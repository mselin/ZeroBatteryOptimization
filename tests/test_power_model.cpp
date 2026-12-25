// SPDX-FileCopyrightText: 2026 mselin
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Host-side checks for the model (src/model), the part of the app that has no
// LVGL in it. CMake builds this file into one program and runs it as the test
// `power_model` (make check-build).
//
// Nothing here needs a device or the root helper. The helper is stood in for
// by kStatus, a status text as `zbo-helper status` prints it, and the files
// the model writes go to the temporary directory.
//
// The tests follow the model's headers: power_model.h, pending_changes.h,
// measurement.h and atomic_file.h. A check that fails is reported with its
// line and the run goes on, so one run shows every failure.

#include "atomic_file.h"
#include "measurement.h"
#include "pending_changes.h"
#include "power_model.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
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

// The state of the power tweaks: power_model.h.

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

void test_governor_choice() {
    model::PowerModel m;
    CHECK(m.parse_status(kStatus));
    // The cycle follows the stored choice even though the running governor
    // (what the old code started from) stays the same.
    std::string choice = m.governor_target();
    CHECK(choice == "schedutil");
    choice = m.cycle_governor(choice, 1);
    m.set_governor_target(choice);
    CHECK(m.governor_target() == "performance");
    choice = m.cycle_governor(m.governor_target(), 1);
    m.set_governor_target(choice);
    CHECK(m.governor_target() == "ondemand");
    CHECK(m.parse_status(kStatus)); // the helper's answer wins
    CHECK(m.governor_target() == "schedutil");
}

void test_masks() {
    CHECK(model::mask_to_csv(0) == "none");
    CHECK(model::mask_to_csv(model::csv_to_mask("bt,wifi_ps")) == "wifi_ps,bt");
    CHECK(model::csv_to_mask("bt;rm -rf /,../x") == 0);
    CHECK(model::mask_count(model::kAllItems) == 13);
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

// Changes that are under way: pending_changes.h.

void test_change_tracker() {
    model::ChangeTracker t;
    const model::ItemMask wifi = 1U << 0;
    const model::ItemMask bt = 1U << 1;
    CHECK(!t.blocks({model::kAllItems, true, true}));

    t.begin({wifi, false, false});
    CHECK(t.blocks({wifi, false, false}));
    CHECK(t.blocks({wifi | bt, false, false}));
    CHECK(!t.blocks({bt, false, false}));
    CHECK(!t.blocks({0, true, false}));
    CHECK(t.blocked_items() == wifi);

    // A status that was already queued says nothing about a run still going.
    t.status_read();
    CHECK(t.blocks({wifi, false, false}));

    // Finished, but the screen still shows the old state.
    t.finish();
    CHECK(t.blocks({wifi, false, false}));
    t.status_read();
    CHECK(!t.blocks({wifi, false, false}));

    // Runs finish in the order they were begun.
    t.begin({wifi, false, false});
    t.begin({0, true, false});
    t.finish();
    t.status_read();
    CHECK(!t.blocks({wifi, false, false}));
    CHECK(t.blocks({0, true, false}));
    t.finish();
    t.status_read();
    CHECK(!t.blocks({model::kAllItems, true, true}));

    // Restore covers everything; a backlight step covers nothing.
    t.begin({});
    CHECK(!t.blocks({model::kAllItems, true, true}));
    t.begin({model::kAllItems, true, true});
    CHECK(t.blocks({bt, false, false}));
    CHECK(t.blocks({0, false, true}));
    t.finish();
    t.finish();
    t.finish(); // one too many is harmless
    t.status_read();
    CHECK(!t.blocks({model::kAllItems, true, true}));
}

void test_backlight_request() {
    model::BacklightRequest b;
    CHECK(!b.target());

    // Five quick steps: one run now, one more with the last value.
    CHECK(b.request(50));
    CHECK(!b.request(40));
    CHECK(!b.request(30));
    CHECK(!b.request(20));
    CHECK(!b.request(10));
    CHECK(b.target() == 10);
    b.status_read(); // an older status must not clear the target
    CHECK(b.target() == 10);
    CHECK(b.finish(true) == 10);
    CHECK(!b.finish(true));
    CHECK(b.target() == 10);
    b.status_read();
    CHECK(!b.target());

    // Back to the value that is already being set: no second run.
    CHECK(b.request(60));
    CHECK(!b.request(70));
    CHECK(!b.request(60));
    CHECK(!b.finish(true));
    b.status_read();

    // A failed run drops the target, so the status shows the real value.
    CHECK(b.request(80));
    CHECK(!b.request(90));
    CHECK(!b.finish(false));
    CHECK(!b.target());

    // Restore during a run: no follow-up.
    CHECK(b.request(30));
    CHECK(!b.request(20));
    b.cancel();
    CHECK(!b.finish(true));
    CHECK(!b.target());
    CHECK(b.request(40)); // and the next step starts a run again
}

// Figures from the readings: measurement.h.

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

    // Missing readings: a few are tolerated, a run of them ends the run and
    // leaves the stored results alone.
    a.start(1);
    CHECK(a.add(120));
    CHECK(!a.miss()); // not running: nothing to give up
    a.start(3);
    CHECK(!a.add(100));
    CHECK(!a.miss());
    CHECK(!a.miss());
    CHECK(!a.add(100)); // a reading in between starts the count again
    CHECK(!a.miss());
    CHECK(!a.miss());
    CHECK(a.miss());
    CHECK(!a.running());
    CHECK(a.has_latest() && a.latest() == 120);
    a.start(2); // and the next run starts clean
    CHECK(!a.miss());
    CHECK(!a.add(10));
    CHECK(a.add(30));
    CHECK(a.latest() == 20 && a.previous() == 120);
}

void test_counter_rate() {
    model::CounterRate r;
    CHECK(r.update(1000, 1000) == 0.0); // first reading: nothing to compare with
    CHECK(r.update(9000, 1000) == 8000.0);
    CHECK(r.update(13000, 500) == 8000.0);
    CHECK(r.update(13000, 0) == 8000.0); // no time passed: keep the last rate
    CHECK(r.update(13040, 1000) == 40.0);

    // The counter vanished (driver unbound): no stale rate, no hub reminder.
    CHECK(r.update(21040, 1000) == 8000.0);
    CHECK(r.update(-1, 1000) == 0.0);
    CHECK(r.rate() == 0.0);
    CHECK(r.update(-1, 1000) == 0.0);
    // Back again: the first reading only sets the starting point.
    CHECK(r.update(500, 1000) == 0.0);
    CHECK(r.update(8500, 1000) == 8000.0);

    // Went backwards (driver reloaded, counter restarted).
    CHECK(r.update(100, 1000) == 0.0);
    CHECK(r.update(140, 1000) == 40.0);
}

// Writing a file in one piece: atomic_file.h.

std::string slurp(const std::filesystem::path& path) {
    std::ifstream file(path);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

void test_atomic_write() {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / ("zbo-atomic-" + std::to_string(::getpid()));
    fs::remove_all(dir);
    fs::create_directories(dir);
    const fs::path file = dir / "app.conf";

    CHECK(model::write_file_atomic(file.string(), "one\n"));
    CHECK(slurp(file) == "one\n");
    CHECK(::chmod(file.c_str(), 0600) == 0);
    CHECK(model::write_file_atomic(file.string(), "two\nlines\n"));
    CHECK(slurp(file) == "two\nlines\n");
    struct stat info{};
    CHECK(::stat(file.c_str(), &info) == 0 && (info.st_mode & 0777) == 0600); // mode kept
    CHECK(!fs::exists(dir / "app.conf.tmp"));

    // A write that cannot happen leaves the old content and no temporary file.
    fs::create_directory(dir / "app.conf.tmp"); // in the way of the temporary file
    CHECK(!model::write_file_atomic(file.string(), "three\n"));
    CHECK(slurp(file) == "two\nlines\n");
    fs::remove_all(dir / "app.conf.tmp");
    CHECK(!model::write_file_atomic((dir / "missing" / "x.conf").string(), "x"));
    CHECK(!fs::exists(dir / "missing"));

    fs::remove_all(dir);
}

} // namespace

int main() {
    test_parse();
    test_governor_choice();
    test_masks();
    test_sets();
    test_change_tracker();
    test_backlight_request();
    test_averager();
    test_counter_rate();
    test_atomic_write();
    if (failures) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return EXIT_FAILURE;
    }
    std::puts("power_model: all checks passed");
    return EXIT_SUCCESS;
}
