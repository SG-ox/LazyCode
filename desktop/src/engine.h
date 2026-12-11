// =============================================================================
//  engine.h : everything that runs behind the GUI.
//
//  Threads
//    input  : low-level hooks + Raw Input and their message loop. Kept off the
//             GUI thread so a busy or minimised window never delays input
//             (Windows drops hooks that stall for about a second).
//    worker : 1 kHz tick: InputState -> InputMapper -> ViGEm virtual pad.
//    GUI    : the caller. Talks to the engine only through this interface.
// =============================================================================
#pragma once

#include <stdint.h>
#include <string>
#include <vector>

#include "app_settings.h"
#include "profile.h"
#include "xinput_report.h"

namespace engine {

struct Live {
  XInputReport report;     // what the virtual pad shows right now
  uint64_t active = 0;     // InputMapper::active_targets()
  float    sensitivity = 1.0f;
  bool     aim_enabled = true;
  uint8_t  layer = 1;
  bool     capturing = false;
  bool     motion_fallback = false;
  // Can games still see mouse movement during this capture? -1: not known yet
  // (mouse not moved since capture started), 0: hidden, 1: visible to games.
  int8_t   mouse_visible = -1;
  bool     pad_connected = false;
  int      player = -1;    // XInput slot 0..3
  uint8_t  rumble_large = 0, rumble_small = 0;
};

// Starts the input and worker threads. Returns false (with `error`) only if
// the keyboard / mouse hooks cannot be installed. A missing ViGEmBus driver is
// not fatal: the GUI still works and shows pad_error().
bool start(const AppSettings& settings, const cfg::Profile& profile, std::string& error);
void stop();

bool        connect_pad();  // (re)try ViGEmBus
std::string pad_error();

void set_profile(const cfg::Profile& p);  // applied on the next tick
void set_settings(const AppSettings& s);  // capture key, blocking, tick rate
void set_capturing(bool on);

Live live();

// Log lines from core_log() (engine, mapper, capture). `version` changes when
// lines are added, so the GUI only copies when needed.
uint32_t log_version();
std::vector<std::string> log_lines();

}  // namespace engine
