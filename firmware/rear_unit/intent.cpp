// SPDX-License-Identifier: MIT
#include "intent.h"
#include <math.h>

namespace {

constexpr float kDeg = 180.0f / (float)M_PI;
constexpr float kDt = 1.0f / WM_WINDOW_HZ;

float g_raw[P_COUNT] = {1, 0, 0, 0};
float g_ema[P_COUNT] = {1, 0, 0, 0};
IntentFeatures g_feat = {};

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

void set_none(float p[P_COUNT]) {
  p[P_NONE] = 1;
  p[P_LEFT] = p[P_RIGHT] = p[P_OTHER] = 0;
}

void softmax(const float z[P_COUNT], float out[P_COUNT]) {
  float mx = z[0];
  for (int i = 1; i < P_COUNT; i++) mx = fmaxf(mx, z[i]);
  float sum = 0;
  for (int i = 0; i < P_COUNT; i++) { out[i] = expf(z[i] - mx); sum += out[i]; }
  for (int i = 0; i < P_COUNT; i++) out[i] /= sum;
}

// Per-wrist features from the window.
//   side: 0 = left, 1 = right
void wrist_features(const Window& w, int side, bool& off, float& t_off, float& elev, float& swing) {
  const uint8_t grip_bit = side == 0 ? WM_GRIP_L_TOUCHED : WM_GRIP_R_TOUCHED;
  auto imu = [side](const Frame& f) -> const float* { return side == 0 ? f.wl : f.wr; };
  const int n = w.size();

  // Hand off the grip, and for how long.
  int k = 0;
  while (k < n && (w.at(k).valid & FV_BAR) && !(w.at(k).buttons & grip_bit)) k++;
  off = k > 0;
  t_off = k * kDt;

  // Forearm elevation from gravity, averaged over the last 0.3 s.
  // Node frame: x along the forearm (forward with the hand on the grip), z up.
  float ax = 0, ay = 0, az = 0;
  int m = n < WM_ELEV_AVG_FRAMES ? n : WM_ELEV_AVG_FRAMES;
  for (int i = 0; i < m; i++) {
    const float* s = imu(w.at(i));
    ax += s[0]; ay += s[1]; az += s[2];
  }
  float amag = sqrtf(ax * ax + ay * ay + az * az);
  elev = amag > 1e-3f ? asinf(clampf(ax / amag, -1, 1)) * kDeg : 0;

  // Outward swing: wrist rotation about vertical since the grip was released,
  // integrated oldest -> newest. Gravity direction is tracked with a light
  // low-pass because the forearm reorients during the swing.
  swing = 0;
  if (off) {
    const float* s0 = imu(w.at(k - 1));
    float gx = s0[0], gy = s0[1], gz = s0[2];
    for (int i = k - 1; i >= 0; i--) {
      const float* s = imu(w.at(i));
      gx += (s[0] - gx) * 0.2f;
      gy += (s[1] - gy) * 0.2f;
      gz += (s[2] - gz) * 0.2f;
      float gm = sqrtf(gx * gx + gy * gy + gz * gz);
      if (gm < 1e-3f) continue;
      float yaw = (s[3] * gx + s[4] * gy + s[5] * gz) / gm;   // deg/s, + = counter-clockwise from above
      swing += yaw * kDt;
    }
    if (side == 1) swing = -swing;   // outward for the right arm is clockwise
  }
}

void standin_predict(const Window& w, float out[P_COUNT]) {
  if (w.size() == 0) { set_none(out); return; }
  IntentFeatures& f = g_feat;
  wrist_features(w, 0, f.off_l, f.t_off_l, f.elev_l, f.swing_l);
  wrist_features(w, 1, f.off_r, f.t_off_r, f.elev_r, f.swing_r);
  const Frame& now = w.at(0);
  f.head_l = clampf(1.0f - now.chk_age_l / WM_SHOULDER_CHECK_S, 0, 1);
  f.head_r = clampf(1.0f - now.chk_age_r / WM_SHOULDER_CHECK_S, 0, 1);

  // "Arm out level to the side": swung outward and held near horizontal.
  float reach_l = clampf(f.swing_l / WM_SWING_FULL_DEG, 0, 1);
  float reach_r = clampf(f.swing_r / WM_SWING_FULL_DEG, 0, 1);
  float level_l = expf(-powf(f.elev_l / WM_ELEV_SIGMA_DEG, 2));
  float level_r = expf(-powf(f.elev_r / WM_ELEV_SIGMA_DEG, 2));
  float s_l = reach_l * level_l;
  float s_r = reach_r * level_r;
  float off_any = (f.off_l || f.off_r) ? 1.0f : 0.0f;

  // Logistic scores, same shape as the browser simulation's stand-in.
  float z[P_COUNT];
  z[P_NONE]  = 3.0f - 6.0f * off_any;
  z[P_LEFT]  = -5.0f + 7.0f * s_l + 2.0f * fminf(f.t_off_l / 0.8f, 1.0f) * s_l + 2.2f * f.head_l - (f.off_l ? 0.0f : 3.0f);
  z[P_RIGHT] = -5.0f + 7.0f * s_r + 2.0f * fminf(f.t_off_r / 0.8f, 1.0f) * s_r + 2.2f * f.head_r - (f.off_r ? 0.0f : 3.0f);
  z[P_OTHER] = -2.5f + 5.5f * off_any * (1.0f - fmaxf(s_l, s_r));
  softmax(z, out);
}

#if WM_USE_TFLITE
// ---------------------------------------------------------------------------
// TODO(model): trained int8 temporal CNN (TensorFlow Lite Micro + ESP-NN).
//
// Plan, so the stand-in can be swapped without touching the safety logic:
//   1. Collect labelled rides with the microSD logger (README: "Logging").
//   2. Train on 2 s x 50 Hz windows of the logged channels; export int8 .tflite.
//   3. Convert to a C array (xxd -i) as model_data.h in this folder.
//   4. Add the TFLite Micro library, build an interpreter with a static arena
//      (~30 KB), quantise the Window channels in the same order and scale as
//      training, invoke, dequantise the 4 outputs and softmax if needed.
//   5. Keep the output order P_NONE, P_LEFT, P_RIGHT, P_OTHER.
// Target: under 10 ms per call at 10 Hz on core 1.
// ---------------------------------------------------------------------------
#error "WM_USE_TFLITE=1: the trained model is not part of v1 yet, see the TODO in intent.cpp"
void tflite_predict(const Window& w, float out[P_COUNT]);
#endif

}  // namespace

void IntentModel::predict(const Window& window, float out[P_COUNT]) {
#if WM_USE_TFLITE
  tflite_predict(window, out);
#else
  standin_predict(window, out);
#endif
}

const IntentFeatures& intent_last_features() { return g_feat; }

void intent_predict(const Window& window, bool enabled) {
  if (!enabled) {
    set_none(g_raw);
    set_none(g_ema);
    return;
  }
  IntentModel::predict(window, g_raw);
}

void intent_smooth() {
  for (int i = 0; i < P_COUNT; i++) g_ema[i] += (g_raw[i] - g_ema[i]) * WM_EMA_ALPHA;
}

const float* intent_raw() { return g_raw; }
const float* intent_smoothed() { return g_ema; }
