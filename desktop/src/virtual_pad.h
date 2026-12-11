// =============================================================================
//  virtual_pad.h : virtual Xbox 360 controller through the ViGEmBus driver.
//
//  This is the desktop stand-in for the firmware's xinput_device: it accepts
//  the same XInputReport, so InputMapper does not know which one it feeds.
// =============================================================================
#pragma once

#include <atomic>
#include <string>
#include "xinput_report.h"

class VirtualPad {
 public:
  VirtualPad() = default;
  ~VirtualPad();
  VirtualPad(const VirtualPad&) = delete;
  VirtualPad& operator=(const VirtualPad&) = delete;

  // Connects to ViGEmBus and plugs in a virtual pad. On failure `error`
  // explains what to do (usually: install the ViGEmBus driver).
  bool connect(std::string& error);
  void disconnect();

  bool update(const XInputReport& r);

  // XInput player slot (0..3) Windows assigned, or -1 if not known yet.
  int player_index() const;

  // Last rumble request from the game (0..255).
  uint8_t rumble_large() const { return rumble_large_.load(); }
  uint8_t rumble_small() const { return rumble_small_.load(); }

  // Used by the ViGEm callback only.
  void on_rumble(uint8_t large, uint8_t small) {
    rumble_large_.store(large);
    rumble_small_.store(small);
  }

 private:
  void* client_ = nullptr;  // PVIGEM_CLIENT (kept opaque to avoid windows.h here)
  void* target_ = nullptr;  // PVIGEM_TARGET
  std::atomic<uint8_t> rumble_large_{0}, rumble_small_{0};
};
