#include "status_led.h"

#include <Arduino.h>
#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "hardware/sync.h"
#include "pico/platform.h"

#include "config.h"

namespace {

uint32_t g_t0h, g_t0l, g_t1h, g_t1l;  // phase lengths in CPU cycles
uint32_t g_last_grb = 0xFFFFFFFF;

uint32_t ns_to_cycles(uint32_t ns) {
  return (uint32_t)(((uint64_t)clock_get_hz(clk_sys) * ns) / 1000000000ull);
}

// Runs from RAM so flash (XIP) cache misses cannot stretch the pulses.
void __not_in_flash_func(write_grb)(uint32_t grb) {
  const uint32_t mask = 1u << cfg::PIN_PIXEL;
  const uint32_t irq = save_and_disable_interrupts();
  for (int i = 23; i >= 0; i--) {
    if (grb & (1u << i)) {
      sio_hw->gpio_set = mask; busy_wait_at_least_cycles(g_t1h);
      sio_hw->gpio_clr = mask; busy_wait_at_least_cycles(g_t1l);
    } else {
      sio_hw->gpio_set = mask; busy_wait_at_least_cycles(g_t0h);
      sio_hw->gpio_clr = mask; busy_wait_at_least_cycles(g_t0l);
    }
  }
  restore_interrupts(irq);
  // >= 50 us low latches the colour; the next update is 20 ms away anyway.
}

uint8_t scale(uint8_t c) { return (uint8_t)((c * (uint16_t)cfg::LED_BRIGHTNESS) / 255u); }

void show(cfg::Rgb c) {
  const uint32_t grb = ((uint32_t)scale(c.g) << 16) | ((uint32_t)scale(c.r) << 8) | scale(c.b);
  if (grb == g_last_grb) return;
  g_last_grb = grb;
  write_grb(grb);
}

}  // namespace

namespace status_led {

void begin() {
  pinMode(cfg::PIN_PIXEL_PWR, OUTPUT);
  digitalWrite(cfg::PIN_PIXEL_PWR, HIGH);
  gpio_init(cfg::PIN_PIXEL);
  gpio_set_dir(cfg::PIN_PIXEL, GPIO_OUT);
  gpio_put(cfg::PIN_PIXEL, 0);

  // WS2812B timing (datasheet +-150 ns): 0 = 350/800 ns, 1 = 700/600 ns.
  // The loop overhead only lengthens the low phases, which are tolerant.
  g_t0h = ns_to_cycles(350);
  g_t0l = ns_to_cycles(800);
  g_t1h = ns_to_cycles(700);
  g_t1l = ns_to_cycles(600);

  delay(1);
  show(cfg::LED_NO_DEVICES);
}

void update(uint8_t keyboards, uint8_t mice, uint8_t usb_devices,
            bool pc_connected, bool aim_enabled, uint32_t now_ms) {
  cfg::Rgb c;
  if (keyboards == 0 && mice == 0 && usb_devices == 0) c = cfg::LED_NO_DEVICES;
  else if (keyboards > 0 && mice > 0)                 c = aim_enabled ? cfg::LED_READY : cfg::LED_AIM_PAUSED;
  else                                                c = cfg::LED_PARTIAL;

  // Blink at 2 Hz until the PC has enumerated the XInput pad.
  if (!pc_connected && ((now_ms / 250) & 1)) c = {0, 0, 0};
  show(c);
}

}  // namespace status_led
