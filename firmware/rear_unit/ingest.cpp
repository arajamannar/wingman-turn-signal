// SPDX-License-Identifier: MIT
#include "ingest.h"
#include <string.h>
#include <math.h>

namespace {

constexpr float kG = 9.80665f;
constexpr float kNodeSamplePeriodMs = 1000.0f / WM_IMU_RATE_HZ;

// Time-stamped ring, oldest -> newest in push order. Small enough to scan.
template <typename T, int N>
struct TimedRing {
  T buf[N];
  int head = -1;
  int count = 0;

  void clear() { head = -1; count = 0; }
  void push(const T& v) {
    head = (head + 1) % N;
    buf[head] = v;
    if (count < N) count++;
  }
  // Sample whose .t is nearest to t, or nullptr if empty.
  const T* nearest(uint32_t t) const {
    if (count == 0) return nullptr;
    const T* best = &buf[head];
    int32_t best_d = abs((int32_t)(best->t - t));
    for (int i = 1; i < count; i++) {
      const T* s = &buf[(head - i + N) % N];
      int32_t d = abs((int32_t)(s->t - t));
      if (d < best_d) { best = s; best_d = d; }
      else if ((int32_t)(s->t - t) < 0) break;   // walked past t, getting worse from here
    }
    return best;
  }
};

struct RawImu   { uint32_t t; int16_t v[6]; };
struct RawBar   { uint32_t t; uint16_t gl, gr; uint8_t buttons; };
struct RawLocal { uint32_t t; float lean, yaw, acc, heading; };

// Maps a node's millis() onto ours. Arrival time minus node time is always
// >= the true offset (radio latency only adds), so track its minimum and let
// it creep up 1 ms per packet to follow crystal drift.
struct ClockMap {
  bool have = false;
  int32_t offset = 0;
  void reset() { have = false; }
  void update(uint32_t arrival, uint32_t node_t) {
    int32_t cand = (int32_t)(arrival - node_t);
    if (!have || cand < offset) { offset = cand; have = true; }
    else if (cand > offset) offset += 1;
  }
  uint32_t to_local(uint32_t node_t) const { return node_t + (uint32_t)offset; }
};

struct NodeData {
  TimedRing<RawImu, 64> imu;     // wrists, helmet: ~1.2 s at 52 Hz
  TimedRing<RawBar, 32> bar;     // bar: ~1.6 s at 20 Hz
  ClockMap clock;
  NodeStats stats;
  bool have_seq = false;
  uint16_t last_seq = 0;
};

portMUX_TYPE g_lock = portMUX_INITIALIZER_UNLOCKED;
NodeData g_nodes[NODE_COUNT];
TimedRing<RawLocal, 32> g_local;   // ~300 ms at 104 Hz, core 1 only

// Button change events from the bar, filled in the host task.
constexpr int kBtnQ = 16;
ButtonEvent g_btn_q[kBtnQ];
volatile int g_btn_w = 0, g_btn_r = 0;
uint8_t g_btn_last = 0;
uint8_t g_buttons_now = 0;

Window g_window;
float g_head_yaw = 0;
uint32_t g_chk_l = 0, g_chk_r = 0;   // millis() of the last shoulder checks, 0 = never
uint32_t g_last_frame_t = 0;

void track_seq(NodeData& n, uint16_t seq) {
  if (n.have_seq) {
    uint16_t expect = n.last_seq + 1;
    if (seq != expect) n.stats.gaps += (uint16_t)(seq - expect);
  }
  n.have_seq = true;
  n.last_seq = seq;
  n.stats.packets++;
}

void imu_to_si(const RawImu& r, float out[6]) {
  for (int i = 0; i < 3; i++) out[i] = r.v[i] / WM_ACC_LSB_PER_G * kG;
  for (int i = 3; i < 6; i++) out[i] = r.v[i] / WM_GYR_LSB_PER_DPS;
}

}  // namespace

const char* node_name(int node) {
  static const char* names[NODE_COUNT] = {"wrist L", "wrist R", "helmet", "bar"};
  return (node >= 0 && node < NODE_COUNT) ? names[node] : "?";
}

void ingest_begin() {
  for (auto& n : g_nodes) {
    n.imu.clear();
    n.bar.clear();
    n.clock.reset();
    memset(&n.stats, 0, sizeof(n.stats));
    n.stats.battery_pct = 255;
    n.have_seq = false;
  }
  g_window.clear();
}

void ingest_node_reset(int node) {
  if (node < 0 || node >= NODE_COUNT) return;
  portENTER_CRITICAL(&g_lock);
  NodeData& n = g_nodes[node];
  n.imu.clear();
  n.bar.clear();
  n.clock.reset();
  n.have_seq = false;
  portEXIT_CRITICAL(&g_lock);
}

// ---------------------------------------------------------------------------
// NimBLE host task
// ---------------------------------------------------------------------------
void ingest_on_imu(int node, const uint8_t* data, size_t len) {
  if (node < 0 || node == NODE_BAR || node >= NODE_COUNT) return;
  if (len < sizeof(wm_imu_batch)) return;
  wm_imu_batch b;
  memcpy(&b, data, sizeof(b));
  uint32_t now = millis();
  uint32_t last_node_t = b.t_ms + (uint32_t)lroundf((WM_IMU_BATCH - 1) * kNodeSamplePeriodMs);

  portENTER_CRITICAL(&g_lock);
  NodeData& n = g_nodes[node];
  track_seq(n, b.seq);
  n.stats.last_ms = now ? now : 1;
  n.stats.battery_pct = b.battery_pct;
  n.stats.flags = b.flags;
  n.clock.update(now, last_node_t);
  for (int i = 0; i < WM_IMU_BATCH; i++) {
    RawImu r;
    r.t = n.clock.to_local(b.t_ms + (uint32_t)lroundf(i * kNodeSamplePeriodMs));
    r.v[0] = b.s[i].ax; r.v[1] = b.s[i].ay; r.v[2] = b.s[i].az;
    r.v[3] = b.s[i].gx; r.v[4] = b.s[i].gy; r.v[5] = b.s[i].gz;
    n.imu.push(r);
  }
  portEXIT_CRITICAL(&g_lock);
}

void ingest_on_bar(const uint8_t* data, size_t len) {
  if (len < sizeof(wm_bar_state)) return;
  wm_bar_state s;
  memcpy(&s, data, sizeof(s));
  uint32_t now = millis();

  portENTER_CRITICAL(&g_lock);
  NodeData& n = g_nodes[NODE_BAR];
  track_seq(n, s.seq);
  n.stats.last_ms = now ? now : 1;
  n.stats.battery_pct = s.battery_pct;
  n.stats.flags = s.buttons & WM_BAR_SENSOR_ERR;
  n.clock.update(now, s.t_ms);
  RawBar r;
  r.t = n.clock.to_local(s.t_ms);
  r.gl = s.grip_l;
  r.gr = s.grip_r;
  r.buttons = s.buttons;
  n.bar.push(r);
  g_buttons_now = s.buttons;

  // Button edges go to the safety logic immediately, not through the delayed window.
  uint8_t btn = s.buttons & (WM_BTN_LEFT | WM_BTN_RIGHT);
  if (btn != g_btn_last) {
    int next = (g_btn_w + 1) % kBtnQ;
    if (next != g_btn_r) {           // drop on overflow; the 20 Hz state resyncs
      g_btn_q[g_btn_w] = {now, btn};
      g_btn_w = next;
    }
    g_btn_last = btn;
  }
  portEXIT_CRITICAL(&g_lock);
}

// ---------------------------------------------------------------------------
// Control loop
// ---------------------------------------------------------------------------
void ingest_push_local(uint32_t t_ms, float lean, float yaw_rate, float acc_long, float heading) {
  g_local.push({t_ms, lean, yaw_rate, acc_long, heading});
}

bool ingest_node_live(int node, uint32_t now_ms) {
  if (node < 0 || node >= NODE_COUNT) return false;
  portENTER_CRITICAL(&g_lock);
  uint32_t last = g_nodes[node].stats.last_ms;
  portEXIT_CRITICAL(&g_lock);
  return last != 0 && (now_ms - last) <= WM_NODE_LOST_MS;
}

NodeStats ingest_node_stats(int node) {
  NodeStats s = {};
  if (node < 0 || node >= NODE_COUNT) return s;
  portENTER_CRITICAL(&g_lock);
  s = g_nodes[node].stats;
  portEXIT_CRITICAL(&g_lock);
  return s;
}

bool ingest_pop_button_event(ButtonEvent& ev) {
  bool got = false;
  portENTER_CRITICAL(&g_lock);
  if (g_btn_r != g_btn_w) {
    ev = g_btn_q[g_btn_r];
    g_btn_r = (g_btn_r + 1) % kBtnQ;
    got = true;
  }
  portEXIT_CRITICAL(&g_lock);
  return got;
}

uint8_t ingest_buttons_now() {
  return ingest_node_live(NODE_BAR, millis()) ? g_buttons_now : 0;
}

const Window& ingest_window() { return g_window; }

const Frame& ingest_build_frame(uint32_t now_ms) {
  Frame f;
  memset(&f, 0, sizeof(f));
  const uint32_t t = now_ms - WM_WINDOW_DELAY_MS;
  f.t_ms = t;

  bool live[NODE_COUNT];
  for (int i = 0; i < NODE_COUNT; i++) live[i] = ingest_node_live(i, now_ms);

  portENTER_CRITICAL(&g_lock);
  if (live[NODE_WRIST_L]) {
    if (const RawImu* r = g_nodes[NODE_WRIST_L].imu.nearest(t)) { imu_to_si(*r, f.wl); f.valid |= FV_WRIST_L; }
  }
  if (live[NODE_WRIST_R]) {
    if (const RawImu* r = g_nodes[NODE_WRIST_R].imu.nearest(t)) { imu_to_si(*r, f.wr); f.valid |= FV_WRIST_R; }
  }
  if (live[NODE_HELMET]) {
    if (const RawImu* r = g_nodes[NODE_HELMET].imu.nearest(t)) {
      f.helmet_gz = r->v[5] / WM_GYR_LSB_PER_DPS;
      f.valid |= FV_HELMET;
    }
  }
  if (live[NODE_BAR]) {
    if (const RawBar* r = g_nodes[NODE_BAR].bar.nearest(t)) {
      f.buttons = r->buttons;
      f.grip_l = r->gl;
      f.grip_r = r->gr;
      f.valid |= FV_BAR;
    }
  }
  portEXIT_CRITICAL(&g_lock);

  if (const RawLocal* r = g_local.nearest(t)) {
    f.lean = r->lean;
    f.yaw_rate = r->yaw;
    f.acc_long = r->acc;
    f.heading = r->heading;
    f.valid |= FV_FRAME;
  }

  // Head yaw relative to the bike: integrate (helmet - frame) yaw rate and
  // high-pass it so slow drift and long head turns fade out.
  float dt = g_last_frame_t ? (t - g_last_frame_t) * 0.001f : 1.0f / WM_WINDOW_HZ;
  if (dt <= 0 || dt > 0.2f) dt = 1.0f / WM_WINDOW_HZ;
  g_last_frame_t = t;
  float keep = 1.0f - dt / WM_HELMET_HP_TAU_S;
  if (f.valid & FV_HELMET) {
    g_head_yaw = g_head_yaw * keep + (f.helmet_gz - f.yaw_rate) * dt;
  } else {
    g_head_yaw *= keep;
  }
  f.head_yaw = g_head_yaw;
  if (f.valid & FV_HELMET) {
    if (g_head_yaw > WM_SHOULDER_CHECK_DEG) g_chk_l = t ? t : 1;
    if (g_head_yaw < -WM_SHOULDER_CHECK_DEG) g_chk_r = t ? t : 1;
  }
  f.chk_age_l = g_chk_l ? fminf((t - g_chk_l) * 0.001f, 99.0f) : 99.0f;
  f.chk_age_r = g_chk_r ? fminf((t - g_chk_r) * 0.001f, 99.0f) : 99.0f;

  g_window.push(f);
  return g_window.newest();
}
