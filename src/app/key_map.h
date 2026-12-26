/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The keys that mean the same thing. The Cardputer's arrows need Fn, so the
 * app takes other keys for them as well, and it does not care whether a
 * letter comes in upper or lower case. The key handling (app.cpp) passes
 * every key through normalise_key() first, and the screens then see one name
 * for each: LV_KEY_UP, LV_KEY_DOWN, LV_KEY_LEFT, LV_KEY_RIGHT, LV_KEY_ENTER
 * or a lower-case letter.
 *
 * It is in a header of its own so that it can be tested without the rest of
 * the app (tests/test_key_map.cpp).
 */

#pragma once

#include "lvgl.h"

#include <cstdint>

namespace app {

// Arrows without Fn: F/X/Z/C (up/down/left/right, as in SidPlayZero), the
// keys the arrows are printed on, and vi's J/K.
inline uint32_t normalise_key(uint32_t key) {
    if (key >= 'A' && key <= 'Z') {
        key += 'a' - 'A';
    }
    switch (key) {
    case 'f':
    case ';':
    case 'k':
        return LV_KEY_UP;
    case 'x':
    case '.':
    case 'j':
        return LV_KEY_DOWN;
    case 'z':
    case ',':
        return LV_KEY_LEFT;
    case 'c':
    case '/':
        return LV_KEY_RIGHT;
    case '\r':
    case '\n':
        return LV_KEY_ENTER;
    default:
        return key;
    }
}

} // namespace app
