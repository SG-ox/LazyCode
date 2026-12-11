// =============================================================================
//  theme.h : graphite colours, fonts and sizes of the kbm2pad GUI.
// =============================================================================
#pragma once

#include "imgui.h"

namespace ui {

namespace col {
constexpr ImU32 bg          = IM_COL32(0x17, 0x19, 0x1c, 255);
constexpr ImU32 sidebar     = IM_COL32(0x1f, 0x22, 0x26, 255);
constexpr ImU32 card        = IM_COL32(0x20, 0x23, 0x27, 255);
constexpr ImU32 raised      = IM_COL32(0x2a, 0x2e, 0x34, 255);
constexpr ImU32 hover       = IM_COL32(0x31, 0x36, 0x3d, 255);
constexpr ImU32 border      = IM_COL32(0x33, 0x37, 0x3e, 255);
constexpr ImU32 border_hi   = IM_COL32(0x45, 0x4b, 0x54, 255);
constexpr ImU32 text        = IM_COL32(0xe8, 0xea, 0xed, 255);
constexpr ImU32 muted       = IM_COL32(0xa3, 0xa9, 0xb2, 255);
constexpr ImU32 faint       = IM_COL32(0x6f, 0x76, 0x80, 255);
constexpr ImU32 accent      = IM_COL32(0x7c, 0xc0, 0xff, 255);
constexpr ImU32 accent_soft = IM_COL32(0x7c, 0xc0, 0xff, 40);
constexpr ImU32 accent_mid  = IM_COL32(0x7c, 0xc0, 0xff, 110);
constexpr ImU32 on_accent   = IM_COL32(0x10, 0x14, 0x1a, 255);
constexpr ImU32 ok          = IM_COL32(0x5f, 0xd3, 0x8d, 255);
constexpr ImU32 warn        = IM_COL32(0xf2, 0xb6, 0x32, 255);
constexpr ImU32 danger      = IM_COL32(0xff, 0x6b, 0x6b, 255);
}  // namespace col

ImVec4 v4(ImU32 c);
ImU32 with_alpha(ImU32 c, int alpha);

struct Fonts {
  ImFont* body = nullptr;      // 15 px
  ImFont* caption = nullptr;   // 13 px (not "small": a Windows macro)
  ImFont* semibold = nullptr;  // 15 px semibold
  ImFont* heading = nullptr;   // 17 px semibold
  ImFont* title = nullptr;     // 22 px semibold
};
extern Fonts fonts;

// Loads Segoe UI from Windows (falls back to ImGui's built-in font) and sets
// the style, both for the given DPI scale (1.0 = 96 DPI).
void setup(float dpi_scale);
float scale();
inline float px(float v) { return v * scale(); }

}  // namespace ui
