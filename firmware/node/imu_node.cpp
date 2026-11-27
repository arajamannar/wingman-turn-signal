// SPDX-License-Identifier: MIT
// Wrist band / helmet clip: LSM6DS3TR-C on the XIAO nRF52840 Sense.
//
// Onboard wiring, from the Seeed core variant (variants/Seeed_XIAO_nRF52840_Sense):
//   PIN_LSM6DS3TR_C_POWER  D15 = P1.08  IMU supply, driven high (high-drive output)
//   PIN_WIRE1_SDA / SCL    D17 = P0.07 / D16 = P0.27   internal I2C bus (Wire1)
//   PIN_LSM6DS3TR_C_INT1   D18 = P0.11  IMU INT1, used as the System OFF wake source
// I2C address 0x6A (SA0 low on the Sense board), WHO_AM_I = 0x6A.
//
// The driver talks to the registers directly: one 12-byte burst per sample, and full
// control of the wake-up interrupt for System OFF.

#include "wm_config.h"

#if WM_ROLE_IS_IMU

#include <Arduino.h>
#include <Wire.h>
#include <math.h>
#include "imu_node.h"
#include "axis_map.h"
#include "ble_link.h"
#include "i2c_regs.h"
#include "power.h"

// LSM6DS3TR-C registers (ST datasheet DocID030071)
#define REG_WHO_AM_I 0x0F
#define REG_CTRL1_XL 0x10
#define REG_CTRL2_G 0x11
#define REG_CTRL3_C 0x12
#define REG_CTRL4_C 0x13
#define REG_CTRL6_C 0x15
#define REG_CTRL7_G 0x16
#define REG_WAKE_UP_SRC 0x1B
#define REG_STATUS 0x1E
#define REG_OUTX_L_G 0x22  // gyro X/Y/Z then accel X/Y/Z, 12 bytes
#define REG_TAP_CFG 0x58
#define REG_WAKE_UP_THS 0x5B
#define REG_WAKE_UP_DUR 0x5C
#define REG_MD1_CFG 0x5E
#define WHO_AM_I_VALUE 0x6A

#define CTRL3_BDU 0x40
#define CTRL3_IF_INC 0x04
#define CTRL3_SW_RESET 0x01
#define FS_XL_2G 0x00
#define FS_XL_4G 0x08
#define FS_G_500 0x04
#define CTRL6_XL_HM_MODE 0x10  // 1 = accelerometer high-performance mode off
#define TAP_CFG_INTERRUPTS_ENABLE 0x80
#define TAP_CFG_SLOPE_FDS 0x10
#define TAP_CFG_LIR 0x01
#define MD1_INT1_WU 0x20
#define STATUS_XLDA 0x01
#define STATUS_GDA 0x02

// Raw sensitivities at +-4 g / +-500 dps: 0.122 mg/LSB and 17.5 mdps/LSB (datasheet table 3).
static const float ACC_RAW_TO_WIRE = 0.122e-3f * WM_ACC_LSB_PER_G;    // ~0.9994
static const float GYR_RAW_TO_WIRE = 17.5e-3f * WM_GYR_LSB_PER_DPS;   // ~1.1469

#define IMU_RETRY_MS 1000        // re-initialise a missing IMU this often
#define IMU_DRDY_TIMEOUT_MS 60   // no new sample for this long counts as an error

static TwoWire &s_bus = Wire1;

static bool s_ok = false;          // IMU found and configured
static bool s_active = false;      // sampling at the configured rate
static uint8_t s_rate_hz = WM_IMU_RATE_HZ;
static uint32_t s_period_ms = 1000 / WM_IMU_RATE_HZ;
static uint32_t s_next_poll_ms = 0;
static uint32_t s_last_sample_ms = 0;
static uint32_t s_next_retry_ms = 0;

static wm_imu_batch s_batch;
static uint8_t s_count = 0;
static uint16_t s_seq = 0;
static bool s_batch_error = false;
static wm_imu_sample s_last = {0, 0, 0, 0, 0, 0};

static bool reg_write(uint8_t reg, uint8_t val) {
  return i2c_write_reg(s_bus, WM_IMU_I2C_ADDR, reg, val);
}

static bool reg_read(uint8_t reg, uint8_t *val) {
  return i2c_read_reg(s_bus, WM_IMU_I2C_ADDR, reg, val);
}

static uint8_t odr_code(uint8_t hz) {
  switch (hz) {
    case 26: return 0x2;
    case 52: return 0x3;
    case 104: return 0x4;
    default: return 0x3;
  }
}

static bool rate_supported(uint8_t hz) {
  return hz == 26 || hz == 52 || hz == 104;
}

static void imu_power_on() {
  // High-drive output: the IMU with gyro running draws close to 1 mA.
  const uint32_t pin = g_ADigitalPinMap[PIN_LSM6DS3TR_C_POWER];
  nrf_gpio_cfg(pin, NRF_GPIO_PIN_DIR_OUTPUT, NRF_GPIO_PIN_INPUT_DISCONNECT, NRF_GPIO_PIN_NOPULL, NRF_GPIO_PIN_H0H1,
               NRF_GPIO_PIN_NOSENSE);
  nrf_gpio_pin_set(pin);
}

static bool imu_configure_idle() {
  // Everything off; registers keep their configuration.
  bool ok = reg_write(REG_CTRL1_XL, 0x00);
  ok &= reg_write(REG_CTRL2_G, 0x00);
  return ok;
}

static bool imu_configure_active() {
  const uint8_t odr = (uint8_t)(odr_code(s_rate_hz) << 4);
  bool ok = reg_write(REG_CTRL6_C, 0x00);  // accelerometer high-performance mode
  ok &= reg_write(REG_CTRL7_G, 0x00);      // gyro high-performance mode
  ok &= reg_write(REG_CTRL1_XL, odr | FS_XL_4G);
  ok &= reg_write(REG_CTRL2_G, odr | FS_G_500);
  return ok;
}

static bool imu_init() {
  uint8_t who = 0;
  if (!reg_read(REG_WHO_AM_I, &who) || who != WHO_AM_I_VALUE) {
    WM_LOG("imu: WHO_AM_I failed (0x%02x)", who);
    return false;
  }
  if (!reg_write(REG_CTRL3_C, CTRL3_SW_RESET)) return false;
  delay(5);
  bool ok = reg_write(REG_CTRL3_C, CTRL3_BDU | CTRL3_IF_INC);
  // No interrupt routing while awake; clear a wake-up event latched before reset.
  ok &= reg_write(REG_MD1_CFG, 0x00);
  ok &= reg_write(REG_TAP_CFG, 0x00);
  uint8_t dummy;
  ok &= reg_read(REG_WAKE_UP_SRC, &dummy);
  ok &= imu_configure_idle();
  return ok;
}

static inline int16_t clamp16(int32_t v) {
  return (int16_t)(v > 32767 ? 32767 : (v < -32768 ? -32768 : v));
}

// Read one sample (sensor axes), scale to the wire units and rotate into the body frame.
static bool imu_read_sample(wm_imu_sample *out) {
  uint8_t b[12];
  if (!i2c_read_regs(s_bus, WM_IMU_I2C_ADDR, REG_OUTX_L_G, b, sizeof(b))) return false;

  int32_t g_raw[3], a_raw[3];
  for (int i = 0; i < 3; i++) {
    const int16_t g = (int16_t)((uint16_t)b[2 * i] | ((uint16_t)b[2 * i + 1] << 8));
    const int16_t a = (int16_t)((uint16_t)b[6 + 2 * i] | ((uint16_t)b[6 + 2 * i + 1] << 8));
    g_raw[i] = lroundf(g * GYR_RAW_TO_WIRE);
    a_raw[i] = lroundf(a * ACC_RAW_TO_WIRE);
  }
  int32_t g_body[3], a_body[3];
  wm_axis_apply(g_raw, g_body);
  wm_axis_apply(a_raw, a_body);

  out->ax = clamp16(a_body[0]);
  out->ay = clamp16(a_body[1]);
  out->az = clamp16(a_body[2]);
  out->gx = clamp16(g_body[0]);
  out->gy = clamp16(g_body[1]);
  out->gz = clamp16(g_body[2]);
  return true;
}

static void push_sample(uint32_t t, const wm_imu_sample &s, bool error) {
  if (s_count == 0) {
    s_batch.t_ms = t;
    s_batch_error = false;
  }
  s_batch.s[s_count++] = s;
  s_batch_error |= error;

  if (s_count < WM_IMU_BATCH) return;

  s_batch.seq = s_seq++;  // a dropped notification shows up as a gap in seq
  s_batch.battery_pct = power_battery_pct();
  s_batch.flags = s_batch_error ? 0x01 : 0x00;
  if (!ble_notify_data(&s_batch, sizeof(s_batch))) {
    WM_LOG("imu: notify failed, seq %u", s_batch.seq);
  }
  s_count = 0;
}

static void set_active(bool active, uint32_t now) {
  if (active == s_active) return;
  s_active = active;
  s_count = 0;
  if (!s_ok) return;
  const bool ok = active ? imu_configure_active() : imu_configure_idle();
  if (!ok) s_ok = false;
  s_next_poll_ms = now + s_period_ms;
  s_last_sample_ms = now;
  WM_LOG("imu: %s", active ? "sampling" : "idle");
}

static void apply_config(uint32_t now) {
  wm_config cfg;
  if (!ble_take_config(&cfg)) return;
  if (cfg.imu_rate_hz == 0 || !rate_supported(cfg.imu_rate_hz) || cfg.imu_rate_hz == s_rate_hz) return;
  s_rate_hz = cfg.imu_rate_hz;
  s_period_ms = 1000u / s_rate_hz;
  WM_LOG("imu: rate %u Hz", s_rate_hz);
  if (s_active && s_ok && !imu_configure_active()) s_ok = false;
  s_count = 0;
  s_next_poll_ms = now;
}

void imu_node_begin() {
  // PDM microphone supply off (D19 = P1.10); the mic is not used.
  pinMode(PIN_PDM_PWR, OUTPUT);
  digitalWrite(PIN_PDM_PWR, LOW);

  imu_power_on();
  delay(20);  // LSM6DS3TR-C boot time is 15 ms
  s_bus.begin();
  s_bus.setClock(WM_IMU_I2C_HZ);
  s_ok = imu_init();
  WM_LOG("imu: init %s", s_ok ? "ok" : "FAILED");
}

void imu_node_update(uint32_t now) {
  apply_config(now);

  // Sample only while the rear unit listens; otherwise keep the IMU powered down.
  set_active(ble_data_subscribed(), now);

  if (!s_ok) {
    if ((int32_t)(now - s_next_retry_ms) >= 0) {
      s_next_retry_ms = now + IMU_RETRY_MS;
      s_ok = imu_init() && (!s_active || imu_configure_active());
      s_last_sample_ms = now;
    }
  }

  if (!s_active) return;
  if ((int32_t)(now - s_next_poll_ms) < 0) return;

  if (s_ok) {
    uint8_t status = 0;
    if (!reg_read(REG_STATUS, &status)) {
      s_ok = false;
    } else if ((status & (STATUS_XLDA | STATUS_GDA)) == (STATUS_XLDA | STATUS_GDA)) {
      wm_imu_sample s;
      if (imu_read_sample(&s)) {
        s_last = s;
        push_sample(now, s, false);
      } else {
        push_sample(now, s_last, true);
        s_ok = false;
      }
      s_last_sample_ms = now;
      // Lock to the IMU's own clock: come back a little before the next sample is due.
      s_next_poll_ms = now + (s_period_ms > 3 ? s_period_ms - 2 : 1);
      return;
    }
  }

  // No new data yet (or IMU missing): keep polling, but keep the batch cadence going
  // with flagged samples so the rear unit's time base stays intact.
  // A missing IMU produces flagged samples at the normal rate; a late one gets a grace time.
  const uint32_t timeout = s_ok ? IMU_DRDY_TIMEOUT_MS : s_period_ms;
  if (now - s_last_sample_ms >= timeout) {
    push_sample(now, s_last, true);
    s_last_sample_ms = now;
    s_next_poll_ms = now + s_period_ms;
    return;
  }
  s_next_poll_ms = s_ok ? now + 1 : s_last_sample_ms + timeout;
}

uint32_t imu_node_idle_ms(uint32_t now) {
  if (!s_active) return 50;
  const int32_t dt = (int32_t)(s_next_poll_ms - now);
  if (dt <= 0) return 1;
  return dt > 20 ? 20 : (uint32_t)dt;
}

void imu_node_prepare_sleep() {
  if (!s_ok && !imu_init()) {
    WM_LOG("imu: not responding, wake on motion unavailable");
    return;
  }
  // Accelerometer only, 12.5 Hz low-power, +-2 g; gyro off.
  reg_write(REG_CTRL2_G, 0x00);
  reg_write(REG_CTRL6_C, CTRL6_XL_HM_MODE);
  reg_write(REG_CTRL1_XL, (0x1 << 4) | FS_XL_2G);
  // Wake-up: high-pass filtered acceleration above WK_THS on any axis, latched until
  // WAKE_UP_SRC is read (imu_init() does that after the reset).
  reg_write(REG_WAKE_UP_DUR, (uint8_t)((WM_IMU_WAKE_DUR & 0x03) << 5));
  reg_write(REG_WAKE_UP_THS, (uint8_t)(WM_IMU_WAKE_THS & 0x3F));
  reg_write(REG_TAP_CFG, TAP_CFG_INTERRUPTS_ENABLE | TAP_CFG_SLOPE_FDS | TAP_CFG_LIR);
  delay(200);  // let the high-pass filter settle so the mode change does not trigger
  uint8_t src;
  reg_read(REG_WAKE_UP_SRC, &src);
  reg_write(REG_MD1_CFG, MD1_INT1_WU);
  // The IMU supply pin keeps its level in System OFF, so the IMU stays powered.
}

#endif  // WM_ROLE_IS_IMU
