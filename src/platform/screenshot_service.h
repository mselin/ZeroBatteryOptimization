/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

// Saves what the screen shows as a PNG file, for bug reports and for the
// pictures in the README. The app calls this when the Print key is pressed and
// tells the user where the file went, or why there is none.
//
// The picture is LVGL's own rendering of the active screen, so it is the same
// on the device and in the simulator. It leaves out what LVGL draws on its
// layers above the screen, the confirmation and help popups among them.
//
// Files go to Pictures/Screenshots in the user's home directory, each under a
// new name with the time in it. An existing file is never written over, and
// nothing is written to a directory that other users share.
//
// This module comes from the CardputerZero app template; where and how the
// file is created was made stricter here.

#pragma once

#include <string>

namespace platform::screenshot {

// Either `success` with the `path` of the new file, or an `error` text that
// can be shown to the user.
struct CaptureResult {
    bool success{false};
    std::string path;
    std::string error;
};

CaptureResult capture_active_screen();

} // namespace platform::screenshot
