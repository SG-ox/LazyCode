# kbm2pad desktop (stage 1: software only)

A Windows app that turns your keyboard and mouse into a **virtual Xbox 360 controller**. It needs no hardware. It runs the same translation code (`lib/kbm_core`) as the RP2040 firmware, so whatever mapping and aim settings you tune here carry over to the hardware bridge unchanged.

```
keyboard ─┐   WinAPI hooks      lib/kbm_core       ViGEmBus driver
          ├─► + Raw Input  ──►  InputMapper   ──►  virtual Xbox 360 pad ──► game
mouse ────┘   (input_capture)   (same as firmware)  (virtual_pad)
```

## What you need

| Item | Where |
|---|---|
| Windows 10 or 11, 64-bit | |
| **ViGEmBus driver** (lets programs create virtual controllers) | https://github.com/nefarius/ViGEmBus/releases: download `ViGEmBus_*_x64_x86_arm64.exe`, install, reboot if asked |
| **Visual Studio 2022 Build Tools** (or Visual Studio Community), workload "Desktop development with C++" | https://visualstudio.microsoft.com/downloads/ |
| **Git** (CMake uses it to download ViGEmClient) | https://git-scm.com/download/win |

CMake ships with the Visual Studio C++ workload.

ViGEmBus is no longer actively developed, but it still works on Windows 10 and 11 and is the standard driver for virtual Xbox controllers. It only needs to be installed once.

## Build

Open **"x64 Native Tools Command Prompt for VS 2022"** in the repository folder:

```bat
cmake -S desktop -B build-desktop -A x64
cmake --build build-desktop --config Release
```

The result is `build-desktop\Release\kbm2pad.exe`, a single file with no DLLs to copy.

## Use

1. Run `kbm2pad.exe`. The console shows `Virtual Xbox 360 controller connected.`
   Check with Windows' **Set up USB game controllers** (`joy.cpl`): an "Xbox 360 Controller for Windows" appears.
2. Start the game and click into its window.
3. Press **F12**. Capture turns **ON**: keyboard and mouse now drive the controller and are hidden from Windows and the game.
4. Press **F12** again to get your normal keyboard and mouse back (for example, to alt-tab).

| Key | Action |
|---|---|
| F12 | Capture on/off (never sent to the game) |
| F8 | Mouse aim on/off |
| Page Up / Page Down / End | Sensitivity +10 % / -10 % / reset |
| Ctrl+C or close the window | Quit; the virtual controller is unplugged |

The bottom line of the console shows live stick values, triggers and pressed buttons. You can tune with it before you even open a game.

**Safety:** Ctrl+Alt+Del always works, even while capturing. If anything goes wrong, open Task Manager and end `kbm2pad.exe`. Windows removes its hooks immediately.

## Settings

| File | What |
|---|---|
| `lib/kbm_core/src/mapping_config.h` | Key and mouse mapping, WASD behaviour, mouse-aim tuning. **Shared with the firmware.** |
| `desktop/src/app_config.h` | Capture key, start state, input blocking, tick rate, status line |

Rebuild after editing (`cmake --build build-desktop --config Release`).

## How it works

* **Keyboard, mouse buttons, wheel:** `WH_KEYBOARD_LL` / `WH_MOUSE_LL` hooks. While capturing, the hooks return 1, which stops the event from reaching any program. Keys are identified by **scan code** (physical position) and converted to USB HID codes, the same codes a USB keyboard sends to the RP2040. WASD stays WASD on Romanian, QWERTZ or any other layout, and AltGr's fake Ctrl is filtered out.
* **Mouse motion:** Raw Input, which gives the sensor's true counts without Windows pointer acceleration, the same numbers the firmware reads. If a Windows build stops Raw Input while the hook blocks the mouse, the app detects it and switches to measuring motion in the hook. The console says which source is active.
* **Translation:** a 1 kHz thread (high-resolution waitable timer) runs `InputMapper` from `lib/kbm_core`, which is exactly the code the firmware runs on Core 0.
* **Output:** ViGEmClient plugs a virtual Xbox 360 pad into ViGEmBus and sends updates only when the state changes.
* **No stuck keys:** keys held when capture starts still have their release delivered to Windows, and capture off releases everything on the virtual pad.

## Known limits (and why the hardware stage exists)

* **Games running as administrator:** Windows does not pass input from elevated windows to non-elevated hooks. If the game (or its launcher) runs as admin, run `kbm2pad.exe` as admin too.
* **Anti-cheat:** some online games block or flag virtual controllers and input hooks. Check before using it in competitive play. The hardware bridge is a real USB controller and needs no driver or hook on the PC.
* **Raw mouse in the game:** blocking works at the Windows message level. A game that reads the mouse through Raw Input may still see mouse motion while capturing. Controller-only games ignore the mouse, so this rarely matters. The hardware bridge removes the problem entirely, because the PC never sees the keyboard or mouse.
* **Software timing:** Windows scheduling adds some jitter on top of the 1 ms tick. The RP2040 has dedicated cores and does not have this.

## Stage 2: moving to hardware

Nothing in `lib/kbm_core` changes. The firmware (`src/`) replaces the two platform pieces:

| Desktop (now) | Firmware (later) |
|---|---|
| `input_capture.cpp` (hooks, Raw Input) | `usb_host_handler.cpp` (PIO USB host, Core 1) |
| `input_state.cpp` (mutex) | `shared_input.cpp` (spin lock) |
| `virtual_pad.cpp` (ViGEm) | `xinput_device.cpp` (USB XInput device) |
| `scancode_map.cpp` | not needed: USB keyboards already send HID codes |

Copy your tuned `mapping_config.h` and flash. See the main `README.md` for the hardware build.
