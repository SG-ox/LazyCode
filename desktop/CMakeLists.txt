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

# Translation core shared with the RP2040 firmware.
set(KBM_CORE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../lib/kbm_core/src)

add_executable(kbm2pad
  src/main.cpp
  src/input_capture.cpp
  src/input_state.cpp
  src/scancode_map.cpp
  src/virtual_pad.cpp
  ${KBM_CORE_DIR}/input_mapper.cpp
  ${KBM_CORE_DIR}/stick_translator.cpp
)
target_include_directories(kbm2pad PRIVATE src ${KBM_CORE_DIR})
target_compile_definitions(kbm2pad PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
target_link_libraries(kbm2pad PRIVATE ViGEmClient::ViGEmClient setupapi winmm)

if(MSVC)
  target_compile_options(kbm2pad PRIVATE /W4 /permissive-)
else()
  target_compile_options(kbm2pad PRIVATE -Wall -Wextra -O2)
  target_link_options(kbm2pad PRIVATE -static)
endif()
