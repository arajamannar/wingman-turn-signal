// SPDX-License-Identifier: MIT
// Handlebar node on the XIAO nRF52840 (non-Sense).
//
// Wiring (see README.md):
//   D1 left thumb button to GND, D2 right thumb button to GND (internal pull-ups)
//   D3 MPR121 IRQ (open drain, active low, internal pull-up)
//   D4 SDA / D5 SCL: MPR121 at 0x5B (ADDR to 3V3), DRV2605L at 0x5A
//   MPR121 E0 = left grip foil, E1 = right grip foil
//
// The MPR121 is driven through its registers (NXP datasheet + AN3889 / AN3891) so one
// burst read gets touch status and both filtered values. The DRV2605L uses the Adafruit
// library with the TI ERM ROM library.

#include "wm_config.h"

#if WM_ROLE_IS_BAR

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_DRV2605.h>
#include "bar_node.h"
#include "ble_link.h"
#include "i2c_regs.h"
#include "power.h"

// ---------------------------------------------------------------------------
// MPR121
// ---------------------------------------------------------------------------
#define MPR_TOUCH_STATUS 0x00  // 0x00..0x01 touch, 0x02..0x03 OOR, 0x04.. filtered data
#define MPR_BASELINE_0 0x1E
#define MPR_MHDR 0x2B          // 0x2B..0x35: baseline filter registers, in this order
#define MPR_TOUCH_TH_0 0x41
#define MPR_DEBOUNCE 0x5B
#define MPR_CONFIG1 0x5C
#define MPR_CONFIG2 0x5D
#define MPR_ECR 0x5E
#define MPR_AUTOCONFIG0 0x7B
#define MPR_AUTOCONFIG1 0x7C
#define MPR_USL 0x7D
#define MPR_LSL 0x7E
#define MPR_TL 0x7F
#define MPR_SOFTRESET 0x80

#define MPR_ELECTRODES 2      // E0 and E1
#define MPR_ECR_RUN (0x80 | MPR_ELECTRODES)  // CL = 10: baseline tracking on, init from first reading
#define MPR_OVCF 0x80         // over-current flag, touch status high byte
#define MPR_ACFF 0x80         // auto-configuration fail flag, OOR status high byte

static bool s_mpr_ok = false;
static uint32_t s_mpr_retry_ms = 0;
static uint32_t s_next_grip_ms = 0;
static uint16_t s_grip[2] = {0, 0};
static uint8_t s_touch_bits = 0;  // WM_GRIP_*_TOUCHED

static bool mpr_write(uint8_t reg, uint8_t val) {
  return i2c_write_reg(Wire, WM_MPR121_ADDR, reg, val);
}

static bool mpr_init() {
  if (!mpr_write(MPR_SOFTRESET, 0x63)) return false;
  delay(2);
  uint8_t c2 = 0;
  // CONFIG2 reads 0x24 after reset: a cheap identity check.
  if (!i2c_read_reg(Wire, WM_MPR121_ADDR, MPR_CONFIG2, &c2) || c2 != 0x24) return false;

  bool ok = mpr_write(MPR_ECR, 0x00);  // stop mode for configuration

  const uint8_t filt[] = {WM_GRIP_MHDR, WM_GRIP_NHDR, WM_GRIP_NCLR, WM_GRIP_FDLR, WM_GRIP_MHDF, WM_GRIP_NHDF,
                          WM_GRIP_NCLF, WM_GRIP_FDLF, WM_GRIP_NHDT, WM_GRIP_NCLT, WM_GRIP_FDLT};
  for (uint8_t i = 0; i < sizeof(filt); i++) ok &= mpr_write(MPR_MHDR + i, filt[i]);

  for (uint8_t e = 0; e < MPR_ELECTRODES; e++) {
    ok &= mpr_write(MPR_TOUCH_TH_0 + 2 * e, WM_GRIP_TOUCH_THRESHOLD);
    ok &= mpr_write(MPR_TOUCH_TH_0 + 2 * e + 1, WM_GRIP_RELEASE_THRESHOLD);
  }
  ok &= mpr_write(MPR_DEBOUNCE, (uint8_t)(((WM_GRIP_DEBOUNCE_RELEASE & 7) << 4) | (WM_GRIP_DEBOUNCE_TOUCH & 7)));
  // CDC / CDT start values (16 uA, 0.5 us); auto-configuration searches the real ones per electrode.
  ok &= mpr_write(MPR_CONFIG1, (uint8_t)(((WM_GRIP_FFI & 3) << 6) | 0x10));
  ok &= mpr_write(MPR_CONFIG2, (uint8_t)((1 << 5) | ((WM_GRIP_SFI & 3) << 3) | (WM_GRIP_ESI & 7)));

  // Auto-configuration and auto-reconfiguration; BVA matches ECR CL = 10.
  ok &= mpr_write(MPR_AUTOCONFIG0, (uint8_t)(((WM_GRIP_FFI & 3) << 6) | (0x2 << 2) | 0x02 | 0x01));
  ok &= mpr_write(MPR_AUTOCONFIG1, 0x00);
  ok &= mpr_write(MPR_USL, WM_GRIP_AUTOCFG_USL);
  ok &= mpr_write(MPR_LSL, WM_GRIP_AUTOCFG_LSL);
  ok &= mpr_write(MPR_TL, WM_GRIP_AUTOCFG_TL);

  ok &= mpr_write(MPR_ECR, MPR_ECR_RUN);  // run: auto-configuration happens now
  return ok;
}

static bool mpr_read() {
  uint8_t b[4 + 2 * MPR_ELECTRODES];
  uint8_t base[MPR_ELECTRODES];
  if (!i2c_read_regs(Wire, WM_MPR121_ADDR, MPR_TOUCH_STATUS, b, sizeof(b))) return false;
  if (!i2c_read_regs(Wire, WM_MPR121_ADDR, MPR_BASELINE_0, base, sizeof(base))) return false;
  if (b[1] & MPR_OVCF) return false;  // over current on REXT: needs a reset
  if (b[3] & MPR_ACFF) WM_LOG("mpr121: auto-configuration failed (OOR 0x%02x%02x)", b[3], b[2]);

  s_touch_bits = (uint8_t)(((b[0] & 0x01) ? WM_GRIP_L_TOUCHED : 0) | ((b[0] & 0x02) ? WM_GRIP_R_TOUCHED : 0));
  for (uint8_t e = 0; e < MPR_ELECTRODES; e++) {
    const int32_t filtered = (int32_t)(((uint16_t)b[4 + 2 * e] | ((uint16_t)b[5 + 2 * e] << 8)) & 0x03FF);
    const int32_t baseline = (int32_t)base[e] << 2;  // baseline register holds the top 8 of 10 bits
    const int32_t d = baseline - filtered;
    s_grip[e] = (uint16_t)(d > 0 ? d : 0);
  }
  return true;
}

// ---------------------------------------------------------------------------
// Buttons
// ---------------------------------------------------------------------------
struct button {
  uint8_t pin;
  uint8_t bit;
  bool stable;     // debounced pressed state
  bool candidate;  // last raw reading
  uint32_t since;  // when the raw reading last changed
};

static button s_btn[2] = {
    {WM_PIN_BTN_LEFT, WM_BTN_LEFT, false, false, 0},
    {WM_PIN_BTN_RIGHT, WM_BTN_RIGHT, false, false, 0},
};

static uint8_t buttons_update(uint32_t now) {
  uint8_t bits = 0;
  for (button &b : s_btn) {
    const bool raw = digitalRead(b.pin) == LOW;  // pressed pulls to GND
    if (raw != b.candidate) {
      b.candidate = raw;
      b.since = now;
    } else if (raw != b.stable && now - b.since >= WM_BTN_DEBOUNCE_MS) {
      b.stable = raw;
    }
    if (b.stable) bits |= b.bit;
  }
  return bits;
}

// ---------------------------------------------------------------------------
// DRV2605L
// ---------------------------------------------------------------------------
#define DRV_MODE_STANDBY 0x40
#define DRV_WAIT(ms) (uint8_t)(0x80 | ((ms) / 10))  // waveform-sequencer wait, 10 ms steps

static Adafruit_DRV2605 s_drv;
static bool s_drv_ok = false;
static bool s_drv_playing = false;
static uint32_t s_drv_retry_ms = 0;

static bool drv_present() {
  uint8_t status = 0;
  if (!i2c_read_reg(Wire, WM_DRV2605_ADDR, DRV2605_REG_STATUS, &status)) return false;
  const uint8_t id = status >> 5;
  return id == 7 || id == 3;  // DRV2605L or DRV2605
}

static bool drv_init() {
  if (!drv_present() || !s_drv.begin(&Wire)) return false;
  s_drv.useERM();
  s_drv.selectLibrary(WM_DRV_LIBRARY);
  s_drv.setMode(DRV2605_MODE_INTTRIG);
  s_drv.writeRegister8(DRV2605_REG_MODE, DRV_MODE_STANDBY);
  return true;
}

static void drv_play(uint8_t pattern) {
  uint8_t seq[8] = {0};
  switch (pattern) {
    case WM_HAPTIC_TICK:  // short sharp click
      seq[0] = WM_DRV_FX_SHARP_CLICK;
      break;
    case WM_HAPTIC_CONFIRM:  // double click
      seq[0] = WM_DRV_FX_DOUBLE_CLICK;
      break;
    case WM_HAPTIC_SENSOR_LOST:  // long buzz
      seq[0] = WM_DRV_FX_ALERT_1000MS;
      break;
    case WM_HAPTIC_PAIRED:  // triple click
      seq[0] = WM_DRV_FX_TRIPLE_CLICK;
      break;
    case WM_HAPTIC_LOW_BATTERY:  // two long buzzes
      seq[0] = WM_DRV_FX_ALERT_750MS;
      seq[1] = DRV_WAIT(300);
      seq[2] = WM_DRV_FX_ALERT_750MS;
      break;
    default:
      WM_LOG("haptic: unknown pattern %u", pattern);
      return;
  }
  s_drv.writeRegister8(DRV2605_REG_MODE, DRV2605_MODE_INTTRIG);  // leave standby
  for (uint8_t i = 0; i < 8; i++) {
    s_drv.setWaveform(i, seq[i]);
    if (seq[i] == 0) break;
  }
  s_drv.go();
  s_drv_playing = true;
}

static void haptic_update(uint32_t now) {
  if (!s_drv_ok) {
    if ((int32_t)(now - s_drv_retry_ms) >= 0) {
      s_drv_retry_ms = now + WM_BAR_SENSOR_RETRY_MS;
      s_drv_ok = drv_init();
    }
    while (ble_take_haptic() != 0) {
    }  // nothing to play on: drop requests
    return;
  }

  if (s_drv_playing) {
    uint8_t go = 0;
    if (!i2c_read_reg(Wire, WM_DRV2605_ADDR, DRV2605_REG_GO, &go)) {
      s_drv_ok = false;
      s_drv_playing = false;
      return;
    }
    if (go & 0x01) return;  // still playing; queued patterns wait
    s_drv_playing = false;
    s_drv.writeRegister8(DRV2605_REG_MODE, DRV_MODE_STANDBY);
  }

  const uint8_t pattern = ble_take_haptic();
  if (pattern != 0) drv_play(pattern);
}

// ---------------------------------------------------------------------------
// State notification
// ---------------------------------------------------------------------------
static wm_bar_state s_sent;
static bool s_sent_valid = false;
static uint32_t s_last_notify_ms = 0;
static uint16_t s_seq = 0;

static uint16_t absdiff(uint16_t a, uint16_t b) {
  return a > b ? (uint16_t)(a - b) : (uint16_t)(b - a);
}

static void notify_update(uint32_t now, uint8_t buttons) {
  wm_bar_state st;
  st.seq = s_seq;
  st.t_ms = now;
  st.grip_l = s_grip[0];
  st.grip_r = s_grip[1];
  st.buttons = buttons;
  st.battery_pct = power_battery_pct();

  bool send = !s_sent_valid || (now - s_last_notify_ms) >= WM_BAR_NOTIFY_PERIOD_MS;
  if (!send && s_sent_valid) {
    if (st.buttons != s_sent.buttons) {
      send = true;  // button or touch edge: send now, no rate limit
    } else if ((now - s_last_notify_ms) >= WM_BAR_MIN_GAP_MS &&
               (absdiff(st.grip_l, s_sent.grip_l) >= WM_GRIP_CHANGE_DEADBAND ||
                absdiff(st.grip_r, s_sent.grip_r) >= WM_GRIP_CHANGE_DEADBAND)) {
      send = true;
    }
  }
  if (!send || !ble_data_subscribed()) return;

  if (ble_notify_data(&st, sizeof(st))) {
    s_seq++;
    s_sent = st;
    s_sent_valid = true;
    s_last_notify_ms = now;
  }
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------
void bar_node_begin() {
  pinMode(WM_PIN_BTN_LEFT, INPUT_PULLUP);
  pinMode(WM_PIN_BTN_RIGHT, INPUT_PULLUP);
  pinMode(WM_PIN_MPR121_IRQ, INPUT_PULLUP);

  Wire.begin();
  Wire.setClock(WM_BAR_I2C_HZ);

  s_mpr_ok = mpr_init();
  s_drv_ok = drv_init();
  WM_LOG("bar: mpr121 %s, drv2605 %s", s_mpr_ok ? "ok" : "FAILED", s_drv_ok ? "ok" : "FAILED");
}

void bar_node_update(uint32_t now) {

  wm_config cfg;
  (void)ble_take_config(&cfg);  // nothing configurable on the bar node in v1

  const uint8_t btn = buttons_update(now);

  if (!s_mpr_ok) {
    if ((int32_t)(now - s_mpr_retry_ms) >= 0) {
      s_mpr_retry_ms = now + WM_BAR_SENSOR_RETRY_MS;
      s_mpr_ok = mpr_init();
    }
  }
  // Read on schedule, or at once when the MPR121 signals a touch-status change.
  if (s_mpr_ok && ((int32_t)(now - s_next_grip_ms) >= 0 || digitalRead(WM_PIN_MPR121_IRQ) == LOW)) {
    s_next_grip_ms = now + WM_GRIP_POLL_MS;
    if (!mpr_read()) {
      s_mpr_ok = false;
      s_mpr_retry_ms = now;  // try a reset straight away
    }
  }
  if (!s_mpr_ok) {
    s_grip[0] = s_grip[1] = 0;
    s_touch_bits = 0;
  }

  const uint8_t buttons = (uint8_t)(btn | s_touch_bits | (s_mpr_ok ? 0 : WM_BAR_SENSOR_ERR));
  notify_update(now, buttons);

  haptic_update(now);
}

void bar_node_prepare_sleep() {
  if (s_mpr_ok) mpr_write(MPR_ECR, 0x00);  // stop mode, a few uA
  if (s_drv_ok) s_drv.writeRegister8(DRV2605_REG_MODE, DRV_MODE_STANDBY);
}

#endif  // WM_ROLE_IS_BAR
