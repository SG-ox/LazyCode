// Sticks & aim: WASD stick, mouse -> right stick tuning, triggers, timing, hotkeys.
#include <math.h>

#include "app.h"
#include "bindings.h"
#include "theme.h"
#include "widgets.h"

namespace gui {
namespace {

using T = cfg::Target;

// Round preview of a stick with a fading trail and the deadzone ring.
struct Trail {
  ImVec2 pts[48];
  int head = 0, count = 0;
  void push(ImVec2 p) {
    pts[head] = p;
    head = (head + 1) % 48;
    if (count < 48) count++;
  }
};

void stick_preview(const char* id, float x, float y, float deadzone, Trail& trail, float size) {
  ImVec2 p = ImGui::GetCursorScreenPos();
  ImGui::Dummy(ImVec2(size, size));
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 c(p.x + size * 0.5f, p.y + size * 0.5f);
  const float R = size * 0.5f - ui::px(4);
  dl->AddCircleFilled(c, R, ui::col::raised, 64);
  dl->AddCircle(c, R, ui::col::border_hi, 64, ui::px(1.2f));
  dl->AddLine(ImVec2(c.x - R, c.y), ImVec2(c.x + R, c.y), ui::col::border);
  dl->AddLine(ImVec2(c.x, c.y - R), ImVec2(c.x, c.y + R), ui::col::border);
  if (deadzone > 0.0f) {  // dashed ring
    const int n = 48;
    for (int i = 0; i < n; i += 2) {
      const float a0 = i * 6.2831853f / n, a1 = (i + 1) * 6.2831853f / n;
      dl->AddLine(ImVec2(c.x + cosf(a0) * R * deadzone, c.y + sinf(a0) * R * deadzone),
                  ImVec2(c.x + cosf(a1) * R * deadzone, c.y + sinf(a1) * R * deadzone),
                  ui::with_alpha(ui::col::warn, 160), ui::px(1));
    }
  }
  trail.push(ImVec2(x, y));
  for (int i = 1; i < trail.count; i++) {
    const int a = (trail.head - i + 48) % 48, b = (trail.head - i - 1 + 48) % 48;
    const int alpha = (int)(140.0f * (1.0f - (float)i / trail.count));
    dl->AddLine(ImVec2(c.x + trail.pts[a].x * R, c.y - trail.pts[a].y * R),
                ImVec2(c.x + trail.pts[b].x * R, c.y - trail.pts[b].y * R), ui::with_alpha(ui::col::accent, alpha),
                ui::px(2));
  }
  dl->AddCircleFilled(ImVec2(c.x + x * R, c.y - y * R), ui::px(6), ui::col::accent);
  (void)id;
}

// Output of the right stick (0..1) for a normalised mouse speed, same maths
// as stick_translator.cpp (radial).
float curve_out(const cfg::StickTuning& t, float m) {
  if (m <= t.zero_snap_moving) return 0.0f;
  const float dz = fminf(fmaxf(t.anti_deadzone, 0.0f), 0.99f);
  const float cap = fminf(fmaxf(t.max_deflection, dz), 1.0f);
  const float e = t.curve_exponent > 0 ? t.curve_exponent : 1.0f;
  const float c = powf(fminf(m, 1.0f), e);
  return dz + (cap - dz) * c;
}

void curve_graph(const cfg::StickTuning& t, float live_out, ImVec2 size) {
  ImVec2 p = ImGui::GetCursorScreenPos();
  ImGui::Dummy(size);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float padl = ui::px(8), padb = ui::px(20);
  const ImVec2 a(p.x + padl, p.y + ui::px(6)), b(p.x + size.x - ui::px(4), p.y + size.y - padb);
  dl->AddRectFilled(a, b, ui::col::raised, ui::px(8));
  for (int i = 1; i < 4; i++) {
    const float gx = a.x + (b.x - a.x) * i / 4, gy = a.y + (b.y - a.y) * i / 4;
    dl->AddLine(ImVec2(gx, a.y), ImVec2(gx, b.y), ui::with_alpha(ui::col::border_hi, 90));
    dl->AddLine(ImVec2(a.x, gy), ImVec2(b.x, gy), ui::with_alpha(ui::col::border_hi, 90));
  }
  const float xmax = 1.25f;
  // Full speed marker (1.0 = "speed for full tilt")
  const float fx = a.x + (b.x - a.x) / xmax;
  dl->AddLine(ImVec2(fx, a.y), ImVec2(fx, b.y), ui::with_alpha(ui::col::muted, 120), ui::px(1));
  // Deadzone level
  const float dzy = b.y - (b.y - a.y) * t.anti_deadzone;
  dl->AddLine(ImVec2(a.x, dzy), ImVec2(b.x, dzy), ui::with_alpha(ui::col::warn, 140), ui::px(1));

  ImVec2 pts[96];
  for (int i = 0; i < 96; i++) {
    const float m = xmax * i / 95.0f;
    const float o = curve_out(t, m);
    pts[i] = ImVec2(a.x + (b.x - a.x) * m / xmax, b.y - (b.y - a.y) * o);
  }
  dl->AddPolyline(pts, 96, ui::col::accent, 0, ui::px(2.2f));
  if (live_out > 0.001f) {
    const float y = b.y - (b.y - a.y) * fminf(live_out, 1.0f);
    dl->AddCircleFilled(ImVec2(b.x - ui::px(6), y), ui::px(5), ui::col::text);
  }
  ImGui::PushFont(ui::fonts.caption);
  dl->AddText(ImVec2(a.x, b.y + ui::px(3)), ui::col::faint, "mouse speed");
  const char* full = "full tilt speed";
  dl->AddText(ImVec2(fx - ImGui::CalcTextSize(full).x * 0.5f, b.y + ui::px(3)), ui::col::faint, full);
  ImGui::PopFont();
}

bool pct_row(const char* label, const char* help, float* v, float lo, float hi) {
  float pct = *v * 100.0f;
  const bool ch = ui::slider_row(label, help, &pct, lo * 100.0f, hi * 100.0f, "%.0f %%");
  if (ch) *v = pct / 100.0f;
  return ch;
}

bool ms_row(const char* label, const char* help, uint16_t* v, int lo, int hi) {
  int x = *v;
  const bool ch = ui::slider_int_row(label, help, &x, lo, hi, "%d ms");
  if (ch) *v = (uint16_t)x;
  return ch;
}

}  // namespace

void page_sticks(App& app) {
  cfg::Profile& p = app.doc.p;
  cfg::StickTuning& t = p.aim;
  static Trail ls_trail, rs_trail;
  bool ch = false;

  page_header("Sticks & aim", "How WASD and the mouse turn into stick movement. Changes apply instantly, even in game.");

  ImGui::BeginDisabled(!app.editing_allowed());
  if (ImGui::BeginTable("cols", 2, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_PadOuterX)) {
    ImGui::TableNextRow();

    // ---------------- Left column ----------------
    ImGui::TableSetColumnIndex(0);
    ui::begin_card("ls", "Left stick", "Movement keys. Hold two directions for a diagonal.");
    ImGui::BeginGroup();
    binding_row(app, T::LsUp, 1, "Up", false, 90);
    binding_row(app, T::LsDown, 1, "Down", false, 90);
    binding_row(app, T::LsLeft, 1, "Left", false, 90);
    binding_row(app, T::LsRight, 1, "Right", false, 90);
    binding_row(app, T::Walk, 1, "Walk", false, 90);
    ImGui::EndGroup();
    ImGui::Dummy(ImVec2(0, ui::px(6)));
    int socd = (int)p.socd;
    ch |= ui::segmented_row("Opposite keys", "What happens when Left and Right (or Up and Down) are held together.\n"
                            "Centre: the stick stays in the middle on that axis.\n"
                            "Last wins: the key pressed last takes over.", &socd, {"Centre", "Last wins"});
    p.socd = (cfg::Socd)socd;
    ch |= ui::toggle_row("Round diagonals", "On: W+D moves the stick to the edge of a circle, like a real stick (71 % on each axis).\n"
                         "Off: both axes go to 100 %, which is faster diagonally in some games.", &p.circular_diagonals);
    ch |= pct_row("Full tilt", "How far a key pushes the stick. Lower it if your character runs when you want a jog.",
                  &p.ls_full_tilt, 0.1f, 1.0f);
    ch |= pct_row("Walk amount", "Stick strength while the Walk key is held.", &p.walk_scale, 0.1f, 1.0f);
    ImGui::Dummy(ImVec2(0, ui::px(4)));
    stick_preview("lsprev", app.live.report.lx / 32767.0f, app.live.report.ly / 32767.0f, 0.0f, ls_trail, ui::px(120));
    ImGui::SameLine();
    ui::faint("Live view of the left stick while capturing.");
    ui::end_card();
    ImGui::Dummy(ImVec2(0, ui::px(6)));

    ui::begin_card("trig", "Triggers, wheel & timing", nullptr);
    {
      int v = p.trigger_value;
      if (ui::slider_int_row("Trigger pull", "How far a key pulls LT / RT, 1 to 255. Lower it for games with a half-pull action.",
                             &v, 1, 255)) {
        p.trigger_value = (uint8_t)v;
        ch = true;
      }
    }
    ch |= ms_row("Wheel tap length", "Each wheel notch taps its button for this long.", &p.wheel_press_ms, 10, 300);
    ch |= ms_row("Gap between taps", "Pause between queued wheel taps, so the game sees each one.", &p.wheel_release_ms, 0, 300);
    {
      int q = p.wheel_max_queued;
      if (ui::slider_int_row("Wheel queue", "Fast spins beyond this many notches are ignored.", &q, 1, 20)) {
        p.wheel_max_queued = (uint8_t)q;
        ch = true;
      }
    }
    ch |= ui::slider_row("Turbo speed", "Presses per second for buttons set to Turbo.", &p.turbo_hz, 1.0f, 30.0f, "%.0f / s");
    ch |= ms_row("Sequence press", "In a sequence (paddles, all bindings), how long each button is held.", &p.macro_press_ms, 10, 500);
    ch |= ms_row("Sequence gap", "Pause between the buttons of a sequence.", &p.macro_gap_ms, 0, 500);
    ui::end_card();
    ImGui::Dummy(ImVec2(0, ui::px(6)));

    ui::begin_card("hot", "Hotkeys while playing", "Change aim on the fly. Shown here for the base layer.");
    binding_row(app, T::ToggleMouseAim, 1, "Aim on / off", false, 130);
    binding_row(app, T::SensUp, 1, "Sensitivity +", false, 130);
    binding_row(app, T::SensDown, 1, "Sensitivity -", false, 130);
    binding_row(app, T::SensReset, 1, "Sensitivity reset", false, 130);
    ui::end_card();

    // ---------------- Right column ----------------
    ImGui::TableSetColumnIndex(1);
    ui::begin_card("rs", "Right stick (mouse)", "The mouse sets how fast the camera turns, like holding a stick.");
    {
      const float rx = app.live.report.rx / 32767.0f, ry = app.live.report.ry / 32767.0f;
      const float pv = ui::px(150);
      stick_preview("rsprev", rx, ry, t.anti_deadzone, rs_trail, pv);
      ImGui::SameLine(0, ui::px(16));
      curve_graph(t, sqrtf(rx * rx + ry * ry), ImVec2(ImGui::GetContentRegionAvail().x, pv));
      ui::faint("Yellow: the game's deadzone you set below. The stick jumps past it as soon as the mouse moves.");
    }
    ImGui::Dummy(ImVec2(0, ui::px(4)));
    {
      // The hotkeys change the running value only; show it inside the slider.
      char fmt[48] = "%.2f";
      if (fabsf(app.live.sensitivity - t.sensitivity) > 0.005f)
        snprintf(fmt, sizeof(fmt), "%%.2f   (now %.2f)", app.live.sensitivity);
      ch |= ui::slider_row("Sensitivity", "Overall camera speed. The hotkeys change it while playing; "
                           "the value in brackets is the one in use right now.", &t.sensitivity,
                           p.sens_min, p.sens_max, fmt);
    }
    {
      ui::row_label("Speed for full tilt", "How fast you move the mouse (counts per second) to reach full stick. "
                    "Lower = faster camera. With a 1600 DPI mouse, 5000 is about 8 cm per second.");
      ch |= ImGui::SliderFloat("##fsc", &t.full_scale_cps, 300.0f, 30000.0f, "%.0f",
                               ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
    }
    ch |= ui::slider_row("Vertical speed", "Up/down speed compared to left/right. 1 = the same.", &t.y_ratio, 0.2f, 3.0f, "%.2f x");
    ch |= ui::toggle_row("Invert vertical", "Mouse up looks down.", &t.invert_y);
    ch |= pct_row("Anti-deadzone", "Set this to the game's own stick deadzone (often 15 to 30 %). Tiny mouse moves then "
                  "still turn the camera. Too high and the camera creeps.", &t.anti_deadzone, 0.0f, 0.6f);
    int shape = (int)t.deadzone_shape;
    ch |= ui::segmented_row("Deadzone shape", "Round fits most games. Square fits games that check each axis on its own.",
                            &shape, {"Round", "Square"});
    t.deadzone_shape = (cfg::DeadzoneShape)shape;
    ch |= pct_row("Max turn speed", "Caps how far the stick goes, to limit the fastest turn.", &t.max_deflection, 0.2f, 1.0f);
    ch |= ui::slider_row("Response curve", "1 = straight. Above 1: finer aim near the centre. Below 1: snappier small moves.",
                         &t.curve_exponent, 0.3f, 3.0f, "%.2f");
    ch |= ui::slider_row("Averaging", "Measures mouse speed over this much recent movement instead of the newest "
                         "report alone. This is the main cure for a shaky camera. Raise it if the camera shakes, "
                         "lower it if aim feels late. 8 ms suits most mice.",
                         &t.average_ms, 0.0f, 30.0f, "%.0f ms");
    ch |= ui::slider_row("Smoothing", "Extra softening after the averaging. Lower it if aim feels late.",
                         &t.smoothing_ms, 0.0f, 30.0f, "%.1f ms");

    ImGui::Dummy(ImVec2(0, ui::px(2)));
    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0, 0, 0, 0));
    if (ImGui::CollapsingHeader("Advanced")) {
      ch |= ui::slider_row("Stop after", "The camera stops when no mouse movement arrives for this long (at least).",
                           &t.stop_timeout_ms, 0.0f, 50.0f, "%.1f ms");
      ch |= ui::slider_row("Stop after reports", "...or this many missed mouse reports, for slow 125 Hz mice.",
                           &t.stop_timeout_reports, 1.0f, 10.0f, "%.1f");
      ch |= ui::slider_row("Slow-move hold", "Very small mouse movements send a report only every 10 to 40 ms. "
                           "The stick waits up to this long for the next one instead of snapping back to the "
                           "centre in between. Raise it if tiny aim adjustments jitter; 0 turns it off.",
                           &t.slow_hold_ms, 0.0f, 100.0f, "%.0f ms");
      ch |= ui::slider_row("Stop fade", "How quickly the stick returns to the centre once stopped.", &t.stop_decay_ms,
                           0.0f, 50.0f, "%.1f ms");
      ch |= ui::slider_row("Centre snap (moving)", "Below this speed the stick is exactly centred.", &t.zero_snap_moving,
                           0.0f, 0.05f, "%.3f");
      ch |= ui::slider_row("Centre snap (stopping)", "Same while stopping: guarantees the camera never drifts.",
                           &t.zero_snap_stopping, 0.0f, 0.2f, "%.3f");
      ch |= pct_row("Stick keys strength", "How far the right stick keys push the stick.", &p.rs_key_deflection, 0.1f, 1.0f);
      ch |= ui::slider_row("Sensitivity step", "Change per Sensitivity + / - press.", &p.sens_step, 1.01f, 1.5f, "x %.2f");
      ch |= ui::slider_row("Sensitivity min", nullptr, &p.sens_min, 0.01f, 5.0f, "%.2f");
      ch |= ui::slider_row("Sensitivity max", nullptr, &p.sens_max, 0.5f, 50.0f, "%.2f");
      if (p.sens_max < p.sens_min) p.sens_max = p.sens_min;
      ImGui::Dummy(ImVec2(0, ui::px(4)));
      ImGui::TextUnformatted("Right stick keys");
      binding_row(app, T::RsUp, 1, "Up", false, 90);
      binding_row(app, T::RsDown, 1, "Down", false, 90);
      binding_row(app, T::RsLeft, 1, "Left", false, 90);
      binding_row(app, T::RsRight, 1, "Right", false, 90);
    }
    ImGui::PopStyleColor();
    if (ui::ghost_button("Reset aim to defaults")) {
      t = cfg::StickTuning{};
      ch = true;
    }
    ui::end_card();

    ImGui::EndTable();
  }
  ImGui::EndDisabled();
  if (ch) app.changed();
}

}  // namespace gui
