// SPDX-FileCopyrightText: 2026 mselin
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Host-side checks for the PowerViewModel (src/viewmodel/power_viewmodel.h):
// what it sends to the root helper for each thing the user asks, what it says
// back in a notice, and what it refuses while a change is still on its way.
// CMake builds this file into one program and runs it as the test
// `power_viewmodel` (make check-build).
//
// Three stand-ins take the place of the device:
//
//   - The helper is a shell script in the temporary directory (ZBO_HELPER). It
//     writes each call to the file `calls`, answers `status` with the file
//     `status`, and for every other call waits while the file `hold` is there
//     and fails with the content of the file `fail` when that is there.
//   - /sys and /proc are a directory of made-up files (ZBO_SYSROOT).
//   - LVGL runs without a display. Its clock is the real one plus what a test
//     adds with advance(), so the one-second sample timer need not be waited
//     for.
//
// The screens are stood in for by the Screen fixture, which keeps the notices
// and the questions the view model hands to its two hooks.
//
// The tests follow the header: the first status, apply and undo, the sets,
// restore and "keep after restart", the governor, the backlight, what a failed
// run says, confirm(), saving a custom set, and the measurement.

#include "check.h"
#include "power_viewmodel.h"

#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;
using viewmodel::NoticeTone;
using viewmodel::PowerViewModel;

// LVGL's clock, in milliseconds.
uint32_t clock_offset_ms = 0;

uint32_t test_clock() {
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(now).count()) +
           clock_offset_ms;
}

const char* kHelper = "echo \"$*\" >> \"$ZBO_TEST_DIR/calls\"\n"
                      "if [ \"$1\" = status ]; then exec cat \"$ZBO_TEST_DIR/status\"; fi\n"
                      "while [ -e \"$ZBO_TEST_DIR/hold\" ]; do sleep 0.02; done\n"
                      "if [ -e \"$ZBO_TEST_DIR/fail\" ]; then cat \"$ZBO_TEST_DIR/fail\"; exit 1; fi\n"
                      "echo done\n";

// A status as `zbo-helper status` prints it: two rows applied by this app
// (wifi_ps, governor), one that cannot be used here (gpu), the rest off.
const char* kStatus = "zbo|0.1.0\n"
                      "item|wifi_ps|on|1|power save on\n"
                      "item|bt|off|0|active\n"
                      "item|journal|off|0|persistent\n"
                      "item|services|off|0|14 enabled\n"
                      "item|governor|on|1|schedutil\n"
                      "item|leds|off|0|on\n"
                      "item|gpu|na|0|no config.txt\n"
                      "item|media|off|0|active\n"
                      "governors|schedutil|ondemand,schedutil,performance\n"
                      "backlight|60\n"
                      "autostart|off\n";

// The made-up device of one test: the helper's directory and the files under
// /sys and /proc. Made before the view model, which reads both when it starts.
struct Device {
    fs::path dir;
    fs::path battery;

    explicit Device(const std::string& name, int timeout_ms = 10000)
        : dir(check::fresh_directory("vm-" + name)), battery(dir / "root/sys/class/power_supply/bq27220-0") {
        check::use_helper_script(dir, kHelper, timeout_ms);
        check::write_file(dir / "status", kStatus);
        // A battery that feeds the device: 423 mA out of it at 3.9 V.
        const std::pair<const char*, const char*> gauge[] = {{"type", "Battery"},
                                                             {"status", "Discharging"},
                                                             {"capacity", "76"},
                                                             {"voltage_now", "3912000"},
                                                             {"current_now", "423000"}};
        for (const auto& [file, value] : gauge) {
            check::write_file(battery / file, std::string(value) + "\n");
        }
        ::setenv("ZBO_SYSROOT", (dir / "root").c_str(), 1);
    }
    ~Device() {
        fs::remove_all(dir);
    }

    // Every call of the helper so far, one line each, without the first
    // `status` that every view model starts with.
    std::string calls() const {
        const std::string all = check::slurp(dir / "calls");
        return all.rfind("status\n", 0) == 0 ? all.substr(7) : all;
    }
    // The same without the `status` calls. When a status is read between
    // changes that were queued together depends on timing; that one is read
    // after the last of them does not.
    std::string changes() const {
        std::istringstream lines(calls());
        std::string line;
        std::string kept;
        while (std::getline(lines, line)) {
            kept += line == "status" ? "" : line + "\n";
        }
        return kept;
    }
    bool status_read_last() const {
        const std::string all = calls();
        return all.size() >= 7 && all.compare(all.size() - 7, 7, "status\n") == 0;
    }
    void forget_calls() const {
        check::write_file(dir / "calls", "status\n");
    }
    // While held, a change stays on its way: the helper waits.
    void hold() const {
        check::write_file(dir / "hold", "");
    }
    void release() const {
        fs::remove(dir / "hold");
    }
};

// What a screen would show: the notices, and the question asked last with
// the action that "yes" would run.
struct Screen {
    std::vector<std::pair<std::string, NoticeTone>> notices;
    std::string question;
    std::function<void()> yes;

    void attach(PowerViewModel& vm) {
        vm.set_ui_hooks(
            [this](const std::string& message, NoticeTone tone) { notices.emplace_back(message, tone); },
            [this](const std::string& title, const std::string&, std::function<void()> action) {
                question = title;
                yes = std::move(action);
            });
    }
    // The only notice since the last call, or "" when there was none or more
    // than one. Forgets them.
    std::string notice() {
        const std::string text = notices.size() == 1 ? notices.front().first : std::string();
        notices.clear();
        return text;
    }
    bool has(const std::string& message, NoticeTone tone) const {
        for (const auto& [text, its_tone] : notices) {
            if (text == message && its_tone == tone) {
                return true;
            }
        }
        return false;
    }
};

// Lets LVGL's timers run until `done` says so, for ten seconds at most.
// Returns whether it did.
bool run_until(const std::function<bool()>& done) {
    const auto start = std::chrono::steady_clock::now();
    while (!done()) {
        if (std::chrono::steady_clock::now() - start > std::chrono::seconds(10)) {
            return false;
        }
        lv_timer_handler();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return true;
}

// Until every run sent so far has ended and its result is taken, the status
// that follows a change included.
bool settle(const PowerViewModel& vm) {
    return run_until([&vm] { return !vm.busy(); });
}

// Lets `milliseconds` of LVGL's time go by at once and runs what became due.
void advance(uint32_t milliseconds) {
    clock_offset_ms += milliseconds;
    lv_timer_handler();
}

// The app started on a made-up device, with its first status read. A test
// that is about the start itself makes the three by hand.
struct Session {
    Device device;
    PowerViewModel vm;
    Screen screen;

    explicit Session(const std::string& name, int timeout_ms = 10000)
        : device(name, timeout_ms), vm((device.dir / "sets.conf").string()) {
        screen.attach(vm);
        CHECK(settle(vm));
    }
};

// Lets the helper go on and waits for the app to be idle. Says whether the
// changes sent since the start were `changes`, a status was read after the
// last of them, and the one notice of the time since was `notice`.
bool finished(Session& session, const std::string& changes, const std::string& notice) {
    session.device.release();
    const bool idle = settle(session.vm);
    return idle && session.device.changes() == changes && session.device.status_read_last() &&
           session.screen.notice() == notice;
}

// Whether a change of the Bluetooth row ended with the one error notice
// `message` and left the row free for the next change.
bool failed_with(Session& session, const std::string& message) {
    const bool said = session.screen.notices.size() == 1 && session.screen.has(message, NoticeTone::Error);
    session.screen.notices.clear();
    return said && !session.vm.changing(model::csv_to_mask("bt"));
}

model::ItemMask mask_of(const char* csv) {
    return model::csv_to_mask(csv);
}

void test_first_status() {
    const Device device("start");
    PowerViewModel vm((device.dir / "sets.conf").string());
    Screen screen;
    screen.attach(vm);
    CHECK(vm.busy());
    CHECK(!vm.model().status_valid());
    vm.refresh_status(); // one is on its way already: not asked twice
    CHECK(settle(vm));
    CHECK(check::slurp(device.dir / "calls") == "status\n");
    CHECK(vm.helper_ok());
    CHECK(vm.model().status_valid());
    CHECK(vm.model().backlight_percent() == 60);
    CHECK(screen.notices.empty());

    // The readings were taken once at the start, the newest last.
    CHECK(vm.sample().battery_present);
    CHECK(vm.sample().current_ma > 422.9 && vm.sample().current_ma < 423.1);
    CHECK(vm.history().back() > 422.9F && vm.history().back() < 423.1F);
    CHECK(vm.history().front() < 0.0F);

    // touch() is what makes the screens redraw.
    const int before = lv_subject_get_int(vm.revision_subject());
    vm.touch();
    CHECK(lv_subject_get_int(vm.revision_subject()) == before + 1);
}

// A helper that does not answer with a status is said once, not at every
// refresh, and is forgiven when it answers again.
void test_helper_not_available() {
    const Device device("nohelper");
    check::write_file(device.dir / "status", "sudo: a password is required\n");
    PowerViewModel vm((device.dir / "sets.conf").string());
    Screen screen;
    screen.attach(vm);
    CHECK(settle(vm));
    CHECK(!vm.helper_ok());
    CHECK(!vm.model().status_valid());
    CHECK(screen.has("Helper not available: is the package installed?", NoticeTone::Error));
    CHECK(screen.notices.size() == 1);

    screen.notices.clear();
    vm.refresh_status();
    CHECK(settle(vm));
    CHECK(!vm.helper_ok());
    CHECK(screen.notices.empty());

    // Nothing can be applied without a status: no row is known to be there.
    vm.apply(model::kAllItems);
    CHECK(!vm.busy());
    CHECK(device.calls() == "status\n");

    check::write_file(device.dir / "status", kStatus);
    vm.refresh_status();
    CHECK(settle(vm));
    CHECK(vm.helper_ok());
    CHECK(screen.notices.empty());
}

void test_apply() {
    Session session("apply");
    auto& [device, vm, screen] = session;

    // A row that cannot be used here is left out, alone it is nothing to do.
    vm.apply(mask_of("gpu"));
    CHECK(!vm.busy());
    CHECK(screen.notices.empty());

    device.hold();
    vm.apply(mask_of("bt,leds,gpu"));
    CHECK(vm.busy());
    CHECK(vm.changing(mask_of("bt")));
    CHECK(vm.changing(mask_of("leds,journal")));
    CHECK(!vm.changing(mask_of("journal")));
    CHECK(!vm.changing_autostart());

    // The same rows again: dropped with a notice, not queued.
    vm.apply(mask_of("bt"));
    CHECK(screen.notice() == "Still working on the last change");
    vm.undo(mask_of("wifi_ps"));     // another row: goes ahead
    vm.apply(mask_of("bt,journal")); // only the row that is free
    CHECK(screen.notices.empty());

    device.release();
    CHECK(settle(vm));
    CHECK(device.changes() == "apply bt,leds\nundo wifi_ps\napply journal\n");
    CHECK(device.status_read_last());
    CHECK(screen.has("Applied 2 tweak(s)", NoticeTone::Success));
    CHECK(screen.has("Undid 1 tweak(s)", NoticeTone::Success));
    CHECK(screen.has("Applied 1 tweak(s)", NoticeTone::Success));
    CHECK(screen.notices.size() == 3);
    CHECK(!vm.changing(model::kAllItems));
}

void test_undo() {
    Session session("undo");
    auto& [device, vm, screen] = session;

    // Only what this app applied is undone: bt is off and not ours.
    vm.undo(mask_of("bt"));
    CHECK(screen.notice() == "Nothing to undo there");
    CHECK(!vm.busy());

    device.hold();
    vm.undo(mask_of("wifi_ps,governor,bt"));
    vm.undo(mask_of("governor"));
    CHECK(screen.notice() == "Still working on the last change");
    CHECK(finished(session, "undo wifi_ps,governor\n", "Undid 2 tweak(s)"));
}

void test_sets() {
    Session session("sets");
    auto& [device, vm, screen] = session;

    vm.apply_set(model::kSetCount); // no such set
    CHECK(!vm.busy());
    vm.apply_set(model::kFirstCustomSet);
    CHECK(screen.notice() == "Custom A is empty: mark tweaks, then S on Sets");
    CHECK(!vm.busy());

    // A set is sent as "sync" with the rows it lists that are there. "Max
    // battery" lists gpu, which this device does not have.
    device.hold();
    vm.apply_set(2);
    CHECK(vm.changing(model::kAllItems));
    vm.apply_set(0); // a set decides every row, so it waits for any of them
    CHECK(screen.notice() == "Still working on the last change");
    vm.apply(mask_of("journal"));
    CHECK(screen.notice() == "Still working on the last change");
    device.release();
    CHECK(settle(vm));
    const std::string wanted = model::mask_to_csv(vm.model().set(2).items & vm.model().available_mask());
    CHECK(wanted.find("gpu") == std::string::npos);
    CHECK(wanted.find("bt") != std::string::npos);
    CHECK(device.calls() == "sync " + wanted + "\nstatus\n");
    CHECK(screen.notice() == "Set: Max battery");
}

void test_restore_and_autostart() {
    Session session("restore");
    auto& [device, vm, screen] = session;

    device.hold();
    vm.set_autostart(true);
    CHECK(vm.changing_autostart());
    CHECK(!vm.changing(model::kAllItems));
    vm.set_autostart(false);
    CHECK(screen.notice() == "Still working on the last change");
    vm.restore_all(); // restore switches "keep after restart" off too
    CHECK(screen.notice() == "Still working on the last change");
    device.release();
    CHECK(settle(vm));
    CHECK(screen.notice() == "Tweaks are kept after restart");

    vm.set_autostart(false);
    CHECK(settle(vm));
    CHECK(screen.notice() == "Tweaks now end at restart");

    // Restore takes every row, the backlight and "keep after restart".
    device.hold();
    vm.restore_all();
    CHECK(vm.changing(mask_of("leds")));
    CHECK(vm.changing_autostart());
    vm.apply(mask_of("leds"));
    vm.set_autostart(true);
    vm.adjust_backlight(10);
    vm.restore_all();
    CHECK(screen.notices.size() == 4);
    CHECK(vm.model().backlight_percent() == 60);
    screen.notices.clear();
    CHECK(finished(session, "autostart on\nautostart off\nrestore\n", "Restored original settings"));
}

void test_governor() {
    Session session("governor");
    auto& [device, vm, screen] = session;

    // The row is applied by this app, so the choice takes effect at once.
    vm.cycle_governor(1);
    CHECK(vm.model().governor_target() == "performance");
    CHECK(settle(vm));
    CHECK(screen.notice() == "Governor: performance");

    // Not applied: the choice is stored, and the notice claims no more.
    std::string status = kStatus;
    status.replace(status.find("item|governor|on|1"), 18, "item|governor|off|0");
    status.replace(status.find("governors|schedutil|"), 20, "governors|performance|");
    check::write_file(device.dir / "status", status);
    vm.refresh_status();
    CHECK(settle(vm));
    vm.cycle_governor(-1);
    CHECK(settle(vm));
    CHECK(screen.notice() == "Governor choice: schedutil");

    vm.set_governor(""); // nothing chosen, nothing sent
    CHECK(!vm.busy());
    device.hold();
    vm.set_governor("ondemand");
    vm.set_governor("performance");
    CHECK(screen.notice() == "Still working on the last change");
    device.release();
    CHECK(settle(vm));
    CHECK(device.calls() == "set governor performance\nstatus\nstatus\nset governor schedutil\nstatus\n"
                            "set governor ondemand\nstatus\n");

    // No list of governors from the helper: nothing to step through.
    status.erase(status.find("governors|"), status.find("backlight|") - status.find("governors|"));
    check::write_file(device.dir / "status", status);
    vm.refresh_status();
    CHECK(settle(vm));
    screen.notices.clear();
    vm.cycle_governor(1);
    CHECK(screen.has("No governor choice available", NoticeTone::Warning));
    CHECK(!vm.busy());
}

// Backlight steps come faster than the helper runs. One run is out at a time,
// the steps taken during it only move the target, and one more run then sets
// the latest value. The screen shows the target at once and no notice.
void test_backlight() {
    Session session("backlight");
    auto& [device, vm, screen] = session;

    device.hold();
    vm.adjust_backlight(10);
    CHECK(vm.model().backlight_percent() == 70);
    vm.adjust_backlight(10);
    vm.adjust_backlight(10);
    vm.adjust_backlight(10);
    vm.adjust_backlight(10); // 100 is the most
    CHECK(vm.model().backlight_percent() == 100);
    vm.adjust_backlight(-10);
    CHECK(vm.model().backlight_percent() == 90);
    CHECK(!vm.changing(model::kAllItems)); // a backlight step holds up no row
    device.release();
    CHECK(settle(vm));
    CHECK(device.changes() == "set backlight 70\nset backlight 90\n"); // 80 and 100 never sent
    CHECK(device.status_read_last());
    CHECK(screen.notices.empty());

    // Never below 5 percent: a dark screen cannot be found again.
    check::write_file(device.dir / "status", std::string(kStatus) + "backlight|10\n");
    vm.refresh_status();
    CHECK(settle(vm));
    device.forget_calls();
    vm.adjust_backlight(-10);
    CHECK(vm.model().backlight_percent() == 5);
    CHECK(settle(vm));
    check::write_file(device.dir / "status", std::string(kStatus) + "backlight|5\n");
    vm.refresh_status();
    CHECK(settle(vm));
    vm.adjust_backlight(-10);
    CHECK(!vm.busy());
    CHECK(device.calls() == "set backlight 5\nstatus\nstatus\n");

    // A device without a backlight the helper can set.
    std::string status = kStatus;
    status.erase(status.find("backlight|60\n"), 13);
    check::write_file(device.dir / "status", status);
    vm.refresh_status();
    CHECK(settle(vm));
    vm.adjust_backlight(10);
    CHECK(screen.notice() == "No backlight control found");
    CHECK(!vm.busy());
}

// What a run that failed says: the helper's last "error:" line, cut to what
// fits on a toast, or a sentence of the app's own when there is none.
void test_failed_run() {
    Session session("fail");
    auto& [device, vm, screen] = session;

    check::write_file(device.dir / "fail", "bt: blocked\nerror: first\nerror: no such device\ndone 1\n");
    vm.apply(mask_of("bt"));
    CHECK(settle(vm));
    CHECK(failed_with(session, "error: no such device")); // the last of the two
    CHECK(vm.helper_ok());

    screen.notices.clear();
    check::write_file(device.dir / "fail", "error: " + std::string(100, 'x') + "\n");
    vm.apply(mask_of("bt"));
    CHECK(settle(vm));
    CHECK(screen.notice() == "error: " + std::string(53, 'x'));

    check::write_file(device.dir / "fail", "sudo: a password is required\n");
    vm.apply(mask_of("bt"));
    CHECK(settle(vm));
    CHECK(screen.notice() == "no sudo permission for the helper");

    check::write_file(device.dir / "fail", "something went wrong\n");
    vm.apply(mask_of("bt"));
    CHECK(settle(vm));
    CHECK(screen.notice() == "helper failed (1)");

    // A backlight step that failed says so too, and the next status puts the
    // real value back on the screen.
    vm.adjust_backlight(10);
    CHECK(vm.model().backlight_percent() == 70);
    CHECK(settle(vm));
    CHECK(screen.notice() == "helper failed (1)");
    CHECK(vm.model().backlight_percent() == 60);
}

// A helper that hangs is given up, the user is told, and the rows it held are
// free again.
void test_run_given_up() {
    Session session("timeout", 300);
    auto& [device, vm, screen] = session;

    device.hold();
    vm.apply(mask_of("bt"));
    CHECK(settle(vm));
    CHECK(failed_with(session, "helper timed out"));
    CHECK(device.calls() == "apply bt\nstatus\n");
    device.release();
}

void test_confirm() {
    const Device device("confirm");
    PowerViewModel vm((device.dir / "sets.conf").string());
    int ran = 0;

    // Without a screen to ask, the action runs: nothing is lost in silence.
    vm.confirm(true, "Restore?", "", [&ran] { ++ran; });
    CHECK(ran == 1);

    Screen screen;
    screen.attach(vm);
    vm.confirm(false, "Not asked", "", [&ran] { ++ran; });
    CHECK(ran == 2);
    CHECK(screen.question.empty());
    vm.confirm(true, "Restore?", "", [&ran] { ++ran; });
    CHECK(ran == 2); // waits for the answer
    CHECK(screen.question == "Restore?");
    screen.yes();
    CHECK(ran == 3);
    vm.confirm(false, "No action", "", nullptr);
    CHECK(settle(vm));
}

void test_save_custom_set() {
    const Device device("save");
    const fs::path sets = device.dir / "config" / "app" / "sets.conf"; // directories not there yet
    PowerViewModel vm(sets.string());
    Screen screen;
    screen.attach(vm);
    CHECK(settle(vm));

    CHECK(!vm.save_selection_to(0)); // Light is not the user's to change
    CHECK(!vm.save_selection_to(model::kSetCount));
    CHECK(screen.notices.empty());
    CHECK(!vm.save_selection_to(model::kFirstCustomSet));
    CHECK(screen.notice() == "Mark tweaks on the Tweaks page first");
    CHECK(!fs::exists(sets));

    vm.model().set_selection(mask_of("bt,leds"));
    CHECK(vm.save_selection_to(model::kFirstCustomSet));
    CHECK(screen.has("Saved to Custom A", NoticeTone::Success));
    CHECK(vm.model().set(model::kFirstCustomSet).items == mask_of("bt,leds"));
    model::PowerModel read_back;
    CHECK(read_back.load_sets(sets.string()));
    CHECK(read_back.set(model::kFirstCustomSet).items == mask_of("bt,leds"));

    // A file that cannot be written: the set is kept for this run, and the
    // notice says that it is no more than that.
    PowerViewModel nowhere((device.dir / "helper" / "sets.conf").string()); // under a file
    Screen other;
    other.attach(nowhere);
    CHECK(settle(nowhere));
    nowhere.model().set_selection(mask_of("journal"));
    CHECK(nowhere.save_selection_to(model::kFirstCustomSet + 1));
    CHECK(other.has("Saved for this session only (cannot write file)", NoticeTone::Warning));
    CHECK(nowhere.model().set(model::kFirstCustomSet + 1).items == mask_of("journal"));
}

// A measurement averages one reading a second for 30 seconds, and only while
// the battery is what feeds the device.
void test_measurement() {
    Session session("measure");
    auto& [device, vm, screen] = session;

    vm.toggle_measurement();
    CHECK(vm.averager().running());
    vm.toggle_measurement(); // the same key stops it
    CHECK(!vm.averager().running());
    CHECK(!vm.averager().has_latest());
    CHECK(screen.notices.empty());

    vm.toggle_measurement();
    for (int second = 0; second < PowerViewModel::kMeasureSeconds - 1; ++second) {
        advance(1000);
    }
    CHECK(vm.averager().running());
    advance(1000);
    CHECK(!vm.averager().running());
    CHECK(screen.notice() == "Measurement done");
    CHECK(vm.averager().has_latest());
    CHECK(vm.averager().latest() > 422.9 && vm.averager().latest() < 423.1);

    // Plugged in during a run: the gauge now shows the charge current.
    vm.toggle_measurement();
    advance(1000);
    check::write_file(device.battery / "status", "Charging\n");
    advance(1000);
    CHECK(!vm.averager().running());
    CHECK(screen.notice() == "Measurement stopped: USB power plugged in");
    vm.toggle_measurement();
    CHECK(!vm.averager().running());
    CHECK(screen.notice() == "On USB power: unplug to measure");

    // The gauge stops answering during a run: given up after a few seconds.
    check::write_file(device.battery / "status", "Discharging\n");
    advance(1000);
    vm.toggle_measurement();
    CHECK(vm.averager().running());
    fs::remove(device.battery / "current_now");
    for (int second = 0; second < model::CurrentAverager::kMaxMissed + 1 && vm.averager().running();
         ++second) {
        advance(1000);
    }
    CHECK(!vm.averager().running());
    CHECK(screen.notice() == "Measurement stopped: no current reading");
    CHECK(vm.history().back() < 0.0F); // "no reading" in the graph
    vm.toggle_measurement();
    CHECK(!vm.averager().running());
    CHECK(screen.notice() == "No battery current reading");
    CHECK(vm.averager().latest() > 422.9 && vm.averager().latest() < 423.1); // result kept
}

// The powered USB hub keeps the controller interrupting thousands of times a
// second; that rate is what the hint on the Status page goes by.
void test_hub_warning() {
    const Device device("hub");
    const fs::path interrupts = device.dir / "root/proc/interrupts";
    check::write_file(interrupts, " 45:   100000   0   GICv2  105 Level  dwc2_hsotg:usb1\n");
    PowerViewModel vm((device.dir / "sets.conf").string());
    CHECK(!vm.hub_warning());
    advance(1000);
    CHECK(!vm.hub_warning()); // no change in a second
    check::write_file(interrupts, " 45:   108000   0   GICv2  105 Level  dwc2_hsotg:usb1\n");
    advance(1000);
    CHECK(vm.usb_irq_rate() > PowerViewModel::kHubIrqThreshold);
    CHECK(vm.hub_warning());
    check::write_file(interrupts, " 45:   108040   0   GICv2  105 Level  dwc2_hsotg:usb1\n");
    advance(1000);
    CHECK(vm.usb_irq_rate() > 0.0);
    CHECK(!vm.hub_warning());
    CHECK(settle(vm));
}

} // namespace

int main() {
    lv_init();
    lv_tick_set_cb(test_clock);
    void (*const tests[])() = {test_first_status,
                               test_helper_not_available,
                               test_apply,
                               test_undo,
                               test_sets,
                               test_restore_and_autostart,
                               test_governor,
                               test_backlight,
                               test_failed_run,
                               test_run_given_up,
                               test_confirm,
                               test_save_custom_set,
                               test_measurement,
                               test_hub_warning};
    for (const auto test : tests) {
        test();
    }
    lv_deinit();
    return check::finish("power_viewmodel");
}
