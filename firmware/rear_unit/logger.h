// SPDX-License-Identifier: MIT
//
// Data-ride logger: with a microSD card that holds a file named LOG_ENABLE,
// every 50 Hz frame plus the model output and the signal state (the rider's
// button presses are the training labels) goes to a new numbered CSV file.
// Writing happens in a task on core 0; the control loop only queues records.
#pragma once
#include <Arduino.h>
#include "ingest.h"
#include "intent.h"

struct LogRecord {
  Frame   f;
  float   p[P_COUNT];   // smoothed model output
  uint8_t signal;       // Signal enum
  uint8_t source;       // Source enum: 1 = button (rider label), 2 = gesture
  uint8_t brake;
  uint8_t gesture_mode;
  float   vbat;
};

void logger_begin();
void logger_push(const LogRecord& r);   // never blocks; counts drops when full
void logger_stop();                     // flush and close (before sleep)
bool logger_active();
void logger_print_status(Print& out);
