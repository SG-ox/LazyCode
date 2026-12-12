# kbm2pad (LazyCode)

Keyboard and mouse to Xbox controller. Two products share one engine:

* `desktop/`: Windows app (C++17, Dear ImGui + Direct3D 11, ViGEmBus virtual Xbox 360 pad).
  This is what the owner uses day to day. `desktop/README.md` documents it for users.
* `src/` + `platformio.ini`: RP2040 firmware (Adafruit Feather RP2040 USB Host). The PC never sees
  the keyboard and mouse, so it also fixes what software cannot (games reading Raw Input).
* `lib/kbm_core/`: shared engine. `profile.h` (bindings, layers, Toggle/Turbo, sequences,
  StickTuning), `input_mapper.*`, `stick_translator.*` (mouse to right stick), `default_profile.cpp`.

## Build and run (Windows)

* `build.bat` (repo root): finds VS 2022 Build Tools, builds, copies to `dist\kbm2pad.exe`.
  `build.bat run` builds and starts it, `build.bat clean` rebuilds from scratch.
  Close kbm2pad first or the copy fails.
* Profiles and `settings.json` live next to the exe (`dist\profiles\...`). The Log page in the app
  shows what happened; the sidebar says whether games can still see the mouse.
* Firmware: `pio run` (PlatformIO).
* GitHub Actions (`.github/workflows/build.yml`) builds both on every push: artifacts
  `kbm2pad-windows` and `kbm2pad-firmware`.

## Conventions

* Commit as the owner, with no co-author line:
  `git -c user.name="SG-ox" -c user.email="n44h6wbnb8@privaterelay.appleid.com" commit`
* Never use em dashes, in code, docs or messages.
* Work on branch `claude/rp2040-hid-xinput-bridge-yv6nb7` unless told otherwise. No pull requests
  unless asked. Do not name new branches after the assistant.
* Keep the MSVC build at zero warnings. Windows headers define `small` as a macro: do not use it
  as an identifier.
* Changes to `lib/kbm_core` affect the firmware too: run `pio run` after them.

## Aim tuning notes (stick_translator)

Mouse speed is averaged over the latest reports covering `average_ms` (8). Pauses up to 16 ms count
as late delivery from Windows, not a stop. Slow movement holds the stick up to `slow_hold_ms` (40)
between reports instead of centring. Response curves below 1 amplify jitter on micro movements.

## Owner's setup

Fortnite, Zero Build, Builder Pro controller preset, 1600 DPI mouse. Their profile is
`Fortnite Builder Pro.json` (G drops via View, X, View with `gap_ms` 300; Mouse 4 toggles car mode,
layer 2). Fortnite still sees mouse movement through Raw Input while capturing; only the hardware
bridge removes that. Epic treats input converters as cheating: the owner has been told.
