// SPDX-License-Identifier: MIT
//
// BLE central: finds, connects and keeps the four Wingman sensor nodes, feeds
// their notifications into ingest, and writes haptic codes to the handlebar.
//
// A manager task on core 0 does all blocking NimBLE calls (scan, connect,
// discovery). Notification callbacks only copy bytes into ingest. Haptic codes
// go through a queue to a small writer task, so the control loop never blocks.
#pragma once
#include <Arduino.h>

void ble_begin();

// Queue a WM_HAPTIC_* code for the handlebar. Never blocks; dropped if the bar
// is not connected.
void ble_send_haptic(uint8_t code);

// Start pairing mode: a 15 s scan that accepts the strongest node of each role
// and remembers it. Connected nodes stay connected unless a replacement is found.
void ble_start_pairing();
bool ble_pairing_active();

// Forget every remembered node (serial command 'f'), then run pairing mode.
void ble_forget_all();

bool ble_role_connected(int node);
uint32_t ble_connected_count();

void ble_print_status(Print& out);
