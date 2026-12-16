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

std::string root_prefix() {
#if USE_DESKTOP
    // Lets the simulator show a fake device tree (see tools/run-simulator.sh).
    if (const char* root = std::getenv("ZBO_SYSROOT")) {
        return root;
    }
#endif
    return {};
}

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
