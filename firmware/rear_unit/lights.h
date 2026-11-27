// SPDX-License-Identifier: MIT
//
// Lights: the 50-pixel chain (chevrons, tail strip, brake bar) and the two
// road projectors, rendered at 100 Hz from the safety state. Also sends the
// haptic tick to the handlebar at the start of every blink.
#pragma once
#include <Arduino.h>
#include "safety.h"
#include "power.h"

void lights_begin();       // pixel driver, projector PWM, 5 V rail on
void lights_update(uint32_t now_ms, const SafetyState& s, const PowerState& p);
void lights_shutdown();    // everything dark (before sleep)
