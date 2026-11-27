// SPDX-License-Identifier: MIT
// Axis normalisation for the IMU roles. This is the ONE place to correct axes after
// the first bench or ride test.
//
// Target frame (wingman_protocol.h): x = forward (direction of travel), y = left, z = up,
// right-handed. At rest the accelerometer reads +1 g on the axis that points up.
//
// Two layers, composed at compile time:
//
// 1. Sensor -> board (WM_SENSOR_TO_BOARD). The board frame of the XIAO nRF52840 Sense:
//      +Xb  towards the USB-C connector
//      +Yb  to the left when you look at the top side (shield can, RGB LED) with the
//           USB-C connector pointing away from you
//      +Zb  out of the top side
//    The LSM6DS3TR-C mounting on the Sense board is ASSUMED to match this frame
//    (identity). Verify with the bench test in README.md and fix this row if needed.
//
// 2. Board -> body, per role (WM_BOARD_TO_BODY_*), for the wearing orientation in README.md:
//    Wrist bands: pod on the back of the wrist, top side facing away from the skin,
//      USB-C toward the fingers; nominal riding pose = forearm pointing forward, back of
//      the wrist up. Then Xb = forward, Zb = up, Yb = left: identity.
//    Helmet clip: on the LEFT helmet strap, top side facing outward (away from the head),
//      USB-C pointing down. Then Xb = down, Zb = left, Yb = backward, so
//      x(fwd) = -Yb, y(left) = +Zb, z(up) = -Xb.
//
// Each row of a map says, for one output axis, which input axis to take and its sign:
//   { {src_x, sign_x}, {src_y, sign_y}, {src_z, sign_z} }  with src 0 = X, 1 = Y, 2 = Z.
// Accelerometer and gyroscope use the same map. The map must be a proper rotation
// (determinant +1), otherwise the gyro would be mirrored; a static_assert checks this.
#pragma once

#include <stdint.h>
#include "wm_config.h"

struct wm_axis_src {
  uint8_t src;
  int8_t sign;
};

struct wm_axis_map {
  wm_axis_src out[3];
};

// --- Layer 1: chip mounting on the board (shared by all IMU roles) ---------------
static constexpr wm_axis_map WM_SENSOR_TO_BOARD = {{{0, +1}, {1, +1}, {2, +1}}};  // ASSUMED identity

// --- Layer 2: board -> body per role ---------------------------------------------
static constexpr wm_axis_map WM_BOARD_TO_BODY_WRIST_L = {{{0, +1}, {1, +1}, {2, +1}}};
static constexpr wm_axis_map WM_BOARD_TO_BODY_WRIST_R = {{{0, +1}, {1, +1}, {2, +1}}};
static constexpr wm_axis_map WM_BOARD_TO_BODY_HELMET  = {{{1, -1}, {2, +1}, {0, -1}}};

// ---------------------------------------------------------------------------------
// Compile-time helpers
// ---------------------------------------------------------------------------------
static constexpr int wm_axis_elem(const wm_axis_map &m, int row, int col) {
  return m.out[row].src == col ? m.out[row].sign : 0;
}

static constexpr int wm_axis_det(const wm_axis_map &m) {
  return wm_axis_elem(m, 0, 0) * (wm_axis_elem(m, 1, 1) * wm_axis_elem(m, 2, 2) - wm_axis_elem(m, 1, 2) * wm_axis_elem(m, 2, 1)) -
         wm_axis_elem(m, 0, 1) * (wm_axis_elem(m, 1, 0) * wm_axis_elem(m, 2, 2) - wm_axis_elem(m, 1, 2) * wm_axis_elem(m, 2, 0)) +
         wm_axis_elem(m, 0, 2) * (wm_axis_elem(m, 1, 0) * wm_axis_elem(m, 2, 1) - wm_axis_elem(m, 1, 1) * wm_axis_elem(m, 2, 0));
}

// out = outer(inner(v)): body axis i takes board axis outer.out[i].src, which itself
// takes sensor axis inner.out[that].src.
static constexpr wm_axis_src wm_axis_compose_row(const wm_axis_map &outer, const wm_axis_map &inner, int i) {
  return wm_axis_src{inner.out[outer.out[i].src].src,
                     (int8_t)(outer.out[i].sign * inner.out[outer.out[i].src].sign)};
}

static constexpr wm_axis_map wm_axis_compose(const wm_axis_map &outer, const wm_axis_map &inner) {
  return wm_axis_map{{wm_axis_compose_row(outer, inner, 0), wm_axis_compose_row(outer, inner, 1),
                      wm_axis_compose_row(outer, inner, 2)}};
}

static_assert(wm_axis_det(WM_SENSOR_TO_BOARD) == 1, "sensor->board map must be a proper rotation");
static_assert(wm_axis_det(WM_BOARD_TO_BODY_WRIST_L) == 1, "wrist L map must be a proper rotation");
static_assert(wm_axis_det(WM_BOARD_TO_BODY_WRIST_R) == 1, "wrist R map must be a proper rotation");
static_assert(wm_axis_det(WM_BOARD_TO_BODY_HELMET) == 1, "helmet map must be a proper rotation");

#if WM_ROLE == 1
static constexpr wm_axis_map WM_AXIS_MAP = wm_axis_compose(WM_BOARD_TO_BODY_WRIST_L, WM_SENSOR_TO_BOARD);
#elif WM_ROLE == 2
static constexpr wm_axis_map WM_AXIS_MAP = wm_axis_compose(WM_BOARD_TO_BODY_WRIST_R, WM_SENSOR_TO_BOARD);
#elif WM_ROLE == 3
static constexpr wm_axis_map WM_AXIS_MAP = wm_axis_compose(WM_BOARD_TO_BODY_HELMET, WM_SENSOR_TO_BOARD);
#endif

#if WM_ROLE_IS_IMU
static_assert(wm_axis_det(WM_AXIS_MAP) == 1, "composed axis map must be a proper rotation");

// Apply the role's map to one raw vector (sensor axes) -> body axes.
static inline void wm_axis_apply(const int32_t in[3], int32_t out[3]) {
  for (int i = 0; i < 3; i++) {
    out[i] = WM_AXIS_MAP.out[i].sign * in[WM_AXIS_MAP.out[i].src];
  }
}
#endif
