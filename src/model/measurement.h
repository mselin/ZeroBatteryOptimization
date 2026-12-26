/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Figures worked out from the readings the app takes once a second. A single
 * reading says little: the battery current jumps about, and the kernel counts
 * USB interrupts since boot. What the screens show is a figure over time, a
 * rate or an average.
 *
 * The power view model owns one of each class here and feeds it every sample;
 * the screens read the result. Nothing here reads the device or keeps time:
 * the caller passes the reading and, where it matters, how long ago the last
 * one was. Plain C++, unit-tested on the host (tests/test_power_model.cpp).
 */

#pragma once

#include <cstdint>

namespace model {

// Events per second from a cumulative counter that is read now and then.
// The rate is 0 whenever it cannot be worked out: the counter is missing
// (negative), has just appeared, or went backwards (the driver was reloaded).
// A rate from before any of those says nothing about now.
class CounterRate {
public:
    double update(long long count, std::uint32_t elapsed_ms) {
        if (count >= 0 && last_ >= 0 && count >= last_ && elapsed_ms > 0) {
            rate_ = static_cast<double>(count - last_) * 1000.0 / elapsed_ms;
        }
        else if (count < 0 || last_ < 0 || count < last_) {
            rate_ = 0.0;
        }
        last_ = count;
        return rate_;
    }
    double rate() const {
        return rate_;
    }

private:
    long long last_{-1};
    double rate_{0.0};
};

// Averages battery current, in mA, over a fixed number of readings and keeps
// the previous result, so a tweak can be judged by a before/after pair. A run
// is started, fed one reading a time, and ends by itself: complete, given up
// after too many missing readings, or cancelled. Only a complete run changes
// the results.
class CurrentAverager {
public:
    void start(int samples_wanted);
    // Returns true when this sample completed the run.
    bool add(double milliamps);
    // A second went by without a reading. Returns true when that was one too
    // many in a row and the run was given up, so it cannot hang for ever.
    bool miss();
    static constexpr int kMaxMissed = 3;
    // Ends a run and keeps the results.
    void cancel();
    // Ends a run and forgets the results as well.
    void clear();

    bool running() const {
        return running_;
    }
    int samples_wanted() const {
        return wanted_;
    }
    int samples_taken() const {
        return taken_;
    }
    bool has_latest() const {
        return has_latest_;
    }
    bool has_previous() const {
        return has_previous_;
    }
    double latest() const {
        return latest_;
    }
    double previous() const {
        return previous_;
    }

private:
    bool running_{false};
    int wanted_{0};
    int taken_{0};
    double sum_{0.0};
    int missed_{0};
    bool has_latest_{false};
    bool has_previous_{false};
    double latest_{0.0};
    double previous_{0.0};
};

} // namespace model
