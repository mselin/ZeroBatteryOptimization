// SPDX-FileCopyrightText: 2026 mselin
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Host-side checks for the key map (src/app/key_map.h): which keys the app
// takes for which, before a screen sees them. CMake builds this file into one
// program and runs it as the test `key_map` (make check-build).
//
// Only LVGL's key names are needed, no display and no input device. The
// README's key table is held against the same code by tests/test_keys_doc.py.

#include "check.h"
#include "key_map.h"

#include <string>
#include <utility>

namespace {

using app::normalise_key;

// The arrows without Fn: F X Z C, the keys the arrows are printed on, vi's
// J and K, and LVGL's own arrow keys, which stay what they are.
void test_arrows() {
    const std::pair<std::string, uint32_t> arrows[] = {
        {"fF;kK", LV_KEY_UP}, {"xX.jJ", LV_KEY_DOWN}, {"zZ,", LV_KEY_LEFT}, {"cC/", LV_KEY_RIGHT}};
    for (const auto& [keys, arrow] : arrows) {
        for (const char key : keys) {
            CHECK(normalise_key(static_cast<uint32_t>(key)) == arrow);
        }
    }
    for (const uint32_t key : {LV_KEY_UP, LV_KEY_DOWN, LV_KEY_LEFT, LV_KEY_RIGHT}) {
        CHECK(normalise_key(key) == key);
    }
}

void test_enter() {
    CHECK(normalise_key('\r') == LV_KEY_ENTER);
    CHECK(normalise_key('\n') == LV_KEY_ENTER);
    CHECK(normalise_key(LV_KEY_ENTER) == LV_KEY_ENTER);
}

// Every other letter comes out in lower case, which is what the screens and
// the global keys compare with. The arrow letters are the only ones that
// turn into something else.
void test_letters() {
    const std::string arrows = "fkxjzc";
    for (char letter = 'a'; letter <= 'z'; ++letter) {
        const auto lower = static_cast<uint32_t>(letter);
        const auto upper = static_cast<uint32_t>(letter - 'a' + 'A');
        CHECK(normalise_key(upper) == normalise_key(lower));
        if (arrows.find(letter) == std::string::npos) {
            CHECK(normalise_key(lower) == lower);
        }
    }
}

// Digits, space, ESC and the keys above the letters' range are passed on as
// they are.
void test_passed_on() {
    for (const char key : std::string("0123456789 +-")) {
        CHECK(normalise_key(static_cast<uint32_t>(key)) == static_cast<uint32_t>(key));
    }
    CHECK(normalise_key(LV_KEY_ESC) == LV_KEY_ESC);
    CHECK(normalise_key(0x10000012U) == 0x10000012U);
    CHECK(normalise_key(0) == 0);
}

} // namespace

int main() {
    test_arrows();
    test_enter();
    test_letters();
    test_passed_on();
    return check::finish("key_map");
}
