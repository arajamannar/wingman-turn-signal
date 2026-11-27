// SPDX-License-Identifier: MIT
// Battery monitor, status LED and System OFF.
#pragma once

#include <stdint.h>
#include "wm_config.h"

void power_begin();
// Call every loop: refreshes the battery reading and drives the status LED.
void power_update(uint32_t now, bool connected);

// 0..100, or 255 before the first reading.
uint8_t power_battery_pct();
uint16_t power_battery_mv();
bool power_battery_low();

// RESETREAS captured by the core at boot (bit 16 = woke from System OFF by a GPIO).
uint32_t power_reset_reason();

// Configure the role's wake pins and enter System OFF. Does not return; waking up
// is a full reset.
void power_system_off();
