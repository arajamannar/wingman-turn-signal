// SPDX-License-Identifier: MIT
//
// Safety logic: the plain, deterministic rules around the intent model.
// This is final v1 logic (not a stand-in): thresholds with a 250 ms hold,
// latch, auto-cancel after the turn, 20 s timeout, thumb buttons always win,
// hazard, pairing gesture, brake light from deceleration, sensor-loss fallback.
#pragma once
#include <Arduino.h>
#include "ingest.h"
#include "imu.h"
#include "intent.h"

enum class Signal : uint8_t { Off = 0, Left, Right, Hazard };
enum class Source : uint8_t { None = 0, Button, Model, Console };

struct SafetyState {
  Signal   signal;
  Source   source;
  uint32_t signal_start_ms;   // blink phase origin
  float    heading0_deg;      // heading when the signal started
  bool     brake;
  bool     gesture_mode;      // false = buttons only (a sensor node is missing)
  uint8_t  live_mask;         // FV_* bits of nodes currently live
  float    hold_l_ms;         // time p(left) has been above threshold
  float    hold_r_ms;
};

void safety_begin();

// Call at 50 Hz with the newest window frame, the live IMU state and the
// smoothed model output. live_mask: FV_* bits of the nodes that are live now.
void safety_update(uint32_t now_ms, const Frame& frame, const FrameState& imu,
                   const float p[P_COUNT], uint8_t live_mask);

// Bench testing from the serial console: same path as the bar's buttons.
void safety_inject_buttons(uint8_t buttons);

const SafetyState& safety_state();
const char* signal_name(Signal s);
const char* source_name(Source s);
