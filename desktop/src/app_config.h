// =============================================================================
//  app_config.h : desktop-only settings for kbm2pad.
//
//  Key mapping and mouse-aim tuning are NOT here: they are shared with the
//  firmware in lib/kbm_core/src/mapping_config.h.
// =============================================================================
#pragma once

#include <stdint.h>
#include "hid_usage.h"

namespace app {

// Key that turns capture on/off. While capture is OFF, the keyboard and mouse
// work normally and the virtual controller sits at neutral. While it is ON,
// keyboard and mouse drive the controller and are hidden from Windows.
// This key is never passed to the game. Ctrl+Alt+Del always works as well.
constexpr uint8_t CAPTURE_TOGGLE_KEY = key::F12;

// Start with capture already on? Off is safer: switch to the game first.
constexpr bool START_CAPTURING = false;

// Hide keyboard/mouse input from Windows and the game while capturing.
// Set to false to test the controller without blocking anything.
constexpr bool BLOCK_INPUT_WHILE_CAPTURING = true;

// Translation rate (Hz). Same 1 ms tick as the firmware.
constexpr uint32_t TICK_HZ = 1000;

// Live status line in the console (stick values, buttons, sensitivity).
constexpr bool SHOW_STATUS_LINE = true;
constexpr uint32_t STATUS_INTERVAL_MS = 100;

}  // namespace app
