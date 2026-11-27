// SPDX-License-Identifier: MIT
// Wrist band / helmet clip: LSM6DS3TR-C sampling, axis normalisation, batching.
#pragma once

#include <stdint.h>
#include "wm_config.h"

#if WM_ROLE_IS_IMU
void imu_node_begin();
void imu_node_update(uint32_t now);
// How long the loop may sleep before the next IMU poll is due.
uint32_t imu_node_idle_ms(uint32_t now);
// Put the IMU into low-power accelerometer mode with the wake-up interrupt on INT1.
void imu_node_prepare_sleep();
#endif
