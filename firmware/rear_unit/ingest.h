// SPDX-License-Identifier: MIT
//
// Ingest: turns BLE packets from the four sensor nodes and the rear unit's own
// IMU into one time-aligned 50 Hz window (the last 2 s), the input of the
// intent model.
//
// Threading: the *_on_* functions run in the NimBLE host task (core 0) and only
// copy data into small per-node rings under a spinlock. Everything else runs in
// the control loop (core 1).
#pragma once
#include <Arduino.h>
#include "config.h"
#include "protocol.h"

// Node index = wm_role - 1.
enum NodeId : uint8_t { NODE_WRIST_L = 0, NODE_WRIST_R, NODE_HELMET, NODE_BAR, NODE_COUNT };

inline int node_from_role(uint8_t role) {
  return (role >= WM_ROLE_WRIST_L && role <= WM_ROLE_BAR) ? role - 1 : -1;
}
const char* node_name(int node);   // "wrist L", "wrist R", "helmet", "bar"

// Frame.valid bits
enum : uint8_t {
  FV_WRIST_L = 1 << NODE_WRIST_L,
  FV_WRIST_R = 1 << NODE_WRIST_R,
  FV_HELMET  = 1 << NODE_HELMET,
  FV_BAR     = 1 << NODE_BAR,
  FV_FRAME   = 1 << 4,   // rear unit IMU
};

// One 50 Hz sample of every channel. Node IMU channels are in the node's own
// normalised frame (x forward, y left, z up as worn), see wingman_protocol.h.
struct Frame {
  uint32_t t_ms;          // rear-unit millis() this frame describes
  uint8_t  valid;         // FV_* bits: which sources were live
  uint8_t  buttons;       // WM_BTN_* | WM_GRIP_*_TOUCHED from the bar
  uint16_t grip_l;        // raw capacitive deltas from the bar
  uint16_t grip_r;
  float    wl[6];         // left wrist:  ax ay az [m/s^2], gx gy gz [deg/s]
  float    wr[6];         // right wrist
  float    helmet_gz;     // helmet yaw rate [deg/s], + = left
  float    head_yaw;      // head yaw relative to the bike, high-passed [deg], + = left
  float    chk_age_l;     // seconds since the last left shoulder check (capped at 99)
  float    chk_age_r;
  float    lean;          // frame lean [deg], + = left
  float    yaw_rate;      // frame yaw rate [deg/s], + = left
  float    acc_long;      // frame longitudinal accel, low-passed [m/s^2], - = braking
  float    heading;       // integrated frame heading [deg], unwrapped
};

// Fixed-size ring of the most recent frames.
class Window {
 public:
  static const int N = WM_WINDOW_FRAMES;
  void push(const Frame& f) {
    head_ = (head_ + 1) % N;
    buf_[head_] = f;
    if (count_ < N) count_++;
  }
  int size() const { return count_; }
  // age 0 = newest frame, age size()-1 = oldest
  const Frame& at(int age) const { return buf_[(head_ - age + N) % N]; }
  const Frame& newest() const { return buf_[head_]; }
  void clear() { count_ = 0; }

 private:
  Frame buf_[N] = {};
  int head_ = N - 1;
  int count_ = 0;
};

// Button change as reported by the bar, in arrival order.
struct ButtonEvent {
  uint32_t t_ms;
  uint8_t  buttons;   // WM_BTN_LEFT | WM_BTN_RIGHT bits only
};

struct NodeStats {
  uint32_t packets;
  uint32_t gaps;         // missing sequence numbers
  uint32_t last_ms;      // millis() of the last packet, 0 = never
  uint8_t  battery_pct;  // 255 = unknown
  uint8_t  flags;        // node error flags from the last packet
};

void ingest_begin();

// --- core 0, NimBLE host task ---------------------------------------------
void ingest_on_imu(int node, const uint8_t* data, size_t len);
void ingest_on_bar(const uint8_t* data, size_t len);
void ingest_node_reset(int node);   // new connection: forget clock offset and samples

// --- core 1, control loop -------------------------------------------------
// Rear-unit IMU output, pushed at the IMU rate.
void ingest_push_local(uint32_t t_ms, float lean, float yaw_rate, float acc_long, float heading);

// Build the frame for time (now - WM_WINDOW_DELAY_MS) and append it to the window.
const Frame& ingest_build_frame(uint32_t now_ms);
const Window& ingest_window();

bool ingest_node_live(int node, uint32_t now_ms);
NodeStats ingest_node_stats(int node);
bool ingest_pop_button_event(ButtonEvent& ev);
uint8_t ingest_buttons_now();   // latest bar button + grip bits, 0 if the bar is lost
