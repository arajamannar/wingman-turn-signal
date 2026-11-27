// SPDX-License-Identifier: MIT
// Minimal register access over Arduino Wire, with error reporting.
#pragma once

#include <Arduino.h>
#include <Wire.h>

// Returns true on ACK.
static inline bool i2c_write_reg(TwoWire &bus, uint8_t addr, uint8_t reg, uint8_t val) {
  bus.beginTransmission(addr);
  bus.write(reg);
  bus.write(val);
  return bus.endTransmission() == 0;
}

// Burst read of `len` bytes starting at `reg` (the device must auto-increment).
static inline bool i2c_read_regs(TwoWire &bus, uint8_t addr, uint8_t reg, uint8_t *buf, uint8_t len) {
  bus.beginTransmission(addr);
  bus.write(reg);
  if (bus.endTransmission(false) != 0) return false;  // repeated start
  if (bus.requestFrom(addr, (size_t)len) != len) return false;
  for (uint8_t i = 0; i < len; i++) buf[i] = (uint8_t)bus.read();
  return true;
}

static inline bool i2c_read_reg(TwoWire &bus, uint8_t addr, uint8_t reg, uint8_t *val) {
  return i2c_read_regs(bus, addr, reg, val, 1);
}
