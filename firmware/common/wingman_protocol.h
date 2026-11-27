// Wingman BLE protocol, shared by the rear unit (central) and every sensor node (peripheral).
// SPDX-License-Identifier: MIT
#pragma once
#include <stdint.h>

// One custom service on every node. Base UUID: 6e7a00xx-3f1c-4b8e-9d2a-77696e676d61
#define WM_SERVICE_UUID "6e7a0001-3f1c-4b8e-9d2a-77696e676d61"
#define WM_ROLE_UUID    "6e7a0002-3f1c-4b8e-9d2a-77696e676d61"  // read,   uint8_t wm_role
#define WM_IMU_UUID     "6e7a0003-3f1c-4b8e-9d2a-77696e676d61"  // notify, wm_imu_batch   (wrist, helmet)
#define WM_BAR_UUID     "6e7a0004-3f1c-4b8e-9d2a-77696e676d61"  // notify, wm_bar_state   (handlebar)
#define WM_HAPTIC_UUID  "6e7a0005-3f1c-4b8e-9d2a-77696e676d61"  // write without response, uint8_t wm_haptic (handlebar)
#define WM_CONFIG_UUID  "6e7a0006-3f1c-4b8e-9d2a-77696e676d61"  // write,  wm_config

#define WM_PROTOCOL_VERSION 1
#define WM_DEVICE_NAME_PREFIX "Wingman-"   // advertised name: Wingman-WL, Wingman-WR, Wingman-HM, Wingman-BAR

enum wm_role : uint8_t {
  WM_ROLE_WRIST_L = 1,
  WM_ROLE_WRIST_R = 2,
  WM_ROLE_HELMET  = 3,
  WM_ROLE_BAR     = 4,
};

// IMU scaling used on the wire (matches LSM6DS3TR-C / LSM6DSOX at these ranges)
#define WM_ACC_LSB_PER_G    8192.0f   // +-4 g
#define WM_GYR_LSB_PER_DPS  65.536f   // +-500 dps (raw 17.5 mdps/LSB rescaled to this)
#define WM_IMU_RATE_HZ      52
#define WM_IMU_BATCH        5         // samples per notification, about 10 notifications per second

// Node axes are normalised before sending so every role uses the same frame:
//   x = forward (direction of travel), y = left, z = up, with the node worn as documented.
#pragma pack(push, 1)
typedef struct {
  int16_t ax, ay, az;   // acceleration
  int16_t gx, gy, gz;   // angular rate
} wm_imu_sample;

typedef struct {
  uint16_t seq;         // increments per notification
  uint32_t t_ms;        // node millis() at the first sample
  uint8_t  battery_pct; // 0..100, 255 = unknown
  uint8_t  flags;       // bit0 = IMU error
  wm_imu_sample s[WM_IMU_BATCH];
} wm_imu_batch;         // 68 bytes

enum {
  WM_BTN_LEFT       = 0x01,
  WM_BTN_RIGHT      = 0x02,
  WM_GRIP_L_TOUCHED = 0x04,
  WM_GRIP_R_TOUCHED = 0x08,
  WM_BAR_SENSOR_ERR = 0x80,
};

typedef struct {
  uint16_t seq;
  uint32_t t_ms;
  uint16_t grip_l;      // MPR121 baseline minus filtered value (bigger = more hand)
  uint16_t grip_r;
  uint8_t  buttons;     // WM_BTN_* | WM_GRIP_*_TOUCHED
  uint8_t  battery_pct;
} wm_bar_state;         // 12 bytes; sent on change and at 20 Hz

typedef struct {
  uint8_t version;      // WM_PROTOCOL_VERSION
  uint8_t imu_rate_hz;  // 0 = keep default
  uint8_t reserved[2];
} wm_config;
#pragma pack(pop)

enum wm_haptic : uint8_t {
  WM_HAPTIC_TICK        = 1,   // every blink while a signal is on
  WM_HAPTIC_CONFIRM     = 2,   // signal started or cancelled
  WM_HAPTIC_SENSOR_LOST = 3,   // a node dropped out, buttons-only mode
  WM_HAPTIC_PAIRED      = 4,
  WM_HAPTIC_LOW_BATTERY = 5,
};

#ifdef __cplusplus
static_assert(sizeof(wm_imu_batch) == 68, "wm_imu_batch size");
static_assert(sizeof(wm_bar_state) == 12, "wm_bar_state size");
#endif
