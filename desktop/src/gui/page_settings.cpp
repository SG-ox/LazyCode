// Profiles & settings, and the log.
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>

#include <string>

#include "app.h"
#include "bindings.h"
#include "names.h"
#include "theme.h"
#include "widgets.h"

namespace fs = std::filesystem;

namespace gui {
namespace {

std::string unique_name(const std::string& base) {
  std::string name = paths::safe_profile_name(base);
  std::error_code ec;
  if (!fs::exists(paths::profile_file(name), ec)) return name;
  for (int i = 2; i < 1000; i++) {
    const std::string n = name + " (" + std::to_string(i) + ")";
    if (!fs::exists(paths::profile_file(n), ec)) return n;
  }
  return name + " (new)";
}

std::wstring widen(const std::string& s) {
  if (s.empty()) return {};
  int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
  std::wstring w((size_t)n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), w.data(), n);
  return w;
}

bool file_dialog(HWND owner, bool save, const std::string& default_name, fs::path& out) {
  wchar_t buf[MAX_PATH * 2] = L"";
  const std::wstring def = widen(default_name);
  def.copy(buf, MAX_PATH);  // buf is zeroed, so it stays terminated
  OPENFILENAMEW ofn{};
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = owner;
  ofn.lpstrFilter = L"kbm2pad profile (*.json)\0*.json\0All files\0*.*\0";
  ofn.lpstrFile = buf;
  ofn.nMaxFile = MAX_PATH * 2;
  ofn.lpstrDefExt = L"json";
  ofn.Flags = OFN_NOCHANGEDIR | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
  const BOOL ok = save ? GetSaveFileNameW(&ofn) : GetOpenFileNameW(&ofn);
  if (!ok) return false;
  out = fs::path(buf);
  return true;
}

// Small modal asking for a profile name. Returns true on OK.
bool name_modal(const char* id, const char* prompt, char* buf, size_t size, const char* ok_label) {
  bool ok = false;
  ImGui::SetNextWindowSize(ImVec2(ui::px(420), 0));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(ui::px(20), ui::px(18)));
  if (ImGui::BeginPopupModal(id, nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoTitleBar)) {
    ImGui::PushFont(ui::fonts.heading);
    ImGui::TextUnformatted(prompt);
    ImGui::PopFont();
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-FLT_MIN);
    const bool enter = ImGui::InputText("##name", buf, size, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::Dummy(ImVec2(0, ui::px(4)));
    if ((ui::accent_button(ok_label) || enter) && buf[0]) {
      ok = true;
      ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ui::ghost_button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }
  ImGui::PopStyleVar();
  return ok;
}

bool confirm_modal(const char* id, const char* text, const char* ok_label) {
  bool ok = false;
  ImGui::SetNextWindowSize(ImVec2(ui::px(420), 0));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(ui::px(20), ui::px(18)));
  if (ImGui::BeginPopupModal(id, nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoTitleBar)) {
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(0, ui::px(6)));
    if (ui::danger_button(ok_label)) {
      ok = true;
      ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ui::ghost_button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }
  ImGui::PopStyleVar();
  return ok;
}

void profiles_card(App& app) {
  static char name[96] = "";
  std::string err;
  ui::begin_card("profiles", "Profiles", "One profile per game. The active one is used right away and saved automatically.");

  app.refresh_profiles();
  const float list_h = ui::px(34) * (float)(app.profiles.size() < 6 ? app.profiles.size() : 6) + ui::px(8);
  ImGui::BeginChild("plist", ImVec2(0, list_h), ImGuiChildFlags_None);
  for (const auto& n : app.profiles) {
    const bool sel = n == app.settings.active_profile;
    ImGui::PushFont(sel ? ui::fonts.semibold : ui::fonts.body);
    if (ImGui::Selectable(n.c_str(), sel, 0, ImVec2(0, ui::px(30))) && !sel) app.open_profile(n);
    ImGui::PopFont();
    if (sel) {
      const ImVec2 lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
      const ImVec2 ts = ImGui::CalcTextSize("active");
      ImGui::GetWindowDrawList()->AddText(ImVec2(hi.x - ts.x - ui::px(10), (lo.y + hi.y - ts.y) * 0.5f),
                                          ImGui::GetColorU32(ui::col::faint), "active");
    }
  }
  ImGui::EndChild();
  ImGui::Dummy(ImVec2(0, ui::px(4)));

  if (ui::ghost_button("New")) { snprintf(name, sizeof(name), "%s", unique_name("New profile").c_str()); ImGui::OpenPopup("New profile"); }
  ui::same_line_if_fits("Duplicate");
  if (ui::ghost_button("Duplicate")) { snprintf(name, sizeof(name), "%s", unique_name(app.settings.active_profile + " copy").c_str()); ImGui::OpenPopup("Duplicate profile"); }
  ui::same_line_if_fits("Rename");
  if (ui::ghost_button("Rename")) { snprintf(name, sizeof(name), "%s", app.settings.active_profile.c_str()); ImGui::OpenPopup("Rename profile"); }
  ui::same_line_if_fits("Import...");
  if (ui::ghost_button("Import...")) {
    fs::path src;
    if (file_dialog(app.hwnd, false, "", src)) {
      ProfileDoc d;
      std::vector<std::string> warnings;
      if (load_profile_file(src, d, warnings, err)) {
        const std::string n = unique_name(src.stem().u8string());
        if (save_profile_file(paths::profile_file(n), d, err)) {
          app.open_profile(n);
          app.notify("Imported as '" + n + "'.");
        } else {
          app.notify("Import failed: " + err, 6);
        }
      } else {
        app.notify("That file is not a usable profile: " + err, 8);
      }
    }
  }
  ui::same_line_if_fits("Export...");
  if (ui::ghost_button("Export...")) {
    fs::path dst;
    if (file_dialog(app.hwnd, true, app.settings.active_profile + ".json", dst)) {
      if (save_profile_file(dst, app.doc, err)) app.notify("Exported to " + dst.u8string());
      else app.notify("Export failed: " + err, 6);
    }
  }
  ui::same_line_if_fits("Reset...");
  if (ui::ghost_button("Reset...")) ImGui::OpenPopup("Reset profile");
  ui::same_line_if_fits("Delete...");
  ImGui::BeginDisabled(app.profiles.size() <= 1);
  if (ui::danger_button("Delete...")) ImGui::OpenPopup("Delete profile");
  ImGui::EndDisabled();

  if (name_modal("New profile", "Name of the new profile", name, sizeof(name), "Create")) {
    const std::string n = unique_name(name);
    ProfileDoc d = default_profile_doc();
    d.name = n;
    if (save_profile_file(paths::profile_file(n), d, err)) app.open_profile(n);
    else app.notify("Could not create it: " + err, 6);
  }
  if (name_modal("Duplicate profile", "Name of the copy", name, sizeof(name), "Duplicate")) {
    const std::string n = unique_name(name);
    if (save_profile_file(paths::profile_file(n), app.doc, err)) app.open_profile(n);
    else app.notify("Could not copy it: " + err, 6);
  }
  if (name_modal("Rename profile", "New name", name, sizeof(name), "Rename")) {
    const std::string n = paths::safe_profile_name(name);
    if (n != app.settings.active_profile) {
      const std::string target = unique_name(n);
      if (app.dirty) app.save_now();
      if (MoveFileW(paths::profile_file(app.settings.active_profile).c_str(), paths::profile_file(target).c_str())) {
        app.settings.active_profile = target;
        app.doc_path = paths::profile_file(target);
        app.doc.name = target;
        app.settings_changed();
        app.refresh_profiles();
        app.notify("Renamed to '" + target + "'.");
      } else {
        app.notify("Could not rename the file.", 6);
      }
    }
  }
  if (confirm_modal("Reset profile", "Put every binding and setting of this profile back to the defaults?", "Reset")) {
    const std::string keep = app.doc.name;
    app.doc = default_profile_doc();
    app.doc.name = keep;
    app.changed();
    app.notify("Profile reset to the defaults.");
  }
  if (confirm_modal("Delete profile", "Delete this profile? Its file goes to the Recycle Bin.", "Delete")) {
    app.dirty = false;
    // SHFileOperation wants a double-NUL terminated list.
    std::wstring from = app.doc_path.wstring();
    from.push_back(L'\0');
    SHFILEOPSTRUCTW op{};
    op.hwnd = app.hwnd;
    op.wFunc = FO_DELETE;
    op.pFrom = from.c_str();
    op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
    if (SHFileOperationW(&op) != 0) app.notify("Could not delete the file.", 5);
    app.refresh_profiles();
    if (!app.profiles.empty()) app.open_profile(app.profiles.front());
  }
  ui::end_card();
}

void capture_card(App& app) {
  AppSettings& s = app.settings;
  bool ch = false;
  ui::begin_card("capture", "Capture", "While capturing, your keyboard and mouse drive the controller and are hidden from Windows.");

  ui::row_label("Capture key", "Turns capture on and off. It is never sent to the game.");
  if (app.learning("capture_key")) {
    app.learn_box("capture_key", ImGui::GetContentRegionAvail().x, "Press a key");
  } else {
    const char* k = names::key_name(s.capture_toggle_key);
    ui::chip("ck", k ? k : "?", false);
    ImGui::SameLine();
    if (ui::ghost_button("Change")) {
      app.start_learn("capture_key", [&app](const cfg::Input& in) {
        if (in.source != cfg::Source::Key) {
          app.notify("Please choose a keyboard key for capture.");
          return;
        }
        app.settings.capture_toggle_key = in.code;
        app.settings_changed();
        const std::string also = also_bound(app.doc.p, in, 1, cfg::Target::None);
        if (!also.empty()) app.notify("That key is also bound to " + also + "; it will only toggle capture now.", 6);
      });
    }
  }
  ch |= ui::toggle_row("Start capturing", "Turn capture on as soon as kbm2pad starts. Off is safer.", &s.start_capturing);
  ch |= ui::toggle_row("Hide input from Windows", "On: games and Windows do not see your keyboard and mouse while capturing.\n"
                       "Off: they see both, handy for testing.", &s.block_input);
  int rate = s.tick_hz >= 1000 ? 2 : (s.tick_hz >= 500 ? 1 : 0);
  if (ui::segmented_row("Update rate", "How often the controller is updated. 1000 Hz is the smoothest; lower uses less CPU.",
                        &rate, {"250 Hz", "500 Hz", "1000 Hz"})) {
    s.tick_hz = rate == 2 ? 1000 : (rate == 1 ? 500 : 250);
    ch = true;
  }
  if (ch) app.settings_changed();
  ui::end_card();
}

void controller_card(App& app) {
  ui::begin_card("pad", "Virtual controller", nullptr);
  int type = 0;
  ui::segmented_row("Type", "What the game sees. PlayStation (DualShock 4) mode is planned for the next update.", &type,
                    {"Xbox 360", "DualShock 4 (soon)"});
  if (app.live.pad_connected) {
    char buf[64];
    snprintf(buf, sizeof(buf), "Connected%s", app.live.player >= 0 ? "" : ", waiting for a player slot");
    ui::status_dot(ui::col::ok, buf);
    if (app.live.player >= 0) {
      ImGui::SameLine();
      ui::faint("Player %d", app.live.player + 1);
    }
  } else {
    ui::status_dot(ui::col::danger, "Not connected");
    const std::string e = engine::pad_error();
    if (!e.empty()) ui::muted("%s", e.c_str());
    if (ui::accent_button("Get the ViGEmBus driver"))
      ShellExecuteW(nullptr, L"open", L"https://github.com/nefarius/ViGEmBus/releases", nullptr, nullptr, SW_SHOWNORMAL);
    ImGui::SameLine();
    if (ui::ghost_button("Try again")) {
      if (engine::connect_pad()) app.notify("Controller connected.");
      else app.notify("Still not available. Install ViGEmBus, then try again.", 5);
    }
  }
  ui::end_card();
}

void app_card(App& app) {
  ui::begin_card("app", "App", nullptr);
  bool autostart = autostart_enabled();
  if (ui::toggle_row("Start with Windows", "Starts kbm2pad minimised when you sign in.", &autostart)) {
    if (!set_autostart(autostart)) app.notify("Could not change the Windows startup entry.");
  }
  ui::row_label("Files", "settings.json and the profiles folder.");
  if (ui::ghost_button("Open folder")) {
    ShellExecuteW(nullptr, L"explore", paths::data_dir().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
  }
  ImGui::SameLine();
  if (ui::ghost_button("Edit profile file")) {
    if (app.dirty) app.save_now();
    ShellExecuteW(nullptr, L"open", L"notepad.exe", app.doc_path.c_str(), nullptr, SW_SHOWNORMAL);
  }
  ui::faint("%s", paths::data_dir().u8string().c_str());
  ui::end_card();
}

}  // namespace

void page_settings(App& app) {
  page_header("Profiles & settings", nullptr);
  if (ImGui::BeginTable("cols", 2, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_PadOuterX)) {
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    profiles_card(app);
    ImGui::Dummy(ImVec2(0, ui::px(6)));
    app_card(app);
    ImGui::TableSetColumnIndex(1);
    capture_card(app);
    ImGui::Dummy(ImVec2(0, ui::px(6)));
    controller_card(app);
    ImGui::EndTable();
  }
}

void page_log(App& app) {
  (void)app;
  static uint32_t seen = 0;
  static std::vector<std::string> lines;
  if (engine::log_version() != seen) {
    seen = engine::log_version();
    lines = engine::log_lines();
  }
  page_header("Log", "What kbm2pad has been doing. Useful if something does not work.");
  if (ui::ghost_button("Copy all")) {
    std::string all;
    for (const auto& l : lines) all += l + "\n";
    ImGui::SetClipboardText(all.c_str());
  }
  ImGui::Dummy(ImVec2(0, ui::px(4)));
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::v4(ui::col::card));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(ui::px(14), ui::px(12)));
  ImGui::BeginChild("logtext", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding);
  for (const auto& l : lines) ImGui::TextUnformatted(l.c_str());
  if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4) ImGui::SetScrollHereY(1.0f);
  ImGui::EndChild();
  ImGui::PopStyleVar();
  ImGui::PopStyleColor();
}

}  // namespace gui
