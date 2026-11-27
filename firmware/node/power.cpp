// SPDX-License-Identifier: MIT
// Battery monitor, status LED and System OFF for the XIAO nRF52840 (Sense).
//
// Pins come from the Seeed nRF52 core variant (variants/Seeed_XIAO_nRF52840[_Sense]):
//   PIN_VBAT (D32 = P0.31, AIN7)    battery divider midpoint, 1 M / 510 k
//   VBAT_ENABLE (D14 = P0.14)       low side of the divider; LOW enables the divider
//   PIN_CHARGING_CURRENT (D22 = P0.13, BQ25101 HICHG)  LOW = 100 mA, input/high = 50 mA
//   LED_RED / LED_GREEN / LED_BLUE (P0.26 / P0.30 / P0.06), active LOW
//     (the variant's LED_STATE_ON says 1, but initVariant() turns them off by writing
//     HIGH, which matches the common-anode LED on the board)

#include <Arduino.h>
#include <bluefruit.h>
#include "power.h"

#define WM_LED_ON LOW
#define WM_LED_OFF HIGH

// Divider on the XIAO nRF52840: VBAT -- 1 M -- PIN_VBAT -- 510 k -- VBAT_ENABLE
static const float VBAT_DIVIDER = (1000.0f + 510.0f) / 510.0f;
// ADC: 12 bit, internal 0.6 V reference with gain 1/4 -> 0..2.4 V full scale.
// The divider puts at most 4.2 V / 2.96 = 1.42 V on the pin.
static const float ADC_FULL_SCALE_MV = 2400.0f;

static uint16_t s_batt_mv = 0;
static uint8_t s_batt_pct = 255;
static uint32_t s_next_batt_ms = 0;

static uint32_t s_next_led_ms = 0;
static uint32_t s_next_lowbat_led_ms = 0;
static uint32_t s_red_second_ms = 0;  // 0 = no second red flash pending

// Simple LiPo discharge curve, 3.3 V = 0 %, 4.2 V = 100 %, linear between points.
static const uint16_t CURVE_MV[] = {3300, 3400, 3500, 3600, 3700, 3800, 3900, 4000, 4100, 4200};
static const uint8_t CURVE_PCT[] = {0, 3, 9, 20, 38, 55, 70, 82, 92, 100};
static_assert(sizeof(CURVE_MV) / sizeof(CURVE_MV[0]) == sizeof(CURVE_PCT), "battery curve size");
static_assert(WM_BATTERY_EMPTY_MV == 3300 && WM_BATTERY_FULL_MV == 4200, "update the battery curve with the limits");

static uint8_t mv_to_pct(uint16_t mv) {
  const unsigned n = sizeof(CURVE_MV) / sizeof(CURVE_MV[0]);
  if (mv <= CURVE_MV[0]) return 0;
  if (mv >= CURVE_MV[n - 1]) return 100;
  for (unsigned i = 1; i < n; i++) {
    if (mv <= CURVE_MV[i]) {
      const uint32_t span_mv = CURVE_MV[i] - CURVE_MV[i - 1];
      const uint32_t span_pct = CURVE_PCT[i] - CURVE_PCT[i - 1];
      return (uint8_t)(CURVE_PCT[i - 1] + (span_pct * (mv - CURVE_MV[i - 1]) + span_mv / 2) / span_mv);
    }
  }
  return 100;
}

static uint16_t read_vbat_mv() {
  uint32_t sum = 0;
  const int n = 8;
  for (int i = 0; i < n; i++) sum += (uint32_t)analogRead(PIN_VBAT);
  const float adc_mv = ((float)sum / n) * ADC_FULL_SCALE_MV / 4096.0f;
  return (uint16_t)(adc_mv * VBAT_DIVIDER + 0.5f);
}

static void battery_update(uint32_t now) {
  if ((int32_t)(now - s_next_batt_ms) < 0 && s_batt_pct != 255) return;
  s_next_batt_ms = now + WM_BATTERY_PERIOD_MS;

  const uint16_t mv = read_vbat_mv();
  // Light smoothing so radio bursts and haptic pulses do not make the value jump.
  s_batt_mv = (s_batt_pct == 255) ? mv : (uint16_t)((3u * s_batt_mv + mv + 2u) / 4u);
  s_batt_pct = mv_to_pct(s_batt_mv);
}

// One short flash. Blocking for WM_LED_FLASH_MS only (a few ms), which neither the IMU
// poll (data registers hold a sample for a full ODR period) nor the button debounce notices.
static void led_flash(uint8_t pin) {
  digitalWrite(pin, WM_LED_ON);
  delay(WM_LED_FLASH_MS);
  digitalWrite(pin, WM_LED_OFF);
}

static void led_update(uint32_t now, bool connected) {
  // Second flash of the red double flash, scheduled without blocking the loop.
  if (s_red_second_ms != 0 && (int32_t)(now - s_red_second_ms) >= 0) {
    s_red_second_ms = 0;
    led_flash(LED_RED);
    return;
  }
  if (power_battery_low() && (int32_t)(now - s_next_lowbat_led_ms) >= 0) {
    s_next_lowbat_led_ms = now + WM_LED_LOWBAT_PERIOD_MS;
    led_flash(LED_RED);
    s_red_second_ms = now + 150;
    if (s_red_second_ms == 0) s_red_second_ms = 1;
    s_next_led_ms = now + 500;  // keep the status flash apart from the red one
    return;
  }
  if ((int32_t)(now - s_next_led_ms) < 0) return;
  if (connected) {
    s_next_led_ms = now + WM_LED_CONN_PERIOD_MS;
    led_flash(LED_GREEN);
  } else {
    s_next_led_ms = now + WM_LED_ADV_PERIOD_MS;
    led_flash(LED_BLUE);
  }
}

void power_begin() {
  // Status LED off (initVariant() already does this; repeat in case that changes).
  pinMode(LED_RED, OUTPUT);
  pinMode(LED_GREEN, OUTPUT);
  pinMode(LED_BLUE, OUTPUT);
  digitalWrite(LED_RED, WM_LED_OFF);
  digitalWrite(LED_GREEN, WM_LED_OFF);
  digitalWrite(LED_BLUE, WM_LED_OFF);

  // 100 mA charge current (BQ25101 HICHG low). The 150 / 300 mAh cells take 0.3-0.7 C.
  pinMode(PIN_CHARGING_CURRENT, OUTPUT);
  digitalWrite(PIN_CHARGING_CURRENT, LOW);

  // Divider permanently enabled: with VBAT_ENABLE low the ADC pin never sees more than
  // about 1.4 V, which is the safe state Seeed recommends while charging. It costs
  // 4.2 V / 1.51 MOhm = 2.8 uA, also in System OFF.
  pinMode(VBAT_ENABLE, OUTPUT);
  digitalWrite(VBAT_ENABLE, LOW);

  analogReference(AR_INTERNAL_2_4);
  analogReadResolution(12);
  analogSampleTime(40);  // 40 us acquisition for the ~340 kOhm divider source impedance
  delay(1);

  battery_update(millis());
}

void power_update(uint32_t now, bool connected) {
  battery_update(now);
  led_update(now, connected);
}

uint8_t power_battery_pct() {
  return s_batt_pct;
}

uint16_t power_battery_mv() {
  return s_batt_mv;
}

bool power_battery_low() {
  return s_batt_pct != 255 && s_batt_pct < WM_BATTERY_LOW_PCT;
}

uint32_t power_reset_reason() {
  return readResetReason();
}

void power_system_off() {
  digitalWrite(LED_RED, WM_LED_OFF);
  digitalWrite(LED_GREEN, WM_LED_OFF);
  digitalWrite(LED_BLUE, WM_LED_OFF);

#if WM_ROLE_IS_IMU
  // LSM6DS3TR-C INT1 (D18 = P0.11) is push-pull, active high, latched by the wake-up
  // configuration in imu_node_prepare_sleep(). The pull-down only keeps the pin defined.
  nrf_gpio_cfg_sense_input(g_ADigitalPinMap[PIN_LSM6DS3TR_C_INT1], NRF_GPIO_PIN_PULLDOWN, NRF_GPIO_PIN_SENSE_HIGH);
#else
  // Either thumb button (to GND) wakes the node.
  nrf_gpio_cfg_sense_input(g_ADigitalPinMap[WM_PIN_BTN_LEFT], NRF_GPIO_PIN_PULLUP, NRF_GPIO_PIN_SENSE_LOW);
  nrf_gpio_cfg_sense_input(g_ADigitalPinMap[WM_PIN_BTN_RIGHT], NRF_GPIO_PIN_PULLUP, NRF_GPIO_PIN_SENSE_LOW);
#endif

  delay(10);  // let the sense inputs settle so a stale DETECT does not wake us at once

  uint8_t sd_en = 0;
  (void)sd_softdevice_is_enabled(&sd_en);
  if (sd_en) {
    sd_power_system_off();
  } else {
    NRF_POWER->SYSTEMOFF = 1;
  }
  // Only reached in a debug session, where System OFF is emulated.
  while (true) {
    __WFE();
  }
}
