# =============================================================================
#  kbm2pad desktop app (Windows 10/11, x64)
#
#  Build (Visual Studio 2022 or Build Tools, "x64 Native Tools" prompt):
#    cmake -S desktop -B build-desktop -A x64
#    cmake --build build-desktop --config Release
#  Result: build-desktop/Release/kbm2pad.exe
#
#  Runtime requirement: the ViGEmBus driver (see desktop/README.md).
# =============================================================================
cmake_minimum_required(VERSION 3.20)
project(kbm2pad LANGUAGES C CXX)

if(NOT WIN32)
  message(FATAL_ERROR "kbm2pad desktop targets Windows (it uses WinAPI hooks and ViGEmBus).")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Single self-contained .exe: static C/C++ runtime.
if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# ViGEmClient: user-mode library for the ViGEmBus virtual gamepad driver.
# Pinned to the final upstream commit (the project is archived, the API is stable).
include(FetchContent)
FetchContent_Declare(
  ViGEmClient
  GIT_REPOSITORY https://github.com/nefarius/ViGEmClient.git
  GIT_TAG        b66d02d57e32cc8595369c53418b843e958649b4
)
FetchContent_MakeAvailable(ViGEmClient)

# nlohmann/json: header-only JSON for profiles and settings.
FetchContent_Declare(
  nlohmann_json
  URL      https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
  URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(nlohmann_json)

# Dear ImGui: the GUI (Win32 + Direct3D 11 backends), compiled into the exe.
FetchContent_Declare(
  imgui
  GIT_REPOSITORY https://github.com/ocornut/imgui.git
  GIT_TAG        v1.91.5
  GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(imgui)
add_library(imgui STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp
  ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp
)
target_include_directories(imgui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_compile_definitions(imgui PUBLIC IMGUI_DISABLE_OBSOLETE_FUNCTIONS UNICODE _UNICODE)
target_link_libraries(imgui PUBLIC d3d11 dxgi d3dcompiler dwmapi)

# Translation core shared with the RP2040 firmware.
set(KBM_CORE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../lib/kbm_core/src)

add_executable(kbm2pad WIN32
  src/main.cpp
  src/engine.cpp
  src/app_settings.cpp
  src/input_capture.cpp
  src/input_state.cpp
  src/names.cpp
  src/profile_io.cpp
  src/scancode_map.cpp
  src/virtual_pad.cpp
  src/gui/app.cpp
  src/gui/bindings.cpp
  src/gui/controller_view.cpp
  src/gui/page_bindings.cpp
  src/gui/page_buttons.cpp
  src/gui/page_paddles.cpp
  src/gui/page_settings.cpp
  src/gui/page_sticks.cpp
  src/gui/theme.cpp
  src/gui/widgets.cpp
  ${KBM_CORE_DIR}/default_profile.cpp
  ${KBM_CORE_DIR}/input_mapper.cpp
  ${KBM_CORE_DIR}/stick_translator.cpp
)
target_include_directories(kbm2pad PRIVATE src ${KBM_CORE_DIR})
target_compile_definitions(kbm2pad PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
target_link_libraries(kbm2pad PRIVATE ViGEmClient::ViGEmClient nlohmann_json::nlohmann_json imgui
                                      setupapi winmm shell32 ole32 comdlg32 advapi32)

if(MSVC)
  target_compile_options(kbm2pad PRIVATE /W4 /permissive-)
else()
  target_compile_options(kbm2pad PRIVATE -Wall -Wextra -O2)
  target_link_options(kbm2pad PRIVATE -static -municode)
endif()
