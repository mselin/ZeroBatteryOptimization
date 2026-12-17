# SPDX-FileCopyrightText: 2026 mselin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Checks on files the package hands to other programs on the device.

Both checks exist because 0.1.2 got them wrong and left a device stuck at
the launcher's startup logo.
"""

import configparser
import os
import pathlib
import struct
import subprocess
import tempfile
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

    def service(self, key):
        # configparser keeps only the last of repeated keys; read them all.
        text = (ROOT / "packaging/zero-battery-opt.service").read_text()
        return [line.split("=", 1)[1] for line in text.splitlines()
                if line.startswith(key + "=")]

    def test_sandbox(self):
        expected = {
            "ProtectSystem": ["strict"],
            "CapabilityBoundingSet": [""],
            "NoNewPrivileges": ["yes"],
            "ProtectHome": ["yes"],
            "PrivateTmp": ["yes"],
            "PrivateDevices": ["yes"],
            "ReadOnlyPaths": ["/proc"],
            "RestrictAddressFamilies": ["AF_UNIX"],
            "SystemCallFilter": ["@system-service", "~@privileged @resources"],
            "StateDirectory": ["zero-battery-opt"],
            "RuntimeDirectory": ["zero-battery-opt"],
            "RuntimeDirectoryPreserve": ["yes"],
        }
        for key, value in expected.items():
            self.assertEqual(self.service(key), value, key)

    def test_sandbox_leaves_what_the_helper_needs(self):
        # Each of these would stop "zbo-helper boot" from doing its work.
        for key in ("ProtectKernelTunables", "PrivateNetwork", "ProcSubset"):
            self.assertEqual(self.service(key), [], key)

    def test_writable_directories_match_the_helper(self):
        import importlib.machinery
        import importlib.util
        loader = importlib.machinery.SourceFileLoader("zbo_helper_unit", str(ROOT / "helper/zbo-helper"))
        spec = importlib.util.spec_from_loader(loader.name, loader)
        zbo = importlib.util.module_from_spec(spec)
        loader.exec_module(zbo)
        self.assertEqual(zbo.STATE_DIR, "/var/lib/" + self.service("StateDirectory")[0])
        self.assertEqual(os.path.dirname(zbo.LOCK_FILE),
                         "/run/" + self.service("RuntimeDirectory")[0])

    def test_not_enabled_at_install(self):
        postinst = (ROOT / "packaging/postinst").read_text()
        self.assertNotIn("systemctl enable", postinst)


class RemovalScriptTest(unittest.TestCase):
    """prerm and postrm, run against a scratch directory instead of the system."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.base = pathlib.Path(self.tmp.name)
        self.state = self.base / "state"
        self.state.mkdir()
        (self.state / "state.json").write_text("{}")
        self.helper = self.base / "zbo-helper"

    def script(self, name, argument, helper_exit=0):
        self.helper.write_text("#!/bin/sh\nexit %d\n" % helper_exit)
        self.helper.chmod(0o755)
        text = (ROOT / "packaging" / name).read_text()
        for real, scratch in (("/usr/libexec/zero-battery-opt/zbo-helper", str(self.helper)),
                              ("/var/lib/zero-battery-opt", str(self.state)),
                              ("/run/systemd/system", str(self.base / "no-systemd"))):
            text = text.replace(real, scratch)
        self.assertNotIn("zero-battery-opt/", text.replace(str(self.base), ""), name)
        return subprocess.run(["sh", "-c", text, name, argument], capture_output=True, text=True, check=False)

    def test_purge_removes_the_state_after_a_clean_restore(self):
        self.assertEqual(self.script("prerm", "remove").returncode, 0)
        self.assertEqual(self.script("postrm", "remove").returncode, 0)
        self.assertTrue(self.state.exists())
        self.assertEqual(self.script("postrm", "purge").returncode, 0)
        self.assertFalse(self.state.exists())

    def test_purge_keeps_the_state_when_the_restore_failed(self):
        self.assertEqual(self.script("prerm", "remove", helper_exit=1).returncode, 0)
        result = self.script("postrm", "purge")
        self.assertEqual(result.returncode, 0)
        self.assertTrue((self.state / "state.json").exists())
        self.assertIn("keeping", result.stderr)

    def test_a_later_clean_restore_lets_purge_remove_it(self):
        self.script("prerm", "remove", helper_exit=1)
        self.assertEqual(self.script("prerm", "remove").returncode, 0)
        self.script("postrm", "purge")
        self.assertFalse(self.state.exists())

    def test_upgrade_does_not_restore_or_mark(self):
        self.assertEqual(self.script("prerm", "upgrade", helper_exit=1).returncode, 0)
        self.assertEqual(sorted(p.name for p in self.state.iterdir()), ["state.json"])


if __name__ == "__main__":
    unittest.main()
