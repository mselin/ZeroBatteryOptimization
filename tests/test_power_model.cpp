// SPDX-FileCopyrightText: 2026 mselin
// SPDX-License-Identifier: GPL-3.0-or-later
// Host-side checks for the plain C++ model (no LVGL needed).

#include "power_model.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

namespace {

int failures = 0;

#define CHECK(condition)                                                         \
    do {                                                                         \
        if (!(condition)) {                                                      \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition); \
            ++failures;                                                          \
        }                                                                        \
    } while (false)

const char* kStatus =
    "zbo|0.1.0\n"
    "item|wifi_ps|on|1|power save on\n"
    "item|bt|off|0|active\n"
    "item|journal|off|0|persistent\n"
    "item|services|off|0|14 enabled\n"
    "item|governor|on|1|schedutil\n"
    "item|leds|on|1|off\n"
    "item|gpu|na|0|no config.txt\n"
    "item|ext_5v|off|0|on\n"
    "item|grove_5v|off|0|on\n"
    "item|desktop|na|0|not installed\n"
    "item|media|off|0|active\n"
    "item|wifi_radio|off|0|enabled\n"
    "item|bogus|on|1|ignored\n"
    "governors|schedutil|ondemand,schedutil,performance\n"
    "backlight|60\n";

void test_parse() {
    model::PowerModel m;
    CHECK(!m.status_valid());
    CHECK(!m.parse_status("sudo: a password is required\n"));
    CHECK(!m.status_valid());
    CHECK(m.parse_status(kStatus));
    CHECK(m.helper_version() == "0.1.0");
    CHECK(m.item(0).state == model::ItemState::On);
    CHECK(m.item(0).managed);
    CHECK(m.item(0).detail == "power save on");
    CHECK(m.item(6).state == model::ItemState::Unavailable);
    CHECK(m.backlight_percent() == 60);
    // No autostart line (older helper): not available, never assumed on.
    CHECK(m.autostart() == model::Autostart::Unavailable);
    CHECK(m.parse_status(std::string(kStatus) + "autostart|off\n"));
    CHECK(m.autostart() == model::Autostart::Off);
    CHECK(m.parse_status(std::string(kStatus) + "autostart|on\n"));
    CHECK(m.autostart() == model::Autostart::On);
    CHECK(m.parse_status(std::string(kStatus) + "autostart|enabled-runtime\n"));
    CHECK(m.autostart() == model::Autostart::Unavailable);
    CHECK(m.parse_status(kStatus));
    CHECK(m.governor_target() == "schedutil");
    CHECK(m.governors().size() == 3);
    CHECK(m.cycle_governor("schedutil", 1) == "performance");
    CHECK(m.cycle_governor("ondemand", -1) == "performance");
    CHECK(m.managed_mask() == model::csv_to_mask("wifi_ps,governor,leds"));
    // A failed refresh keeps the last good state.
    CHECK(!m.parse_status("garbage"));
    CHECK(m.status_valid());
    CHECK(m.backlight_percent() == 60);
}

void test_masks() {
    CHECK(model::mask_to_csv(0) == "none");
    CHECK(model::mask_to_csv(model::csv_to_mask("bt,wifi_ps")) == "wifi_ps,bt");
    CHECK(model::csv_to_mask("bt;rm -rf /,../x") == 0);
    CHECK(model::mask_count(model::kAllItems) == 12);
    CHECK(model::mask_to_labels(model::csv_to_mask("bt,leds")) == "Bluetooth off, Board LEDs off");
}

void test_sets() {
    model::PowerModel m;
    CHECK(m.set_for_key('1') == 0);
    CHECK(m.set_for_key('0') == 4);
    CHECK(m.set_for_key('5') == -1);
    CHECK(m.active_set() == -1);
    CHECK(m.parse_status(kStatus));
    CHECK(m.active_set() == 0); // Light = wifi_ps, governor, leds
    // Wi-Fi radio off is never part of a built-in set.
    for (std::size_t i = 0; i < model::kFirstCustomSet; ++i) {
        CHECK((m.set(i).items & model::csv_to_mask("wifi_radio")) == 0);
    }

    m.set_custom(0, model::kAllItems); // built-in sets are read-only
    CHECK(m.set(0).items == model::csv_to_mask("wifi_ps,governor,leds"));

    m.toggle_selected(1);
    m.toggle_selected(5);
    CHECK(m.selected(1) && m.selected(5) && !m.selected(0));
    m.set_custom(3, m.selection());

    const auto path = (std::filesystem::temp_directory_path() / "zbo-test-sets.conf").string();
    CHECK(m.save_sets(path));
    model::PowerModel loaded;
    CHECK(loaded.load_sets(path));
    CHECK(loaded.set(3).items == model::csv_to_mask("bt,leds"));
    CHECK(loaded.set(4).items == 0);
    std::filesystem::remove(path);
    CHECK(!loaded.load_sets(path));
}

void test_averager() {
    model::CurrentAverager a;
    CHECK(!a.add(100));
    a.start(2);
    CHECK(!a.add(100));
    CHECK(a.add(300));
    CHECK(a.has_latest() && !a.has_previous());
    CHECK(a.latest() == 200);
    a.start(1);
    CHECK(a.add(150));
    CHECK(a.has_previous() && a.previous() == 200 && a.latest() == 150);
    a.clear();
    CHECK(!a.has_latest() && !a.running());
}

} // namespace

int main() {
    test_parse();
    test_masks();
    test_sets();
    test_averager();
    if (failures) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return EXIT_FAILURE;
    }
    std::puts("power_model: all checks passed");
    return EXIT_SUCCESS;
}
