// SPDX-License-Identifier: MIT
//
// Intent: what the rider's hands are doing, as four class probabilities.
//
// IntentModel is the swap point. v1 ships a hand-tuned stand-in built from a
// few interpretable features; the trained int8 network will implement the same
// predict() call (WM_USE_TFLITE=1, see intent.cpp).
#pragma once
#include "ingest.h"

enum IntentClass : uint8_t { P_NONE = 0, P_LEFT, P_RIGHT, P_OTHER, P_COUNT };

class IntentModel {
 public:
  // Classify the window (newest frame = window.at(0)). Writes probabilities
  // that sum to 1 into out[P_NONE..P_OTHER].
  static void predict(const Window& window, float out[P_COUNT]);
};

// Features the stand-in model computes, kept for the status print and the log.
struct IntentFeatures {
  bool  off_l, off_r;       // hand off the grip
  float t_off_l, t_off_r;   // seconds off the grip (capped at the window length)
  float elev_l, elev_r;     // forearm elevation [deg], 0 = level, - = pointing down
  float swing_l, swing_r;   // wrist yaw since release [deg], + = outward for that side
  float head_l, head_r;     // shoulder-check prime, 1 = just now, 0 = 4 s ago or never
};
const IntentFeatures& intent_last_features();

// Run the model (call at WM_INTENT_HZ). When disabled (buttons-only mode) the
// output is pinned to "none".
void intent_predict(const Window& window, bool enabled);

// Exponential smoothing of the latest model output (call at 50 Hz).
void intent_smooth();

const float* intent_raw();       // last model output
const float* intent_smoothed();  // EMA, what the safety logic uses
