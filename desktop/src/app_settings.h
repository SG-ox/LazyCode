// =============================================================================
//  app_settings.h : desktop-only settings (settings.json next to the exe) and
//  where kbm2pad keeps its files.
//
//  Key mapping and mouse-aim tuning are NOT here: they are per profile
//  (profiles/<name>.json, see profile_io.h).
// =============================================================================
#pragma once

#include <stdint.h>
#include <filesystem>
#include <string>
#include <vector>
#include "hid_usage.h"

struct AppSettings {
  std::string active_profile = "Default";

  // Key that turns capture on/off. While capture is OFF, the keyboard and
  // mouse work normally and the virtual controller sits at neutral. While it
  // is ON, they drive the controller and are hidden from Windows.
  // This key is never passed to the game. Ctrl+Alt+Del always works as well.
  uint8_t capture_toggle_key = key::F12;

  bool start_capturing = false;  // off is safer: switch to the game first
  bool block_input = true;       // hide keyboard/mouse from Windows while capturing
  uint32_t tick_hz = 1000;       // translation rate, same 1 ms tick as the firmware
  int window_w = 1360;           // last window size (unscaled pixels)
  int window_h = 860;
};

namespace paths {
// Folder with settings.json and profiles/: next to kbm2pad.exe when that is
// writable (portable), otherwise %APPDATA%\kbm2pad.
std::filesystem::path data_dir();
std::filesystem::path settings_file();
std::filesystem::path profiles_dir();
std::filesystem::path profile_file(const std::string& name);
// Profile names, from profiles/*.json, sorted.
std::vector<std::string> list_profiles();
// Turns any text into a usable file name ("My game: v2" -> "My game v2").
std::string safe_profile_name(const std::string& name);
}  // namespace paths

bool load_settings(AppSettings& s, std::vector<std::string>& warnings, std::string& error);
bool save_settings(const AppSettings& s, std::string& error);
