// =============================================================================
//  input_capture.h : reads the PC's keyboard and mouse and (optionally) hides
//  them from Windows and the game while capture is on.
//
//  Desktop equivalent of the firmware's usb_host_handler. Must be started and
//  pumped (GetMessage loop) on the same thread: Windows calls low-level hooks
//  on the thread that installed them.
//
//  Sources
//  -------
//  * Keyboard, mouse buttons, wheel : WH_KEYBOARD_LL / WH_MOUSE_LL hooks.
//    Returning 1 from a hook stops the event from reaching any application,
//    which is how input is hidden from the game while capturing.
//  * Mouse motion : Raw Input (WM_INPUT). Raw Input delivers the sensor's
//    true counts, free of Windows pointer acceleration and screen edges, i.e.
//    the same numbers the firmware reads from the USB mouse.
//    If Raw Input stops arriving while the hook blocks motion (behaviour can
//    differ between Windows builds), capture falls back to measuring motion
//    in the hook against a pinned cursor position.
// =============================================================================
#pragma once

#include "input_state.h"
#include "profile.h"

namespace capture {

// Install hooks and register for Raw Input. Call from the thread that pumps
// messages for them (the engine's input thread). Returns false and prints the reason on failure.
bool start(InputState* state);
void stop();

// Runtime options (safe to call from any thread, at any time).
void configure(uint8_t toggle_key, bool block_input);

bool capturing();
void set_capturing(bool on);

// True when mouse motion comes from the hook fallback instead of Raw Input.
bool using_motion_fallback();
bool blocking();  // block_input as configured

// Incremented every time capture is toggled (lets the UI thread notice).
unsigned toggle_count();

// Learn mode (GUI "press a key"): the next key press anywhere, or mouse button
// / wheel inside the learn box, is reported by learn_result() and swallowed.
void learn_begin();
void learn_cancel();
bool learning();
bool learn_result(cfg::Input& out);  // true once per learned input
void set_learn_box(long left, long top, long right, long bottom);  // screen pixels

}  // namespace capture
