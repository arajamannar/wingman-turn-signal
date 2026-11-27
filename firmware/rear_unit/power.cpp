// SPDX-License-Identifier: MIT
#include "power.h"
#include <esp_sleep.h>
#include <driver/rtc_io.h>
#include "config.h"
#include "protocol.h"
#include "ble_central.h"
#include "lights.h"
#include "logger.h"

namespace {

PowerState g_ps = {0, Battery::Absent};
uint8_t g_critical_count = 0;
bool g_have_reading = false;

float read_vbat() {
  uint32_t mv = 0;
  for (int i = 0; i < 8; i++) mv += analogReadMilliVolts(WM_PIN_VBAT_ADC);
  return (mv / 8.0f) * WM_VBAT_DIVIDER / 1000.0f;
}

// Level with hysteresis: drop below a threshold, recover only above it + hyst.
Battery classify(float v, Battery prev) {
  if (v < WM_VBAT_ABSENT_V) return Battery::Absent;
  auto above = [&](float th, Battery lvl) { return prev <= lvl ? v >= th : v >= th + WM_VBAT_HYST_V; };
  // Order: Ok < Low < TailOnly < Critical (Absent treated as Ok for hysteresis).
  if (prev == Battery::Absent) prev = Battery::Ok;
  if (above(WM_VBAT_WARN_V, Battery::Ok)) return Battery::Ok;
  if (above(WM_VBAT_TAIL_ONLY_V, Battery::Low)) return Battery::Low;
  if (above(WM_VBAT_SLEEP_V, Battery::TailOnly)) return Battery::TailOnly;
  return Battery::Critical;
}

}  // namespace

const char* battery_name(Battery b) {
  switch (b) {
    case Battery::Ok: return "ok";
    case Battery::Low: return "LOW";
    case Battery::TailOnly: return "VERY LOW, tail only";
    case Battery::Critical: return "CRITICAL";
    default: return "no cell (USB)";
  }
}

void power_begin() {
  pinMode(WM_PIN_5V_EN, OUTPUT);
  digitalWrite(WM_PIN_5V_EN, LOW);
  pinMode(WM_PIN_VBAT_ADC, INPUT);

  uint32_t causes = esp_sleep_get_wakeup_causes();
  if (causes & (1UL << ESP_SLEEP_WAKEUP_EXT0)) Serial.println("[power] woke on motion");
  else if (causes & (1UL << ESP_SLEEP_WAKEUP_TIMER)) Serial.println("[power] woke to re-check the battery");

  float v = read_vbat();
  g_ps.vbat = v;
  g_ps.level = classify(v, Battery::Ok);
  g_have_reading = true;
  Serial.printf("[power] battery %.2f V (%s)\n", v, battery_name(g_ps.level));
  if (g_ps.level == Battery::Critical) {
    power_deep_sleep("battery flat at boot", true);
  }
}

void power_rail(bool on) { digitalWrite(WM_PIN_5V_EN, on ? HIGH : LOW); }

const PowerState& power_state() { return g_ps; }

void power_update(uint32_t now, const FrameState& imu, uint32_t last_activity_ms) {
  float v = read_vbat();
  g_ps.vbat = g_have_reading ? g_ps.vbat + (v - g_ps.vbat) * 0.3f : v;
  g_have_reading = true;

  Battery lvl = classify(g_ps.vbat, g_ps.level);
  // Critical needs three readings in a row: brake-light current sags the cell briefly.
  if (lvl == Battery::Critical) {
    if (++g_critical_count < 3) lvl = g_ps.level;
  } else {
    g_critical_count = 0;
  }
  if (lvl != g_ps.level) {
    Serial.printf("[power] battery %.2f V: %s\n", g_ps.vbat, battery_name(lvl));
    if (lvl == Battery::Low || lvl == Battery::TailOnly) ble_send_haptic(WM_HAPTIC_LOW_BATTERY);
    g_ps.level = lvl;
  }
  if (g_ps.level == Battery::Critical) power_deep_sleep("battery critical", true);

  // Idle sleep needs the IMU: it is also the wake-up source.
  if (imu.ok) {
    uint32_t last = imu.last_motion_ms;
    if ((int32_t)(last_activity_ms - last) > 0) last = last_activity_ms;
    if (now - last > WM_SLEEP_IDLE_MS) power_deep_sleep("no motion or rider input for 5 min", false);
  }
}

void power_deep_sleep(const char* why, bool timer_recheck) {
  Serial.printf("[power] deep sleep: %s\n", why);
  Serial.flush();
  logger_stop();
  lights_shutdown();
  power_rail(false);
  imu_arm_wakeup();

  rtc_gpio_pullup_dis((gpio_num_t)WM_PIN_IMU_INT1);
  rtc_gpio_pulldown_en((gpio_num_t)WM_PIN_IMU_INT1);   // INT1 is active high
  esp_sleep_enable_ext0_wakeup((gpio_num_t)WM_PIN_IMU_INT1, 1);
  if (timer_recheck) esp_sleep_enable_timer_wakeup(10ULL * 60ULL * 1000000ULL);   // 10 min
  delay(20);
  esp_deep_sleep_start();
}
