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

constexpr int kTagStatus = 0;
constexpr int kTagMutation = 1;
constexpr int kBacklightMin = 5;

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

void PowerViewModel::notify(const std::string& message, NoticeTone tone) {
    if (notify_) {
        notify_(message, tone);
    }
}

void PowerViewModel::confirm(bool ask,
                             const std::string& title,
                             const std::string& body,
                             std::function<void()> action) {
    if (ask && confirm_) {
        confirm_(title, body, std::move(action));
    } else if (action) {
        action();
    }
}

void PowerViewModel::refresh_status() {
    if (status_queued_) {
        return;
    }
    status_queued_ = true;
    helper_.submit(kTagStatus, {"status"}, false);
    lv_timer_resume(poll_timer_);
}

void PowerViewModel::mutate(std::vector<std::string> args, std::string description) {
    pending_descriptions_.push_back(std::move(description));
    helper_.submit(kTagMutation, std::move(args), true);
    lv_timer_resume(poll_timer_);
    touch();
}

void PowerViewModel::apply(model::ItemMask mask) {
    mask &= model_.available_mask();
    if (mask) {
        mutate({"apply", model::mask_to_csv(mask)},
               "Applied " + std::to_string(model::mask_count(mask)) + " tweak(s)");
    }
}

void PowerViewModel::undo(model::ItemMask mask) {
    mask &= model_.managed_mask();
    if (mask) {
        mutate({"undo", model::mask_to_csv(mask)},
               "Undid " + std::to_string(model::mask_count(mask)) + " tweak(s)");
    } else {
        notify("Nothing to undo there", NoticeTone::Info);
    }
}

void PowerViewModel::apply_set(std::size_t index) {
    if (index >= model::kSetCount) {
        return;
    }
    const auto& set = model_.set(index);
    if (set.items == 0) {
        notify(std::string(set.name) + " is empty: tick tweaks, then S", NoticeTone::Warning);
        return;
    }
    // sync = undo what this app changed but the set does not list, then apply
    // the set, so switching sets never leaves stale tweaks behind.
    mutate({"sync", model::mask_to_csv(set.items & model_.available_mask())},
           std::string("Set: ") + set.name);
}

void PowerViewModel::restore_all() {
    mutate({"restore"}, "Restored original settings");
}

void PowerViewModel::set_autostart(bool enable) {
    mutate({"autostart", enable ? "on" : "off"},
           enable ? "Tweaks will be re-applied at boot" : "Nothing runs at boot any more");
}

void PowerViewModel::set_governor(const std::string& name) {
    if (!name.empty()) {
        mutate({"set", "governor", name}, "Governor: " + name);
    }
}

void PowerViewModel::adjust_backlight(int delta_percent) {
    const int current = model_.backlight_percent();
    if (current < 0) {
        notify("No backlight control found", NoticeTone::Warning);
        return;
    }
    const int next = std::clamp(current + delta_percent, kBacklightMin, 100);
    if (next == current) {
        return;
    }
    model_.set_backlight_percent(next); // optimistic; status confirms it
    mutate({"set", "backlight", std::to_string(next)}, "");
}

bool PowerViewModel::save_selection_to(std::size_t set_index) {
    if (set_index >= model::kSetCount || !model_.set(set_index).custom) {
        return false;
    }
    if (model_.selection() == 0) {
        notify("Tick tweaks on the Tweaks page first", NoticeTone::Warning);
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

void PowerViewModel::toggle_measurement() {
    if (averager_.running()) {
        averager_.cancel();
    } else if (!sample_.has_current) {
        notify("No battery current reading", NoticeTone::Warning);
    } else {
        averager_.start(kMeasureSeconds);
    }
    touch();
}

void PowerViewModel::take_sample() {
    sample_ = platform::read_power_sample();

    std::copy(history_.begin() + 1, history_.end(), history_.begin());
    history_.back() = sample_.has_current ? static_cast<float>(sample_.current_ma) : -1.0F;

    const uint32_t now = lv_tick_get();
    if (sample_.usb_interrupts >= 0 && last_usb_interrupts_ >= 0) {
        const uint32_t elapsed = lv_tick_diff(now, last_usb_tick_);
        if (elapsed > 0 && sample_.usb_interrupts >= last_usb_interrupts_) {
            usb_irq_rate_ = static_cast<double>(sample_.usb_interrupts - last_usb_interrupts_) *
                            1000.0 / elapsed;
        }
    }
    last_usb_interrupts_ = sample_.usb_interrupts;
    last_usb_tick_ = now;

    if (averager_.running() && sample_.has_current && averager_.add(sample_.current_ma)) {
        notify("Measurement done", NoticeTone::Success);
    }
    touch();
}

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
            continue;
        }

        std::string description;
        if (!pending_descriptions_.empty()) {
            description = std::move(pending_descriptions_.front());
            pending_descriptions_.pop_front();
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

void PowerViewModel::sample_timer_cb(lv_timer_t* timer) {
    static_cast<PowerViewModel*>(lv_timer_get_user_data(timer))->take_sample();
}

void PowerViewModel::poll_timer_cb(lv_timer_t* timer) {
    static_cast<PowerViewModel*>(lv_timer_get_user_data(timer))->poll_helper();
}

} // namespace viewmodel
