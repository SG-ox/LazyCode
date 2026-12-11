#include "app.h"

#include <shellapi.h>
#include <math.h>

#include "core_log.h"
#include "input_capture.h"
#include "names.h"
#include "theme.h"
#include "widgets.h"

namespace fs = std::filesystem;

namespace gui {

namespace {
double now_s() { return ImGui::GetTime(); }

fs::file_time_type mtime(const fs::path& p) {
  std::error_code ec;
  const auto t = fs::last_write_time(p, ec);
  return ec ? fs::file_time_type{} : t;
}
}  // namespace

// -----------------------------------------------------------------------------
void page_header(const char* title, const char* subtitle) {
  ImGui::PushFont(ui::fonts.title);
  ImGui::TextUnformatted(title);
  ImGui::PopFont();
  if (subtitle) {
    ImGui::PushStyleColor(ImGuiCol_Text, ui::v4(ui::col::muted));
    ImGui::TextUnformatted(subtitle);
    ImGui::PopStyleColor();
  }
  ImGui::Dummy(ImVec2(0, ui::px(6)));
}

// -----------------------------------------------------------------------------
//  Lifecycle
// -----------------------------------------------------------------------------
void App::init(const std::string& profile_override) {
  std::error_code ec;
  fs::create_directories(paths::profiles_dir(), ec);
  std::string err;

  if (fs::exists(paths::settings_file(), ec)) {
    std::vector<std::string> warnings;
    if (!load_settings(settings, warnings, err)) core_log("settings.json: %s (using defaults)\n", err.c_str());
    for (const auto& w : warnings) core_log("warning: %s\n", w.c_str());
  } else if (!save_settings(settings, err)) {
    core_log("Could not create settings.json: %s\n", err.c_str());
  }
  if (!profile_override.empty()) settings.active_profile = profile_override;

  refresh_profiles();
  if (profiles.empty()) {
    if (!save_profile_file(paths::profile_file("Default"), default_profile_doc(), err))
      core_log("Could not create the Default profile: %s\n", err.c_str());
    refresh_profiles();
  }
  write_text_file(paths::profiles_dir() / L"names.txt", names_reference(), err);

  bool found = false;
  for (const auto& n : profiles) found = found || n == settings.active_profile;
  if (!found) {
    core_log("Profile '%s' not found, using '%s'.\n", settings.active_profile.c_str(),
             profiles.empty() ? "Default" : profiles.front().c_str());
    settings.active_profile = profiles.empty() ? "Default" : profiles.front();
  }
  doc_path = paths::profile_file(settings.active_profile);
  reload_from_file(true);
  core_log("Profile: %s\n", doc_path.u8string().c_str());
}

void App::shutdown() {
  cancel_learn();
  if (dirty && editing_allowed()) save_now();
  std::string err;
  save_settings(settings, err);
}

void App::reload_from_file(bool startup) {
  ProfileDoc d;
  std::vector<std::string> warnings;
  std::string err;
  doc_mtime = mtime(doc_path);
  if (load_profile_file(doc_path, d, warnings, err)) {
    doc = d;
    load_error.clear();
    load_warnings = warnings;
    dirty = false;
    engine::set_profile(doc.p);
    if (!startup) notify("Profile reloaded from the file.");
    for (const auto& w : warnings) core_log("warning: %s\n", w.c_str());
  } else {
    load_error = err;
    core_log("Profile '%s' has an error: %s\n", settings.active_profile.c_str(), err.c_str());
    if (startup) {
      doc = default_profile_doc();
      doc.name = settings.active_profile;
      engine::set_profile(doc.p);
    }
  }
}

void App::refresh_profiles() { profiles = paths::list_profiles(); }

// -----------------------------------------------------------------------------
//  Profile edits
// -----------------------------------------------------------------------------
void App::changed() {
  engine::set_profile(doc.p);
  dirty = true;
  dirty_time = now_s();
}

void App::save_now() {
  if (!editing_allowed()) return;
  std::string err;
  if (save_profile_file(doc_path, doc, err)) {
    dirty = false;
    doc_mtime = mtime(doc_path);
  } else {
    notify("Could not save: " + err, 6.0);
    dirty_time = now_s() + 5.0;  // retry later
  }
}

bool App::open_profile(const std::string& name) {
  if (dirty && editing_allowed()) save_now();
  cancel_learn();
  settings.active_profile = name;
  doc_path = paths::profile_file(name);
  reload_from_file(false);
  if (load_error.empty()) notify("Profile: " + name);
  settings_changed();
  return load_error.empty();
}

void App::settings_changed() {
  engine::set_settings(settings);
  std::string err;
  if (!save_settings(settings, err)) notify("Could not save settings: " + err, 6.0);
}

// -----------------------------------------------------------------------------
//  Learning
// -----------------------------------------------------------------------------
void App::start_learn(const char* id, std::function<void(const cfg::Input&)> done) {
  learn_id = id;
  learn_done = std::move(done);
  learn_box_seen = true;
  capture::set_learn_box(0, 0, 0, 0);
  capture::learn_begin();
}

void App::cancel_learn() {
  if (learn_id.empty()) return;
  capture::learn_cancel();
  learn_id.clear();
  learn_done = nullptr;
}

void App::learn_box(const char* id, float width, const char* prompt) {
  if (!learning(id)) return;
  learn_box_seen = true;
  const float h = ImGui::GetFrameHeight();
  const float cancel_w = ImGui::CalcTextSize("Cancel").x + ui::px(24);
  const float w = (width > cancel_w + ui::px(120) ? width : ui::px(300)) - cancel_w - ui::px(8);
  ImVec2 p = ImGui::GetCursorScreenPos();
  ImGui::InvisibleButton("##learnbox", ImVec2(w, h));
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float pulse = 0.55f + 0.45f * sinf((float)ImGui::GetTime() * 5.0f);
  dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), ui::col::accent_soft, ui::px(7));
  dl->AddRect(p, ImVec2(p.x + w, p.y + h), ui::with_alpha(ui::col::accent, (int)(120 + 135 * pulse)),
              ui::px(7), 0, ui::px(1.5f));
  const char* text = prompt ? prompt : "Press a key, or click / scroll here with the mouse";
  ImGui::PushClipRect(p, ImVec2(p.x + w, p.y + h), true);
  const ImVec2 ts = ImGui::CalcTextSize(text);
  dl->AddText(ImVec2(p.x + ui::px(10), p.y + (h - ts.y) * 0.5f), ui::col::text, text);
  ImGui::PopClipRect();

  // Mouse clicks and the wheel are only learned inside this box (screen pixels).
  POINT a{(LONG)p.x, (LONG)p.y}, b{(LONG)(p.x + w), (LONG)(p.y + h)};
  ClientToScreen(hwnd, &a);
  ClientToScreen(hwnd, &b);
  capture::set_learn_box(a.x, a.y, b.x, b.y);

  ImGui::SameLine(0, ui::px(8));
  if (ui::ghost_button("Cancel")) cancel_learn();
}

void App::notify(const std::string& msg, double seconds) {
  toast = msg;
  toast_until = now_s() + seconds;
}

// -----------------------------------------------------------------------------
//  Per frame housekeeping
// -----------------------------------------------------------------------------
void App::poll() {
  live = engine::live();

  if (!learn_id.empty()) {
    cfg::Input in;
    if (capture::learn_result(in)) {
      auto done = std::move(learn_done);
      learn_id.clear();
      learn_done = nullptr;
      if (done && in.valid()) done(in);
    } else if (!learn_box_seen) {
      cancel_learn();  // its box is gone (page changed, popup closed)
    }
  }
  learn_box_seen = false;

  const double t = now_s();
  if (dirty && editing_allowed() && t - dirty_time > 0.4) save_now();

  if (t >= next_file_check) {  // edited outside the app?
    next_file_check = t + 0.5;
    const auto m = mtime(doc_path);
    if (m != doc_mtime && !dirty) reload_from_file(false);
  }
}

// -----------------------------------------------------------------------------
//  Sidebar
// -----------------------------------------------------------------------------
namespace {
bool nav_item(const char* label, bool selected) {
  const float h = ui::px(38);
  const float w = ImGui::GetContentRegionAvail().x;
  ImVec2 p = ImGui::GetCursorScreenPos();
  const bool clicked = ImGui::InvisibleButton(label, ImVec2(w, h));
  const bool hovered = ImGui::IsItemHovered();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  if (selected || hovered)
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), selected ? ui::col::accent_soft : ui::col::hover, ui::px(8));
  if (selected)
    dl->AddRectFilled(ImVec2(p.x, p.y + ui::px(9)), ImVec2(p.x + ui::px(3), p.y + h - ui::px(9)),
                      ui::col::accent, ui::px(2));
  ImGui::PushFont(selected ? ui::fonts.semibold : ui::fonts.body);
  const ImVec2 ts = ImGui::CalcTextSize(label);
  dl->AddText(ImVec2(p.x + ui::px(14), p.y + (h - ts.y) * 0.5f), selected ? ui::col::text : ui::col::muted, label);
  ImGui::PopFont();
  return clicked;
}
}  // namespace

void App::sidebar() {
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::v4(ui::col::sidebar));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(ui::px(16), ui::px(20)));
  ImGui::BeginChild("sidebar", ImVec2(ui::px(240), 0), ImGuiChildFlags_AlwaysUseWindowPadding,
                    ImGuiWindowFlags_NoScrollbar);

  ImGui::PushFont(ui::fonts.title);
  ImGui::TextUnformatted("kbm2pad");
  ImGui::PopFont();
  ImGui::PushStyleColor(ImGuiCol_Text, ui::v4(ui::col::faint));
  ImGui::TextUnformatted("Keyboard & mouse to controller");
  ImGui::PopStyleColor();
  ImGui::Dummy(ImVec2(0, ui::px(10)));

  ui::section_label("PROFILE");
  ImGui::SetNextItemWidth(-FLT_MIN);
  if (ImGui::BeginCombo("##profile", settings.active_profile.c_str())) {
    refresh_profiles();
    for (const auto& n : profiles) {
      const bool sel = n == settings.active_profile;
      if (ImGui::Selectable(n.c_str(), sel) && !sel) open_profile(n);
    }
    ImGui::Separator();
    if (ImGui::Selectable("Manage profiles...")) page = PAGE_SETTINGS;
    ImGui::EndCombo();
  }
  ImGui::Dummy(ImVec2(0, ui::px(10)));

  static const char* pages[PAGE_COUNT] = {"Buttons & triggers", "Sticks & aim", "Back paddles",
                                          "All bindings", "Profiles & settings", "Log"};
  for (int i = 0; i < PAGE_COUNT; i++) {
    if (nav_item(pages[i], page == i) && page != i) {
      page = i;
      cancel_learn();
    }
  }

  // Status at the bottom
  const float bottom_h = ui::px(178);
  const float y = ImGui::GetWindowHeight() - bottom_h;
  if (ImGui::GetCursorPosY() < y) ImGui::SetCursorPosY(y);
  ImGui::Separator();
  ImGui::Dummy(ImVec2(0, ui::px(4)));
  const char* toggle = names::key_name(settings.capture_toggle_key);
  if (live.capturing) {
    ui::status_dot(ui::col::ok, "Capturing");
  } else {
    ui::status_dot(ui::col::faint, "Not capturing");
  }
  ImGui::PushFont(ui::fonts.caption);
  ImGui::PushStyleColor(ImGuiCol_Text, ui::v4(ui::col::faint));
  ImGui::Text(live.capturing ? "Press %s to stop" : "Press %s in your game", toggle ? toggle : "?");
  ImGui::PopStyleColor();
  ImGui::PopFont();
  ImGui::Dummy(ImVec2(0, ui::px(4)));
  if (live.pad_connected) {
    char buf[64];
    if (live.player >= 0) snprintf(buf, sizeof(buf), "Controller on, player %d", live.player + 1);
    else snprintf(buf, sizeof(buf), "Controller on");
    ui::status_dot(ui::col::ok, buf);
  } else {
    ui::status_dot(ui::col::danger, "No virtual controller");
    if (ui::link_button("Fix this")) page = PAGE_SETTINGS;
  }
  if (live.capturing && live.mouse_visible == 1) {
    ui::status_dot(ui::col::warn, "Games can see the mouse");
    if (ImGui::IsItemHovered())
      ImGui::SetTooltip("Windows still passes mouse movement to games that read it directly\n"
                        "(Raw Input). Some games then flip between controller and keyboard.\n"
                        "An app cannot block that; the hardware bridge can. See the Log page.");
  } else if (live.capturing && live.mouse_visible == 0) {
    ui::status_dot(ui::col::ok, "Mouse hidden from games");
  }
  if (live.capturing && !live.aim_enabled) {
    ui::status_dot(ui::col::warn, "Mouse aim paused");
  }

  ImGui::EndChild();
  ImGui::PopStyleVar();
  ImGui::PopStyleColor();
}

// -----------------------------------------------------------------------------
//  Banners above every page
// -----------------------------------------------------------------------------
void App::banners() {
  auto banner = [](ImU32 color, const char* id) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::v4(ui::with_alpha(color, 28)));
    ImGui::PushStyleColor(ImGuiCol_Border, ui::v4(ui::with_alpha(color, 120)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(ui::px(14), ui::px(10)));
    ImGui::BeginChild(id, ImVec2(0, 0),
                      ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
  };
  auto end_banner = []() {
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);
    ImGui::Dummy(ImVec2(0, ui::px(4)));
  };

  if (!load_error.empty()) {
    banner(ui::col::danger, "err");
    ImGui::PushFont(ui::fonts.semibold);
    ImGui::Text("The profile file '%s' has a mistake, so editing is paused.", settings.active_profile.c_str());
    ImGui::PopFont();
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted(load_error.c_str());
    ImGui::PopTextWrapPos();
    ui::muted("Fix and save the file (it reloads by itself), or replace it with what the app shows now.");
    if (ui::ghost_button("Open the file")) ShellExecuteW(nullptr, L"open", L"notepad.exe", doc_path.c_str(), nullptr, SW_SHOWNORMAL);
    ImGui::SameLine();
    if (ui::danger_button("Replace the file")) {
      load_error.clear();
      save_now();
      notify("File replaced.");
    }
    end_banner();
  } else if (!load_warnings.empty()) {
    banner(ui::col::warn, "warn");
    ImGui::Text("%d setting(s) in the profile file could not be used and were skipped:", (int)load_warnings.size());
    for (size_t i = 0; i < load_warnings.size() && i < 6; i++) ui::muted("%s", load_warnings[i].c_str());
    if (ui::ghost_button("Dismiss")) load_warnings.clear();
    ImGui::SameLine();
    if (ui::ghost_button("Clean up the file")) {
      load_warnings.clear();
      save_now();
      notify("Saved without the skipped settings.");
    }
    end_banner();
  }
}

// -----------------------------------------------------------------------------
void App::frame() {
  poll();

  const ImGuiViewport* vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(vp->WorkPos);
  ImGui::SetNextWindowSize(vp->WorkSize);
  ImGui::Begin("##root", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                   ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollbar);

  sidebar();
  ImGui::SameLine(0, 0);

  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(ui::px(32), ui::px(26)));
  ImGui::BeginChild("content", ImVec2(0, 0), ImGuiChildFlags_AlwaysUseWindowPadding);
  banners();
  switch (page) {
    case PAGE_BUTTONS: page_buttons(*this); break;
    case PAGE_STICKS: page_sticks(*this); break;
    case PAGE_PADDLES: page_paddles(*this); break;
    case PAGE_BINDINGS: page_bindings(*this); break;
    case PAGE_SETTINGS: page_settings(*this); break;
    case PAGE_LOG: page_log(*this); break;
    default: page = PAGE_BUTTONS; break;
  }
  ImGui::EndChild();
  ImGui::PopStyleVar();

  // Toast
  if (!toast.empty() && ImGui::GetTime() < toast_until) {
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImGui::PushFont(ui::fonts.body);
    const float maxw = ui::px(460);
    const ImVec2 ts = ImGui::CalcTextSize(toast.c_str(), nullptr, false, maxw);
    const ImVec2 pad(ui::px(16), ui::px(12));
    const ImVec2 br(vp->WorkPos.x + vp->WorkSize.x - ui::px(24), vp->WorkPos.y + vp->WorkSize.y - ui::px(24));
    const ImVec2 tl(br.x - ts.x - pad.x * 2, br.y - ts.y - pad.y * 2);
    dl->AddRectFilled(tl, br, IM_COL32(0x2d, 0x32, 0x39, 245), ui::px(10));
    dl->AddRect(tl, br, ui::col::border_hi, ui::px(10));
    dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(tl.x + pad.x, tl.y + pad.y), ui::col::text,
                toast.c_str(), nullptr, maxw);
    ImGui::PopFont();
  }

  ImGui::End();
}

// -----------------------------------------------------------------------------
//  Start with Windows
// -----------------------------------------------------------------------------
namespace {
const wchar_t* RUN_KEY = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
const wchar_t* RUN_VALUE = L"kbm2pad";
}  // namespace

bool autostart_enabled() {
  HKEY k;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, KEY_QUERY_VALUE, &k) != ERROR_SUCCESS) return false;
  const bool on = RegQueryValueExW(k, RUN_VALUE, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
  RegCloseKey(k);
  return on;
}

bool set_autostart(bool on) {
  HKEY k;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, KEY_SET_VALUE, &k) != ERROR_SUCCESS) return false;
  LONG r;
  if (on) {
    wchar_t exe[MAX_PATH * 2];
    GetModuleFileNameW(nullptr, exe, (DWORD)(sizeof(exe) / sizeof(exe[0])));
    const std::wstring cmd = L"\"" + std::wstring(exe) + L"\" --minimized";
    r = RegSetValueExW(k, RUN_VALUE, 0, REG_SZ, (const BYTE*)cmd.c_str(), (DWORD)((cmd.size() + 1) * sizeof(wchar_t)));
  } else {
    r = RegDeleteValueW(k, RUN_VALUE);
  }
  RegCloseKey(k);
  return r == ERROR_SUCCESS;
}

}  // namespace gui
