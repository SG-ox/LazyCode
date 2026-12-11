# LazyCode: Keyboard + Mouse to XInput Controller

Play controller-only PC, cloud and emulated games with a keyboard and mouse. The game sees a single **Xbox 360 (XInput) controller**.

The project is built in two stages that share one translation core:

| Stage | What | Folder |
|---|---|---|
| **1. Software** | Windows app: hooks + Raw Input -> virtual Xbox 360 pad (ViGEmBus). No hardware needed. | [`desktop/`](desktop/README.md) |
| **2. Hardware** | RP2040 USB bridge: keyboard + mouse plug into the board, the PC sees a real USB controller. | `src/` (this README) |
| Shared | Mapping tables, WASD logic, mouse-to-stick maths. Identical on both. | `lib/kbm_core/` |

```
LazyCode/
├── lib/kbm_core/src/      shared core: profile.h, default_profile.cpp, input_mapper, stick_translator
├── desktop/               stage 1: Windows app (CMake)
├── src/                   stage 2: RP2040 firmware (PlatformIO)
└── platformio.ini
```

**Start with [`desktop/README.md`](desktop/README.md).** On the PC, a window lets you click a button on a drawn controller and press the key for it; the mapping and aim settings are saved as profile files. The firmware uses the same engine with the built-in profile from `lib/kbm_core/src/default_profile.cpp`.

---

# Stage 2: RP2040 hardware bridge

Firmware for the **Adafruit Feather RP2040 with USB Type A Host** (#5723). Plug a USB hub with a keyboard and mouse into the board's USB-A port. The PC sees a single **wired Xbox 360 controller** (XInput) on the USB-C port.

```
 keyboard ─┐
           ├─ USB 2.0 hub ─► USB-A (PIO USB host, Core 1) ─► RP2040 ─► USB-C (XInput device, Core 0) ─► PC
 mouse ────┘
```

## Hardware pin map (verified against the arduino-pico board variant)

| Function                | GPIO | Variant macro       |
|-------------------------|------|---------------------|
| USB-A D+                | 16   | `PIN_USB_HOST_DP`   |
| USB-A D-                | 17   | `PIN_USB_HOST_DM`   |
| USB-A 5V (VBUS) enable  | 18   | `PIN_5V_EN` (HIGH = on) |
| NeoPixel data           | 21   | `PIN_NEOPIXEL`      |
| NeoPixel power          | 20   | `NEOPIXEL_POWER` (HIGH = on) |
| Debug UART TX (Serial1) | 0    | `PIN_SERIAL1_TX`    |

Pico-PIO-USB requires D- = D+ + 1, which this board satisfies. A `static_assert` checks the variant pins at compile time.

## Build environment

**PlatformIO + Earle Philhower `arduino-pico` core** (via `maxgerhardt/platform-raspberrypi`). This is the cleanest option: the core bundles Adafruit TinyUSB with both device and PIO host support in one stack, has an official board definition for this Feather, and runs `setup1()/loop1()` on Core 1 without extra code.

Key settings in `platformio.ini`:

| Setting | Why |
|---|---|
| `board = adafruit_feather_usb_host` | Pins, 8 MB flash, boot2 for this board |
| `board_build.f_cpu = 120000000L` | PIO USB needs a multiple of 12 MHz |
| `-DUSE_TINYUSB` | Adafruit TinyUSB instead of the Pico SDK USB stack |
| `lib_deps = sekigon-gonnoc/Pico PIO USB` | When `pio_usb.h` is visible, the bundled `tusb_config_rp2040.h` sets `CFG_TUH_RPI_PIO_USB=1` (host on rhport 1) |

The bundled TinyUSB config already gives `CFG_TUH_HUB=1`, `CFG_TUH_DEVICE_MAX=4` (hub + 3 devices) and `CFG_TUH_HID=12` interfaces, enough for a hub, a gaming keyboard and a gaming mouse.

### Build and flash

```bash
pip install platformio
pio run                       # build
# The firmware has no USB serial port, so enter the bootloader by hand:
# hold BOOT, tap RESET, release BOOT, then:
pio run -t upload             # uses picotool
```

You can also drag `.pio/build/feather_usb_host/firmware.uf2` onto the `RPI-RP2` drive.

Debug log: connect a 3.3 V USB-UART to **TX (GPIO0)** and GND, 115200 8N1. Set `cfg::DEBUG_UART = false` to turn it off.

## How the XInput device is built

TinyUSB has no XInput class, so the firmware adds one (`src/xinput_device.cpp`):

1. **Descriptor.** `XInputInterface` derives from `Adafruit_USBD_Interface`. `TinyUSBDevice.addInterface()` calls it to allocate interface 0, EP `0x81` IN and EP `0x01` OUT, then writes:
   * Interface: class `0xFF`, subclass `0x5D`, protocol `0x01` (wired Xbox 360 pad), 2 endpoints
   * The undocumented 17-byte `0x21` descriptor from a real wired pad, patched with our endpoint addresses
   * EP IN: interrupt, 32 bytes, `bInterval = 1` (1000 Hz reports)
   * EP OUT: interrupt, 32 bytes, `bInterval = 8` (rumble and LED commands)
2. **Class driver.** `usbd_app_driver_get_cb()` (weak in TinyUSB) is overridden to register an application driver. TinyUSB probes app drivers before its built-in vendor driver, so our `open()` claims the `0xFF/0x5D/0x01` interface, opens both endpoints and arms the OUT endpoint.
3. **Single interface.** arduino-pico starts TinyUSB with a CDC serial port before `setup()`. `xinput::begin()` detaches, calls `clearConfiguration()` (which removes CDC), sets VID/PID `045E:028E` and bcdDevice `0x0114`, adds the XInput interface and re-attaches. Windows loads the in-box `xusb22.sys`, so no driver install is needed.
4. **Reports.** The 20-byte report (`00 14 wButtons LT RT LX LY RX RY + 6 reserved`) is sent from `loop()` whenever it changes and the endpoint is free. On arduino-pico, `tud_task()` runs from a software IRQ on Core 0, so `send()` takes the core's `__usb_mutex` with `mutex_try_enter` (never blocks) before `usbd_edpt_claim` + `usbd_edpt_xfer`.
5. **Rumble/LED.** OUT packets are parsed (`00 08 00 big small` and `01 03 pattern`) and exposed through `xinput::rumble_large()` and related functions for future use.

## Architecture

| Core | Runs | Files |
|---|---|---|
| Core 1 | PIO USB host (`tuh_task`), hub enumeration, HID report parsing | `usb_host_handler.*`, `hid_report_parser.*` |
| Core 0 | 1 kHz translation tick, XInput device, NeoPixel | `main.cpp`, `xinput_device.*`, `status_led.*`, plus `lib/kbm_core` (`input_mapper.*`, `stick_translator.*`) |
| Shared | Cross-core hand-off | `shared_input.*` |
| Config | Pins, USB identity, LED | `src/config.h` |
| Config | Mapping and aim tuning: types in `profile.h`, built-in values in `default_profile.cpp` (shared with the desktop app) | `lib/kbm_core/src/` |

**Thread-safe hand-off (`shared_input`).** Key bitmap, mouse buttons and device counts are level state, so Core 1 just overwrites them. Mouse motion and wheel are **accumulated** by Core 1 and drained by Core 0 in `take()`. A double buffer would drop counts if Core 1 wrote twice between reads, so accumulators are the correct choice for relative devices. A single hardware spin lock (`critical_section_t`) guards both. Each critical section is a few word copies and takes well under 1 µs.

**HID parsing.** Interfaces are put in **report protocol** and their report descriptors are parsed (`hid_report_parser.cpp`). This matters because boot protocol clips mouse deltas to ±127 per poll, which a high-DPI 1000 Hz mouse exceeds during fast flicks. The parser finds buttons, 8/12/16-bit X/Y and wheel fields, modifier bits, 6KRO arrays and NKRO bitmaps, including report-ID devices. If a descriptor is larger than TinyUSB's 256-byte enumeration buffer or cannot be understood, boot-capable interfaces fall back to boot protocol automatically.

**1000 Hz polling.** Pico-PIO-USB generates the 1 ms SOF from a hardware alarm on Core 1, and nothing else runs on Core 1. Each report callback re-arms its endpoint at once, so every frame is polled for devices with `bInterval = 1`, including through the hub.

## Default mapping

| Input | XInput |
|---|---|
| W A S D | Left stick (SOCD neutral, circular diagonals) |
| Left Alt (hold) | Walk: left stick at 50 % |
| Mouse movement | Right stick |
| Left click / Right click | RT / LT |
| Middle click, V | R3 |
| Mouse back / forward | LB / RB |
| Wheel up / down | Y / D-pad down (one tap per detent) |
| Space | A |
| Left Ctrl, C, Backspace | B |
| R, E | X |
| F | Y |
| Q / G | LB / RB |
| Z / X | LT / RT |
| Left Shift | L3 |
| Esc, Enter | Start |
| Tab, M | Back |
| Home | Guide |
| Arrow keys, 1-4 | D-pad |
| I J K L | Right stick, digital (adds to mouse) |
| F8 | Toggle mouse aim on/off (LED turns purple) |
| Page Up / Page Down / End | Sensitivity +10 % / -10 % / reset |

For the firmware, edit the `KEYS` and `MOUSE` tables in `lib/kbm_core/src/default_profile.cpp`. Several keys can drive the same target. On the PC, the same mapping is the `Default` profile, which you can edit without rebuilding (see `desktop/README.md`).

## Mouse-to-stick tuning (`cfg::StickTuning`, `right_stick` in a profile)

The pipeline in `lib/kbm_core/src/stick_translator.cpp`:

1. **Interval-aware velocity.** Counts are divided by the time since the previous report, not by the tick length, and held until the next report. A 125 Hz mouse and a 1000 Hz mouse moving at the same hand speed produce the same flat stick value, with no 8 ms sawtooth.
2. **Stop detection.** After `max(stop_timeout_ms, stop_timeout_reports x measured report interval)` without motion, the held velocity drops to 0.
3. **Smoothing.** A first-order low-pass (`smoothing_ms`), or `stop_decay_ms` while stopping.
4. **Normalise.** `speed x sensitivity / full_scale_cps`, with `y_ratio` and `invert_y`.
5. **Zero snap.** Below `zero_snap_*` the output is exactly 0, so the camera never drifts.
6. **Curve, anti-deadzone, cap.** `out = anti_deadzone + (max_deflection - anti_deadzone) x min(mag, 1) ^ curve_exponent`. This is applied radially (direction preserved) or per axis (`deadzone_shape: axial`).

Measured on the host with the real translator code (default settings, 2000 counts/s):

| Case | Right stick X |
|---|---|
| 1000 Hz mouse, steady | 17039, flat |
| 125 Hz mouse, steady | 17039, flat |
| 1 count micro-move | 7608 (above the 20 % game deadzone) |
| Stop, 1000 Hz | exactly 0 after about 10 ms |
| Stop, 125 Hz | exactly 0 after about 27 ms |

Tuning order:
1. Set `anti_deadzone` to the game's stick deadzone. Raise it until tiny mouse movements turn the camera, and stop before the camera creeps.
2. Set `max_deflection` below 1.0 if full stick turns faster than you want.
3. Adjust `full_scale_cps` (or Page Up/Down at runtime) for overall speed.
4. Use `curve` (`curve_exponent`) > 1 for finer aim near center, or < 1 for snappier small movements.
5. Raise `smoothing_ms` if the camera looks jittery, lower it if it feels laggy.

## Status LED

| Colour | Meaning |
|---|---|
| Red | Nothing on the USB-A port |
| Yellow | Hub only, or only a keyboard or only a mouse |
| Green | Keyboard and mouse active |
| Purple | Mouse aim paused (F8) |
| Blinking | The PC has not configured the XInput pad yet |

The NeoPixel is bit-banged with cycle-accurate timing from RAM rather than driven by PIO, because Pico-PIO-USB already uses both PIO blocks.

## Notes and limits

* Up to 3 devices behind one hub (`CFG_TUH_DEVICE_MAX = 4` includes the hub). Use a simple USB 2.0 hub, and a powered one if your devices have heavy RGB lighting.
* Mouse-to-stick is an approximation: a stick sets turn **speed**, a mouse sets **position**. Expect it to feel like a very responsive controller, not like native mouse aim.
* The default VID/PID matches the wired Xbox 360 controller so Windows uses its in-box driver. Change `DEV_VID` / `DEV_PID` in `config.h` if you prefer your own IDs (interface class `0xFF/0x5D/0x01` still binds `xusb22` on most systems).
* Some online games forbid input converters in their terms of service. Check before using this in competitive play.
