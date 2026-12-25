/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "power_viewmodel.h"

#include <algorithm>
#include <filesystem>
#include <sstream>

namespace viewmodel {
namespace {

// Every result carries the tag of its request. A status run only reads; any
// other run changes the system and has an entry in pending_runs_.
constexpr int kTagStatus = 0;
constexpr int kTagMutation = 1;
// Lowest level the backlight keys reach, in percent. The helper holds the
// same limit, so the level shown is the level set.
constexpr int kBacklightMin = 5;

} // namespace

PowerViewModel::PowerViewModel(std::string sets_path)
    : sets_path_(std::move(sets_path)), revision_(0) {
    history_.fill(-1.0F);
    model_.load_sets(sets_path_);
    sample_timer_ = lv_timer_create(sample_timer_cb, 1000, this);
    poll_timer_ = lv_timer_create(poll_timer_cb, 80, this);
    lv_timer_pause(poll_timer_);
    take_sample();
    refresh_status();
}

PowerViewModel::~PowerViewModel() {
    if (sample_timer_) {
        lv_timer_delete(sample_timer_);
    }
    if (poll_timer_) {
        lv_timer_delete(poll_timer_);
    }
}

void PowerViewModel::set_ui_hooks(NotifyFn notify, ConfirmFn confirm) {
    notify_ = std::move(notify);
    confirm_ = std::move(confirm);
}

void PowerViewModel::touch() {
    revision_.set(revision_.value() + 1);
}

void PowerViewModel::refresh_status() {
    if (status_queued_) {
        return;
    }
    status_queued_ = true;
    helper_.submit(kTagStatus, {"status"}, false);
    lv_timer_resume(poll_timer_);
}

void PowerViewModel::apply(model::ItemMask mask) {
    mask &= model_.available_mask();
    if (!mask) {
        return;
    }
    mask &= ~changes_.blocked_items();
    if (!mask) {
        notify_busy();
        return;
    }
    mutate({"apply", model::mask_to_csv(mask)},
           "Applied " + std::to_string(model::mask_count(mask)) + " tweak(s)",
           {mask, false, false});
}

void PowerViewModel::undo(model::ItemMask mask) {
    mask &= model_.managed_mask();
    if (!mask) {
        notify("Nothing to undo there", NoticeTone::Info);
        return;
    }
    mask &= ~changes_.blocked_items();
    if (!mask) {
        notify_busy();
        return;
    }
    mutate({"undo", model::mask_to_csv(mask)},
           "Undid " + std::to_string(model::mask_count(mask)) + " tweak(s)",
           {mask, false, false});
}

void PowerViewModel::apply_set(std::size_t index) {
    if (index >= model::kSetCount) {
        return;
    }
    const auto& set = model_.set(index);
    if (set.items == 0) {
        notify(std::string(set.name) + " is empty: mark tweaks, then S on Sets", NoticeTone::Warning);
        return;
    }
    // A set decides every row, so it waits for any row still changing.
    if (changing(model::kAllItems)) {
        notify_busy();
        return;
    }
    // sync = undo what this app changed but the set does not list, then apply
    // the set, so switching sets never leaves stale tweaks behind.
    mutate({"sync", model::mask_to_csv(set.items & model_.available_mask())},
           std::string("Set: ") + set.name,
           {model::kAllItems, false, false});
}

void PowerViewModel::restore_all() {
    if (changing(model::kAllItems) || changing_autostart()) {
        notify_busy();
        return;
    }
    // Restore also puts the backlight back, so no target outlives it.
    backlight_.cancel();
    mutate({"restore"}, "Restored original settings", {model::kAllItems, true, true});
}

void PowerViewModel::set_autostart(bool enable) {
    if (changing_autostart()) {
        notify_busy();
        return;
    }
    mutate({"autostart", enable ? "on" : "off"},
           enable ? "Tweaks are kept after restart" : "Tweaks now end at restart",
           {0, true, false});
}

void PowerViewModel::set_governor(const std::string& name) {
    if (name.empty()) {
        return;
    }
    const int index = model::item_index("governor");
    const model::ItemMask mask = index >= 0 ? model::ItemMask{1} << index : 0;
    if (changing(mask)) {
        notify_busy();
        return;
    }
    // The helper writes the governor only while this app has the row applied.
    // Otherwise it stores the choice, and the toast must not claim more.
    const bool applied = index >= 0 && model_.item(static_cast<std::size_t>(index)).managed;
    model_.set_governor_target(name);
    mutate({"set", "governor", name},
           applied ? "Governor: " + name : "Governor choice: " + name,
           {mask, false, false});
}

void PowerViewModel::cycle_governor(int direction) {
    // From the stored choice, not from what the kernel runs: while the row is
    // off the running governor never changes, so the cycle could not advance.
    const std::string& from = model_.governor_target().empty() ? sample_.governor : model_.governor_target();
    const std::string next = model_.cycle_governor(from, direction);
    if (next.empty()) {
        notify("No governor choice available", NoticeTone::Warning);
    }
    else {
        set_governor(next);
    }
}

void PowerViewModel::adjust_backlight(int delta_percent) {
    const int current = model_.backlight_percent();
    if (current < 0) {
        notify("No backlight control found", NoticeTone::Warning);
        return;
    }
    if (changes_.blocks({0, false, true})) { // a restore is resetting it
        notify_busy();
        return;
    }
    const int next = std::clamp(current + delta_percent, kBacklightMin, 100);
    if (next == current) {
        return;
    }
    // Shown at once. Steps taken while the helper is still setting an earlier
    // one only move the target; one more run then sets the latest value.
    model_.set_backlight_percent(next);
    if (backlight_.request(next)) {
        mutate({"set", "backlight", std::to_string(next)}, "", {}, true);
    }
    else {
        touch();
    }
}

bool PowerViewModel::save_selection_to(std::size_t set_index) {
    if (set_index >= model::kSetCount || !model_.set(set_index).custom) {
        return false;
    }
    if (model_.selection() == 0) {
        notify("Mark tweaks on the Tweaks page first", NoticeTone::Warning);
        return false;
    }
    model_.set_custom(set_index, model_.selection());
    std::error_code error;
    std::filesystem::create_directories(std::filesystem::path(sets_path_).parent_path(), error);
    if (!model_.save_sets(sets_path_)) {
        notify("Saved for this session only (cannot write file)", NoticeTone::Warning);
    } else {
        notify(std::string("Saved to ") + model_.set(set_index).name, NoticeTone::Success);
    }
    touch();
    return true;
}

void PowerViewModel::confirm(bool ask,
                             const std::string& title,
                             const std::string& body,
                             std::function<void()> action) {
    if (ask && confirm_) {
        confirm_(title, body, std::move(action));
    }
    else if (action) {
        action();
    }
}

void PowerViewModel::notify(const std::string& message, NoticeTone tone) {
    if (notify_) {
        notify_(message, tone);
    }
}

void PowerViewModel::notify_busy() {
    notify("Still working on the last change", NoticeTone::Info);
}

void PowerViewModel::toggle_measurement() {
    if (averager_.running()) {
        averager_.cancel();
    } else if (!sample_.has_current) {
        notify("No battery current reading", NoticeTone::Warning);
    }
    else if (sample_.external_power) {
        // The gauge then shows charge current, not what the device draws.
        notify("On USB power: unplug to measure", NoticeTone::Warning);
    }
    else {
        averager_.start(kMeasureSeconds);
    }
    touch();
}

void PowerViewModel::take_sample() {
    sample_ = platform::read_power_sample();

    std::copy(history_.begin() + 1, history_.end(), history_.begin());
    history_.back() = sample_.has_current ? static_cast<float>(sample_.current_ma) : -1.0F;

    const uint32_t now = lv_tick_get();
    usb_irq_rate_.update(sample_.usb_interrupts, lv_tick_diff(now, last_usb_tick_));
    last_usb_tick_ = now;

    if (averager_.running()) {
        if (sample_.external_power) {
            averager_.cancel();
            notify("Measurement stopped: USB power plugged in", NoticeTone::Warning);
        }
        else if (!sample_.has_current) {
            if (averager_.miss()) {
                notify("Measurement stopped: no current reading", NoticeTone::Warning);
            }
        }
        else if (averager_.add(sample_.current_ma)) {
            notify("Measurement done", NoticeTone::Success);
        }
    }
    touch();
}

void PowerViewModel::sample_timer_cb(lv_timer_t* timer) {
    static_cast<PowerViewModel*>(lv_timer_get_user_data(timer))->take_sample();
}

namespace {

// The helper prints one line per action and "error: ..." on failure; the last
// meaningful line is what fits on a toast.
std::string last_line(const std::string& text, bool errors_only) {
    std::istringstream lines(text);
    std::string line;
    std::string best;
    while (std::getline(lines, line)) {
        if (line.empty()) {
            continue;
        }
        const bool is_error = line.rfind("error:", 0) == 0 || line.rfind("sudo:", 0) == 0;
        if (!errors_only || is_error) {
            best = line;
        }
    }
    if (best.size() > 60) {
        best.resize(60);
    }
    return best;
}

} // namespace

// Takes every result the helper has ready, in the order the runs were asked
// for. Runs end in that order too, which is what lets a result be matched to
// its request without an id:
//
// - A status result is parsed into the model. It was read after every change
//   that has finished so far, so those changes stop blocking their rows.
//   While a backlight run is still out, the level the user asked for stays on
//   screen in place of the older one this status carries.
// - Any other result belongs to the oldest entry of pending_runs_. After a
//   backlight step, a level asked for during the run is sent straight away,
//   without a notice. Otherwise the user is told how the run went, with the
//   helper's own last error line when it failed, and a status is asked for.
//
// The poll timer is paused again once the helper has nothing left to do.
void PowerViewModel::poll_helper() {
    platform::HelperResult result;
    bool changed = false;
    while (helper_.poll(result)) {
        changed = true;
        if (result.tag == kTagStatus) {
            status_queued_ = false;
            const bool ok = result.exit_code == 0 && model_.parse_status(result.output);
            if (!ok && helper_ok_) {
                notify("Helper not available: is the package installed?", NoticeTone::Error);
            }
            helper_ok_ = ok;
            // Results come back in the order the helper ran them, so this
            // status was read after every change that has finished so far.
            changes_.status_read();
            backlight_.status_read();
            if (const auto target = backlight_.target()) {
                model_.set_backlight_percent(*target); // a newer step is still on its way
            }
            continue;
        }

        PendingRun run{};
        if (!pending_runs_.empty()) {
            run = std::move(pending_runs_.front());
            pending_runs_.pop_front();
        }
        changes_.finish();
        const std::string& description = run.description;
        if (run.backlight_step) {
            if (const auto next = backlight_.finish(result.exit_code == 0)) {
                // Keys were pressed during the run: go straight to the latest value.
                mutate({"set", "backlight", std::to_string(*next)}, "", {}, true);
                continue;
            }
        }
        if (result.exit_code == 0) {
            if (!description.empty()) {
                notify(description, NoticeTone::Success);
            }
        } else {
            std::string reason = last_line(result.output, true);
            if (result.exit_code == -2) {
                reason = "helper timed out";
            } else if (reason.rfind("sudo:", 0) == 0) {
                reason = "no sudo permission for the helper";
            } else if (reason.empty()) {
                reason = "helper failed (" + std::to_string(result.exit_code) + ")";
            }
            notify(reason, NoticeTone::Error);
        }
        refresh_status();
    }
    if (!helper_.busy()) {
        lv_timer_pause(poll_timer_);
    }
    if (changed) {
        touch();
    }
}

void PowerViewModel::poll_timer_cb(lv_timer_t* timer) {
    static_cast<PowerViewModel*>(lv_timer_get_user_data(timer))->poll_helper();
}

void PowerViewModel::mutate(std::vector<std::string> args,
                            std::string description,
                            const model::ChangeScope& scope,
                            bool backlight_step) {
    pending_runs_.push_back({std::move(description), backlight_step});
    changes_.begin(scope);
    helper_.submit(kTagMutation, std::move(args), true);
    lv_timer_resume(poll_timer_);
    touch();
}

} // namespace viewmodel
