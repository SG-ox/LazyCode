// =============================================================================
//  debug_log.h : printf-style logging to Serial1 (GPIO0 TX, 115200 8N1).
//  Only used for rare events (mount / unmount / boot), never per report.
// =============================================================================
#pragma once

#include <Arduino.h>
#include "config.h"

#define LOG(...)                                   \
  do {                                             \
    if (cfg::DEBUG_UART) Serial1.printf(__VA_ARGS__); \
  } while (0)

// core_log() (used by the shared kbm_core library) is implemented in
// debug_log.cpp on top of the same UART.
