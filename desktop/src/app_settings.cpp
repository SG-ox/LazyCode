#include "app_settings.h"

#include <windows.h>
#include <shlobj.h>

#include <string.h>
#include <algorithm>
#include <nlohmann/json.hpp>

#include "names.h"
#include "profile_io.h"

using json = nlohmann::ordered_json;
namespace fs = std::filesystem;

namespace paths {

namespace {
fs::path exe_dir() {
  wchar_t buf[MAX_PATH * 2];
  const DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof(buf) / sizeof(buf[0])));
  if (n == 0 || n >= sizeof(buf) / sizeof(buf[0])) return fs::current_path();
  return fs::path(buf).parent_path();
}

bool writable(const fs::path& dir) {
  const fs::path probe = dir / L".kbm2pad_write_test";
  HANDLE h = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                         FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
  if (h == INVALID_HANDLE_VALUE) return false;
  CloseHandle(h);
  return true;
}
}  // namespace

fs::path data_dir() {
  static const fs::path dir = [] {
    const fs::path exe = exe_dir();
    if (writable(exe)) return exe;
    wchar_t* appdata = nullptr;
    fs::path d = exe;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &appdata))) {
      d = fs::path(appdata) / L"kbm2pad";
      CoTaskMemFree(appdata);
    }
    std::error_code ec;
    fs::create_directories(d, ec);
    return d;
  }();
  return dir;
}

fs::path settings_file() { return data_dir() / L"settings.json"; }
fs::path profiles_dir() { return data_dir() / L"profiles"; }

std::string safe_profile_name(const std::string& name) {
  std::string out;
  for (char c : name) {
    if ((unsigned char)c < 32 || strchr("<>:\"/\\|?*", c)) continue;
    out += c;
  }
  while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
  while (!out.empty() && out.front() == ' ') out.erase(0, 1);
  return out.empty() ? "Profile" : out;
}

fs::path profile_file(const std::string& name) {
  return profiles_dir() / fs::u8path(safe_profile_name(name) + ".json");
}

std::vector<std::string> list_profiles() {
  std::vector<std::string> out;
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(profiles_dir(), ec)) {
    if (!e.is_regular_file(ec) || e.path().extension() != L".json") continue;
    out.push_back(e.path().stem().u8string());
  }
  std::sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) {
    return _stricmp(a.c_str(), b.c_str()) < 0;
  });
  return out;
}

}  // namespace paths

// -----------------------------------------------------------------------------
bool load_settings(AppSettings& s, std::vector<std::string>& warnings, std::string& error) {
  std::string text;
  if (!read_text_file(paths::settings_file(), text, error)) return false;
  json j;
  try {
    j = json::parse(text, nullptr, true, true);
  } catch (const json::parse_error& e) {
    error = std::string("settings.json: ") + e.what();
    return false;
  }
  if (!j.is_object()) { error = "settings.json must contain one JSON object"; return false; }

  AppSettings out;
  for (auto it = j.begin(); it != j.end(); ++it) {
    const std::string& k = it.key();
    const json& v = it.value();
    auto bad = [&](const char* what) { warnings.push_back("settings." + k + ": " + what); };
    if (k == "active_profile") {
      if (v.is_string()) out.active_profile = v.get<std::string>(); else bad("should be text");
    } else if (k == "capture_toggle_key") {
      uint8_t u = 0;
      if (v.is_string() && names::parse_key(v.get<std::string>(), u)) out.capture_toggle_key = u;
      else bad("unknown key name, kept F12");
    } else if (k == "start_capturing") {
      if (v.is_boolean()) out.start_capturing = v.get<bool>(); else bad("should be true or false");
    } else if (k == "block_input") {
      if (v.is_boolean()) out.block_input = v.get<bool>(); else bad("should be true or false");
    } else if (k == "tick_hz") {
      if (v.is_number()) out.tick_hz = (uint32_t)std::clamp(v.get<double>(), 125.0, 2000.0);
      else bad("should be a number");
    } else if (k == "window_width" || k == "window_height") {
      if (v.is_number_integer()) (k == "window_width" ? out.window_w : out.window_h) = std::clamp(v.get<int>(), 600, 8000);
    } else if (k == "show_status_line") {
      // older versions (console app); ignored
    } else {
      bad("unknown setting, ignored");
    }
  }
  s = out;
  return true;
}

bool save_settings(const AppSettings& s, std::string& error) {
  json j;
  j["active_profile"] = s.active_profile;
  const char* key = names::key_name(s.capture_toggle_key);
  j["capture_toggle_key"] = key ? key : "F12";
  j["start_capturing"] = s.start_capturing;
  j["block_input"] = s.block_input;
  j["tick_hz"] = s.tick_hz;
  j["window_width"] = s.window_w;
  j["window_height"] = s.window_h;
  return write_text_file(paths::settings_file(), j.dump(2) + "\n", error);
}
