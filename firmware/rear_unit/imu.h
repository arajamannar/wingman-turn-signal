// SPDX-License-Identifier: MIT
//
// Rear-unit IMU (LSM6DSOX on the back plate): lean, yaw rate, heading and
// longitudinal acceleration of the bike, in the body frame defined in config.h.
#pragma once
#include <Arduino.h>

struct FrameState {
  bool     ok;             // sensor found and returning data
  float    lean_deg;       // + = leaning left
  float    yaw_rate_dps;   // + = turning left
  float    heading_deg;    // integral of yaw rate since boot, unwrapped
  float    acc_long_ms2;   // low-passed, slope-corrected; - = braking
  bool     moving;         // above the motion thresholds this sample
  uint32_t last_motion_ms; // millis() when motion was last seen
};

// Probe 0x6A / 0x6B, configure 104 Hz +-4 g +-500 dps and run the boot
// calibration (hold the bike upright and still for WM_CAL_SECONDS).
bool imu_begin();

// Read one sample and update the filters. Call at ~104 Hz.
void imu_update();

const FrameState& imu_state();

// Low-power accelerometer + wake-up interrupt on INT1, for deep sleep.
void imu_arm_wakeup();

void imu_print_status(Print& out);
