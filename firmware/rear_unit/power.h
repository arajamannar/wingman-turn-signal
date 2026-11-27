// SPDX-License-Identifier: MIT
//
// Power: battery monitoring, the 5 V pixel rail, and deep sleep with wake on
// motion (LSM6DSOX wake-up interrupt on INT1 -> GPIO4).
#pragma once
#include <Arduino.h>
#include "imu.h"

enum class Battery : uint8_t {
  Ok,         // above 3.45 V
  Low,        // below 3.45 V: warn (haptic + tail pulse), everything still on
  TailOnly,   // below 3.30 V: only the tail strip stays lit
  Critical,   // below 3.10 V: deep sleep
  Absent,     // no cell (USB power on the bench): ignore the thresholds
};

struct PowerState {
  float   vbat;      // filtered, volts
  Battery level;
};

// Call first in setup(): rail off, ADC ready, sleep at once if the cell is flat.
void power_begin();

void power_rail(bool on);   // 5 V step-up for the pixels

// Call at 1 Hz. last_activity_ms: last rider interaction seen over BLE
// (buttons or grip pads). Sleeps after WM_SLEEP_IDLE_MS without motion or activity.
void power_update(uint32_t now_ms, const FrameState& imu, uint32_t last_activity_ms);

const PowerState& power_state();
const char* battery_name(Battery b);

// Lights off, log closed, IMU wake armed, then esp_deep_sleep_start().
[[noreturn]] void power_deep_sleep(const char* why, bool timer_recheck);
