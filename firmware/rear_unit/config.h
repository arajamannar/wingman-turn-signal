// SPDX-License-Identifier: MIT
//
// Wingman rear unit: every pin, threshold and tuning constant in one place.
// Units are in the name or the comment. Change things here, not in the modules.
#pragma once
#include <stdint.h>

// ---------------------------------------------------------------------------
// Firmware identity
// ---------------------------------------------------------------------------
#define WM_FW_NAME    "wingman-rear"
#define WM_FW_VERSION "1.0.0"

// ---------------------------------------------------------------------------
// Pins (Seeed XIAO ESP32S3 Sense). XIAO label -> GPIO.
// ---------------------------------------------------------------------------
#define WM_PIN_VBAT_ADC     1    // D0  battery divider midpoint, VBAT / 2
#define WM_PIN_PROJ_LEFT    2    // D1  left projector, PWM into AMC7135 VDD
#define WM_PIN_PROJ_RIGHT   3    // D2  right projector, PWM into AMC7135 VDD
#define WM_PIN_IMU_INT1     4    // D3  LSM6DSOX INT1, RTC GPIO for deep-sleep wake
#define WM_PIN_I2C_SDA      5    // D4
#define WM_PIN_I2C_SCL      6    // D5
#define WM_PIN_PIXELS       43   // D6  pixel data via 74AHCT1G125
#define WM_PIN_5V_EN        44   // D7  5 V step-up enable, high = pixel rail on
#define WM_PIN_SD_SCK       7    // microSD on the Sense board
#define WM_PIN_SD_MISO      8
#define WM_PIN_SD_MOSI      9
#define WM_PIN_SD_CS        21

#define WM_I2C_HZ           400000
#define WM_IMU_ADDR_A       0x6A
#define WM_IMU_ADDR_B       0x6B

// ---------------------------------------------------------------------------
// Pixel chain: 50 x WS2812B-2020, GRB, in physical chain order.
// Edit this table if the carrier boards change; everything else follows it.
// ---------------------------------------------------------------------------
enum PixelSegment : uint8_t {
  SEG_L_OUTER = 0,   // left outer chevron
  SEG_L_MIDDLE,      // left middle chevron
  SEG_L_INNER,       // left inner chevron
  SEG_TAIL_L,        // tail strip, left half (left -> right)
  SEG_BRAKE,         // brake bar (left -> right)
  SEG_TAIL_R,        // tail strip, right half (left -> right)
  SEG_R_INNER,       // right inner chevron
  SEG_R_MIDDLE,      // right middle chevron
  SEG_R_OUTER,       // right outer chevron
  SEG_COUNT
};

struct PixelRange { uint8_t first; uint8_t count; };

//                                       first count
static const PixelRange WM_PIXEL_MAP[SEG_COUNT] = {
  /* SEG_L_OUTER  */ {  0, 5 },
  /* SEG_L_MIDDLE */ {  5, 5 },
  /* SEG_L_INNER  */ { 10, 5 },
  /* SEG_TAIL_L   */ { 15, 6 },
  /* SEG_BRAKE    */ { 21, 8 },
  /* SEG_TAIL_R   */ { 29, 6 },
  /* SEG_R_INNER  */ { 35, 5 },
  /* SEG_R_MIDDLE */ { 40, 5 },
  /* SEG_R_OUTER  */ { 45, 5 },
};
#define WM_PIXEL_COUNT 50

// ---------------------------------------------------------------------------
// Light output
// ---------------------------------------------------------------------------
#define WM_BRIGHTNESS        255   // global scale for every pixel, 0..255
#define WM_AMBER_R           255   // WS2812 "amber"; tune by eye against a real indicator
#define WM_AMBER_G           90
#define WM_AMBER_B           0
#define WM_TAIL_LEVEL        64    // tail strip red, 0..255 (25 %)
#define WM_BRAKE_LEVEL       255   // brake bar red when braking
#define WM_BLINK_PERIOD_MS   667   // 90 flashes per minute
#define WM_BLINK_LIT_PCT     56    // lit for the first 56 % of each period
#define WM_CHEVRON_STAGGER_MS 60   // inner -> middle -> outer within the lit phase
#define WM_PROJ_PWM_HZ       1000
#define WM_PROJ_PWM_BITS     8
#define WM_PROJ_DUTY         255   // lower this if bring-up test 4 shows the bracket runs hot
#define WM_LOWBAT_PULSE_MS   1500  // slow single amber pulse on the tail
#define WM_LOWBAT_PULSE_EVERY_MS 30000

// ---------------------------------------------------------------------------
// Frame IMU (LSM6DSOX on the back plate)
//
// Body frame used everywhere in this firmware: x = forward, y = left, z = up
// (right-handed). Each body axis is taken from one sensor axis with a sign.
// Sensor axes: 0 = X, 1 = Y, 2 = Z.
//
// Default mounting: chip flat on the vertical back plate with sensor Y pointing
// up and sensor Z pointing backward (forward = -Z). For a right-handed sensor
// that puts sensor X to the rider's right, so left = -X. The static_assert in
// imu.cpp rejects a mirrored (left-handed) mapping.
// ---------------------------------------------------------------------------
#define WM_IMU_FWD_AXIS   2
#define WM_IMU_FWD_SIGN  (-1)
#define WM_IMU_LEFT_AXIS  0
#define WM_IMU_LEFT_SIGN (-1)
#define WM_IMU_UP_AXIS    1
#define WM_IMU_UP_SIGN   (+1)

#define WM_IMU_RATE_HZ_LOCAL   104
#define WM_CAL_SECONDS         2.0f   // hold the bike still this long at boot
#define WM_CAL_ATTEMPTS        3
#define WM_CAL_MAX_GYRO_STD    1.5f   // deg/s; above this the bike was moving
#define WM_CAL_MAX_ACC_STD     0.3f   // m/s^2
#define WM_CAL_MAX_ROLL_DEG    6.0f   // larger sideways tilt at boot = on a kickstand,
                                      // keep the stored roll instead
#define WM_LEAN_TAU_S          0.5f   // complementary filter time constant
#define WM_LEAN_GATE_YAW_DPS   8.0f   // turning: trust the gyro only
#define WM_LEAN_GATE_ACC       1.0f   // m/s^2 away from 1 g: trust the gyro only
#define WM_ACC_LP_TAU_S        0.08f  // longitudinal accel low-pass
#define WM_SLOPE_TAU_S         8.0f   // slow estimate of gravity along x on hills, 0 = off
#define WM_SLOPE_FREEZE_MS2    1.0f   // stop learning slope while accelerating or braking
#define WM_MOTION_GYRO_DPS     4.0f   // frame counts as moving above this
#define WM_MOTION_ACC_MS2      0.6f   // or this far from 1 g

// ---------------------------------------------------------------------------
// BLE central
// ---------------------------------------------------------------------------
#define WM_MAX_LINKS           4
#define WM_MTU                 185
#define WM_CONN_ITVL_BAR       12     // 1.25 ms units: 15 ms
#define WM_CONN_ITVL_IMU       24     // 30 ms
#define WM_CONN_SUPERVISION    200    // 10 ms units: 2 s
#define WM_CONNECT_TIMEOUT_MS  3000
#define WM_ACQUIRE_SCAN_MS     15000  // accept-strongest window at boot and in pairing mode
#define WM_SCAN_CHUNK_MS       2000
#define WM_NODE_LOST_MS        1000   // no packet for this long = sensor lost

// ---------------------------------------------------------------------------
// Ingest / window
// ---------------------------------------------------------------------------
#define WM_WINDOW_HZ           50
#define WM_WINDOW_FRAMES       100    // 2 s at 50 Hz
#define WM_WINDOW_DELAY_MS     120    // window lags real time so 10 Hz batches can be
                                      // resampled; raise if wrist channels look stepped
#define WM_HELMET_HP_TAU_S     2.0f   // high-pass on integrated head yaw
#define WM_SHOULDER_CHECK_DEG  35.0f
#define WM_SHOULDER_CHECK_S    4.0f   // a check primes that side for this long

// ---------------------------------------------------------------------------
// Intent model
// ---------------------------------------------------------------------------
#ifndef WM_USE_TFLITE
#define WM_USE_TFLITE          0      // 1 = trained int8 network (not in v1, see intent.cpp)
#endif
#define WM_INTENT_HZ           10
#define WM_EMA_ALPHA           0.15f  // applied at 50 Hz to the latest model output
#define WM_ELEV_SIGMA_DEG      15.0f  // how quickly "arm level" falls off
#define WM_SWING_FULL_DEG      90.0f  // outward swing that counts as fully extended
#define WM_ELEV_AVG_FRAMES     15     // 0.3 s of wrist accel for gravity

// ---------------------------------------------------------------------------
// Safety
// ---------------------------------------------------------------------------
#define WM_TRIGGER_P           0.80f
#define WM_TRIGGER_P_PRIMED    0.70f  // after a shoulder check on that side
#define WM_REARM_P             0.50f  // a side must drop below this before it can re-trigger
#define WM_TRIGGER_HOLD_MS     250
#define WM_CANCEL_HEADING_DEG  60.0f
#define WM_CANCEL_LEAN_DEG     3.0f
#define WM_SIGNAL_TIMEOUT_MS   20000
#define WM_BRAKE_ON_MS2        (-2.0f)
#define WM_BRAKE_OFF_MS2       (-1.0f)
#define WM_CHORD_WINDOW_MS     120    // second button within this = "both buttons"
#define WM_HAZARD_PRESS_MAX_MS 1000   // both pressed and released within this = hazard toggle
#define WM_PAIRING_HOLD_MS     3000   // both held this long = pairing mode

// ---------------------------------------------------------------------------
// Power
// ---------------------------------------------------------------------------
#define WM_VBAT_DIVIDER        2.0f
#define WM_VBAT_WARN_V         3.45f
#define WM_VBAT_TAIL_ONLY_V    3.30f
#define WM_VBAT_SLEEP_V        3.10f
#define WM_VBAT_HYST_V         0.05f
#define WM_VBAT_ABSENT_V       2.50f  // below this: no cell, running from USB; ignore
#define WM_SLEEP_IDLE_MS       (5UL * 60UL * 1000UL)
#define WM_WAKE_THS            2      // LSM6DSOX wake threshold, 1 LSB = 62.5 mg at +-4 g

// ---------------------------------------------------------------------------
// Logger
// ---------------------------------------------------------------------------
#define WM_LOG_ENABLE_FILE     "/LOG_ENABLE"
#define WM_LOG_PREFIX          "/WM_"
#define WM_LOG_FLUSH_MS        1000
#define WM_LOG_QUEUE_LEN       100    // 2 s of records

// ---------------------------------------------------------------------------
// Tasks
// ---------------------------------------------------------------------------
#define WM_CORE_RADIO          0      // BLE manager, haptics, logger
#define WM_CORE_CONTROL        1      // Arduino loop(): imu, safety, intent, lights, power
