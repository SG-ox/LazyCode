// =============================================================================
//  input_state.h : desktop counterpart of the firmware's shared_input.
//
//  Producer: the Windows hook / raw input callbacks on the main thread.
//  Consumer: the 1 kHz translation thread.
//  Same rules as on the RP2040: key and button levels are overwritten, mouse
//  motion and wheel are accumulated and drained, so no counts are lost.
// =============================================================================
#pragma once

#include <mutex>
#include "input_snapshot.h"

class InputState {
 public:
  InputState();

  void set_key(uint8_t usage, bool down);
  void set_mouse_button(uint8_t mask, bool down);
  void add_motion(int32_t dx, int32_t dy);
  void add_wheel(int32_t detents);
  void release_all();  // all keys/buttons up, motion dropped

  // Copy the current state and reset the motion / wheel accumulators.
  void take(InputSnapshot& out);

 private:
  std::mutex mutex_;
  InputSnapshot s_;
};
