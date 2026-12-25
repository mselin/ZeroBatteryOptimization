/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "measurement.h"

namespace model {

void CurrentAverager::start(int samples_wanted) {
    running_ = samples_wanted > 0;
    wanted_ = samples_wanted;
    taken_ = 0;
    sum_ = 0.0;
    missed_ = 0;
}

bool CurrentAverager::add(double milliamps) {
    if (!running_) {
        return false;
    }
    sum_ += milliamps;
    missed_ = 0;
    if (++taken_ < wanted_) {
        return false;
    }
    running_ = false;
    if (has_latest_) {
        previous_ = latest_;
        has_previous_ = true;
    }
    latest_ = sum_ / taken_;
    has_latest_ = true;
    return true;
}

bool CurrentAverager::miss() {
    if (!running_ || ++missed_ < kMaxMissed) {
        return false;
    }
    cancel();
    return true;
}

void CurrentAverager::cancel() {
    running_ = false;
    taken_ = 0;
    sum_ = 0.0;
    missed_ = 0;
}

void CurrentAverager::clear() {
    cancel();
    has_latest_ = false;
    has_previous_ = false;
}

} // namespace model
