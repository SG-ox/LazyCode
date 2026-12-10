// =============================================================================
//  usb_host_handler.cpp : Core 1 PIO USB host + HID report handling.
//
//  Timing notes
//  ------------
//  * Pico-PIO-USB generates the 1 ms Full Speed frame (SOF) from a hardware
//    alarm on the core that called USBHost.begin(), i.e. Core 1. Nothing else
//    runs on Core 1, so frame timing has essentially zero jitter.
//  * Interrupt IN endpoints are polled at the device's bInterval. Gaming mice
//    and keyboards advertise bInterval = 1, which gives 1000 Hz polling,
//    including through a hub (low-speed devices behind the hub are handled by
//    PIO USB's PRE-packet support).
//  * Each report callback re-arms the endpoint immediately with
//    tuh_hid_receive_report() so no frame is missed.
// =============================================================================
#include "usb_host_handler.h"

#include <Arduino.h>
#include <Adafruit_TinyUSB.h>
#include <string.h>
#include "pio_usb.h"
#include "hardware/clocks.h"

#include "config.h"
#include "debug_log.h"
#include "hid_report_parser.h"
#include "shared_input.h"

static_assert(cfg::PIN_HOST_DM == cfg::PIN_HOST_DP + 1,
              "Pico-PIO-USB (DPDM pinout) requires D- = D+ + 1");
#if defined(PIN_USB_HOST_DP)
static_assert(PIN_USB_HOST_DP == cfg::PIN_HOST_DP, "board variant D+ pin mismatch");
static_assert(PIN_5V_EN == cfg::PIN_HOST_5V, "board variant 5V enable pin mismatch");
#endif

// rhport 1 = PIO USB host. rhport 0 is the native USB device (XInput).
Adafruit_USBH_Host USBHost;

namespace {

struct HidSlot {
  bool    in_use = false;
  uint8_t dev_addr = 0;
  uint8_t idx = 0;
  hid::InterfaceLayout layout;
  uint32_t kb_keys[hid::InterfaceLayout::MAX_KEYBOARDS][KEY_BITMAP_WORDS];
  uint8_t  mouse_buttons[hid::InterfaceLayout::MAX_MICE];
};

HidSlot g_slots[CFG_TUH_HID];
uint8_t g_usb_devices = 0;  // every mounted device, hubs included

HidSlot* find_slot(uint8_t addr, uint8_t idx) {
  for (auto& s : g_slots)
    if (s.in_use && s.dev_addr == addr && s.idx == idx) return &s;
  return nullptr;
}

HidSlot* alloc_slot(uint8_t addr, uint8_t idx) {
  if (HidSlot* s = find_slot(addr, idx)) return s;
  for (auto& s : g_slots) {
    if (!s.in_use) {
      s = HidSlot{};
      memset(s.kb_keys, 0, sizeof(s.kb_keys));
      memset(s.mouse_buttons, 0, sizeof(s.mouse_buttons));
      s.in_use = true;
      s.dev_addr = addr;
      s.idx = idx;
      return &s;
    }
  }
  return nullptr;
}

// Merge every slot into one keyboard bitmap / one mouse button byte and
// publish them, together with the device counts used by the status LED.
void publish_levels() {
  uint32_t keys[KEY_BITMAP_WORDS] = {};
  uint8_t  buttons = 0;
  uint32_t kb_devs = 0, mouse_devs = 0;  // bitmask of device addresses

  for (const auto& s : g_slots) {
    if (!s.in_use) continue;
    for (int k = 0; k < s.layout.keyboard_count; k++)
      for (int w = 0; w < KEY_BITMAP_WORDS; w++) keys[w] |= s.kb_keys[k][w];
    for (int m = 0; m < s.layout.mouse_count; m++) buttons |= s.mouse_buttons[m];
    if (s.layout.has_keyboard()) kb_devs |= 1u << (s.dev_addr & 31);
    if (s.layout.has_mouse())    mouse_devs |= 1u << (s.dev_addr & 31);
  }

  shared_input::set_keys(keys);
  shared_input::set_mouse_buttons(buttons);
  shared_input::set_device_counts((uint8_t)__builtin_popcount(kb_devs),
                                  (uint8_t)__builtin_popcount(mouse_devs),
                                  g_usb_devices);
}

inline void set_key(uint32_t* bm, uint8_t usage) { bm[usage >> 5] |= 1u << (usage & 31); }

// Returns true if the keyboard bitmap changed.
bool decode_keyboard(const hid::KeyboardLayout& kb, const uint8_t* d, size_t n, uint32_t* out) {
  uint32_t bm[KEY_BITMAP_WORDS] = {};

  for (int r = 0; r < kb.range_count; r++) {
    const auto& range = kb.ranges[r];
    for (uint16_t b = 0; b < range.count; b++) {
      if (hid::read_bit(d, n, range.bit_offset + b)) {
        unsigned usage = range.first_usage + b;
        if (usage <= 0xFF) set_key(bm, (uint8_t)usage);
      }
    }
  }

  for (int a = 0; a < kb.array_count; a++) {
    const auto& arr = kb.arrays[a];
    for (uint8_t j = 0; j < arr.count; j++) {
      uint32_t code = hid::read_bits(d, n, arr.bit_offset + j * arr.bit_size, arr.bit_size);
      if (code == 0) continue;
      uint32_t usage = arr.usage_min + code;
      // 0x01..0x03 = ErrorRollOver / POSTFail / ErrorUndefined: the keyboard
      // cannot report the real state, keep the previous one.
      if (usage >= 0x01 && usage <= 0x03) return false;
      if (usage <= 0xFF) set_key(bm, (uint8_t)usage);
    }
  }

  if (memcmp(bm, out, sizeof(bm)) == 0) return false;
  memcpy(out, bm, sizeof(bm));
  return true;
}

void process_report(HidSlot& s, const uint8_t* report, uint16_t len) {
  const uint8_t* d = report;
  size_t n = len;
  uint8_t rid = 0;
  if (s.layout.uses_report_ids) {
    if (n == 0) return;
    rid = d[0];
    d++;
    n--;
  }

  bool levels_changed = false;

  for (int m = 0; m < s.layout.mouse_count; m++) {
    const auto& ml = s.layout.mice[m];
    if (ml.report_id != rid) continue;

    uint8_t btn = 0;
    for (int b = 0; b < ml.button_count; b++)
      if (hid::read_bit(d, n, ml.button_bit[b])) btn |= (uint8_t)(1u << b);

    const int32_t dx = hid::read_field(d, n, ml.x);
    const int32_t dy = hid::read_field(d, n, ml.y);
    const int32_t wh = hid::read_field(d, n, ml.wheel);
    if (dx || dy || wh) shared_input::add_mouse_motion(dx, dy, wh);

    if (btn != s.mouse_buttons[m]) {
      s.mouse_buttons[m] = btn;
      levels_changed = true;
    }
  }

  for (int k = 0; k < s.layout.keyboard_count; k++) {
    const auto& kl = s.layout.keyboards[k];
    if (kl.report_id != rid) continue;
    levels_changed |= decode_keyboard(kl, d, n, s.kb_keys[k]);
  }

  if (levels_changed) publish_levels();
}

}  // namespace

// -----------------------------------------------------------------------------
//  TinyUSB host callbacks (all run on Core 1 inside tuh_task())
// -----------------------------------------------------------------------------
extern "C" {

void tuh_mount_cb(uint8_t dev_addr) {
  g_usb_devices++;
  uint16_t vid = 0, pid = 0;
  tuh_vid_pid_get(dev_addr, &vid, &pid);
  LOG("[host] device %u mounted %04x:%04x\r\n", dev_addr, vid, pid);
  publish_levels();
}

void tuh_umount_cb(uint8_t dev_addr) {
  if (g_usb_devices) g_usb_devices--;
  LOG("[host] device %u removed\r\n", dev_addr);
  publish_levels();
}

void tuh_hid_mount_cb(uint8_t dev_addr, uint8_t idx, const uint8_t* desc, uint16_t desc_len) {
  HidSlot* s = alloc_slot(dev_addr, idx);
  if (!s) {
    LOG("[host] no free HID slot for %u/%u\r\n", dev_addr, idx);
    return;
  }

  const uint8_t itf_proto = tuh_hid_interface_protocol(dev_addr, idx);
  const bool parsed = desc && desc_len && hid::parse_report_descriptor(desc, desc_len, s->layout);

  if (parsed) {
    LOG("[host] hid %u/%u report proto: %u mouse, %u kbd layouts%s\r\n", dev_addr, idx,
        s->layout.mouse_count, s->layout.keyboard_count,
        s->layout.uses_report_ids ? " (report IDs)" : "");
    tuh_hid_receive_report(dev_addr, idx);
  } else if (itf_proto == HID_ITF_PROTOCOL_KEYBOARD || itf_proto == HID_ITF_PROTOCOL_MOUSE) {
    // Descriptor too large for the enumeration buffer, or a layout we do not
    // understand: switch this interface to boot protocol, which has a fixed
    // format. Reports start once the SET_PROTOCOL request has completed.
    if (itf_proto == HID_ITF_PROTOCOL_KEYBOARD) hid::make_boot_keyboard(s->layout);
    else hid::make_boot_mouse(s->layout);
    LOG("[host] hid %u/%u fallback to boot %s\r\n", dev_addr, idx,
        itf_proto == HID_ITF_PROTOCOL_KEYBOARD ? "keyboard" : "mouse");
    if (!tuh_hid_set_protocol(dev_addr, idx, HID_PROTOCOL_BOOT))
      tuh_hid_receive_report(dev_addr, idx);
  } else {
    // Consumer control, vendor macro interface, etc. Not needed.
    s->in_use = false;
    return;
  }
  publish_levels();
}

void tuh_hid_set_protocol_complete_cb(uint8_t dev_addr, uint8_t idx, uint8_t protocol) {
  (void)protocol;
  tuh_hid_receive_report(dev_addr, idx);
}

void tuh_hid_umount_cb(uint8_t dev_addr, uint8_t idx) {
  if (HidSlot* s = find_slot(dev_addr, idx)) {
    const bool was_mouse = s->layout.has_mouse();
    s->in_use = false;
    publish_levels();
    if (was_mouse) shared_input::clear_motion();
  }
}

void tuh_hid_report_received_cb(uint8_t dev_addr, uint8_t idx, const uint8_t* report, uint16_t len) {
  if (HidSlot* s = find_slot(dev_addr, idx)) process_report(*s, report, len);
  tuh_hid_receive_report(dev_addr, idx);  // re-arm right away for the next frame
}

}  // extern "C"

// -----------------------------------------------------------------------------
namespace usb_host {

void begin() {
  // Core 0 owns initialisation of the shared state and the debug UART.
  while (!shared_input::ready()) tight_loop_contents();

  const uint32_t cpu_hz = clock_get_hz(clk_sys);
  if (cpu_hz % 12000000u != 0) {
    LOG("[host] FATAL: CPU clock %lu Hz is not a multiple of 12 MHz, PIO USB disabled\r\n",
        (unsigned long)cpu_hz);
    return;
  }

  // Turn on VBUS for the USB-A port (hub / keyboard / mouse power).
  pinMode(cfg::PIN_HOST_5V, OUTPUT);
  digitalWrite(cfg::PIN_HOST_5V, HIGH);

  pio_usb_configuration_t pio_cfg = PIO_USB_DEFAULT_CONFIG;
  pio_cfg.pin_dp = cfg::PIN_HOST_DP;        // D- is implicitly D+ + 1 (GPIO17)
  pio_cfg.pinout = PIO_USB_PINOUT_DPDM;
  USBHost.configure_pio_usb(1, &pio_cfg);

  // Ask every HID interface for its native REPORT protocol (full resolution).
  tuh_hid_set_default_protocol(HID_PROTOCOL_REPORT);

  USBHost.begin(1);
  LOG("[host] PIO USB host running on core 1 (D+ GPIO%u, D- GPIO%u, 5V_EN GPIO%u)\r\n",
      cfg::PIN_HOST_DP, cfg::PIN_HOST_DM, cfg::PIN_HOST_5V);
}

void task() {
  USBHost.task();
}

}  // namespace usb_host
