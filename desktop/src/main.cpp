// =============================================================================
//  kbm2pad (desktop) : keyboard + mouse -> virtual Xbox 360 controller, with a
//  GUI to map every button and tune the aim.
//
//  It runs exactly the same translation code (lib/kbm_core) as the RP2040
//  firmware:
//    firmware : USB host  -> shared_input -> InputMapper -> USB XInput device
//    desktop  : WinAPI hooks -> InputState -> InputMapper -> ViGEm virtual pad
//
//  Threads: GUI (this file, Dear ImGui + Direct3D 11), plus the engine's input
//  and 1 kHz worker threads (engine.cpp).
//
//  kbm2pad.exe [--profile NAME] [--minimized]
// =============================================================================
#include <windows.h>
#include <d3d11.h>
#include <dwmapi.h>
#include <shellapi.h>

#include <string>

#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"

#include "core_log.h"
#include "engine.h"
#include "gui/app.h"
#include "gui/theme.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace {

ID3D11Device* g_device = nullptr;
ID3D11DeviceContext* g_context = nullptr;
IDXGISwapChain* g_swapchain = nullptr;
ID3D11RenderTargetView* g_rtv = nullptr;
bool g_occluded = false;
UINT g_resize_w = 0, g_resize_h = 0;
float g_dpi_scale = 1.0f;
bool g_dpi_changed = false;

constexpr const wchar_t* WINDOW_CLASS = L"kbm2pad_window";

void create_rtv() {
  ID3D11Texture2D* back = nullptr;
  g_swapchain->GetBuffer(0, IID_PPV_ARGS(&back));
  if (back) {
    g_device->CreateRenderTargetView(back, nullptr, &g_rtv);
    back->Release();
  }
}

void cleanup_rtv() {
  if (g_rtv) { g_rtv->Release(); g_rtv = nullptr; }
}

bool create_device(HWND hwnd) {
  DXGI_SWAP_CHAIN_DESC sd{};
  sd.BufferCount = 2;
  sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  sd.BufferDesc.RefreshRate.Numerator = 60;
  sd.BufferDesc.RefreshRate.Denominator = 1;
  sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
  sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  sd.OutputWindow = hwnd;
  sd.SampleDesc.Count = 1;
  sd.Windowed = TRUE;
  sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
  const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
  D3D_FEATURE_LEVEL got;
  HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, levels, 2,
                                             D3D11_SDK_VERSION, &sd, &g_swapchain, &g_device, &got, &g_context);
  if (hr == DXGI_ERROR_UNSUPPORTED)  // no GPU driver: software rendering
    hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, levels, 2, D3D11_SDK_VERSION, &sd,
                                       &g_swapchain, &g_device, &got, &g_context);
  if (hr != S_OK) return false;
  create_rtv();
  return true;
}

void cleanup_device() {
  cleanup_rtv();
  if (g_swapchain) { g_swapchain->Release(); g_swapchain = nullptr; }
  if (g_context) { g_context->Release(); g_context = nullptr; }
  if (g_device) { g_device->Release(); g_device = nullptr; }
}

LRESULT WINAPI wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp)) return true;
  switch (msg) {
    case WM_SIZE:
      if (wp == SIZE_MINIMIZED) return 0;
      g_resize_w = (UINT)LOWORD(lp);
      g_resize_h = (UINT)HIWORD(lp);
      return 0;
    case WM_GETMINMAXINFO: {
      auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
      mmi->ptMinTrackSize.x = (LONG)(1080 * g_dpi_scale);
      mmi->ptMinTrackSize.y = (LONG)(700 * g_dpi_scale);
      return 0;
    }
    case WM_DPICHANGED: {
      g_dpi_scale = HIWORD(wp) / 96.0f;
      g_dpi_changed = true;
      const RECT* r = reinterpret_cast<const RECT*>(lp);
      SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                   SWP_NOZORDER | SWP_NOACTIVATE);
      return 0;
    }
    case WM_SYSCOMMAND:
      if ((wp & 0xfff0) == SC_KEYMENU) return 0;  // no Alt menu
      break;
    case WM_CLOSE:  // keep the window until its size is saved
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

std::string utf8(const wchar_t* w) {
  const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
  std::string s(n > 0 ? (size_t)n - 1 : 0, '\0');
  if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
  return s;
}

}  // namespace

// -----------------------------------------------------------------------------
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
  // One kbm2pad at a time: a second one would add a second virtual controller.
  HANDLE single = CreateMutexW(nullptr, TRUE, L"Local\\kbm2pad_single_instance");
  if (GetLastError() == ERROR_ALREADY_EXISTS) {
    if (HWND other = FindWindowW(WINDOW_CLASS, nullptr)) {
      ShowWindow(other, SW_RESTORE);
      SetForegroundWindow(other);
    }
    return 0;
  }

  std::string profile_override;
  bool minimized = false;
  int argc = 0;
  if (LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc)) {
    for (int i = 1; i < argc; i++) {
      if (wcscmp(argv[i], L"--profile") == 0 && i + 1 < argc) profile_override = utf8(argv[++i]);
      else if (wcscmp(argv[i], L"--minimized") == 0) minimized = true;
    }
    LocalFree(argv);
  }

  ImGui_ImplWin32_EnableDpiAwareness();

  gui::App app;
  app.init(profile_override);

  std::string err;
  if (!engine::start(app.settings, app.doc.p, err)) {
    MessageBoxW(nullptr, L"kbm2pad could not install its keyboard and mouse hooks.\n\n"
                L"Another program may be blocking them. Try running kbm2pad as administrator.",
                L"kbm2pad", MB_ICONERROR);
    return 1;
  }

  // ---- Window ----
  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.style = CS_CLASSDC;
  wc.lpfnWndProc = wnd_proc;
  wc.hInstance = inst;
  wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.lpszClassName = WINDOW_CLASS;
  RegisterClassExW(&wc);

  POINT origin{0, 0};
  const HMONITOR mon = MonitorFromPoint(origin, MONITOR_DEFAULTTOPRIMARY);
  g_dpi_scale = ImGui_ImplWin32_GetDpiScaleForMonitor(mon);
  MONITORINFO mi{};
  mi.cbSize = sizeof(mi);
  GetMonitorInfoW(mon, &mi);
  const int work_w = mi.rcWork.right - mi.rcWork.left, work_h = mi.rcWork.bottom - mi.rcWork.top;
  int w = (int)(app.settings.window_w * g_dpi_scale), h = (int)(app.settings.window_h * g_dpi_scale);
  if (w > work_w) w = work_w;
  if (h > work_h) h = work_h;
  HWND hwnd = CreateWindowExW(0, WINDOW_CLASS, L"kbm2pad", WS_OVERLAPPEDWINDOW,
                              mi.rcWork.left + (work_w - w) / 2, mi.rcWork.top + (work_h - h) / 2, w, h,
                              nullptr, nullptr, inst, nullptr);
  app.hwnd = hwnd;
  g_dpi_scale = ImGui_ImplWin32_GetDpiScaleForHwnd(hwnd);

  // Dark title bar (Windows 10 2004+ / 11)
  const BOOL dark = TRUE;
  if (FAILED(DwmSetWindowAttribute(hwnd, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &dark, sizeof(dark))))
    DwmSetWindowAttribute(hwnd, 19, &dark, sizeof(dark));

  if (!create_device(hwnd)) {
    cleanup_device();
    engine::stop();
    MessageBoxW(nullptr, L"Direct3D 11 is not available on this PC.", L"kbm2pad", MB_ICONERROR);
    return 1;
  }
  ShowWindow(hwnd, minimized ? SW_SHOWMINNOACTIVE : show);
  UpdateWindow(hwnd);

  // ---- Dear ImGui ----
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;  // layout is fixed, nothing to remember
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
  ImGui_ImplWin32_Init(hwnd);
  ImGui_ImplDX11_Init(g_device, g_context);
  ui::setup(g_dpi_scale);

  const float clear[4] = {0x17 / 255.0f, 0x19 / 255.0f, 0x1c / 255.0f, 1.0f};
  bool done = false;
  while (!done) {
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
      if (msg.message == WM_QUIT) done = true;
    }
    if (done) break;

    // Stay light while a game has the focus: the window only needs to look alive.
    if (IsIconic(hwnd)) {
      Sleep(50);
      continue;
    }
    if (GetForegroundWindow() != hwnd) Sleep(app.live.capturing ? 60 : 25);
    if (g_occluded && g_swapchain->Present(0, DXGI_PRESENT_TEST) == DXGI_STATUS_OCCLUDED) {
      Sleep(20);
      continue;
    }
    g_occluded = false;

    if (g_resize_w && g_resize_h) {
      cleanup_rtv();
      g_swapchain->ResizeBuffers(0, g_resize_w, g_resize_h, DXGI_FORMAT_UNKNOWN, 0);
      g_resize_w = g_resize_h = 0;
      create_rtv();
    }
    if (g_dpi_changed) {
      g_dpi_changed = false;
      ui::setup(g_dpi_scale);
      ImGui_ImplDX11_InvalidateDeviceObjects();
    }

    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    app.frame();
    ImGui::Render();
    g_context->OMSetRenderTargets(1, &g_rtv, nullptr);
    g_context->ClearRenderTargetView(g_rtv, clear);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    const HRESULT hr = g_swapchain->Present(1, 0);
    g_occluded = (hr == DXGI_STATUS_OCCLUDED);
  }

  // Remember the window size (unscaled)
  WINDOWPLACEMENT wpl{};
  wpl.length = sizeof(wpl);
  if (GetWindowPlacement(hwnd, &wpl)) {
    const RECT& r = wpl.rcNormalPosition;
    app.settings.window_w = (int)((r.right - r.left) / g_dpi_scale);
    app.settings.window_h = (int)((r.bottom - r.top) / g_dpi_scale);
  }
  app.shutdown();
  engine::stop();

  ImGui_ImplDX11_Shutdown();
  ImGui_ImplWin32_Shutdown();
  ImGui::DestroyContext();
  cleanup_device();
  DestroyWindow(hwnd);
  UnregisterClassW(WINDOW_CLASS, inst);
  if (single) CloseHandle(single);
  return 0;
}
