#include "virtual_pad.h"

#include <windows.h>
#include <ViGEm/Client.h>

namespace {

VOID CALLBACK on_x360_notification(PVIGEM_CLIENT, PVIGEM_TARGET, UCHAR large, UCHAR small,
                                   UCHAR /*led*/, LPVOID user) {
  static_cast<VirtualPad*>(user)->on_rumble(large, small);
}

}  // namespace

VirtualPad::~VirtualPad() { disconnect(); }

bool VirtualPad::connect(std::string& error) {
  auto client = vigem_alloc();
  if (!client) {
    error = "Out of memory allocating the ViGEm client.";
    return false;
  }

  VIGEM_ERROR err = vigem_connect(client);
  if (!VIGEM_SUCCESS(err)) {
    vigem_free(client);
    if (err == VIGEM_ERROR_BUS_NOT_FOUND) {
      error = "The ViGEmBus driver is not installed. Install it from "
              "https://github.com/nefarius/ViGEmBus/releases (ViGEmBus_*_x64_x86_arm64.exe), "
              "then run kbm2pad again.";
    } else {
      char buf[96];
      snprintf(buf, sizeof(buf), "Could not connect to ViGEmBus (error 0x%08lX).",
               (unsigned long)err);
      error = buf;
    }
    return false;
  }

  auto target = vigem_target_x360_alloc();
  err = vigem_target_add(client, target);
  if (!VIGEM_SUCCESS(err)) {
    char buf[96];
    snprintf(buf, sizeof(buf), "Could not plug in the virtual Xbox 360 pad (error 0x%08lX).",
             (unsigned long)err);
    error = buf;
    vigem_target_free(target);
    vigem_disconnect(client);
    vigem_free(client);
    return false;
  }

  vigem_target_x360_register_notification(client, target, &on_x360_notification, this);

  client_ = client;
  target_ = target;
  return true;
}

void VirtualPad::disconnect() {
  auto client = static_cast<PVIGEM_CLIENT>(client_);
  auto target = static_cast<PVIGEM_TARGET>(target_);
  if (target && client) {
    vigem_target_x360_unregister_notification(target);
    vigem_target_remove(client, target);
    vigem_target_free(target);
  }
  if (client) {
    vigem_disconnect(client);
    vigem_free(client);
  }
  client_ = target_ = nullptr;
}

bool VirtualPad::update(const XInputReport& r) {
  if (!client_ || !target_) return false;
  XUSB_REPORT x{};
  x.wButtons      = r.buttons;  // identical bit layout (XUSB_GAMEPAD_* == XINPUT_GAMEPAD_*)
  x.bLeftTrigger  = r.lt;
  x.bRightTrigger = r.rt;
  x.sThumbLX      = r.lx;
  x.sThumbLY      = r.ly;
  x.sThumbRX      = r.rx;
  x.sThumbRY      = r.ry;
  return VIGEM_SUCCESS(vigem_target_x360_update(static_cast<PVIGEM_CLIENT>(client_),
                                                static_cast<PVIGEM_TARGET>(target_), x));
}

int VirtualPad::player_index() const {
  if (!client_ || !target_) return -1;
  ULONG idx = 0;
  if (!VIGEM_SUCCESS(vigem_target_x360_get_user_index(static_cast<PVIGEM_CLIENT>(client_),
                                                      static_cast<PVIGEM_TARGET>(target_), &idx)))
    return -1;
  return (int)idx;
}
