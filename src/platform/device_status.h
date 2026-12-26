/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

// What the title bar's small icons show: whether there is Wi-Fi and how strong,
// whether a cable network is up, and how full the battery is. This module
// comes from the CardputerZero app template, and its code is the template's.
//
// The title bar reads a fresh status on its own timer. Everything comes from
// files under /sys and /proc that need no privileges, and a file that is
// missing leaves its fields at "not there". The desktop build reads nothing
// and reports everything present and full, so the simulator shows every icon.
//
// The figures the power pages work with (current, voltage, runtime) are not
// here: they have a reader of their own (sys_stats.h).

#pragma once

#include <cstdint>

namespace platform {

// The network and battery state of one moment. "Present" means the kernel
// lists such a device, "connected" that its link is up (it has a carrier).
// A percentage is 0 to 100, or -1 when it could not be read.
struct DeviceStatus {
    bool wifi_present{false};
    bool wifi_connected{false};
    int32_t wifi_strength_percent{-1}; // of the first connected Wi-Fi interface
    bool ethernet_present{false};
    bool ethernet_connected{false};
    bool battery_present{false}; // a battery whose charge level could be read
    bool battery_charging{false};
    int32_t battery_percent{-1};
};

DeviceStatus read_device_status();

} // namespace platform
