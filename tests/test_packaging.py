# SPDX-FileCopyrightText: 2026 mselin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Checks on files the package hands to other programs on the device.

Both checks exist because 0.1.2 got them wrong and left a device stuck at
the launcher's startup logo.
"""

import configparser
import pathlib
import struct
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
PNG_MAGIC = b"\x89PNG\r\n\x1a\n"


class LauncherIconTest(unittest.TestCase):
    def test_icons_are_8_bit_rgba(self):
        # LVGL's lodepng decoder, as built into older APPLaunch releases,
        # overflows its buffer on 16-bit PNGs and takes the launcher down.
        icons = sorted((ROOT / "assets/images").glob("zero-battery-opt*.png"))
        self.assertEqual(len(icons), 3)
        for icon in icons:
            data = icon.read_bytes()
            self.assertEqual(data[:8], PNG_MAGIC, icon.name)
            self.assertEqual(data[12:16], b"IHDR", icon.name)
            width, height, depth, colour, _, _, interlace = struct.unpack(">IIBBBBB", data[16:29])
            self.assertEqual(depth, 8, "%s must be 8 bits per channel" % icon.name)
            self.assertEqual(colour, 6, "%s must be RGBA" % icon.name)
            self.assertEqual(interlace, 0, icon.name)
            self.assertEqual(width, height, icon.name)
            self.assertIn(width, (80, 100), icon.name)


class BootUnitTest(unittest.TestCase):
    def setUp(self):
        self.unit = configparser.ConfigParser(strict=False, interpolation=None)
        self.unit.optionxform = str
        self.unit.read(ROOT / "packaging/zero-battery-opt.service")

    def test_no_ordering_cycle_with_install_target(self):
        wanted_by = self.unit["Install"]["WantedBy"].split()
        after = self.unit["Unit"].get("After", "").split()
        self.assertEqual(set(wanted_by) & set(after), set())

    def test_only_runs_with_saved_state(self):
        self.assertEqual(self.unit["Unit"]["ConditionPathExists"],
                         "/var/lib/zero-battery-opt/state.json")

    def test_not_enabled_at_install(self):
        postinst = (ROOT / "packaging/postinst").read_text()
        self.assertNotIn("systemctl enable", postinst)


if __name__ == "__main__":
    unittest.main()
