/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Glue between the screens, the plain PowerModel, the root helper and the
 * sysfs readings. Screens observe revision_subject() and redraw from the
 * getters; everything here runs on the LVGL thread.
 */

#pragma once

#include "helper_client.h"
#include "measurement.h"
#include "pending_changes.h"
#include "power_model.h"
#include "subjects.h"
#include "sys_stats.h"

#include "lvgl.h"

#include <array>
#include <deque>
#include <functional>
#include <string>

namespace viewmodel {

enum class NoticeTone { Info, Success, Warning, Error };

class PowerViewModel {
public:
    using NotifyFn = std::function<void(const std::string& message, NoticeTone tone)>;
    using ConfirmFn = std::function<void(const std::string& title,
                                         const std::string& body,
                                         std::function<void()> on_confirm)>;

    static constexpr std::size_t kHistorySize = 60;
    static constexpr int kMeasureSeconds = 30;
    // The reference measurements show ~8000 IRQ/s with the hub powered and
    // close to none with it off.
    static constexpr double kHubIrqThreshold = 2000.0;

    explicit PowerViewModel(std::string sets_path);
    ~PowerViewModel();

    PowerViewModel(const PowerViewModel&) = delete;
    PowerViewModel& operator=(const PowerViewModel&) = delete;

    void set_ui_hooks(NotifyFn notify, ConfirmFn confirm);

    lv_subject_t* revision_subject() { return revision_.native(); }
    void touch(); // tell the screens something changed

    model::PowerModel& model() { return model_; }
    const platform::PowerSample& sample() const { return sample_; }
    // Oldest first; negative entries mean "no reading".
    const std::array<float, kHistorySize>& history() const { return history_; }
    double usb_irq_rate() const {
        return usb_irq_rate_.rate();
    }
    bool hub_warning() const {
        return usb_irq_rate() > kHubIrqThreshold;
    }
    bool busy() const { return helper_.busy(); }
    bool helper_ok() const { return helper_ok_; }

    // True while a change to any of these rows (or to "keep after restart")
    // has been sent and its outcome is not on screen yet. Requests that
    // overlap one are dropped with a short notice instead of being queued.
    bool changing(model::ItemMask mask) const {
        return changes_.blocks({mask, false, false});
    }
    bool changing_autostart() const {
        return changes_.blocks({0, true, false});
    }
    void notify_busy();

    void refresh_status();
    void apply(model::ItemMask mask);
    void undo(model::ItemMask mask);
    void apply_set(std::size_t index);
    void restore_all();
    // Keep tweaks after a restart (off unless the user asks for it).
    void set_autostart(bool enable);
    // Picks the governor the "CPU governor" row uses. It takes effect at once
    // only while that row is applied; otherwise it is stored for the next apply.
    void set_governor(const std::string& name);
    // Left/right on the governor row: the next choice after the current one.
    void cycle_governor(int direction);
    void adjust_backlight(int delta_percent);
    bool save_selection_to(std::size_t set_index);

    // Runs `action` directly, or after a confirmation dialog when `ask`.
    void confirm(bool ask,
                 const std::string& title,
                 const std::string& body,
                 std::function<void()> action);
    void notify(const std::string& message, NoticeTone tone = NoticeTone::Info);

    model::CurrentAverager& averager() { return averager_; }
    void toggle_measurement();

    // Cursor positions survive page switches.
    int tweaks_cursor{0};
    int sets_cursor{0};

private:
    static void sample_timer_cb(lv_timer_t* timer);
    static void poll_timer_cb(lv_timer_t* timer);
    void take_sample();
    void poll_helper();
    void mutate(std::vector<std::string> args,
                std::string description,
                const model::ChangeScope& scope,
                bool backlight_step = false);

    model::PowerModel model_;
    model::CurrentAverager averager_;
    platform::HelperClient helper_;
    platform::PowerSample sample_;
    std::array<float, kHistorySize> history_{};
    struct PendingRun {
        std::string description;
        bool backlight_step;
    };
    std::deque<PendingRun> pending_runs_;
    model::ChangeTracker changes_;
    model::BacklightRequest backlight_;
    std::string sets_path_;
    NotifyFn notify_;
    ConfirmFn confirm_;
    reactive::IntSubject revision_;
    lv_timer_t* sample_timer_{nullptr};
    lv_timer_t* poll_timer_{nullptr};
    uint32_t last_usb_tick_{0};
    model::CounterRate usb_irq_rate_;
    bool helper_ok_{true};
    bool status_queued_{false};
};

} // namespace viewmodel
