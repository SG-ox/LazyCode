// =============================================================================
//  controller_view.h : draws the controller (front and back) with ImGui and
//  tells which part is under the mouse. Shapes come from controller_art.h.
// =============================================================================
#pragma once

#include <stdint.h>
#include "imgui.h"

namespace view {

// Art space (640 x 440) -> screen.
struct Xform {
  ImVec2 origin{0, 0};
  float s = 1.0f;
  ImVec2 operator()(float x, float y) const { return ImVec2(origin.x + x * s, origin.y + y * s); }
  ImVec2 to_art(ImVec2 p) const { return ImVec2((p.x - origin.x) / s, (p.y - origin.y) / s); }
};
// Largest centred fit of the art inside the rectangle.
Xform fit(ImVec2 pos, ImVec2 size);

enum Part : int {
  P_NONE = -1, P_LT, P_RT, P_LB, P_RB, P_LS, P_RS, P_DPAD, P_A, P_B, P_X, P_Y,
  P_GUIDE, P_VIEW, P_MENU, P_SHARE, P_COUNT
};
constexpr uint32_t bit(Part p) { return 1u << p; }

struct FrontState {
  uint32_t hover = 0, selected = 0, active = 0;  // bit(Part) masks
  float ls_x = 0, ls_y = 0, rs_x = 0, rs_y = 0;  // -1 .. 1, +y up
  uint8_t dpad = 0;                              // 1 up, 2 down, 4 left, 8 right
  bool l3 = false, r3 = false;
  bool dim_share = true;                         // Share has no Xbox 360 equivalent
};
void draw_front(ImDrawList* dl, const Xform& x, const FrontState& st);
Part hit_front(const Xform& x, ImVec2 mouse);
ImVec2 anchor(const Xform& x, Part p);  // where a callout line ends
// Like anchor(), but on the rim of a round control, on the side facing `from`,
// so the callout dot does not sit on the button's own label.
ImVec2 anchor_toward(const Xform& x, Part p, ImVec2 from);

struct BackState {
  uint8_t hover = 0, selected = 0, active = 0;  // bit n = paddle n (0..3)
};
void draw_back(ImDrawList* dl, const Xform& x, const BackState& st);
int hit_back(const Xform& x, ImVec2 mouse);  // paddle 0..3 or -1
ImVec2 paddle_anchor(const Xform& x, int paddle);

}  // namespace view
