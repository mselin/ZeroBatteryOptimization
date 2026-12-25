/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "sys_stats.h"

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace platform {
namespace {

// Where /sys and /proc are looked for. On the device that is the real ones.
std::string root_prefix() {
#if USE_DESKTOP
    // Lets the simulator show a fake device tree (see tools/run-simulator.sh).
    if (const char* root = std::getenv("ZBO_SYSROOT")) {
        return root;
    }
#endif
    return {};
}

// The first line of a file, without the line end. Most of these files hold
// one value on one line. `value` is left alone when the file cannot be read.
bool read_line(const std::filesystem::path& path, std::string& value) {
    std::ifstream file(path);
    if (!file || !std::getline(file, value)) {
        return false;
    }
    while (!value.empty() && (value.back() == '\n' || value.back() == '\r' || value.back() == ' ')) {
        value.pop_back();
    }
    return true;
}

// A file that holds one number. Text that does not start with a number, and
// "inf" or "nan", count as not readable and leave `value` alone.
bool read_number(const std::filesystem::path& path, double& value) {
    std::string text;
    if (!read_line(path, text) || text.empty()) {
        return false;
    }
    char* end = nullptr;
    const double parsed = std::strtod(text.c_str(), &end);
    if (end == text.c_str() || !std::isfinite(parsed)) {
        return false;
    }
    value = parsed;
    return true;
}

// Fills the battery fields from the first power supply of type "Battery".
//
// The kernel reports in millionths: voltage_now in uV, current_now in uA,
// power_now in uW, charge_now in uAh and energy_now in uWh. Some fuel gauges
// offer the current and charge files and others the power and energy ones,
// so each figure is taken from the first file that is there:
//
//   current  = current_now, or else power_now / voltage
//   runtime  = charge_now / current, or else energy_now / voltage / current
//
// The sign of the current differs between drivers, so only its size is kept
// and `status` says which way it flows. A runtime is worked out only while
// the battery is what feeds the device and the current is above 1 mA; below
// that the division gives a figure with no meaning.
void read_battery(const std::string& root, PowerSample& sample) {
    std::error_code error;
    const std::filesystem::path base = root + "/sys/class/power_supply";
    for (std::filesystem::directory_iterator it(base, error), end; !error && it != end;
         it.increment(error)) {
        const auto& dir = it->path();
        std::string type;
        if (!read_line(dir / "type", type) || type != "Battery") {
            continue;
        }
        sample.battery_present = true;

        double value = 0.0;
        if (read_number(dir / "capacity", value)) {
            sample.percent = static_cast<int>(std::lround(value));
        }
        std::string status;
        if (read_line(dir / "status", status)) {
            sample.charging = status == "Charging";
            sample.external_power = sample.charging || status == "Full" || status == "Not charging";
        }
        if (read_number(dir / "voltage_now", value) && value > 0) {
            sample.has_voltage = true;
            sample.voltage_v = value / 1e6;
        }
        if (read_number(dir / "current_now", value)) {
            sample.has_current = true;
            sample.current_ma = std::fabs(value) / 1e3;
        } else if (read_number(dir / "power_now", value) && sample.has_voltage) {
            sample.has_current = true;
            sample.current_ma = std::fabs(value) / 1e3 / sample.voltage_v;
        }
        if (sample.has_current && sample.current_ma > 1.0 && !sample.external_power) {
            if (read_number(dir / "charge_now", value) && value > 0) {
                sample.runtime_hours = (value / 1e3) / sample.current_ma;
            } else if (read_number(dir / "energy_now", value) && value > 0 && sample.has_voltage) {
                sample.runtime_hours = (value / 1e3 / sample.voltage_v) / sample.current_ma;
            }
        }
        return;
    }
}

// How often the USB controller has interrupted the CPUs since boot, from
// /proc/interrupts. A line there is the interrupt's number, one count for each
// CPU, and then text that names the driver, for example:
//
//    45:   120034   98211   GICv2  105 Level  dwc2_hsotg:usb1
//
// The controller is dwc2 or dwc_otg, depending on the kernel's driver, and
// can have more than one line; all of them are added up. Returns -1 when no
// line names it. The count matters because the powered USB hub keeps the
// controller interrupting thousands of times a second, so its rate shows
// whether the hub is on (see kHubIrqThreshold in power_viewmodel.h).
long long read_usb_interrupts(const std::string& root) {
    std::ifstream file(root + "/proc/interrupts");
    if (!file) {
        return -1;
    }
    long long total = -1;
    std::string line;
    while (std::getline(file, line)) {
        if (line.find("dwc2") == std::string::npos && line.find("dwc_otg") == std::string::npos) {
            continue;
        }
        std::istringstream fields(line);
        std::string token;
        fields >> token; // "NN:"
        long long count = 0;
        while (fields >> token) {
            char* end = nullptr;
            const long long parsed = std::strtoll(token.c_str(), &end, 10);
            if (end == token.c_str() || *end != '\0') {
                break; // first non-numeric column ends the per-CPU counters
            }
            count += parsed;
        }
        total = (total < 0 ? 0 : total) + count;
    }
    return total;
}

} // namespace

PowerSample read_power_sample() {
    const std::string root = root_prefix();
    PowerSample sample;
    read_battery(root, sample);

    double value = 0.0;
    if (read_number(root + "/sys/class/thermal/thermal_zone0/temp", value)) {
        sample.has_temperature = true;
        sample.temperature_c = value / 1000.0;
    }
    read_line(root + "/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor", sample.governor);
    sample.usb_interrupts = read_usb_interrupts(root);
    return sample;
}

} // namespace platform
