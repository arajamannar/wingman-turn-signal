// SPDX-License-Identifier: MIT
//
// Wingman rear unit, firmware v1.
//
// Seeed XIAO ESP32S3 Sense under the saddle: BLE central for the four sensor
// nodes, frame IMU, intent model, safety logic, lights, power and data logging.
// See README.md in this folder for wiring, build and use.
//
// Scheduling: one cooperative fixed-rate loop on core 1 runs the control path
//   imu 104 Hz -> window 50 Hz -> intent 10 Hz -> safety 50 Hz -> lights 100 Hz,
//   power 1 Hz, serial console.
// Core 0 runs the NimBLE host, the BLE manager, the haptic writer and the
// microSD logger, so radio and card latency never stall the lights.

#include "config.h"
#include "protocol.h"
#include "ingest.h"
#include "imu.h"
#include "intent.h"
#include "safety.h"
#include "lights.h"
#include "power.h"
#include "logger.h"
#include "ble_central.h"

namespace {

// Fixed-rate tick that catches up without bursting after a long stall.
struct Every {
  uint32_t period_us;
  uint32_t next_us;
  bool due(uint32_t now_us) {
    if ((int32_t)(now_us - next_us) < 0) return false;
    next_us += period_us;
    if ((int32_t)(now_us - next_us) > (int32_t)(4 * period_us)) next_us = now_us + period_us;
    return true;
  }
};

Every t_imu    = {1000000UL / WM_IMU_RATE_HZ_LOCAL, 0};
Every t_frame  = {1000000UL / WM_WINDOW_HZ, 0};
Every t_lights = {10000UL, 0};
Every t_power  = {1000000UL, 0};

uint32_t g_frames = 0;
uint32_t g_last_activity = 0;
uint8_t g_last_buttons = 0;

constexpr uint8_t kGestureNodes = FV_BAR | FV_WRIST_L | FV_WRIST_R;

uint8_t live_mask(uint32_t now) {
  uint8_t m = 0;
  for (int i = 0; i < NODE_COUNT; i++) if (ingest_node_live(i, now)) m |= (1 << i);
  if (imu_state().ok) m |= FV_FRAME;
  return m;
}

void frame_tick(uint32_t now) {
  const Frame& f = ingest_build_frame(now);
  uint8_t live = live_mask(now);
  bool gesture_ok = (live & kGestureNodes) == kGestureNodes;

  if (g_frames++ % (WM_WINDOW_HZ / WM_INTENT_HZ) == 0) intent_predict(ingest_window(), gesture_ok);
  intent_smooth();
  safety_update(now, f, imu_state(), intent_smoothed(), live);

  // Rider input over BLE keeps the unit awake (sensor streams alone do not).
  uint8_t btn = ingest_buttons_now();
  if (btn != g_last_buttons) {
    g_last_buttons = btn;
    g_last_activity = now;
  }

  if (logger_active()) {
    const SafetyState& s = safety_state();
    LogRecord r;
    r.f = f;
    memcpy(r.p, intent_smoothed(), sizeof(r.p));
    r.signal = (uint8_t)s.signal;
    r.source = (uint8_t)s.source;
    r.brake = s.brake;
    r.gesture_mode = s.gesture_mode;
    r.vbat = power_state().vbat;
    logger_push(r);
  }
}

void print_status() {
  uint32_t now = millis();
  const SafetyState& s = safety_state();
  const float* p = intent_smoothed();
  const IntentFeatures& ft = intent_last_features();
  const PowerState& ps = power_state();

  Serial.printf("\n--- %s %s, up %lu s ---\n", WM_FW_NAME, WM_FW_VERSION, (unsigned long)(now / 1000));
  Serial.printf("signal: %s", signal_name(s.signal));
  if (s.signal != Signal::Off) {
    Serial.printf(" (%s) for %.1f s, heading change %.0f deg", source_name(s.source),
                  (now - s.signal_start_ms) / 1000.0f, imu_state().heading_deg - s.heading0_deg);
  }
  Serial.printf(" | brake %s | %s\n", s.brake ? "ON" : "off", s.gesture_mode ? "gesture mode" : "buttons only");
  Serial.printf("model: none %.2f  left %.2f  right %.2f  other %.2f | hold L %.0f ms  R %.0f ms\n",
                p[P_NONE], p[P_LEFT], p[P_RIGHT], p[P_OTHER], s.hold_l_ms, s.hold_r_ms);
  Serial.printf("hands: L %s %.1f s elev %+.0f swing %+.0f | R %s %.1f s elev %+.0f swing %+.0f | check L %.2f R %.2f\n",
                ft.off_l ? "off" : "on ", ft.t_off_l, ft.elev_l, ft.swing_l,
                ft.off_r ? "off" : "on ", ft.t_off_r, ft.elev_r, ft.swing_r, ft.head_l, ft.head_r);
  Serial.printf("battery: %.2f V %s\n", ps.vbat, battery_name(ps.level));
  imu_print_status(Serial);
  ble_print_status(Serial);
  logger_print_status(Serial);
  Serial.println("keys: ? status  l/r left/right button  b both buttons  p pairing  f forget nodes  z sleep");
}

void console() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    switch (c) {
      case '?': print_status(); break;
      case 'l': safety_inject_buttons(WM_BTN_LEFT); safety_inject_buttons(0); break;
      case 'r': safety_inject_buttons(WM_BTN_RIGHT); safety_inject_buttons(0); break;
      case 'b': safety_inject_buttons(WM_BTN_LEFT | WM_BTN_RIGHT); safety_inject_buttons(0); break;
      case 'p': ble_start_pairing(); break;
      case 'f': ble_forget_all(); break;
      case 'z': power_deep_sleep("console", false); break;
      case '\r': case '\n': case ' ': break;
      default: Serial.println("keys: ? status  l/r left/right button  b both buttons  p pairing  f forget nodes  z sleep");
    }
    g_last_activity = millis();
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 800) delay(10);   // USB CDC: don't wait long without a host
  Serial.printf("\n[boot] %s %s\n", WM_FW_NAME, WM_FW_VERSION);

  power_begin();          // may go straight back to sleep on a flat cell
  ingest_begin();
  safety_begin();
  lights_begin();
  lights_update(millis(), safety_state(), power_state());   // tail on while calibrating
  imu_begin();            // ~2 s: hold the bike upright and still
  ble_begin();
  logger_begin();

  uint32_t now_us = micros();
  t_imu.next_us = t_frame.next_us = t_lights.next_us = now_us;
  t_power.next_us = now_us + 1000000UL;
  g_last_activity = millis();
  Serial.println("[boot] ready, press ? for status");
}

void loop() {
  uint32_t now_us = micros();

  if (t_imu.due(now_us)) {
    imu_update();
    const FrameState& st = imu_state();
    ingest_push_local(millis(), st.lean_deg, st.yaw_rate_dps, st.acc_long_ms2, st.heading_deg);
  }
  if (t_frame.due(now_us)) frame_tick(millis());
  if (t_lights.due(now_us)) lights_update(millis(), safety_state(), power_state());
  if (t_power.due(now_us)) power_update(millis(), imu_state(), g_last_activity);
  console();

  delay(1);   // let the idle task run; every period above is >= 9 ms
}
