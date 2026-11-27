// SPDX-License-Identifier: MIT
#include "safety.h"
#include <math.h>
#include "config.h"
#include "protocol.h"
#include "ble_central.h"

namespace {

constexpr uint8_t kBoth = WM_BTN_LEFT | WM_BTN_RIGHT;
constexpr uint8_t kNeeded = FV_BAR | FV_WRIST_L | FV_WRIST_R;   // for gesture mode

SafetyState g = {};
float g_heading_now = 0, g_lean_now = 0;
bool g_imu_ok = false;
bool g_armed_l = true, g_armed_r = true;   // model may trigger that side
uint32_t g_last_ms = 0;

// --- signal transitions -----------------------------------------------------
void start_signal(Signal s, Source src, uint32_t now, bool haptic) {
  g.signal = s;
  g.source = src;
  g.signal_start_ms = now;
  g.heading0_deg = g_heading_now;
  g.hold_l_ms = g.hold_r_ms = 0;
  if (haptic) ble_send_haptic(WM_HAPTIC_CONFIRM);
  Serial.printf("[signal] %s ON (%s)\n", signal_name(s), source_name(src));
}

void stop_signal(const char* why, bool haptic) {
  if (g.signal == Signal::Off) return;
  Serial.printf("[signal] %s OFF (%s)\n", signal_name(g.signal), why);
  g.signal = Signal::Off;
  g.source = Source::None;
  g_armed_l = g_armed_r = false;   // the arm must come down before the model can fire again
  if (haptic) ble_send_haptic(WM_HAPTIC_CONFIRM);
}

// --- thumb buttons ----------------------------------------------------------
// A single press acts at once (latency target 60 ms). If the other button
// follows within WM_CHORD_WINDOW_MS it was meant as "both": the single action
// is undone and the press becomes a hazard toggle or a pairing hold.
enum class BtnPhase : uint8_t { Idle, Single, Chord, WaitRelease };

struct Snapshot { Signal signal; Source source; uint32_t start; float heading0; };

struct {
  BtnPhase phase = BtnPhase::Idle;
  uint8_t  prev = 0;
  uint32_t t0 = 0;
  bool     haptic_pending = false;
  bool     pairing_fired = false;
  Snapshot undo = {};
} b;

void press_side(Signal side, uint32_t now, bool haptic_now) {
  if (g.signal == side) {
    stop_signal("button", haptic_now);
  } else {
    if (g.signal != Signal::Off) {
      Serial.printf("[signal] %s -> %s (button)\n", signal_name(g.signal), signal_name(side));
    }
    start_signal(side, Source::Button, now, haptic_now);
  }
}

void on_buttons(uint8_t now_btn, uint32_t t, Source src) {
  uint8_t pressed = now_btn & ~b.prev;
  switch (b.phase) {
    case BtnPhase::Idle:
      if (now_btn == kBoth) {
        b.phase = BtnPhase::Chord;
        b.t0 = t;
        b.pairing_fired = false;
      } else if (pressed) {
        b.undo = {g.signal, g.source, g.signal_start_ms, g.heading0_deg};
        press_side(pressed & WM_BTN_LEFT ? Signal::Left : Signal::Right, t, false);
        if (src == Source::Console && g.signal != Signal::Off) g.source = Source::Console;
        b.haptic_pending = true;
        b.phase = BtnPhase::Single;
        b.t0 = t;
      }
      break;

    case BtnPhase::Single:
      if (now_btn == kBoth && t - b.t0 <= WM_CHORD_WINDOW_MS) {
        // Both buttons after all: take the single press back.
        g.signal = b.undo.signal;
        g.source = b.undo.source;
        g.signal_start_ms = b.undo.start;
        g.heading0_deg = b.undo.heading0;
        Serial.printf("[signal] both buttons: back to %s\n", signal_name(g.signal));
        b.haptic_pending = false;
        b.phase = BtnPhase::Chord;
        b.pairing_fired = false;
      } else if (now_btn == kBoth) {
        // Other button pressed while the first is still held, well after it.
        press_side(pressed & WM_BTN_LEFT ? Signal::Left : Signal::Right, t, true);
        b.phase = BtnPhase::WaitRelease;
      } else if (pressed) {
        // One released and the other pressed between two packets: a new press.
        if (b.haptic_pending) ble_send_haptic(WM_HAPTIC_CONFIRM);
        b.haptic_pending = false;
        b.phase = BtnPhase::Idle;
        b.prev = now_btn & ~pressed;
        on_buttons(now_btn, t, src);
        return;
      } else if (now_btn == 0) {
        if (b.haptic_pending) ble_send_haptic(WM_HAPTIC_CONFIRM);
        b.haptic_pending = false;
        b.phase = BtnPhase::Idle;
      }
      break;

    case BtnPhase::Chord:
      if (now_btn != kBoth) {
        if (!b.pairing_fired && t - b.t0 < WM_HAZARD_PRESS_MAX_MS) {
          if (g.signal == Signal::Hazard) {
            stop_signal("both buttons", true);
          } else {
            g.signal = Signal::Off;
            start_signal(Signal::Hazard, src == Source::Console ? Source::Console : Source::Button, t, true);
          }
        }
        b.phase = now_btn == 0 ? BtnPhase::Idle : BtnPhase::WaitRelease;
      }
      break;

    case BtnPhase::WaitRelease:
      if (now_btn == 0) b.phase = BtnPhase::Idle;
      break;
  }
  b.prev = now_btn;
}

void buttons_tick(uint32_t now) {
  if (b.phase == BtnPhase::Single && b.haptic_pending && now - b.t0 > WM_CHORD_WINDOW_MS) {
    ble_send_haptic(WM_HAPTIC_CONFIRM);
    b.haptic_pending = false;
  }
  if (b.phase == BtnPhase::Chord && !b.pairing_fired && b.prev == kBoth && now - b.t0 >= WM_PAIRING_HOLD_MS) {
    b.pairing_fired = true;
    b.phase = BtnPhase::WaitRelease;
    Serial.println("[safety] both buttons held 3 s: pairing mode");
    ble_start_pairing();
  }
}

void buttons_reset() {
  if (b.phase == BtnPhase::Single && b.haptic_pending) ble_send_haptic(WM_HAPTIC_CONFIRM);
  b.phase = BtnPhase::Idle;
  b.prev = 0;
  b.haptic_pending = false;
}

void describe_mask(uint8_t missing, char* buf, size_t n) {
  buf[0] = 0;
  for (int i = 0; i < NODE_COUNT; i++) {
    if (missing & (1 << i)) {
      if (buf[0]) strlcat(buf, ", ", n);
      strlcat(buf, node_name(i), n);
    }
  }
}

}  // namespace

const char* signal_name(Signal s) {
  switch (s) {
    case Signal::Left: return "LEFT";
    case Signal::Right: return "RIGHT";
    case Signal::Hazard: return "HAZARD";
    default: return "off";
  }
}

const char* source_name(Source s) {
  switch (s) {
    case Source::Button: return "button";
    case Source::Model: return "gesture";
    case Source::Console: return "console";
    default: return "-";
  }
}

void safety_begin() {
  g = {};
  g.gesture_mode = false;   // until the bar and both wrists are streaming
  g_last_ms = millis();
}

void safety_inject_buttons(uint8_t buttons) {
  on_buttons(buttons & kBoth, millis(), Source::Console);
}

const SafetyState& safety_state() { return g; }

void safety_update(uint32_t now, const Frame& frame, const FrameState& imu,
                   const float p[P_COUNT], uint8_t live_mask) {
  float dt_ms = (float)(now - g_last_ms);
  if (dt_ms <= 0 || dt_ms > 200) dt_ms = 1000.0f / WM_WINDOW_HZ;
  g_last_ms = now;
  g_imu_ok = imu.ok;
  g_heading_now = imu.heading_deg;
  g_lean_now = imu.lean_deg;
  g.live_mask = live_mask;

  // 1. Sensor loss -> buttons-only mode.
  bool gesture_ok = (live_mask & kNeeded) == kNeeded;
  if (gesture_ok != g.gesture_mode) {
    g.gesture_mode = gesture_ok;
    g.hold_l_ms = g.hold_r_ms = 0;
    if (gesture_ok) {
      Serial.println("[safety] all sensors live: gesture mode");
    } else {
      char who[48];
      describe_mask(kNeeded & ~live_mask, who, sizeof(who));
      Serial.printf("[safety] sensor lost (%s): buttons-only mode\n", who);
      ble_send_haptic(WM_HAPTIC_SENSOR_LOST);
    }
  }

  // 2. Thumb buttons always win.
  if (live_mask & FV_BAR) {
    ButtonEvent ev;
    while (ingest_pop_button_event(ev)) on_buttons(ev.buttons, ev.t_ms, Source::Button);
  } else if (b.phase != BtnPhase::Idle && b.prev != 0) {
    buttons_reset();
  }
  buttons_tick(now);

  // 3. Model trigger: a side above threshold for 250 ms.
  if (g.gesture_mode && g.signal != Signal::Hazard) {
    float th_l = frame.chk_age_l < WM_SHOULDER_CHECK_S ? WM_TRIGGER_P_PRIMED : WM_TRIGGER_P;
    float th_r = frame.chk_age_r < WM_SHOULDER_CHECK_S ? WM_TRIGGER_P_PRIMED : WM_TRIGGER_P;
    if (p[P_LEFT] < WM_REARM_P) g_armed_l = true;
    if (p[P_RIGHT] < WM_REARM_P) g_armed_r = true;
    g.hold_l_ms = p[P_LEFT] > th_l ? g.hold_l_ms + dt_ms : 0;
    g.hold_r_ms = p[P_RIGHT] > th_r ? g.hold_r_ms + dt_ms : 0;
    if (g_armed_l && g.hold_l_ms >= WM_TRIGGER_HOLD_MS && g.signal != Signal::Left) {
      Serial.printf("[intent] left %.2f held %d ms%s\n", p[P_LEFT], WM_TRIGGER_HOLD_MS,
                    th_l < WM_TRIGGER_P ? " (shoulder check primed)" : "");
      start_signal(Signal::Left, Source::Model, now, true);
    } else if (g_armed_r && g.hold_r_ms >= WM_TRIGGER_HOLD_MS && g.signal != Signal::Right) {
      Serial.printf("[intent] right %.2f held %d ms%s\n", p[P_RIGHT], WM_TRIGGER_HOLD_MS,
                    th_r < WM_TRIGGER_P ? " (shoulder check primed)" : "");
      start_signal(Signal::Right, Source::Model, now, true);
    }
  } else {
    g.hold_l_ms = g.hold_r_ms = 0;
  }

  // 4. Latched turn signal: auto-cancel after the turn, or time out.
  if (g.signal == Signal::Left || g.signal == Signal::Right) {
    float dh = fabsf(g_heading_now - g.heading0_deg);
    if (g_imu_ok && dh >= WM_CANCEL_HEADING_DEG && fabsf(g_lean_now) < WM_CANCEL_LEAN_DEG) {
      char why[64];
      snprintf(why, sizeof(why), "turn done: heading %.0f deg, lean %.1f deg", dh, g_lean_now);
      stop_signal(why, true);
    } else if (now - g.signal_start_ms > WM_SIGNAL_TIMEOUT_MS) {
      stop_signal("no turn after 20 s", true);
    }
  }

  // 5. Brake light from deceleration alone, with hysteresis.
  if (!imu.ok) {
    g.brake = false;
  } else if (!g.brake && imu.acc_long_ms2 < WM_BRAKE_ON_MS2) {
    g.brake = true;
    Serial.printf("[brake] ON (%.1f m/s2)\n", imu.acc_long_ms2);
  } else if (g.brake && imu.acc_long_ms2 > WM_BRAKE_OFF_MS2) {
    g.brake = false;
    Serial.println("[brake] off");
  }
}
