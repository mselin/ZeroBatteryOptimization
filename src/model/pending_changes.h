/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Bookkeeping for helper runs that have been queued but whose effect is not
 * yet in the status the screens show. Until it is, a key press would be
 * decided from stale state (a second ENTER on a row would queue the opposite
 * of what the user sees), so the view model refuses changes that overlap one
 * still under way.
 *
 * The power view model owns one ChangeTracker and one BacklightRequest, and
 * tells them when it queues a run, when a run ends and when a status result
 * arrives. Nothing here talks to the helper. Plain C++, no LVGL, unit-tested
 * on the host (tests/test_power_model.cpp).
 */

#pragma once

#include "power_model.h"

#include <deque>
#include <optional>

namespace model {

// What one helper run may change. An empty scope overlaps nothing, so a run
// that has one blocks no key.
struct ChangeScope {
    ItemMask items{0};
    bool autostart{false};
    bool backlight{false};

    bool overlaps(const ChangeScope& other) const {
        return (items & other.items) != 0 || (autostart && other.autostart) || (backlight && other.backlight);
    }
    void add(const ChangeScope& other) {
        items |= other.items;
        autostart = autostart || other.autostart;
        backlight = backlight || other.backlight;
    }
};

// The helper runs requests in order, so the oldest begun change is the one a
// result belongs to, and any status result that arrives after a change's
// result was read after that change ran.
class ChangeTracker {
public:
    // A run with this scope was queued.
    void begin(const ChangeScope& scope) {
        running_.push_back(scope);
    }

    // The oldest run ended (well or badly); its scope stays blocked until the
    // next status result.
    void finish() {
        if (!running_.empty()) {
            unconfirmed_.add(running_.front());
            running_.pop_front();
        }
    }

    // A status result arrived: everything that had finished is now on screen.
    void status_read() {
        unconfirmed_ = {};
    }

    // Would a change of `scope` be decided from state the screen does not
    // show yet?
    bool blocks(const ChangeScope& scope) const {
        return scope.overlaps(blocked());
    }
    ItemMask blocked_items() const {
        return blocked().items;
    }

private:
    ChangeScope blocked() const {
        ChangeScope all = unconfirmed_;
        for (const auto& scope : running_) {
            all.add(scope);
        }
        return all;
    }

    std::deque<ChangeScope> running_;
    ChangeScope unconfirmed_;
};

// Backlight steps arrive faster than the helper runs. Only one run is out at
// a time; presses during it move the target, and one more run follows with
// the latest value. While a target is set it is what the screen shows, so the
// percentage never steps back to an intermediate value. All values are the
// backlight in percent.
class BacklightRequest {
public:
    std::optional<int> target() const {
        return target_;
    }

    // Returns true when the caller has to start a helper run for `percent`.
    bool request(int percent) {
        target_ = percent;
        if (running_) {
            return false;
        }
        running_ = true;
        sent_ = percent;
        return true;
    }

    // The run ended. Returns the value for a follow-up run, if one is needed.
    std::optional<int> finish(bool ok) {
        running_ = false;
        if (!ok) {
            target_.reset();
        }
        if (!target_ || *target_ == sent_) {
            return std::nullopt;
        }
        running_ = true;
        sent_ = *target_;
        return target_;
    }

    // A status result arrived. Between runs it shows the real value, so the
    // target has served its purpose.
    void status_read() {
        if (!running_) {
            target_.reset();
        }
    }

    // Something else (restore) sets the backlight: stop insisting on a target.
    void cancel() {
        target_.reset();
    }

private:
    std::optional<int> target_;
    int sent_{0};
    bool running_{false};
};

} // namespace model
