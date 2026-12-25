/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * What the app can read about power without privileges: the battery, the
 * SoC temperature, the CPU governor and the USB controller's interrupt
 * counter. These are the figures a tweak is judged by.
 *
 * The power view model takes one sample a second and shows it on the Status
 * and Measure pages. A sample is the readings of one moment and nothing more:
 * rates and averages over time are worked out in the model (measurement.h).
 * Everything comes from files under /sys and /proc. A file that is missing or
 * does not hold a number leaves its field at "not known", it is never an
 * error, because kernels and boards differ in what they offer.
 *
 * The title bar's small battery and network icons have a reader of their own
 * (device_status.h).
 */

#pragma once

#include <string>

namespace platform {

// The power readings of one moment. A value that could not be read keeps the
// default below: a `has_` flag that is false, -1, or an empty text. The
// battery fields describe the first battery the kernel lists, and without one
// `battery_present` is false and they all keep their defaults.
struct PowerSample {
    bool battery_present{false};
    bool charging{false};
    // Charging, full, or plugged in with charging held off ("Not charging").
    // The battery current then says nothing about what the device draws.
    bool external_power{false};
    int percent{-1}; // charge level, 0 to 100
    bool has_current{false};
    double current_ma{0.0}; // mA, magnitude; into the battery while `charging`
    bool has_voltage{false};
    double voltage_v{0.0};      // V, always above 0 when `has_voltage`
    double runtime_hours{-1.0}; // h, estimate while discharging, -1 if unknown
    bool has_temperature{false};
    double temperature_c{0.0};    // degrees Celsius, the SoC's first thermal zone
    std::string governor;         // of the first CPU, as the kernel names it
    long long usb_interrupts{-1}; // count since boot for dwc2/dwc_otg, -1 if absent
};

// Reads everything afresh. Called from the UI thread: these are a handful of
// small files that the kernel answers from memory.
PowerSample read_power_sample();

} // namespace platform
