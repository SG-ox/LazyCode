#include "theme.h"

#include <windows.h>
#include <string>

namespace ui {

Fonts fonts;
namespace {
float g_scale = 1.0f;

std::wstring font_path(const wchar_t* file) {
  wchar_t dir[MAX_PATH];
  UINT n = GetWindowsDirectoryW(dir, MAX_PATH);
  if (n == 0 || n >= MAX_PATH) return L"";
  return std::wstring(dir) + L"\\Fonts\\" + file;
}

bool file_exists(const std::wstring& p) {
  const DWORD a = GetFileAttributesW(p.c_str());
  return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

std::string narrow(const std::wstring& w) {
  if (w.empty()) return {};
  int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string s((size_t)n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), n, nullptr, nullptr);
  return s;
}

ImFont* load(const wchar_t* file, float size) {
  static const ImWchar ranges[] = {0x0020, 0x00FF, 0x2013, 0x2014, 0x2022, 0x2022, 0x2026, 0x2026,
                                   0x2190, 0x2193, 0x2212, 0x2212, 0};
  ImGuiIO& io = ImGui::GetIO();
  const std::wstring p = font_path(file);
  if (!p.empty() && file_exists(p)) {
    ImFontConfig cfg;
    cfg.OversampleH = 2;
    cfg.OversampleV = 2;
    if (ImFont* f = io.Fonts->AddFontFromFileTTF(narrow(p).c_str(), size, &cfg, ranges)) return f;
  }
  ImFontConfig cfg;
  cfg.SizePixels = size;
  return io.Fonts->AddFontDefault(&cfg);
}
}  // namespace

ImVec4 v4(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

ImU32 with_alpha(ImU32 c, int alpha) {
  return (c & ~IM_COL32_A_MASK) | ((ImU32)(alpha & 0xFF) << IM_COL32_A_SHIFT);
}

float scale() { return g_scale; }

void setup(float s) {
  g_scale = s < 0.5f ? 0.5f : s;
  ImGuiIO& io = ImGui::GetIO();
  io.Fonts->Clear();
  fonts.body = load(L"segoeui.ttf", px(15.0f));  // first font = default
  fonts.caption = load(L"segoeui.ttf", px(13.0f));
  fonts.semibold = load(L"seguisb.ttf", px(15.0f));
  fonts.heading = load(L"seguisb.ttf", px(17.0f));
  fonts.title = load(L"seguisb.ttf", px(22.0f));
  io.Fonts->Build();

  ImGuiStyle& st = ImGui::GetStyle();
  st = ImGuiStyle();
  st.WindowRounding = 0.0f;
  st.ChildRounding = 10.0f;
  st.FrameRounding = 6.0f;
  st.PopupRounding = 10.0f;
  st.GrabRounding = 6.0f;
  st.TabRounding = 6.0f;
  st.ScrollbarRounding = 8.0f;
  st.WindowBorderSize = 0.0f;
  st.ChildBorderSize = 1.0f;
  st.PopupBorderSize = 1.0f;
  st.FrameBorderSize = 0.0f;
  st.WindowPadding = ImVec2(0, 0);
  st.FramePadding = ImVec2(10, 6);
  st.ItemSpacing = ImVec2(10, 8);
  st.ItemInnerSpacing = ImVec2(8, 6);
  st.ScrollbarSize = 12.0f;
  st.GrabMinSize = 14.0f;
  st.SelectableTextAlign = ImVec2(0.0f, 0.5f);
  st.ScaleAllSizes(g_scale);

  ImVec4* c = st.Colors;
  c[ImGuiCol_Text] = v4(col::text);
  c[ImGuiCol_TextDisabled] = v4(col::faint);
  c[ImGuiCol_WindowBg] = v4(col::bg);
  c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
  c[ImGuiCol_PopupBg] = v4(IM_COL32(0x24, 0x27, 0x2c, 255));
  c[ImGuiCol_Border] = v4(col::border);
  c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
  c[ImGuiCol_FrameBg] = v4(col::raised);
  c[ImGuiCol_FrameBgHovered] = v4(col::hover);
  c[ImGuiCol_FrameBgActive] = v4(col::hover);
  c[ImGuiCol_TitleBg] = v4(col::sidebar);
  c[ImGuiCol_TitleBgActive] = v4(col::sidebar);
  c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
  c[ImGuiCol_ScrollbarGrab] = v4(col::border_hi);
  c[ImGuiCol_ScrollbarGrabHovered] = v4(col::faint);
  c[ImGuiCol_ScrollbarGrabActive] = v4(col::muted);
  c[ImGuiCol_CheckMark] = v4(col::accent);
  c[ImGuiCol_SliderGrab] = v4(col::accent);
  c[ImGuiCol_SliderGrabActive] = v4(IM_COL32(0xa6, 0xd5, 0xff, 255));
  c[ImGuiCol_Button] = v4(col::raised);
  c[ImGuiCol_ButtonHovered] = v4(col::hover);
  c[ImGuiCol_ButtonActive] = v4(col::border_hi);
  c[ImGuiCol_Header] = v4(col::accent_soft);
  c[ImGuiCol_HeaderHovered] = v4(col::hover);
  c[ImGuiCol_HeaderActive] = v4(col::accent_soft);
  c[ImGuiCol_Separator] = v4(col::border);
  c[ImGuiCol_TableHeaderBg] = v4(col::raised);
  c[ImGuiCol_TableBorderStrong] = v4(col::border);
  c[ImGuiCol_TableBorderLight] = v4(col::border);
  c[ImGuiCol_TableRowBg] = ImVec4(0, 0, 0, 0);
  c[ImGuiCol_TableRowBgAlt] = v4(IM_COL32(255, 255, 255, 6));
  c[ImGuiCol_TextSelectedBg] = v4(col::accent_mid);
  c[ImGuiCol_NavCursor] = v4(col::accent);
  c[ImGuiCol_ModalWindowDimBg] = ImVec4(0, 0, 0, 0.55f);
}

}  // namespace ui
