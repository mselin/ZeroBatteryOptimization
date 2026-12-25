/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * What the four pages show and what their keys do: the glue between the
 * screens, the plain PowerModel, the root helper and the readings from /sys.
 *
 * The application creates one PowerViewModel and hands it to every screen. A
 * screen observes revision_subject(), which counts up whenever something here
 * changed, and redraws from the getters. A key press calls one of the
 * requests below.
 *
 * Nothing here changes the system. A change becomes one run of zbo-helper
 * (helper_client.h), and the request returns at once. When the run has ended,
 * the user is told how it went and the helper is asked for its status again,
 * so the rows show what the helper read back from the system. Until that
 * status has arrived, a request for the same rows is refused with a short
 * notice, because it would be decided from what is no longer true
 * (pending_changes.h). Two values are shown ahead of the helper, the backlight
 * level and the governor choice, so that a key shows its effect at once.
 *
 * Two LVGL timers drive it: one takes a reading every second, the other
 * collects the helper's results while a run is under way. Everything here
 * runs on the LVGL thread.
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

// The kind of a notice to the user. How each kind looks is the application's
// choice.
enum class NoticeTone { Info, Success, Warning, Error };

class PowerViewModel {
public:
    // How the view model reaches the user. It knows no widget: the application
    // gives it one function that shows a short notice and one that asks before
    // `on_confirm` runs.
    using NotifyFn = std::function<void(const std::string& message, NoticeTone tone)>;
    using ConfirmFn = std::function<void(const std::string& title,
                                         const std::string& body,
                                         std::function<void()> on_confirm)>;

    // Readings kept for the chart on the Status page: one a second, so a minute.
    static constexpr std::size_t kHistorySize = 60;
    // Length of one run on the Measure page, in seconds (one reading a second).
    static constexpr int kMeasureSeconds = 30;
    // The reference measurements show ~8000 IRQ/s with the hub powered and
    // close to none with it off.
    static constexpr double kHubIrqThreshold = 2000.0;

    // `sets_path` is the file the user's own sets are loaded from and saved to.
    // Starts the timers, takes the first reading and asks for the first status.
    explicit PowerViewModel(std::string sets_path);
    ~PowerViewModel();

    PowerViewModel(const PowerViewModel&) = delete;
    PowerViewModel& operator=(const PowerViewModel&) = delete;

    // Without hooks a notice is dropped and a confirmation counts as given.
    void set_ui_hooks(NotifyFn notify, ConfirmFn confirm);

    // What the screens observe and read.
    lv_subject_t* revision_subject() { return revision_.native(); }
    void touch(); // tell the screens something changed

    model::PowerModel& model() { return model_; }
    const platform::PowerSample& sample() const { return sample_; }
    // Battery current in mA, oldest first; negative entries mean "no reading".
    const std::array<float, kHistorySize>& history() const { return history_; }
    // Interrupts a second from the USB controller, between the last two
    // readings.
    double usb_irq_rate() const {
        return usb_irq_rate_.rate();
    }
    bool hub_warning() const {
        return usb_irq_rate() > kHubIrqThreshold;
    }
    // A helper run is queued or under way, or its result is not collected yet.
    bool busy() const { return helper_.busy(); }
    // False while the last status run failed or could not be understood.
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

    // The requests. Each returns at once; the outcome arrives as a notice and
    // as a new status. `mask` has one bit for each row of the Tweaks page.
    void refresh_status();
    void apply(model::ItemMask mask);
    void undo(model::ItemMask mask);
    // Makes the applied tweaks exactly those of one set of the Sets page.
    void apply_set(std::size_t index);
    // Puts back everything the helper recorded, the backlight and the boot
    // option included.
    void restore_all();
    // Keep tweaks after a restart (off unless the user asks for it).
    void set_autostart(bool enable);
    // Picks the governor the "CPU governor" row uses. It takes effect at once
    // only while that row is applied; otherwise it is stored for the next apply.
    void set_governor(const std::string& name);
    // Left/right on the governor row: the next choice after the current one.
    void cycle_governor(int direction);
    // One step of the backlight keys, in percent of full brightness. The level
    // stays between 5 and 100; the helper holds the same lower limit.
    void adjust_backlight(int delta_percent);
    // Stores the rows ticked on the Tweaks page as one of the user's own sets,
    // and writes the sets file. False when nothing was stored: the set is a
    // built-in one, or no row is ticked.
    bool save_selection_to(std::size_t set_index);

    // Runs `action` directly, or after a confirmation dialog when `ask`.
    void confirm(bool ask,
                 const std::string& title,
                 const std::string& body,
                 std::function<void()> action);
    void notify(const std::string& message, NoticeTone tone = NoticeTone::Info);
    // The notice for a request that was refused because of a change under way.
    void notify_busy();

    // The Measure page: the average current over kMeasureSeconds on battery.
    model::CurrentAverager& averager() { return averager_; }
    // Starts a run, or stops the one that is going.
    void toggle_measurement();

    // Cursor positions survive page switches.
    int tweaks_cursor{0};
    int sets_cursor{0};

private:
    // Every second: one reading for the pages, the chart and a measurement.
    void take_sample();
    static void sample_timer_cb(lv_timer_t* timer);

    // While the helper is busy: collects what it has finished.
    void poll_helper();
    static void poll_timer_cb(lv_timer_t* timer);

    // Queues one helper run that changes the system. `description` is the
    // notice when it succeeds (empty: none), `scope` is what it may change.
    void mutate(std::vector<std::string> args,
                std::string description,
                const model::ChangeScope& scope,
                bool backlight_step = false);

    // What the helper last reported, and the user's sets and selection.
    model::PowerModel model_;
    model::CurrentAverager averager_;
    platform::HelperClient helper_;

    // The latest reading and the chart: oldest first, -1 for "no reading".
    platform::PowerSample sample_;
    std::array<float, kHistorySize> history_{};

    // One entry for each change the helper has not finished, oldest first.
    // The helper answers in the order it was asked, so the front entry
    // belongs to the next result.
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

    // The USB interrupt counter is turned into a rate over the time between
    // two readings, in LVGL ticks (ms).
    uint32_t last_usb_tick_{0};
    model::CounterRate usb_irq_rate_;

    bool helper_ok_{true};
    // A status run is queued, so a second one would add nothing.
    bool status_queued_{false};
};

} // namespace viewmodel
