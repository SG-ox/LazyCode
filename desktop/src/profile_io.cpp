#include "profile_io.h"

#include <windows.h>

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

#include "names.h"

using json = nlohmann::ordered_json;
namespace fs = std::filesystem;

namespace {

constexpr int FORMAT_VERSION = 1;

// ---------------------------------------------------------------------------
//  Reading helpers: every value is optional, wrong types and out-of-range
//  numbers become warnings, never errors.
// ---------------------------------------------------------------------------
struct Reader {
  std::vector<std::string>& warnings;

  void warn(const std::string& where, const std::string& what) {
    warnings.push_back(where + ": " + what);
  }

  const json* field(const json& obj, const char* key) {
    auto it = obj.find(key);
    return it == obj.end() ? nullptr : &*it;
  }

  template <typename T>
  void number(const json& obj, const std::string& path, const char* key, T& v, double lo, double hi) {
    const json* j = field(obj, key);
    if (!j) return;
    if (!j->is_number()) { warn(path + "." + key, "should be a number, kept " + std::to_string(v)); return; }
    double d = j->get<double>();
    if (d < lo || d > hi) {
      const double c = d < lo ? lo : hi;
      std::ostringstream m;
      m << d << " is outside " << lo << " .. " << hi << ", using " << c;
      warn(path + "." + key, m.str());
      d = c;
    }
    v = (T)d;
  }

  void boolean(const json& obj, const std::string& path, const char* key, bool& v) {
    const json* j = field(obj, key);
    if (!j) return;
    if (!j->is_boolean()) { warn(path + "." + key, "should be true or false"); return; }
    v = j->get<bool>();
  }

  template <typename E>
  void choice(const json& obj, const std::string& path, const char* key, E& v,
              bool (*parse)(const std::string&, E&), const char* options) {
    const json* j = field(obj, key);
    if (!j) return;
    if (!j->is_string() || !parse(j->get<std::string>(), v))
      warn(path + "." + key, std::string("should be one of: ") + options);
  }

  const json* object(const json& obj, const char* key) {
    const json* j = field(obj, key);
    if (j && !j->is_object()) { warn(key, "should be an object { ... }"); return nullptr; }
    return j;
  }

  void unknown_keys(const json& obj, const std::string& path, std::initializer_list<const char*> known) {
    for (auto it = obj.begin(); it != obj.end(); ++it) {
      bool ok = false;
      for (const char* k : known) ok = ok || it.key() == k;
      if (!ok) warn(path.empty() ? it.key() : path + "." + it.key(), "unknown setting, ignored");
    }
  }

  // "target": "A"  or  "targets": ["A", "B"]
  bool targets(const json& obj, const std::string& path, cfg::Binding& b) {
    std::vector<std::string> ids;
    if (const json* t = field(obj, "target")) {
      if (t->is_string()) ids.push_back(t->get<std::string>());
    }
    if (const json* t = field(obj, "targets")) {
      if (t->is_array())
        for (const auto& e : *t)
          if (e.is_string()) ids.push_back(e.get<std::string>());
    }
    if (ids.empty()) warn(path, "missing \"target\"");
    for (const auto& id : ids) {
      cfg::Target target = cfg::Target::None;
      if (!names::parse_target(id, target)) { warn(path, "unknown target '" + id + "'"); continue; }
      if (!b.add_target(target) && target != cfg::Target::None)
        warn(path, "more than 4 targets, '" + id + "' ignored");
    }
    return b.target_count > 0;
  }
};

// Floats are stored as float; print them short ("0.2", not "0.200000003").
double tidy(float v) {
  char buf[32];
  snprintf(buf, sizeof(buf), "%.6g", (double)v);
  return atof(buf);
}

json binding_json(const cfg::Binding& b, bool with_input_first) {
  json j;
  if (with_input_first) j["input"] = names::input_name(b.input);
  if (b.target_count == 1) {
    j["target"] = names::target_id(b.targets[0]);
  } else {
    json arr = json::array();
    for (uint8_t i = 0; i < b.target_count; i++) arr.push_back(names::target_id(b.targets[i]));
    j["targets"] = arr;
  }
  if (b.mode != cfg::MacroMode::Together) j["mode"] = names::mode_id(b.mode);
  if (b.layer != 1) j["layer"] = b.layer;
  if (b.mode == cfg::MacroMode::Sequence && b.gap_ms) j["gap_ms"] = b.gap_ms;
  return j;
}

// One flat object per line: {"input": "W", "target": "LsUp"}
std::string inline_dump(const json& j) {
  std::string s = "{";
  bool first = true;
  for (auto it = j.begin(); it != j.end(); ++it) {
    if (!first) s += ", ";
    first = false;
    s += json(it.key()).dump() + ": " + it.value().dump();
  }
  return s + "}";
}

std::string indent(const std::string& text, const std::string& pad) {
  std::string out;
  for (char c : text) {
    out += c;
    if (c == '\n') out += pad;
  }
  return out;
}

}  // namespace

// -----------------------------------------------------------------------------
ProfileDoc default_profile_doc() {
  ProfileDoc d;
  d.name = "Default";
  d.p = cfg::default_profile();
  return d;
}

// -----------------------------------------------------------------------------
bool profile_from_json(const std::string& text, ProfileDoc& out,
                       std::vector<std::string>& warnings, std::string& error) {
  json root;
  try {
    root = json::parse(text, nullptr, true, /*ignore_comments=*/true);
  } catch (const json::parse_error& e) {
    // what(): "[json.exception.parse_error.101] parse error at line 3, column 38: ..."
    const std::string what = e.what();
    const size_t p = what.find("] ");
    error = "JSON " + (p == std::string::npos ? what : what.substr(p + 2));
    return false;
  }
  if (!root.is_object()) {
    error = "the file must contain one JSON object { ... }";
    return false;
  }

  Reader r{warnings};
  ProfileDoc d;
  d.name = out.name;
  cfg::Profile& p = d.p;  // starts from the defaults of every setting...
  p.binding_count = 0;    // ...but with no bindings: the file lists them all

  r.unknown_keys(root, "", {"kbm2pad_profile", "left_stick", "right_stick", "triggers", "wheel",
                            "macros", "turbo_hz", "behaviour", "bindings", "paddles"});

  if (const json* ver = r.field(root, "kbm2pad_profile")) {
    if (ver->is_number_integer() && ver->get<int>() > FORMAT_VERSION)
      r.warn("kbm2pad_profile", "file is from a newer kbm2pad; unknown settings are ignored");
  }

  if (const json* ls = r.object(root, "left_stick")) {
    r.unknown_keys(*ls, "left_stick", {"socd", "circular_diagonals", "full_tilt", "walk_scale"});
    r.choice(*ls, "left_stick", "socd", p.socd, names::parse_socd, "neutral, last_input_wins");
    r.boolean(*ls, "left_stick", "circular_diagonals", p.circular_diagonals);
    r.number(*ls, "left_stick", "full_tilt", p.ls_full_tilt, 0.0, 1.0);
    r.number(*ls, "left_stick", "walk_scale", p.walk_scale, 0.0, 1.0);
  }

  if (const json* rs = r.object(root, "right_stick")) {
    cfg::StickTuning& t = p.aim;
    r.unknown_keys(*rs, "right_stick",
                   {"sensitivity", "full_scale_cps", "y_ratio", "invert_y", "anti_deadzone",
                    "deadzone_shape", "max_deflection", "curve", "average_ms", "smoothing_ms",
                    "stop_timeout_ms", "stop_timeout_reports", "stop_decay_ms", "slow_hold_ms",
                    "zero_snap_moving", "zero_snap_stopping", "key_deflection",
                    "sensitivity_step", "sensitivity_min", "sensitivity_max"});
    const std::string s = "right_stick";
    r.number(*rs, s, "sensitivity_min", p.sens_min, 0.01, 100.0);
    r.number(*rs, s, "sensitivity_max", p.sens_max, 0.01, 100.0);
    if (p.sens_max < p.sens_min) p.sens_max = p.sens_min;
    r.number(*rs, s, "sensitivity", t.sensitivity, p.sens_min, p.sens_max);
    r.number(*rs, s, "sensitivity_step", p.sens_step, 1.0, 2.0);
    r.number(*rs, s, "full_scale_cps", t.full_scale_cps, 50.0, 200000.0);
    r.number(*rs, s, "y_ratio", t.y_ratio, 0.05, 20.0);
    r.boolean(*rs, s, "invert_y", t.invert_y);
    r.number(*rs, s, "anti_deadzone", t.anti_deadzone, 0.0, 0.95);
    r.choice(*rs, s, "deadzone_shape", t.deadzone_shape, names::parse_shape, "radial, axial");
    r.number(*rs, s, "max_deflection", t.max_deflection, 0.05, 1.0);
    r.number(*rs, s, "curve", t.curve_exponent, 0.2, 5.0);
    r.number(*rs, s, "average_ms", t.average_ms, 0.0, 60.0);
    r.number(*rs, s, "smoothing_ms", t.smoothing_ms, 0.0, 100.0);
    r.number(*rs, s, "stop_timeout_ms", t.stop_timeout_ms, 0.0, 200.0);
    r.number(*rs, s, "stop_timeout_reports", t.stop_timeout_reports, 1.0, 20.0);
    r.number(*rs, s, "stop_decay_ms", t.stop_decay_ms, 0.0, 200.0);
    r.number(*rs, s, "slow_hold_ms", t.slow_hold_ms, 0.0, 200.0);
    r.number(*rs, s, "zero_snap_moving", t.zero_snap_moving, 0.0, 0.5);
    r.number(*rs, s, "zero_snap_stopping", t.zero_snap_stopping, 0.0, 0.5);
    r.number(*rs, s, "key_deflection", p.rs_key_deflection, 0.0, 1.0);
  }

  if (const json* tr = r.object(root, "triggers")) {
    r.unknown_keys(*tr, "triggers", {"pressed_value"});
    r.number(*tr, "triggers", "pressed_value", p.trigger_value, 1.0, 255.0);
  }

  if (const json* wh = r.object(root, "wheel")) {
    r.unknown_keys(*wh, "wheel", {"press_ms", "release_ms", "max_queued"});
    r.number(*wh, "wheel", "press_ms", p.wheel_press_ms, 5.0, 1000.0);
    r.number(*wh, "wheel", "release_ms", p.wheel_release_ms, 0.0, 1000.0);
    r.number(*wh, "wheel", "max_queued", p.wheel_max_queued, 1.0, 50.0);
  }

  if (const json* mc = r.object(root, "macros")) {
    r.unknown_keys(*mc, "macros", {"press_ms", "gap_ms"});
    r.number(*mc, "macros", "press_ms", p.macro_press_ms, 5.0, 2000.0);
    r.number(*mc, "macros", "gap_ms", p.macro_gap_ms, 0.0, 2000.0);
  }

  r.number(root, "", "turbo_hz", p.turbo_hz, 1.0, 50.0);

  if (const json* bh = r.object(root, "behaviour")) {
    for (auto it = bh->begin(); it != bh->end(); ++it) {
      cfg::Target t = cfg::Target::None;
      cfg::Behaviour b = cfg::Behaviour::Normal;
      if (!names::parse_target(it.key(), t)) { r.warn("behaviour", "unknown target '" + it.key() + "'"); continue; }
      if (!it.value().is_string() || !names::parse_behaviour(it.value().get<std::string>(), b)) {
        r.warn("behaviour." + it.key(), "should be normal, toggle or turbo");
        continue;
      }
      p.behaviour[static_cast<uint8_t>(t)] = b;
    }
  }

  auto read_binding = [&](const json& e, const std::string& path, uint8_t paddle) {
    if (!e.is_object()) { r.warn(path, "should be an object { ... }"); return; }
    r.unknown_keys(e, path, {"input", "target", "targets", "mode", "layer", "gap_ms", "paddle", "name"});
    if (paddle) {
      if (const json* n = r.field(e, "name"))
        if (n->is_string()) d.paddle_names[paddle - 1] = n->get<std::string>();
    }
    const json* in = r.field(e, "input");
    const bool no_input = !in || !in->is_string() || in->get<std::string>().empty();
    cfg::Binding b;
    if (no_input) {
      if (!paddle) { r.warn(path, "missing \"input\""); return; }
      // A paddle without a key yet may still have its buttons chosen.
      if (!e.contains("target") && !e.contains("targets")) return;
    } else if (!names::parse_input(in->get<std::string>(), b.input)) {
      r.warn(path, "unknown key or mouse input '" + in->get<std::string>() + "'");
      return;
    }
    if (!r.targets(e, path, b)) return;  // already reported
    r.choice(e, path, "mode", b.mode, names::parse_mode, "together, sequence");
    r.number(e, path, "layer", b.layer, 1.0, 3.0);
    r.number(e, path, "gap_ms", b.gap_ms, 0.0, 2000.0);
    b.paddle = paddle;
    if (p.binding_count >= cfg::MAX_BINDINGS) {
      r.warn(path, "too many bindings (max " + std::to_string(cfg::MAX_BINDINGS) + ")");
      return;
    }
    p.bindings[p.binding_count++] = b;
  };

  if (const json* bl = r.field(root, "bindings")) {
    if (!bl->is_array()) r.warn("bindings", "should be a list [ ... ]");
    else
      for (size_t i = 0; i < bl->size(); i++)
        read_binding((*bl)[i], "bindings[" + std::to_string(i + 1) + "]", 0);
  }

  if (const json* pl = r.field(root, "paddles")) {
    if (!pl->is_array()) r.warn("paddles", "should be a list [ ... ]");
    else
      for (size_t i = 0; i < pl->size(); i++) {
        const json& e = (*pl)[i];
        const std::string path = "paddles[" + std::to_string(i + 1) + "]";
        uint8_t n = (uint8_t)(i + 1);
        if (e.is_object()) r.number(e, path, "paddle", n, 1.0, cfg::PADDLE_COUNT);
        if (i >= cfg::PADDLE_COUNT && !(e.is_object() && e.contains("paddle"))) {
          r.warn(path, "only 4 paddles (P1 .. P4)");
          continue;
        }
        read_binding(e, path, n);
      }
  }

  out = d;
  return true;
}

// -----------------------------------------------------------------------------
std::string profile_to_json(const ProfileDoc& d) {
  const cfg::Profile& p = d.p;
  const cfg::StickTuning& t = p.aim;

  json ls;
  ls["socd"] = names::socd_id(p.socd);
  ls["circular_diagonals"] = p.circular_diagonals;
  ls["full_tilt"] = tidy(p.ls_full_tilt);
  ls["walk_scale"] = tidy(p.walk_scale);

  json rs;
  rs["sensitivity"] = tidy(t.sensitivity);
  rs["full_scale_cps"] = tidy(t.full_scale_cps);
  rs["y_ratio"] = tidy(t.y_ratio);
  rs["invert_y"] = t.invert_y;
  rs["anti_deadzone"] = tidy(t.anti_deadzone);
  rs["deadzone_shape"] = names::shape_id(t.deadzone_shape);
  rs["max_deflection"] = tidy(t.max_deflection);
  rs["curve"] = tidy(t.curve_exponent);
  rs["average_ms"] = tidy(t.average_ms);
  rs["smoothing_ms"] = tidy(t.smoothing_ms);
  rs["stop_timeout_ms"] = tidy(t.stop_timeout_ms);
  rs["stop_timeout_reports"] = tidy(t.stop_timeout_reports);
  rs["stop_decay_ms"] = tidy(t.stop_decay_ms);
  rs["slow_hold_ms"] = tidy(t.slow_hold_ms);
  rs["zero_snap_moving"] = tidy(t.zero_snap_moving);
  rs["zero_snap_stopping"] = tidy(t.zero_snap_stopping);
  rs["key_deflection"] = tidy(p.rs_key_deflection);
  rs["sensitivity_step"] = tidy(p.sens_step);
  rs["sensitivity_min"] = tidy(p.sens_min);
  rs["sensitivity_max"] = tidy(p.sens_max);

  json behaviour = json::object();
  for (uint8_t i = 0; i < cfg::TARGET_COUNT; i++)
    if (p.behaviour[i] != cfg::Behaviour::Normal)
      behaviour[names::target_id(static_cast<cfg::Target>(i))] = names::behaviour_id(p.behaviour[i]);

  std::vector<std::string> bindings, paddles;
  for (uint8_t i = 0; i < p.binding_count; i++)
    if (!p.bindings[i].paddle) bindings.push_back(inline_dump(binding_json(p.bindings[i], true)));
  for (uint8_t n = 1; n <= cfg::PADDLE_COUNT; n++) {
    json j;
    j["paddle"] = n;
    j["name"] = d.paddle_names[n - 1];
    j["input"] = "";
    for (uint8_t i = 0; i < p.binding_count; i++) {
      if (p.bindings[i].paddle != n) continue;
      j["input"] = names::input_name(p.bindings[i].input);
      const json body = binding_json(p.bindings[i], false);
      for (auto it = body.begin(); it != body.end(); ++it) j[it.key()] = it.value();
      break;
    }
    paddles.push_back(inline_dump(j));
  }

  auto list = [](const std::vector<std::string>& items) {
    if (items.empty()) return std::string("[]");
    std::string s = "[\n";
    for (size_t i = 0; i < items.size(); i++) s += "    " + items[i] + (i + 1 < items.size() ? ",\n" : "\n");
    return s + "  ]";
  };
  auto obj = [](const json& j) { return indent(j.dump(2), "  "); };

  std::string s;
  s += "// kbm2pad profile. Save this file and the app reloads it at once.\n";
  s += "// Every key, mouse and controller name is listed in names.txt (same folder).\n";
  s += "{\n";
  s += "  \"kbm2pad_profile\": " + std::to_string(FORMAT_VERSION) + ",\n";
  s += "  \"left_stick\": " + obj(ls) + ",\n";
  s += "  \"right_stick\": " + obj(rs) + ",\n";
  s += "  \"triggers\": " + inline_dump(json{{"pressed_value", p.trigger_value}}) + ",\n";
  s += "  \"wheel\": " + inline_dump(json{{"press_ms", p.wheel_press_ms},
                                          {"release_ms", p.wheel_release_ms},
                                          {"max_queued", p.wheel_max_queued}}) + ",\n";
  s += "  \"macros\": " + inline_dump(json{{"press_ms", p.macro_press_ms},
                                           {"gap_ms", p.macro_gap_ms}}) + ",\n";
  s += "  \"turbo_hz\": " + json(tidy(p.turbo_hz)).dump() + ",\n";
  s += "  \"behaviour\": " + inline_dump(behaviour) + ",\n";
  s += "  \"bindings\": " + list(bindings) + ",\n";
  s += "  \"paddles\": " + list(paddles) + "\n";
  s += "}\n";
  return s;
}

// -----------------------------------------------------------------------------
bool read_text_file(const fs::path& file, std::string& text, std::string& error) {
  std::ifstream f(file, std::ios::binary);
  if (!f) { error = "cannot open " + file.u8string(); return false; }
  std::ostringstream ss;
  ss << f.rdbuf();
  text = ss.str();
  if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB &&
      (unsigned char)text[2] == 0xBF)
    text.erase(0, 3);  // Notepad's UTF-8 BOM
  return true;
}

bool write_text_file(const fs::path& file, const std::string& text, std::string& error) {
  const fs::path tmp = file.wstring() + L".tmp";
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    if (!f) { error = "cannot write " + tmp.u8string(); return false; }
    f << text;
    if (!f.flush()) { error = "write failed: " + tmp.u8string(); return false; }
  }
  if (!MoveFileExW(tmp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    error = "cannot replace " + file.u8string() + " (error " + std::to_string(GetLastError()) + ")";
    DeleteFileW(tmp.c_str());
    return false;
  }
  return true;
}

bool load_profile_file(const fs::path& file, ProfileDoc& out, std::vector<std::string>& warnings,
                       std::string& error) {
  std::string text;
  if (!read_text_file(file, text, error)) return false;
  ProfileDoc d;
  d.name = file.stem().u8string();
  if (!profile_from_json(text, d, warnings, error)) return false;
  out = d;
  return true;
}

bool save_profile_file(const fs::path& file, const ProfileDoc& d, std::string& error) {
  return write_text_file(file, profile_to_json(d), error);
}

// -----------------------------------------------------------------------------
std::string names_reference() {
  std::string s;
  s += "kbm2pad names reference (generated by the app, do not edit)\n";
  s += "===========================================================\n\n";
  s += "CONTROLLER TARGETS (\"target\" / \"targets\" in a binding, keys of \"behaviour\")\n";
  for (uint8_t i = 1; i < cfg::TARGET_COUNT; i++) {
    const auto t = static_cast<cfg::Target>(i);
    char line[96];
    snprintf(line, sizeof(line), "  %-16s %s\n", names::target_id(t), names::target_label(t));
    s += line;
  }
  s += "\nMOUSE INPUTS (\"input\")\n";
  s += "  MouseLeft  MouseRight  MouseMiddle  Mouse4 (back)  Mouse5 (forward)  WheelUp  WheelDown\n";
  s += "\nKEYBOARD INPUTS (\"input\"), physical US positions\n";
  s += "  A .. Z   0 .. 9   F1 .. F24\n";
  std::string row = " ";
  for (int u = 0x28; u <= 0xE7; u++) {
    if (u >= key::F1 && u <= key::F12) continue;
    if (u >= key::F13 && u <= key::F24) continue;
    const char* n = names::key_name((uint8_t)u);
    if (!n) continue;
    if (row.size() + strlen(n) > 90) { s += row + "\n"; row = " "; }
    row += std::string(" ") + n;
  }
  s += row + "\n";
  s += "\nOTHER VALUES\n";
  s += "  behaviour      : normal, toggle, turbo\n";
  s += "  mode           : together (hold all targets), sequence (tap them in order)\n";
  s += "  gap_ms         : sequence only, pause between taps for this binding (default: macros gap_ms)\n";
  s += "  layer          : 1 (base), 2, 3  (layers are active while Layer2 / Layer3 is held)\n";
  s += "  socd           : neutral, last_input_wins\n";
  s += "  deadzone_shape : radial, axial\n";
  return s;
}
