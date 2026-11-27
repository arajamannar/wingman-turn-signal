// SPDX-License-Identifier: MIT
// Build-time configuration for the Wingman sensor node firmware.
//
// The role is chosen at build time with -DWM_ROLE=<n> (see README.md):
//   1 = left wrist band, 2 = right wrist band, 3 = helmet clip, 4 = handlebar node.
// Everything else here is a tunable default; change it here, not in the modules.
#pragma once

#include "wingman_protocol.h"

// ---------------------------------------------------------------------------
// Role
// ---------------------------------------------------------------------------
#ifndef WM_ROLE
#define WM_ROLE 1  // default: left wrist band (WM_ROLE_WRIST_L)
#endif

#if WM_ROLE == 1
#define WM_ROLE_NAME_SUFFIX "WL"
#define WM_ROLE_IS_IMU 1
#elif WM_ROLE == 2
#define WM_ROLE_NAME_SUFFIX "WR"
#define WM_ROLE_IS_IMU 1
#elif WM_ROLE == 3
#define WM_ROLE_NAME_SUFFIX "HM"
#define WM_ROLE_IS_IMU 1
#elif WM_ROLE == 4
#define WM_ROLE_NAME_SUFFIX "BAR"
#define WM_ROLE_IS_IMU 0
#else
#error "WM_ROLE must be 1 (WRIST_L), 2 (WRIST_R), 3 (HELMET) or 4 (BAR)"
#endif

#define WM_ROLE_IS_BAR (!WM_ROLE_IS_IMU)
#define WM_DEVICE_NAME (WM_DEVICE_NAME_PREFIX WM_ROLE_NAME_SUFFIX)

// The IMU roles need the Sense board (onboard LSM6DS3TR-C on the internal I2C bus).
#if WM_ROLE_IS_IMU && !defined(TARGET_SEEED_XIAO_NRF52840_SENSE) && !defined(ARDUINO_Seeed_XIAO_nRF52840_Sense)
#error "IMU roles (1-3) must be built for the XIAO nRF52840 Sense FQBN (Seeeduino:nrf52:xiaonRF52840Sense)"
#endif

// ---------------------------------------------------------------------------
// Debug output on the USB serial port (0 = off). Leave off for battery builds.
// ---------------------------------------------------------------------------
#ifndef WM_DEBUG
#define WM_DEBUG 0
#endif

// ---------------------------------------------------------------------------
// BLE link
// ---------------------------------------------------------------------------
#define WM_BLE_TX_POWER_DBM 0       // 0 dBm reaches the rear unit with margin
#define WM_BLE_MTU 185
#define WM_ADV_FAST_INTERVAL 32     // 20 ms, units of 0.625 ms
#define WM_ADV_SLOW_INTERVAL 1600   // 1 s
#define WM_ADV_FAST_TIMEOUT_S 30    // fast advertising for the first 30 s
#define WM_CONN_SLAVE_LATENCY 0
#define WM_CONN_SUP_TIMEOUT_10MS 200  // 2 s supervision timeout, so the rear unit sees sensor loss quickly
#if WM_ROLE_IS_BAR
#define WM_CONN_INTERVAL_MS 15.0f
#else
#define WM_CONN_INTERVAL_MS 30.0f
#endif
#define WM_CONN_INTERVAL_UNITS ((uint16_t)(WM_CONN_INTERVAL_MS / 1.25f))  // 1.25 ms units

// ---------------------------------------------------------------------------
// Power
// ---------------------------------------------------------------------------
#define WM_SLEEP_AFTER_MS (2UL * 60UL * 1000UL)  // not connected for this long -> System OFF
#define WM_BATTERY_PERIOD_MS 10000UL             // battery read interval
#define WM_BATTERY_LOW_PCT 10                    // red LED blink below this
#define WM_BATTERY_EMPTY_MV 3300                 // 0 %
#define WM_BATTERY_FULL_MV 4200                  // 100 %

// Status LED (onboard RGB, active low). Flashes are kept very short so they look dim
// and cost almost nothing; perceived brightness of a short flash scales with its length.
#define WM_LED_FLASH_MS 4
#define WM_LED_ADV_PERIOD_MS 1000UL      // blue flash while advertising
#define WM_LED_CONN_PERIOD_MS 5000UL     // green flash while connected
#define WM_LED_LOWBAT_PERIOD_MS 4000UL   // red double flash on low battery

// ---------------------------------------------------------------------------
// IMU roles (LSM6DS3TR-C)
// ---------------------------------------------------------------------------
#define WM_IMU_I2C_ADDR 0x6A
#define WM_IMU_I2C_HZ 400000
// Wake-up (motion) threshold used while in System OFF. The accelerometer runs at
// 12.5 Hz low-power, +-2 g; 1 LSB of WK_THS = 2 g / 64 = 31.25 mg.
#define WM_IMU_WAKE_THS 4   // 4 x 31.25 mg = 125 mg
#define WM_IMU_WAKE_DUR 0   // samples above threshold before the interrupt fires (0..3)

// ---------------------------------------------------------------------------
// Handlebar node
// ---------------------------------------------------------------------------
// Pins (XIAO silk names). I2C is the default Wire bus on D4 (SDA) / D5 (SCL).
#define WM_PIN_BTN_LEFT D1
#define WM_PIN_BTN_RIGHT D2
#define WM_PIN_MPR121_IRQ D3
#define WM_MPR121_ADDR 0x5B   // ADDR tied to 3V3
#define WM_DRV2605_ADDR 0x5A  // fixed
#define WM_BAR_I2C_HZ 400000

#define WM_BTN_DEBOUNCE_MS 20
#define WM_BAR_POLL_MS 5            // button polling period (loop period of the bar node)
#define WM_GRIP_POLL_MS 10          // MPR121 read period (sooner when its IRQ line is low)
#define WM_BAR_MIN_GAP_MS 10        // minimum spacing of grip-only change notifications
#define WM_GRIP_CHANGE_DEADBAND 4   // grip change (counts) that triggers an early notification
#define WM_BAR_NOTIFY_PERIOD_MS 50  // 20 Hz keep-alive notification
#define WM_BAR_SENSOR_RETRY_MS 5000 // retry a missing MPR121/DRV2605 this often

// MPR121 tuning for a 30 x 80 mm copper foil under bar tape, on shielded cable.
// The tape and Kapton reduce the signal compared with a bare pad, so the thresholds
// are lower than the Adafruit defaults (12 / 6). Units: filtered-data counts.
#define WM_GRIP_TOUCH_THRESHOLD 8
#define WM_GRIP_RELEASE_THRESHOLD 4
// Debounce: number of consecutive samples to confirm touch / release (0..7).
#define WM_GRIP_DEBOUNCE_TOUCH 2
#define WM_GRIP_DEBOUNCE_RELEASE 2
// Electrode sample interval (CONFIG2 ESI): 0=1 ms, 1=2 ms, 2=4 ms, 3=8 ms, 4=16 ms.
#define WM_GRIP_ESI 2
// Second-level filter (CONFIG2 SFI): 0=4, 1=6, 2=10, 3=18 samples.
#define WM_GRIP_SFI 0
// First-level filter (CONFIG1 FFI): 0=6, 1=10, 2=18, 3=34 samples. Must match AUTOCONFIG0.
#define WM_GRIP_FFI 0
// Auto-config limits for VDD = 3.3 V (NXP AN3889): USL = (VDD-0.7)/VDD*256, TL = 0.9*USL, LSL = 0.65*USL.
#define WM_GRIP_AUTOCFG_USL 201
#define WM_GRIP_AUTOCFG_TL 181
#define WM_GRIP_AUTOCFG_LSL 131
// Baseline tracking (NXP AN3891). Rising = signal moves away from touch (hand gone, drift),
// falling = towards touch. Falling is slow so a hand that settles onto the grip is not
// absorbed into the baseline; touched-state tracking is off (NHDT = 0).
#define WM_GRIP_MHDR 0x01
#define WM_GRIP_NHDR 0x01
#define WM_GRIP_NCLR 0x0E
#define WM_GRIP_FDLR 0x00
#define WM_GRIP_MHDF 0x01
#define WM_GRIP_NHDF 0x01
#define WM_GRIP_NCLF 0xFF
#define WM_GRIP_FDLF 0x02
#define WM_GRIP_NHDT 0x00
#define WM_GRIP_NCLT 0x00
#define WM_GRIP_FDLT 0x00

// DRV2605L effect IDs from the TI ROM library (ERM library A = 1).
#define WM_DRV_LIBRARY 1
#define WM_DRV_FX_SHARP_CLICK 4      // "Sharp Click - 100%"
#define WM_DRV_FX_DOUBLE_CLICK 10    // "Double Click - 100%"
#define WM_DRV_FX_TRIPLE_CLICK 12    // "Triple Click - 100%"
#define WM_DRV_FX_ALERT_750MS 15     // "750 ms Alert 100%"
#define WM_DRV_FX_ALERT_1000MS 16    // "1000 ms Alert 100%"

// ---------------------------------------------------------------------------
// Logging (USB serial, only when WM_DEBUG is set)
// ---------------------------------------------------------------------------
#if WM_DEBUG
#include <Arduino.h>
#define WM_LOG(...)            \
  do {                         \
    Serial.printf(__VA_ARGS__); \
    Serial.println();          \
  } while (0)
#else
#define WM_LOG(...) \
  do {              \
  } while (0)
#endif
