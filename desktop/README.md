# kbm2pad desktop (stage 1: software only)

A Windows app that turns your keyboard and mouse into a **virtual Xbox 360 controller**, with a dark window where you click a button on a drawn controller and press the key you want for it. It needs no hardware. It runs the same translation code (`lib/kbm_core`) as the RP2040 firmware, so the mapping and aim behave the same on the hardware bridge.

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

ViGEmBus is no longer actively developed, but it still works on Windows 10 and 11 and is the standard driver for virtual Xbox controllers. It only needs to be installed once.

## Download

Every push to GitHub builds the app automatically:

1. Open the repository on GitHub, then **Actions**, then the latest **Build** run with a green tick.
2. Under **Artifacts**, download **kbm2pad-windows** and unzip it anywhere (for example `C:\Games\kbm2pad`).

It is a single `kbm2pad.exe` with no DLLs and no installer.

## Build it on your own PC

No GitHub needed: one double-click builds the exe on your machine, in about 20 seconds after the first time.

**Once:** open PowerShell and install the compiler and Git (about 3 GB, takes a while):

```powershell
winget install Microsoft.VisualStudio.2022.BuildTools --override "--quiet --wait --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
winget install Git.Git
```

Then get the code (in a new PowerShell window, so Git is found):

```powershell
git clone -b claude/rp2040-hid-xinput-bridge-yv6nb7 https://github.com/SG-ox/LazyCode.git
```

**Every time:** double-click `build.bat` in the `LazyCode` folder. The result is `dist\kbm2pad.exe`. `build.bat run` builds and starts it; `build.bat clean` starts the build from scratch if something odd happens. Close kbm2pad before building, or the new exe cannot replace it. `git pull` fetches the latest changes.

The app keeps its profiles next to the exe, so the first time copy your `profiles` folder and `settings.json` from your old kbm2pad folder into `dist`.

GitHub still builds every push as well (see Download above), so both ways stay available.

## Use

1. Run `kbm2pad.exe`. The sidebar shows **Controller on, player 1** once the virtual pad is plugged in.
   Check with Windows' **Set up USB game controllers** (`joy.cpl`): an "Xbox 360 Controller for Windows" appears.
2. Start the game and click into its window.
3. Press **F12**. Capture turns **on**: keyboard and mouse now drive the controller and are hidden from Windows and the game.
4. Press **F12** again to get your normal keyboard and mouse back (for example, to alt-tab or to change a setting).

Closing the window quits and unplugs the virtual controller. Only one copy runs at a time: starting it again brings the open window to the front.

**Safety:** Ctrl+Alt+Del always works, even while capturing. If anything goes wrong, open Task Manager and end `kbm2pad.exe`. Windows removes its hooks immediately.

### The window

| Page | What you do there |
|---|---|
| **Buttons & triggers** | A drawing of the controller with a label for every button. Click a button or its label, then **+ Add** and press any key or mouse button (the wheel works too). Each key can be Normal, **Toggle** (press once to hold) or **Turbo** (repeats while held). The Base / Layer 2 / Layer 3 switch at the top edits the layers. Pressed buttons light up live while you play. |
| **Sticks & aim** | WASD keys, opposite-key behaviour, diagonals, walk. Mouse aim: sensitivity, speed for full tilt, anti-deadzone, curve, smoothing, with a live stick view and a response graph. Trigger pull, wheel timing, macro timing, the sensitivity and aim hotkeys. **Advanced** shows every remaining value. |
| **Back paddles** | P1 to P4 on a drawing of the back. Give each a name and a key, and choose what it presses: one button, several together, or a sequence. |
| **All bindings** | Every binding in one table, with a filter. One key can press up to 4 buttons, as Together or Sequence, in any layer. |
| **Profiles & settings** | New, duplicate, rename, import, export, reset and delete profiles. Capture key, input hiding, update rate, start with Windows. |
| **Log** | What the app has been doing, with **Copy all** for bug reports. |

Every change is used at once, even mid-game, and saved automatically. Hover the **?** marks for an explanation of each setting. Ctrl+click a slider to type an exact value.

Default keys (all of them can be changed):

| Key | Action |
|---|---|
| F12 | Capture on/off (never sent to the game) |
| F8 | Mouse aim on/off |
| Page Up / Page Down / End | Sensitivity +10 % / -10 % / reset |

Command line: `kbm2pad.exe --profile "Elden Ring"` starts with that profile, `--minimized` starts minimized (used by "Start with Windows").

## Profiles

On first start the app creates these files next to `kbm2pad.exe` (or in `%APPDATA%\kbm2pad` if that folder is read-only):

```
settings.json          capture key, start state, input blocking, active profile
profiles\Default.json  the mapping and every tuning value
profiles\names.txt     every key, mouse and controller name you can use
```

Everything the window changes is stored in these files, so you never have to open them. They are plain text for anyone who prefers that, or wants to share a profile: **edit one with any text editor and save, and the app reloads it at once**, even while you play. If the file has a mistake, the window shows the line and pauses editing until it is fixed, while the controller keeps the previous version. A typo in one setting only skips that setting, with a warning.

The sections below describe the file format.

### Bindings

```jsonc
"bindings": [
  {"input": "W", "target": "LsUp"},                    // one key, one controller input
  {"input": "Space", "target": "A"},
  {"input": "MouseLeft", "target": "RT"},
  {"input": "WheelUp", "target": "Y"},                 // one tap per wheel notch
  {"input": "Q", "targets": ["LB", "RB"]},             // several buttons together
  {"input": "T", "targets": ["X", "Y"], "mode": "sequence"},  // tap X, then Y
  {"input": "CapsLock", "target": "Layer2"},           // hold for layer 2...
  {"input": "W", "target": "DpadUp", "layer": 2}       // ...where W is D-pad up instead
]
```

* `input`: a key (`A`, `5`, `F12`, `LeftShift`, `Space`, `Numpad7`, ...), a mouse button (`MouseLeft`, `MouseRight`, `MouseMiddle`, `Mouse4`, `Mouse5`) or `WheelUp` / `WheelDown`. Keys are physical positions on a US keyboard, so WASD stays WASD on any layout.
* `target` / `targets`: up to 4 of `A B X Y LB RB LT RT L3 R3 Start Back Guide DpadUp DpadDown DpadLeft DpadRight LsUp LsDown LsLeft LsRight RsUp RsDown RsLeft RsRight Walk ToggleMouseAim SensUp SensDown SensReset Layer2 Layer3`.
* `mode`: `together` (default, hold them all) or `sequence` (tap them one after another; timing in `"macros"`).
* `gap_ms`: for a sequence, the pause between taps for this binding only. Raise it for menus that need time to open, for example `{"input": "G", "targets": ["Back", "X", "Back"], "mode": "sequence", "gap_ms": 300}`.
* `layer`: 2 or 3 makes the binding work only while a `Layer2` / `Layer3` key is held. Keys that have a binding in that layer lose their normal binding while it is held.
* Several inputs can drive the same target.

### Back paddles

`"paddles"` holds P1 to P4, the extra back buttons of an Elite-style controller. They work like bindings with a name:

```json
"paddles": [
  {"paddle": 1, "name": "Jump", "input": "Mouse4", "target": "A"},
  {"paddle": 2, "name": "Slide", "input": "Mouse5", "targets": ["B", "R3"]},
  {"paddle": 3, "name": "Reload swap", "input": "E", "targets": ["X", "Y"], "mode": "sequence"},
  {"paddle": 4, "name": "", "input": ""}
]
```

### Toggle and Turbo

```json
"behaviour": {"LT": "toggle", "A": "turbo"},
"turbo_hz": 15
```

`toggle`: press once to hold the button, press again to let go (handy for aiming or walking). `turbo`: the button repeats `turbo_hz` times per second while held.

### Tuning values

| Section | Setting | Meaning |
|---|---|---|
| `left_stick` | `socd` | Opposite keys held together: `neutral` (stick centres) or `last_input_wins` |
| | `circular_diagonals` | `true`: W+D gives 71 % on each axis like a real stick. `false`: 100 % on both |
| | `full_tilt` | How far a WASD press pushes the stick (0 to 1) |
| | `walk_scale` | Multiplier while `Walk` is held |
| `right_stick` | `sensitivity` | Overall mouse speed (Page Up/Down change it while playing) |
| | `full_scale_cps` | Mouse speed (counts per second) that gives full stick. Lower = faster camera |
| | `y_ratio`, `invert_y` | Vertical speed relative to horizontal, and inversion |
| | `anti_deadzone` | Jump past the game's own stick deadzone. Set it to the game's deadzone (often 0.15 to 0.3) |
| | `deadzone_shape` | `radial` (most games) or `axial` |
| | `max_deflection` | Cap on how far the stick goes, to limit the max turn speed |
| | `curve` | 1 = linear, above 1 = finer aim near centre, below 1 = snappier small moves |
| | `average_ms` | Mouse speed is measured over this much recent movement (default 8). The main cure for a shaky camera: raise it if the camera shakes, lower it if aim feels late |
| | `smoothing_ms` | Extra softening after the averaging (default 2). Lower it if aim feels laggy |
| | `stop_timeout_ms`, `stop_timeout_reports`, `stop_decay_ms` | How quickly the camera stops when the mouse stops |
| | `slow_hold_ms` | Very small movements send a report only every 10 to 40 ms; the stick waits up to this long (default 40) for the next one instead of snapping back to centre. Raise it if micro adjustments jitter |
| | `zero_snap_moving`, `zero_snap_stopping` | Below this, the stick is exactly centred (no drift) |
| | `key_deflection` | How far `RsUp` / `RsDown` / `RsLeft` / `RsRight` keys push the stick |
| | `sensitivity_step`, `_min`, `_max` | Step and limits of the sensitivity hotkeys |
| `triggers` | `pressed_value` | Trigger value (1 to 255) when a key holds LT / RT. Lower it for half-pull |
| `wheel` | `press_ms`, `release_ms`, `max_queued` | Length of each wheel tap, gap between taps, how many notches can queue |
| `macros` | `press_ms`, `gap_ms` | Timing of `sequence` bindings |

### settings.json

| Setting | Default | Meaning |
|---|---|---|
| `active_profile` | `"Default"` | Profile loaded at start |
| `capture_toggle_key` | `"F12"` | Turns capture on/off |
| `start_capturing` | `false` | Start with capture already on |
| `block_input` | `true` | Hide keyboard and mouse from Windows while capturing. `false` is handy for testing |
| `tick_hz` | `1000` | Translation rate |
| `window_width`, `window_height` | `1360`, `860` | Window size, remembered on exit |

The Profiles & settings page changes all of these. Edits to the file by hand apply the next time the app starts.

## How it works

* **Keyboard, mouse buttons, wheel:** `WH_KEYBOARD_LL` / `WH_MOUSE_LL` hooks. While capturing, the hooks return 1, which stops the event from reaching any program. Keys are identified by **scan code** (physical position) and converted to USB HID codes, the same codes a USB keyboard sends to the RP2040. WASD stays WASD on Romanian, QWERTZ or any other layout, and AltGr's fake Ctrl is filtered out.
* **Mouse motion:** Raw Input, which gives the sensor's true counts without Windows pointer acceleration, the same numbers the firmware reads. If a Windows build stops Raw Input while the hook blocks the mouse, the app detects it and switches to measuring motion in the hook. The Log page says which source is active.
* **Translation:** a 1 kHz thread (high-resolution waitable timer) runs `InputMapper` from `lib/kbm_core`, which is exactly the code the firmware runs on Core 0.
* **Output:** ViGEmClient plugs a virtual Xbox 360 pad into ViGEmBus and sends updates only when the state changes.
* **Window:** Dear ImGui on Direct3D 11. It redraws slowly while in the background, so it costs almost nothing while you play. The controller drawings are vector shapes in `src/gui/controller_art.h`, generated by `tools/controller_art.py`.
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

The firmware currently uses the built-in profile (`lib/kbm_core/src/default_profile.cpp`). See the main `README.md` for the hardware build.
