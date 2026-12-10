// =============================================================================
//  KBM -> XInput bridge for the Adafruit Feather RP2040 with USB Type A Host
//
//    USB-A (PIO USB host, Core 1)  : hub + keyboard + mouse
//    USB-C (native USB device, Core 0) : emulated Xbox 360 controller
//
//  Core 0  setup()/loop()  : XInput device, 1 kHz translation tick, status LED
//  Core 1  setup1()/loop1(): PIO USB host stack only (tuh_task), HID parsing
//
//  Data flows Core 1 -> Core 0 through shared_input (spin-lock guarded,
//  motion accumulated so no mouse counts are ever lost).
// =============================================================================
#include <Arduino.h>
#include <Adafruit_TinyUSB.h>

#include "config.h"
#include "debug_log.h"
#include "input_mapper.h"
#include "shared_input.h"
#include "status_led.h"
#include "usb_host_handler.h"
#include "xinput_device.h"

namespace {

InputMapper   g_mapper;
InputSnapshot g_snap{};
XInputReport  g_pending;       // latest computed report
XInputReport  g_sent;          // last report the PC actually received
bool          g_have_sent = false;
uint64_t      g_last_tick_us = 0;
uint32_t      g_last_led_ms = 0;
uint32_t      g_last_reports = 0;

}  // namespace

// =============================================================================
//  Core 0
// =============================================================================
void setup() {
  if (cfg::DEBUG_UART) {
    Serial1.begin(115200);
    LOG("\r\n[boot] KBM XInput bridge, clk %lu Hz\r\n", (unsigned long)F_CPU);
  }

  status_led::begin();

  // Shared state must exist before Core 1 touches it; Core 1 spins on ready().
  shared_input::init();

  // Replace the default CDC device with a single XInput interface.
  xinput::begin();

  g_last_tick_us = time_us_64();
}

void loop() {
  // Process USB device events now (they also run from the USB IRQ).
  TinyUSB_Device_Task();

  const uint64_t now_us = time_us_64();
  const uint32_t now_ms = (uint32_t)(now_us / 1000);

  // ---- Fixed-rate translation tick (1 kHz) ----
  if (now_us - g_last_tick_us >= cfg::TRANSLATE_TICK_US) {
    float dt = (float)(now_us - g_last_tick_us) * 1e-6f;
    if (dt > 0.02f) dt = 0.02f;  // after a stall, do not fake a huge velocity
    g_last_tick_us = now_us;

    shared_input::take(g_snap);
    g_pending = g_mapper.update(g_snap, dt, now_ms);

    // Any new input while the PC sleeps -> ask it to wake up.
    if (g_snap.reports != g_last_reports) {
      g_last_reports = g_snap.reports;
      if (tud_suspended()) xinput::wake_host();
    }
  }

  // ---- Send whenever the state changed and the IN endpoint is free ----
  if (!g_have_sent || g_pending != g_sent) {
    if (xinput::send(g_pending)) {
      g_sent = g_pending;
      g_have_sent = true;
    }
  }
  if (!xinput::ready()) g_have_sent = false;  // resend full state after re-enumeration

  // ---- Status LED ----
  if (now_ms - g_last_led_ms >= cfg::LED_UPDATE_MS) {
    g_last_led_ms = now_ms;
    status_led::update(g_snap.keyboards, g_snap.mice, g_snap.usb_devices,
                       xinput::ready(), g_mapper.mouse_aim_enabled(), now_ms);
  }
}

// =============================================================================
//  Core 1 : nothing but the USB host stack
// =============================================================================
void setup1() {
  usb_host::begin();
}

void loop1() {
  usb_host::task();
}
