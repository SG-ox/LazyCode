// =============================================================================
//  app.h : GUI state shared by all pages (profile being edited, settings,
//  live engine status, "press a key" learning, notifications).
// =============================================================================
#pragma once

#include <windows.h>

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "app_settings.h"
#include "engine.h"
#include "imgui.h"
#include "profile_io.h"

namespace gui {

enum Page { PAGE_BUTTONS, PAGE_STICKS, PAGE_PADDLES, PAGE_BINDINGS, PAGE_SETTINGS, PAGE_LOG, PAGE_COUNT };

struct App {
  HWND hwnd = nullptr;
  AppSettings settings;

  // Profile being edited (always the active one)
  ProfileDoc doc;
  std::filesystem::path doc_path;
  std::filesystem::file_time_type doc_mtime{};
  std::string load_error;                  // set: the file is broken, editing paused
  std::vector<std::string> load_warnings;  // problems that were skipped
  bool dirty = false;
  double dirty_time = 0.0;
  double next_file_check = 0.0;
  std::vector<std::string> profiles;

  engine::Live live;
  int page = PAGE_BUTTONS;
  int layer = 1;  // layer edited on the Buttons page (1..3)

  // "Press a key" learning
  std::string learn_id;
  std::function<void(const cfg::Input&)> learn_done;
  bool learn_box_seen = false;

  // Notification at the bottom right
  std::string toast;
  double toast_until = 0.0;

  // --- lifecycle ---
  void init(const std::string& profile_override);
  void frame();
  void shutdown();

  // --- profile ---
  void changed();  // call after every edit of doc.p / doc.paddle_names
  void save_now();
  bool open_profile(const std::string& name);
  void refresh_profiles();
  bool editing_allowed() const { return load_error.empty(); }

  // --- settings ---
  void settings_changed();

  // --- learning ---
  bool learning(const char* id) const { return learn_id == id; }
  void start_learn(const char* id, std::function<void(const cfg::Input&)> done);
  void cancel_learn();
  // The box that receives mouse clicks / wheel while learning. Call every frame
  // while learning(id) is true.
  void learn_box(const char* id, float width, const char* prompt = nullptr);

  void notify(const std::string& msg, double seconds = 3.0);

 private:
  void sidebar();
  void banners();
  void poll();
  void reload_from_file(bool startup);
};

// Page header: big title, muted subtitle. Returns the x where right-aligned
// header controls may start (call ImGui::SameLine(x) to place them).
void page_header(const char* title, const char* subtitle);

void page_buttons(App& app);
void page_sticks(App& app);
void page_paddles(App& app);
void page_bindings(App& app);
void page_settings(App& app);
void page_log(App& app);

// Windows "start with Windows" registry entry.
bool autostart_enabled();
bool set_autostart(bool on);

}  // namespace gui
