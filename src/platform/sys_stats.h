/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Unprivileged readings from sysfs/procfs: battery, SoC temperature, CPU
 * governor and the USB controller interrupt counter.
 */

#pragma once

#include <string>

namespace platform {

struct PowerSample {
    bool battery_present{false};
    bool charging{false};
    // Charging, full, or plugged in with charging held off ("Not charging").
    // The battery current then says nothing about what the device draws.
    bool external_power{false};
    int percent{-1};
    bool has_current{false};
    double current_ma{0.0}; // magnitude; into the battery while `charging`
    bool has_voltage{false};
    double voltage_v{0.0};
    double runtime_hours{-1.0}; // estimate while discharging, -1 if unknown
    bool has_temperature{false};
    double temperature_c{0.0};
    std::string governor;
    long long usb_interrupts{-1}; // cumulative count for dwc2/dwc_otg, -1 if absent
};

PowerSample read_power_sample();

} // namespace platform
