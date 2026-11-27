// SPDX-License-Identifier: MIT
#include "lights.h"
#include <Adafruit_NeoPixel.h>
#include <string.h>
#include "config.h"
#include "protocol.h"
#include "ble_central.h"

namespace {

struct Rgb { uint8_t r, g, b; };

constexpr Rgb kOff = {0, 0, 0};
constexpr uint32_t kLitMs = (uint32_t)WM_BLINK_PERIOD_MS * WM_BLINK_LIT_PCT / 100;

Adafruit_NeoPixel g_strip(WM_PIXEL_COUNT, WM_PIN_PIXELS, NEO_GRB + NEO_KHZ800);
Rgb g_frame[WM_PIXEL_COUNT];
Rgb g_shown[WM_PIXEL_COUNT];
uint32_t g_last_show = 0;
bool g_begun = false;

uint32_t g_blink_origin = 0;     // signal start the tick counter belongs to
int32_t g_blink_index = -1;
uint32_t g_lowbat_next = 0;      // millis() of the next low-battery pulse
uint32_t g_lowbat_start = 0;

inline uint8_t scale(uint16_t v) { return (uint8_t)((v * WM_BRIGHTNESS) / 255); }
inline Rgb rgb(uint16_t r, uint16_t g, uint16_t b) { return {scale(r), scale(g), scale(b)}; }
inline Rgb amber(uint16_t level = 255) {
  return rgb(WM_AMBER_R * level / 255, WM_AMBER_G * level / 255, WM_AMBER_B * level / 255);
}
inline Rgb red(uint16_t level) { return rgb(level, 0, 0); }

void fill(PixelSegment seg, Rgb c) {
  const PixelRange& r = WM_PIXEL_MAP[seg];
  for (int i = 0; i < r.count; i++) {
    int px = r.first + i;
    if (px < WM_PIXEL_COUNT) g_frame[px] = c;
  }
}

void projector(int pin, bool on) { ledcWrite(pin, on ? WM_PROJ_DUTY : 0); }

// Chevrons of one side for the current blink phase: inner -> middle -> outer.
void draw_side(bool left, uint32_t phase_ms) {
  const PixelSegment order[3] = {
    left ? SEG_L_INNER : SEG_R_INNER,
    left ? SEG_L_MIDDLE : SEG_R_MIDDLE,
    left ? SEG_L_OUTER : SEG_R_OUTER,
  };
  for (int i = 0; i < 3; i++) {
    if (phase_ms >= (uint32_t)i * WM_CHEVRON_STAGGER_MS) fill(order[i], amber());
  }
}

void show_if_changed(uint32_t now) {
  if (memcmp(g_frame, g_shown, sizeof(g_frame)) == 0 && now - g_last_show < 500) return;
  for (int i = 0; i < WM_PIXEL_COUNT; i++) g_strip.setPixelColor(i, g_frame[i].r, g_frame[i].g, g_frame[i].b);
  g_strip.show();
  memcpy(g_shown, g_frame, sizeof(g_frame));
  g_last_show = now;
}

}  // namespace

void lights_begin() {
  power_rail(true);
  delay(5);   // let the step-up come up before the first data edge
  g_strip.begin();
  g_strip.clear();
  g_strip.show();
  memset(g_shown, 0, sizeof(g_shown));
  ledcAttach(WM_PIN_PROJ_LEFT, WM_PROJ_PWM_HZ, WM_PROJ_PWM_BITS);
  ledcAttach(WM_PIN_PROJ_RIGHT, WM_PROJ_PWM_HZ, WM_PROJ_PWM_BITS);
  projector(WM_PIN_PROJ_LEFT, false);
  projector(WM_PIN_PROJ_RIGHT, false);
  g_begun = true;
}

void lights_update(uint32_t now, const SafetyState& s, const PowerState& p) {
  if (!g_begun) return;
  for (auto& px : g_frame) px = kOff;

  const bool tail_only = p.level == Battery::TailOnly || p.level == Battery::Critical;
  const bool low = p.level == Battery::Low || tail_only;

  // Tail strip: always on at 25 % red.
  fill(SEG_TAIL_L, red(WM_TAIL_LEVEL));
  fill(SEG_TAIL_R, red(WM_TAIL_LEVEL));

  // Low battery: a slow single amber pulse over the tail, at boot and every 30 s.
  if (low) {
    if (g_lowbat_next == 0 || (int32_t)(now - g_lowbat_next) >= 0) {
      g_lowbat_start = now;
      g_lowbat_next = now + WM_LOWBAT_PULSE_EVERY_MS;
    }
    uint32_t t = now - g_lowbat_start;
    if (t < WM_LOWBAT_PULSE_MS) {
      float x = (float)t / WM_LOWBAT_PULSE_MS;            // 0..1
      float env = x < 0.5f ? 2 * x : 2 * (1 - x);         // triangle
      Rgb a = amber((uint16_t)(160 * env));
      Rgb r = red((uint16_t)(WM_TAIL_LEVEL * (1 - env)));
      Rgb c = {(uint8_t)min(255, a.r + r.r), a.g, a.b};
      fill(SEG_TAIL_L, c);
      fill(SEG_TAIL_R, c);
    }
  } else {
    g_lowbat_next = 0;
  }

  if (!tail_only) {
    // Brake bar: off normally, full red when braking. Pairing mode breathes amber.
    if (s.brake) {
      fill(SEG_BRAKE, red(WM_BRAKE_LEVEL));
    } else if (ble_pairing_active()) {
      uint32_t t = now % 2000;
      uint16_t lvl = (uint16_t)(t < 1000 ? t : 2000 - t) * 120 / 1000;
      fill(SEG_BRAKE, amber(lvl));
    }
  }

  // Turn signals and hazard.
  bool lit = false;
  bool left = s.signal == Signal::Left || s.signal == Signal::Hazard;
  bool right = s.signal == Signal::Right || s.signal == Signal::Hazard;
  if (s.signal != Signal::Off) {
    uint32_t since = now - s.signal_start_ms;
    uint32_t phase = since % WM_BLINK_PERIOD_MS;
    lit = phase < kLitMs;

    // Haptic tick on every blink after the first (the first gets the confirm buzz).
    int32_t idx = (int32_t)(since / WM_BLINK_PERIOD_MS);
    if (s.signal_start_ms != g_blink_origin) {
      g_blink_origin = s.signal_start_ms;
      g_blink_index = idx;
    } else if (idx != g_blink_index) {
      g_blink_index = idx;
      if (!tail_only) ble_send_haptic(WM_HAPTIC_TICK);
    }

    if (lit && !tail_only) {
      if (left) draw_side(true, phase);
      if (right) draw_side(false, phase);
    }
  } else {
    g_blink_origin = 0;
  }
  projector(WM_PIN_PROJ_LEFT, lit && left && !tail_only);
  projector(WM_PIN_PROJ_RIGHT, lit && right && !tail_only);

  show_if_changed(now);
}

void lights_shutdown() {
  if (!g_begun) return;
  for (auto& px : g_frame) px = kOff;
  g_strip.clear();
  g_strip.show();
  projector(WM_PIN_PROJ_LEFT, false);
  projector(WM_PIN_PROJ_RIGHT, false);
}
