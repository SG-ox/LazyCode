#include "xinput_device.h"

#include <Arduino.h>
#include <Adafruit_TinyUSB.h>
#include <string.h>
#include "device/usbd_pvt.h"
#include "pico/mutex.h"

#include "config.h"
#include "debug_log.h"

// Global USB mutex from Adafruit_TinyUSB_rp2040.cpp. On arduino-pico, tud_task()
// runs from a software IRQ on Core 0; holding this mutex while we touch the
// device stack from loop() keeps the two from racing.
extern mutex_t __usb_mutex;

bool XInputReport::operator==(const XInputReport& o) const {
  return memcmp(this, &o, sizeof(XInputReport)) == 0;
}

namespace {

constexpr uint8_t XINPUT_ITF_CLASS    = 0xFF;  // vendor specific
constexpr uint8_t XINPUT_ITF_SUBCLASS = 0x5D;  // Xbox 360 controller
constexpr uint8_t XINPUT_ITF_PROTOCOL = 0x01;  // wired gamepad
constexpr uint8_t XINPUT_EP_SIZE      = 32;
constexpr uint16_t XINPUT_DESC_LEN    = 9 + 17 + 7 + 7;

constexpr uint8_t RHPORT = 0;  // native USB controller

// Driver state (written from the USB task IRQ, read from loop()).
volatile uint8_t s_ep_in  = 0;
volatile uint8_t s_ep_out = 0;
volatile uint8_t s_rumble_large = 0, s_rumble_small = 0, s_led = 0;

CFG_TUSB_MEM_ALIGN uint8_t s_tx_buf[sizeof(XInputReport)];
CFG_TUSB_MEM_ALIGN uint8_t s_rx_buf[XINPUT_EP_SIZE];

// -----------------------------------------------------------------------------
//  Configuration descriptor fragment
// -----------------------------------------------------------------------------
class XInputInterface : public Adafruit_USBD_Interface {
 public:
  uint16_t getInterfaceDescriptor(uint8_t /*itfnum_deprecated*/, uint8_t* buf,
                                  uint16_t bufsize) override {
    if (!buf) return XINPUT_DESC_LEN;  // length query only
    if (bufsize < XINPUT_DESC_LEN) return 0;

    const uint8_t itf    = TinyUSBDevice.allocInterface(1);
    const uint8_t ep_in  = TinyUSBDevice.allocEndpoint(TUSB_DIR_IN);
    const uint8_t ep_out = TinyUSBDevice.allocEndpoint(TUSB_DIR_OUT);

    const uint8_t desc[XINPUT_DESC_LEN] = {
      // Interface 0: 2 endpoints, vendor class 0xFF / 0x5D / 0x01
      9, TUSB_DESC_INTERFACE, itf, 0, 2,
      XINPUT_ITF_CLASS, XINPUT_ITF_SUBCLASS, XINPUT_ITF_PROTOCOL, 0,

      // Undocumented Xbox 360 "gamepad" class descriptor (type 0x21) copied
      // from a genuine wired controller. Bytes 6 and 12 name the IN and OUT
      // endpoints, so they are patched with the ones we were given.
      0x11, 0x21, 0x00, 0x01, 0x01, 0x25, ep_in, 0x14, 0x00, 0x00,
      0x00, 0x00, 0x13, ep_out, 0x08, 0x00, 0x00,

      // EP IN: interrupt, 32 bytes, 1 ms -> 1000 Hz report rate
      7, TUSB_DESC_ENDPOINT, ep_in, TUSB_XFER_INTERRUPT,
      XINPUT_EP_SIZE, 0, cfg::XINPUT_IN_INTERVAL_MS,

      // EP OUT: interrupt, 32 bytes (rumble / LED commands from the PC)
      7, TUSB_DESC_ENDPOINT, ep_out, TUSB_XFER_INTERRUPT,
      XINPUT_EP_SIZE, 0, cfg::XINPUT_OUT_INTERVAL_MS,
    };
    memcpy(buf, desc, sizeof(desc));
    return sizeof(desc);
  }
};

XInputInterface g_xinput_itf;

// -----------------------------------------------------------------------------
//  TinyUSB application class driver
// -----------------------------------------------------------------------------
void drv_init(void) {}
bool drv_deinit(void) { return true; }

void drv_reset(uint8_t rhport) {
  (void)rhport;
  s_ep_in = 0;
  s_ep_out = 0;
}

uint16_t drv_open(uint8_t rhport, tusb_desc_interface_t const* itf, uint16_t max_len) {
  TU_VERIFY(itf->bInterfaceClass == XINPUT_ITF_CLASS &&
            itf->bInterfaceSubClass == XINPUT_ITF_SUBCLASS &&
            itf->bInterfaceProtocol == XINPUT_ITF_PROTOCOL, 0);

  uint16_t drv_len = sizeof(tusb_desc_interface_t);
  uint8_t const* p = tu_desc_next(itf);
  uint8_t found = 0;

  // Walk the 0x21 class descriptor and both endpoint descriptors.
  while (found < itf->bNumEndpoints && drv_len < max_len) {
    if (tu_desc_type(p) == TUSB_DESC_ENDPOINT) {
      auto const* ep = (tusb_desc_endpoint_t const*)p;
      TU_ASSERT(usbd_edpt_open(rhport, ep), 0);
      if (tu_edpt_dir(ep->bEndpointAddress) == TUSB_DIR_IN) s_ep_in = ep->bEndpointAddress;
      else s_ep_out = ep->bEndpointAddress;
      found++;
    }
    drv_len += tu_desc_len(p);
    p = tu_desc_next(p);
  }

  if (s_ep_out) usbd_edpt_xfer(rhport, s_ep_out, s_rx_buf, sizeof(s_rx_buf), false);
  return drv_len;
}

bool drv_control_xfer_cb(uint8_t rhport, uint8_t stage, tusb_control_request_t const* req) {
  // xusb22.sys works without any interface control requests. Stall anything
  // we do not know.
  (void)rhport; (void)stage; (void)req;
  return false;
}

bool drv_xfer_cb(uint8_t rhport, uint8_t ep_addr, xfer_result_t result, uint32_t len) {
  if (ep_addr == s_ep_out) {
    if (result == XFER_RESULT_SUCCESS && len >= 3) {
      // Rumble:  00 08 00 <large> <small> 00 00 00
      // LED:     01 03 <pattern>
      if (s_rx_buf[0] == 0x00 && s_rx_buf[1] == 0x08 && len >= 5) {
        s_rumble_large = s_rx_buf[3];
        s_rumble_small = s_rx_buf[4];
      } else if (s_rx_buf[0] == 0x01 && s_rx_buf[1] == 0x03) {
        s_led = s_rx_buf[2];
      }
    }
    usbd_edpt_xfer(rhport, s_ep_out, s_rx_buf, sizeof(s_rx_buf), false);
  }
  // IN completions need no action: the endpoint simply becomes free again.
  return true;
}

usbd_class_driver_t const g_driver = {
  .name            = "XINPUT",
  .init            = drv_init,
  .deinit          = drv_deinit,
  .reset           = drv_reset,
  .open            = drv_open,
  .control_xfer_cb = drv_control_xfer_cb,
  .xfer_cb         = drv_xfer_cb,
  .xfer_isr        = nullptr,
  .sof             = nullptr,
};

}  // namespace

// Registers our driver with the TinyUSB device stack (overrides a weak stub).
extern "C" usbd_class_driver_t const* usbd_app_driver_get_cb(uint8_t* driver_count) {
  *driver_count = 1;
  return &g_driver;
}

// -----------------------------------------------------------------------------
namespace xinput {

void begin() {
  // arduino-pico already started TinyUSB with a CDC serial interface before
  // setup(). Drop off the bus, rebuild the configuration, come back.
  TinyUSBDevice.detach();

  TinyUSBDevice.clearConfiguration();  // removes CDC, device class back to 0
  TinyUSBDevice.setID(cfg::DEV_VID, cfg::DEV_PID);
  TinyUSBDevice.setDeviceVersion(cfg::DEV_BCD);
  TinyUSBDevice.setManufacturerDescriptor(cfg::DEV_MANUFACTURER);
  TinyUSBDevice.setProductDescriptor(cfg::DEV_PRODUCT);
  TinyUSBDevice.setConfigurationMaxPower(cfg::DEV_MAX_POWER_MA);
  TinyUSBDevice.addInterface(g_xinput_itf);

  delay(20);  // let the host register the disconnect
  TinyUSBDevice.attach();
  LOG("[xinput] attached as %04x:%04x\r\n", cfg::DEV_VID, cfg::DEV_PID);
}

bool ready() { return s_ep_in != 0 && tud_ready(); }

bool send(const XInputReport& r) {
  if (!ready()) return false;
  if (!mutex_try_enter(&__usb_mutex, nullptr)) return false;  // USB task busy

  bool ok = false;
  const uint8_t ep = s_ep_in;
  if (usbd_edpt_claim(RHPORT, ep)) {
    memcpy(s_tx_buf, &r, sizeof(r));
    ok = usbd_edpt_xfer(RHPORT, ep, s_tx_buf, sizeof(s_tx_buf), false);
    if (!ok) usbd_edpt_release(RHPORT, ep);
  }
  mutex_exit(&__usb_mutex);
  return ok;
}

void wake_host() {
  if (tud_suspended()) tud_remote_wakeup();
}

uint8_t rumble_large() { return s_rumble_large; }
uint8_t rumble_small() { return s_rumble_small; }
uint8_t led_pattern() { return s_led; }

}  // namespace xinput
