// The keyboard, as the app wants it: every key press and release goes to one
// place, whatever is on the screen. The app is driven by shortcuts and has no
// widgets to move a focus between, so LVGL's own key handling is not enough:
// it sends a key only to the widget that has the focus, and it does not say
// when a key was let go.
//
// On the device the keys come from the kernel's input devices. In the
// simulator they come from the keypad drawn beside the screen, which the
// desktop's keyboard also presses (src/app/desktop_virtual_keypad.cpp), and
// which attaches the same router. The app's key controller (src/app/app.cpp)
// is the listener.
//
// Only one held key is followed at a time. Keys are shortcuts here, not text:
// a letter arrives in its unshifted form, and there are no chords.

#pragma once

#include "lvgl.h"

#include <cstddef>
#include <cstdint>

namespace platform {

// A key is one of LVGL's key codes (LV_KEY_ESC and the like), a printable
// character, or one of the keys below, which LVGL has no code for. Their
// values lie above the last Unicode character, so they cannot be mistaken for
// a character.
constexpr uint32_t kSpecialKeyBase = 0x200000U;
constexpr uint32_t kKeyPrintScreen = kSpecialKeyBase | 18U;
constexpr uint32_t kKeyHelp = kSpecialKeyBase | 19U;

// Called when a key goes down, and once more with `long_pressed` set when it
// is still down a little later (0.7 s). Returns whether the key was taken.
// `key_name` is describe_key(key). `user_data` is passed on as it was given.
using GlobalKeyListener = bool (*)(uint32_t key,
                                   const char* key_name,
                                   bool long_pressed,
                                   void* user_data);

// Called once for every press the global listener was told about: when the
// key is let go, or when another key goes down while it is still held.
using KeyReleaseListener = void (*)(uint32_t key, const char* key_name, void* user_data);

// On the device: finds the keyboards and makes each an LVGL keypad for
// `display`, with the router attached. Does nothing in the desktop build,
// where the simulator creates its own keypads.
void init_key_input(lv_display_t* display);

// Makes the key events of an LVGL keypad go to the listeners. For a keypad
// that was not created by init_key_input().
void attach_key_router(lv_indev_t* indev);

// There is one listener of each kind, and setting one replaces the one before.
// Clearing does nothing unless the listener and its `user_data` are the ones
// that are set, so an owner that goes away late does not remove its successor.
void set_global_key_listener(GlobalKeyListener listener, void* user_data);
void clear_global_key_listener(GlobalKeyListener listener, void* user_data);
void set_key_release_listener(KeyReleaseListener listener, void* user_data);
void clear_key_release_listener(KeyReleaseListener listener, void* user_data);

// A short name for a key, for logs. The text is good until the next call.
const char* describe_key(uint32_t key);

} // namespace platform
