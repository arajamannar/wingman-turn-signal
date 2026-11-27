// SPDX-License-Identifier: MIT
// BLE peripheral: Wingman service, advertising, connection parameters.
#pragma once

#include <stdint.h>
#include "wm_config.h"

void ble_begin();
void ble_stop();

// Call from the loop: sends the PHY / data length / MTU / interval requests after connecting.
void ble_update(uint32_t now);

bool ble_connected();
// millis() of the last connect/disconnect (or boot). Used for the 2 minute sleep timer.
uint32_t ble_last_activity_ms();

// Send one notification on the role's data characteristic. Returns false if the
// central is not subscribed or the SoftDevice queue is full.
bool ble_notify_data(const void *data, uint16_t len);
bool ble_data_subscribed();

// Last config written by the central (wm_config), and a flag that it changed.
bool ble_take_config(wm_config *out);

#if WM_ROLE_IS_BAR
// Haptic pattern written by the central (0 = none pending). Clears the pending value.
uint8_t ble_take_haptic();
#endif
