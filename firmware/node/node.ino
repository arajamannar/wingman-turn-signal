// SPDX-License-Identifier: MIT
// Wingman sensor node firmware, v1.
//
// One sketch for all four sensor nodes. The role is fixed at build time with
// -DWM_ROLE=1|2|3|4 (left wrist, right wrist, helmet, handlebar); see README.md for the
// arduino-cli commands. The node is a BLE peripheral; the rear unit is the only central.

#include <Arduino.h>
#include "wm_config.h"
#include "ble_link.h"
#include "power.h"
#if WM_ROLE_IS_IMU
#include "imu_node.h"
#else
#include "bar_node.h"
#endif

void setup() {
#if WM_DEBUG
  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 2000) delay(10);
#endif
  WM_LOG("Wingman node %s, role %d, reset reason 0x%08lx", WM_DEVICE_NAME, WM_ROLE,
         (unsigned long)power_reset_reason());

  power_begin();

#if WM_ROLE_IS_IMU
  imu_node_begin();
#else
  bar_node_begin();
#endif

  ble_begin();
}

void loop() {
  const uint32_t now = millis();

  ble_update(now);
  power_update(now, ble_connected());

#if WM_ROLE_IS_IMU
  imu_node_update(now);
#else
  bar_node_update(now);
#endif

  // Not connected for WM_SLEEP_AFTER_MS: shut down until the wake source fires.
  if (!ble_connected() && (now - ble_last_activity_ms()) > WM_SLEEP_AFTER_MS) {
    WM_LOG("idle for %lu ms, entering System OFF", (unsigned long)(now - ble_last_activity_ms()));
    ble_stop();
#if WM_ROLE_IS_IMU
    imu_node_prepare_sleep();
#else
    bar_node_prepare_sleep();
#endif
    power_system_off();  // does not return
  }

#if WM_ROLE_IS_IMU
  delay(imu_node_idle_ms(millis()));
#else
  delay(WM_BAR_POLL_MS);
#endif
}
