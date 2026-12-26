# SPDX-FileCopyrightText: 2026 mselin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Tests for helper/zbo-helper against a fake root tree and fake commands.

Run with:  python3 -m unittest discover -s tests -v
"""

import importlib.machinery
import importlib.util
import io
import json
import os
import shutil
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout

HERE = os.path.dirname(os.path.abspath(__file__))
HELPER = os.path.join(HERE, "..", "helper", "zbo-helper")

loader = importlib.machinery.SourceFileLoader("zbo_helper", HELPER)
spec = importlib.util.spec_from_loader("zbo_helper", loader)
zbo = importlib.util.module_from_spec(spec)
loader.exec_module(zbo)

WIFI_UUID = "11111111-2222-3333-4444-555555555555"


class FakeSystem(zbo.System):
    """Fake root directory plus an in-memory systemctl / nmcli."""

    def __init__(self, root, root_user=True):
        super().__init__(root)
        self.root_user = root_user
        self.calls = []
        self.units = {
            "bluetooth.service": {"enabled": "enabled", "active": True},
            "avahi-daemon.service": {"enabled": "enabled", "active": True},
            "avahi-daemon.socket": {"enabled": "enabled", "active": True},
            "cloud-init-local.service": {"enabled": "enabled", "active": False},
            "apt-daily.timer": {"enabled": "enabled", "active": True},
            "man-db.timer": {"enabled": "disabled", "active": False},
            "lightdm.service": {"enabled": "enabled", "active": True},
            zbo.BOOT_UNIT: {"enabled": "disabled", "active": False},
        }
        self.iw_power_save = "on"
        self.fail_verbs = set()
        self.powersave = {WIFI_UUID: "0"}
        self.radio = "enabled"

    def is_root(self):
        return self.root_user

    def run(self, argv, timeout=30):
        self.calls.append(list(argv))
        tool, args = argv[0], argv[1:]
        if tool == "systemctl":
            return self.systemctl(args)
        if tool == "nmcli":
            return self.nmcli(args)
        if tool == "iw":
            if args[2:] == ["get", "power_save"]:
                return 0, "Power save: %s\n" % self.iw_power_save
            self.iw_power_save = args[-1]
            return 0, ""
        if tool == "ip":
            put(self.root, "/sys/class/net/%s/operstate" % args[2], "down\n")
            return 0, ""
        raise AssertionError("unexpected command: %r" % (argv,))

    def systemctl(self, args):
        verb, unit = args[0], args[-1]
        if verb == "restart":
            return 0, ""
        st = self.units.get(unit)
        if verb == "is-enabled":
            return (0, st["enabled"] + "\n") if st else (1, "not-found\n")
        if verb == "is-active":
            return (0, "active\n") if st and st["active"] else (3, "inactive\n")
        if st is None or verb in self.fail_verbs:
            return 1, ""
        if verb == "disable":
            st["enabled"] = "disabled"
            if "--now" in args:
                st["active"] = False
        elif verb == "enable":
            st["enabled"] = "enabled"
        elif verb == "start":
            st["active"] = True
        elif verb == "stop":
            st["active"] = False
        else:
            raise AssertionError("unexpected systemctl verb %s" % verb)
        return 0, ""

    def nmcli(self, args):
        if args[:2] == ["radio", "wifi"]:
            if len(args) == 3:
                self.radio = "enabled" if args[2] == "on" else "disabled"
                return 0, ""
            return 0, self.radio + "\n"
        if args[:4] == ["-t", "-f", "UUID,TYPE", "connection"]:
            return 0, "%s:802-11-wireless\nabc:loopback\n" % WIFI_UUID
        if args[0] == "-g":
            return 0, self.powersave[args[-1]] + "\n"
        if args[:2] == ["device", "set"]:
            if args[4] == "yes":
                put(self.root, "/sys/class/net/%s/operstate" % args[2], "up\n")
            return 0, ""
        if args[:2] == ["connection", "modify"]:
            self.powersave[args[2]] = args[4]
            return 0, ""
        raise AssertionError("unexpected nmcli call %r" % (args,))


def put(root, path, text):
    full = root + path
    os.makedirs(os.path.dirname(full), exist_ok=True)
    with open(full, "w") as fh:
        fh.write(text)


def get(root, path):
    with open(root + path) as fh:
        return fh.read().strip()


CONFIG_TXT = "# comment\ndtparam=audio=on\ngpu_mem=128\n[all]\nenable_uart=1\n"


class HelperBase(unittest.TestCase):
    KEEP = False

    def setUp(self):
        self.root = tempfile.mkdtemp(prefix="zbo-test-")
        self.addCleanup(shutil.rmtree, self.root, ignore_errors=True)
        r = self.root
        put(r, "/boot/firmware/config.txt", CONFIG_TXT)
        put(r, "/etc/systemd/journald.conf", "[Journal]\n")
        for n in (0,):
            base = "/sys/devices/system/cpu/cpufreq/policy%d" % n
            put(r, base + "/scaling_governor", "ondemand\n")
            put(r, base + "/scaling_available_governors",
                "conservative ondemand userspace powersave performance schedutil\n")
        put(r, "/sys/class/leds/ACT/brightness", "255\n")
        put(r, "/sys/class/leds/ACT/trigger", "none rc-feedback [mmc0] timer heartbeat\n")
        put(r, "/sys/class/leds/default-on/brightness", "1\n")
        put(r, "/sys/class/leds/ext_5v_out/brightness", "1\n")
        put(r, "/sys/class/leds/grove_5v_out/brightness", "255\n")
        put(r, "/sys/class/backlight/backlight/brightness", "200\n")
        put(r, "/sys/class/backlight/backlight/max_brightness", "255\n")
        os.makedirs(r + "/sys/class/net/wlan0")
        # eth0 is a USB adapter (1-1.1) behind a hub (1-1), as on the Cardputer Zero.
        os.makedirs(r + "/sys/devices/usb1/1-1/1-1.1/1-1.1:1.0")
        os.makedirs(r + "/sys/class/net/eth0")
        os.symlink("../../../devices/usb1/1-1/1-1.1/1-1.1:1.0", r + "/sys/class/net/eth0/device")
        for dev in ("1-1", "1-1.1"):
            put(r, "/sys/bus/usb/devices/%s/power/control" % dev, "on\n")
            put(r, "/sys/bus/usb/devices/%s/power/runtime_status" % dev, "active\n")
        os.makedirs(r + "/run")
        put(r, zbo.BOOT_ID_FILE, "boot-1\n")
        self.fake = FakeSystem(r)
        if self.KEEP:
            put(r, zbo.STATE_FILE, json.dumps({"version": 1, "items": {}, "keep": True}))

    def run_helper(self, *args):
        out, err = io.StringIO(), io.StringIO()
        with redirect_stdout(out), redirect_stderr(err):
            code = zbo.main(["zbo-helper", *args], zbo.Helper(self.fake))
        return code, out.getvalue(), err.getvalue()

    def status(self):
        code, out, _ = self.run_helper("status")
        self.assertEqual(code, 0)
        result = {}
        for line in out.splitlines():
            parts = line.split("|")
            if parts[0] == "item":
                result[parts[1]] = (parts[2], parts[3], parts[4])
            else:
                result["_" + parts[0]] = parts[1:]
        return result

    def state(self):
        return json.loads(get(self.root, zbo.STATE_FILE))


class HelperTest(HelperBase):
    """The helper with "keep after restart" switched on: permanent changes."""

    KEEP = True

    # -- interface hardening ------------------------------------------------

    def test_rejects_unknown_and_hostile_arguments(self):
        for args in (
            ("apply", "bogus"),
            ("apply", "bt;reboot"),
            ("apply", "../../etc/passwd"),
            ("apply", "bt", "extra"),
            ("apply",),
            ("undo", ""),
            ("set", "governor", "userspace"),
            ("set", "governor", "powersave; id"),
            ("set", "backlight", "-5"),
            ("set", "backlight", "50%"),
            ("set", "volume", "3"),
            ("frobnicate",),
            ("apply", "bt," * 200),
        ):
            before = list(self.fake.calls)
            code, _, _ = self.run_helper(*args)
            self.assertNotEqual(code, 0, args)
            self.assertEqual(self.state()["items"], {}, args)
            mutating = [c for c in self.fake.calls[len(before):]
                        if c[1] in ("disable", "enable", "start", "connection", "radio")]
            self.assertEqual(mutating, [], args)

    def test_mutations_need_root_but_status_does_not(self):
        self.fake.root_user = False
        code, _, err = self.run_helper("apply", "bt")
        self.assertEqual(code, 77)
        self.assertIn("root", err)
        self.assertEqual(self.fake.units["bluetooth.service"]["enabled"], "enabled")
        self.assertEqual(self.status()["bt"][0], "off")

    # -- items --------------------------------------------------------------

    def test_initial_status(self):
        st = self.status()
        self.assertEqual(set(zbo.ITEMS), {k for k in st if not k.startswith("_")})
        for item in ("wifi_ps", "bt", "journal", "services", "governor", "leds", "gpu",
                     "ext_5v", "grove_5v", "desktop", "wifi_radio", "eth_sleep"):
            self.assertEqual(st[item][0], "off", item)
            self.assertEqual(st[item][1], "0", item)
        self.assertEqual(st["media"][0], "na")
        self.assertEqual(st["_backlight"], ["78"])
        self.assertEqual(st["_governors"][0], "schedutil")

    def test_services_round_trip(self):
        self.assertEqual(self.run_helper("apply", "services,bt")[0], 0)
        st = self.status()
        self.assertEqual(st["services"][:2], ("on", "1"))
        self.assertEqual(st["bt"][:2], ("on", "1"))
        self.assertFalse(self.fake.units["apt-daily.timer"]["active"])
        recorded = self.state()["items"]["services"]["orig"]
        self.assertNotIn("man-db.timer", recorded)  # was already disabled
        self.assertEqual(recorded["avahi-daemon.service"], {"enabled": True, "active": True})

        self.assertEqual(self.run_helper("undo", "services")[0], 0)
        self.assertEqual(self.fake.units["avahi-daemon.service"], {"enabled": "enabled", "active": True})
        self.assertEqual(self.fake.units["apt-daily.timer"], {"enabled": "enabled", "active": True})
        # boot-time one-shots are re-enabled but never started by hand
        self.assertEqual(self.fake.units["cloud-init-local.service"],
                         {"enabled": "enabled", "active": False})
        self.assertNotIn(["systemctl", "start", "--no-block", "cloud-init-local.service"], self.fake.calls)
        self.assertEqual(self.fake.units["man-db.timer"]["enabled"], "disabled")
        self.assertEqual(self.fake.units["bluetooth.service"]["enabled"], "disabled")  # bt untouched
        self.assertEqual(self.status()["services"][:2], ("off", "0"))

    def test_apply_twice_keeps_first_original(self):
        self.run_helper("apply", "governor,ext_5v")
        self.run_helper("apply", "governor,ext_5v")
        orig = self.state()["items"]
        self.assertEqual(orig["governor"]["orig"], {"governor": "ondemand"})
        self.assertEqual(orig["ext_5v"]["orig"], {"brightness": "1"})

    def test_wifi_powersave_and_radio(self):
        self.run_helper("apply", "wifi_ps")
        self.assertEqual(self.fake.powersave[WIFI_UUID], "3")
        self.assertIn(["iw", "dev", "wlan0", "set", "power_save", "on"], self.fake.calls)
        self.assertEqual(self.status()["wifi_ps"][0], "on")
        self.run_helper("undo", "wifi_ps")
        self.assertEqual(self.fake.powersave[WIFI_UUID], "0")

        self.run_helper("apply", "wifi_radio")
        self.assertEqual(self.fake.radio, "disabled")
        self.assertEqual(self.status()["wifi_radio"][0], "on")
        self.run_helper("undo", "wifi_radio")
        self.assertEqual(self.fake.radio, "enabled")

    def test_journal_dropin(self):
        self.run_helper("apply", "journal")
        self.assertIn("Storage=volatile", get(self.root, zbo.JOURNAL_DROPIN))
        self.assertIn(["systemctl", "restart", "systemd-journald"], self.fake.calls)
        self.assertEqual(self.status()["journal"][0], "on")
        self.run_helper("undo", "journal")
        self.assertFalse(os.path.exists(self.root + zbo.JOURNAL_DROPIN))

    def test_governor_preference(self):
        gov = "/sys/devices/system/cpu/cpufreq/policy0/scaling_governor"
        self.run_helper("apply", "governor")
        self.assertEqual(get(self.root, gov), "schedutil")
        self.assertEqual(self.run_helper("set", "governor", "powersave")[0], 0)
        self.assertEqual(get(self.root, gov), "powersave")
        self.assertEqual(self.status()["governor"], ("on", "1", "powersave"))
        self.run_helper("undo", "governor")
        self.assertEqual(get(self.root, gov), "ondemand")
        # preference set while not applied must not touch the system
        self.run_helper("set", "governor", "conservative")
        self.assertEqual(get(self.root, gov), "ondemand")

    def test_leds_and_rails(self):
        self.run_helper("apply", "leds,ext_5v,grove_5v")
        self.assertEqual(get(self.root, "/sys/class/leds/ACT/brightness"), "0")
        self.assertEqual(get(self.root, "/sys/class/leds/ACT/trigger"), "none")
        self.assertEqual(get(self.root, "/sys/class/leds/default-on/brightness"), "0")
        self.assertEqual(get(self.root, "/sys/class/leds/grove_5v_out/brightness"), "0")
        # the kernel would now report [none]
        put(self.root, "/sys/class/leds/ACT/trigger", "[none] rc-feedback mmc0 timer heartbeat\n")
        self.assertEqual(self.status()["leds"][0], "on")
        self.run_helper("undo", "leds,grove_5v")
        self.assertEqual(get(self.root, "/sys/class/leds/ACT/brightness"), "255")
        self.assertEqual(get(self.root, "/sys/class/leds/ACT/trigger"), "mmc0")
        self.assertEqual(get(self.root, "/sys/class/leds/grove_5v_out/brightness"), "255")
        self.assertEqual(get(self.root, "/sys/class/leds/ext_5v_out/brightness"), "0")

    def test_gpu_edits_only_the_gpu_line(self):
        self.run_helper("apply", "gpu")
        self.assertEqual(get(self.root, "/boot/firmware/config.txt"),
                         CONFIG_TXT.replace("gpu_mem=128", "gpu_mem=64").strip())
        self.assertEqual(get(self.root, zbo.STATE_DIR + "/config.txt.orig"), CONFIG_TXT.strip())
        self.assertEqual(self.status()["gpu"], ("on", "1", "64M (after reboot)"))
        self.run_helper("boot")
        self.assertEqual(self.status()["gpu"], ("on", "1", "64M"))
        self.run_helper("undo", "gpu")
        self.assertEqual(get(self.root, "/boot/firmware/config.txt"), CONFIG_TXT.strip())

    def test_gpu_skipped_without_line_or_when_small(self):
        put(self.root, "/boot/firmware/config.txt", "dtparam=audio=on\n")
        self.assertEqual(self.status()["gpu"][0], "na")
        self.run_helper("apply", "gpu")
        self.assertEqual(get(self.root, "/boot/firmware/config.txt"), "dtparam=audio=on")
        put(self.root, "/boot/firmware/config.txt", "gpu_mem=32\n")
        self.run_helper("apply", "gpu")
        self.assertEqual(get(self.root, "/boot/firmware/config.txt"), "gpu_mem=32")
        self.assertFalse(os.path.exists(self.root + zbo.STATE_FILE)
                         and "gpu" in self.state()["items"])

    def test_backlight_floor_and_restore(self):
        bl = "/sys/class/backlight/backlight/brightness"
        self.assertEqual(self.run_helper("set", "backlight", "0")[0], 0)
        self.assertEqual(get(self.root, bl), "13")  # 5 % floor, never black
        self.run_helper("set", "backlight", "40")
        self.assertEqual(get(self.root, bl), "102")
        self.assertEqual(self.run_helper("set", "backlight", "999")[0], 0)
        self.assertEqual(get(self.root, bl), "255")
        self.run_helper("restore")
        self.assertEqual(get(self.root, bl), "200")

    def test_sync_applies_and_undoes(self):
        self.run_helper("sync", "bt,leds,governor")
        self.assertEqual(set(self.state()["items"]), {"bt", "leds", "governor"})
        self.run_helper("sync", "bt,journal")
        self.assertEqual(set(self.state()["items"]), {"bt", "journal"})
        self.assertEqual(get(self.root, "/sys/class/leds/ACT/brightness"), "255")
        self.run_helper("sync", "none")
        self.assertEqual(self.state()["items"], {})
        self.assertEqual(self.fake.units["bluetooth.service"], {"enabled": "enabled", "active": True})

    def test_eth_sleep(self):
        ctl = "/sys/bus/usb/devices/%s/power/control"
        put(self.root, ctl % "1-1", "auto\n")  # the hub was already allowed to sleep
        self.assertEqual(self.status()["eth_sleep"], ("off", "0", "eth0 always on"))
        self.run_helper("apply", "eth_sleep")
        self.assertEqual(get(self.root, ctl % "1-1.1"), "auto")
        self.assertEqual(self.state()["items"]["eth_sleep"]["orig"], {"1-1": "auto", "1-1.1": "on"})
        self.assertEqual(self.status()["eth_sleep"], ("on", "1", "eth0 in use"))
        put(self.root, "/sys/bus/usb/devices/1-1.1/power/runtime_status", "suspended\n")
        self.assertEqual(self.status()["eth_sleep"][2], "eth0 asleep")
        self.run_helper("undo", "eth_sleep")
        self.assertEqual(get(self.root, ctl % "1-1.1"), "on")
        self.assertEqual(get(self.root, ctl % "1-1"), "auto")

    def test_eth_sleep_ignores_bad_state_and_other_nics(self):
        ctl = "/sys/bus/usb/devices/%s/power/control"
        put(self.root, zbo.STATE_FILE, json.dumps({"version": 1, "keep": self.KEEP, "items": {
            "eth_sleep": {"orig": {"../../../etc/x": "on", "1-1": "rm -rf", "1-1.1": "on"}, "at": 1}}}))
        put(self.root, ctl % "1-1.1", "auto\n")
        put(self.root, ctl % "1-1", "auto\n")
        self.run_helper("undo", "eth_sleep")
        self.assertEqual(get(self.root, ctl % "1-1.1"), "on")
        self.assertEqual(get(self.root, ctl % "1-1"), "auto")
        self.assertFalse(os.path.exists(self.root + "/etc/x"))
        # Without a USB network adapter there is nothing to do.
        os.unlink(self.root + "/sys/class/net/eth0/device")
        self.assertEqual(self.status()["eth_sleep"][0], "na")
        self.run_helper("apply", "eth_sleep")
        self.assertNotIn("eth_sleep", self.state()["items"])
        self.assertEqual(get(self.root, ctl % "1-1.1"), "on")

    def test_restore_everything(self):
        self.run_helper("apply", ",".join(zbo.ITEMS))
        st = self.status()
        for item in zbo.ITEMS:
            if item != "media":
                self.assertEqual(st[item][0], "on" if item != "leds" else st[item][0], item)
        self.assertEqual(self.run_helper("restore")[0], 0)
        self.assertEqual(self.state()["items"], {})
        self.assertEqual(self.fake.radio, "enabled")
        self.assertEqual(self.fake.powersave[WIFI_UUID], "0")
        self.assertEqual(self.fake.units["lightdm.service"], {"enabled": "enabled", "active": True})
        self.assertEqual(get(self.root, "/boot/firmware/config.txt"), CONFIG_TXT.strip())
        self.assertEqual(get(self.root, "/sys/devices/system/cpu/cpufreq/policy0/scaling_governor"), "ondemand")
        self.assertEqual(get(self.root, "/sys/class/leds/ext_5v_out/brightness"), "1")

    def test_boot_reapplies_runtime_items_only(self):
        self.run_helper("apply", "governor,leds,ext_5v,bt")
        self.run_helper("set", "backlight", "40")
        r = self.root
        put(r, "/sys/devices/system/cpu/cpufreq/policy0/scaling_governor", "ondemand\n")
        put(r, "/sys/class/leds/ACT/brightness", "255\n")
        put(r, "/sys/class/leds/ext_5v_out/brightness", "1\n")
        put(r, "/sys/class/leds/grove_5v_out/brightness", "255\n")
        put(r, "/sys/class/backlight/backlight/brightness", "255\n")
        self.assertEqual(self.run_helper("boot")[0], 0)
        self.assertEqual(get(r, "/sys/devices/system/cpu/cpufreq/policy0/scaling_governor"), "schedutil")
        self.assertEqual(get(r, "/sys/class/leds/ACT/brightness"), "0")
        self.assertEqual(get(r, "/sys/class/leds/ext_5v_out/brightness"), "0")
        self.assertEqual(get(r, "/sys/class/leds/grove_5v_out/brightness"), "255")  # not managed
        self.assertEqual(get(r, "/sys/class/backlight/backlight/brightness"), "102")
        # originals must survive the boot re-apply
        self.assertEqual(self.state()["items"]["governor"]["orig"], {"governor": "ondemand"})

    def test_corrupt_state_file_is_tolerated(self):
        put(self.root, zbo.STATE_FILE, "{not json")
        self.assertEqual(self.run_helper("apply", "bt")[0], 0)
        self.assertIn("bt", self.state()["items"])

    def test_corrupt_state_file_is_kept_aside(self):
        put(self.root, zbo.STATE_FILE, "{not json")
        code, out, _ = self.run_helper("apply", "bt")
        self.assertEqual(code, 0)
        self.assertEqual(get(self.root, zbo.STATE_FILE + ".corrupt"), "{not json")
        self.assertIn("kept as", out)

    def test_state_entries_of_the_wrong_shape_are_dropped(self):
        put(self.root, zbo.STATE_FILE, json.dumps({"version": 1, "items": {"bt": "x", "leds": {}}}))
        self.assertEqual(self.run_helper("restore")[0], 0)
        self.assertEqual(self.run_helper("apply", "bt")[0], 0)
        self.assertIsInstance(self.state()["items"]["bt"]["orig"], dict)

    def test_apply_takes_no_unit_name_from_the_state_file(self):
        """A record may name a unit that is not in the fixed list: apply and undo leave it alone."""
        stranger = {"enabled": "enabled", "active": True}
        self.fake.units["ssh.service"] = stranger
        for keep, mode in ((True, zbo.KEEP), (False, zbo.RUNTIME)):
            with self.subTest(mode=mode):
                self.fake.units["bluetooth.service"] = {"enabled": "enabled", "active": True}
                self.fake.calls.clear()
                was = {"enabled": True, "active": True}
                entry = {"orig": {"ssh.service": was, "bluetooth.service": was}, "mode": mode}
                put(self.root, zbo.STATE_FILE, json.dumps(
                    {"version": 1, "items": {"bt": entry}, "keep": keep, "boot_id": "boot-1"}))

                self.assertEqual(self.run_helper("apply", "bt")[0], 0)
                self.assertFalse(self.fake.units["bluetooth.service"]["active"])
                self.assertEqual(list(self.state()["items"]["bt"]["orig"]), ["bluetooth.service"])
                self.assertEqual(self.run_helper("undo", "bt")[0], 0)
                self.assertEqual(self.fake.units["bluetooth.service"],
                                 {"enabled": "enabled", "active": True})

                self.assertEqual(stranger, {"enabled": "enabled", "active": True})
                self.assertEqual([call for call in self.fake.calls if "ssh.service" in call], [])

    def test_lock_file_is_root_only(self):
        self.assertEqual(self.run_helper("apply", "bt")[0], 0)
        mode = os.stat(self.root + zbo.LOCK_FILE).st_mode & 0o777
        self.assertEqual(mode, 0o600)
        directory = os.path.dirname(self.root + zbo.LOCK_FILE)
        self.assertEqual(os.stat(directory).st_mode & 0o777, 0o700)

    def test_lock_has_a_directory_of_its_own(self):
        # The boot unit is given write access to this directory only.
        self.assertEqual(os.path.dirname(zbo.LOCK_FILE), "/run/zero-battery-opt")

    def test_lock_file_is_not_followed_through_a_symlink(self):
        target = os.path.join(self.root, "victim")
        put(self.root, "/victim", "keep")
        os.makedirs(os.path.dirname(self.root + zbo.LOCK_FILE), exist_ok=True)
        os.symlink(target, self.root + zbo.LOCK_FILE)
        code, _, err = self.run_helper("apply", "bt")
        self.assertEqual(code, 1)
        self.assertIn("error:", err)
        self.assertEqual(get(self.root, "/victim"), "keep")

    def test_a_held_lock_fails_instead_of_waiting_forever(self):
        import fcntl

        old = zbo.LOCK_WAIT_S
        zbo.LOCK_WAIT_S = 0.3
        os.makedirs(os.path.dirname(self.root + zbo.LOCK_FILE), exist_ok=True)
        try:
            with open(self.root + zbo.LOCK_FILE, "w") as other:
                fcntl.flock(other, fcntl.LOCK_EX)
                code, _, err = self.run_helper("apply", "bt")
        finally:
            zbo.LOCK_WAIT_S = old
        self.assertEqual(code, 1)
        self.assertIn("still running", err)

    def test_unexpected_exception_is_reported_without_traceback(self):
        def boom(*_args, **_kwargs):
            raise RuntimeError("kaboom")

        self.fake.write_atomic = boom
        code, _, err = self.run_helper("apply", "bt")
        self.assertEqual(code, 1)
        self.assertIn("error: RuntimeError: kaboom", err)

    def test_failed_disable_is_an_error_and_not_recorded(self):
        real = self.fake.systemctl

        def failing(args):
            return (1, "") if args[0] == "disable" else real(args)

        self.fake.systemctl = failing
        code, out, _ = self.run_helper("apply", "bt")
        self.assertEqual(code, 1)
        self.assertIn("could not disable", out)
        self.assertEqual(self.status()["bt"][1], "0")

    def test_refused_wifi_change_is_an_error_and_not_recorded(self):
        real = self.fake.nmcli

        def failing(args):
            return (4, "") if args[:2] == ["connection", "modify"] else real(args)

        self.fake.nmcli = failing
        self.assertEqual(self.run_helper("apply", "wifi_ps")[0], 1)
        self.assertEqual(self.status()["wifi_ps"][1], "0")

    def test_wifi_undo_leaves_live_power_save_alone_unless_it_was_disabled(self):
        self.assertEqual(self.run_helper("apply", "wifi_ps")[0], 0)
        self.fake.calls.clear()
        self.assertEqual(self.run_helper("undo", "wifi_ps")[0], 0)
        self.assertNotIn(["iw", "dev", "wlan0", "set", "power_save", "off"], self.fake.calls)

        self.fake.powersave[WIFI_UUID] = "2"
        self.assertEqual(self.run_helper("apply", "wifi_ps")[0], 0)
        self.assertEqual(self.run_helper("undo", "wifi_ps")[0], 0)
        self.assertIn(["iw", "dev", "wlan0", "set", "power_save", "off"], self.fake.calls)

    def test_gpu_undo_keeps_the_record_when_the_line_is_gone(self):
        put(self.root, zbo.CONFIG_TXT, "gpu_mem=128\n")
        self.assertEqual(self.run_helper("apply", "gpu")[0], 0)
        put(self.root, zbo.CONFIG_TXT, "# nothing here\n")
        code, out, _ = self.run_helper("undo", "gpu")
        self.assertEqual(code, 1)
        self.assertIn("original was gpu_mem=128", out)
        self.assertEqual(self.state()["items"]["gpu"]["orig"], {"gpu_mem": 128})

    def test_gpu_rewrite_keeps_the_file_mode(self):
        put(self.root, zbo.CONFIG_TXT, "gpu_mem=128\n")
        os.chmod(self.root + zbo.CONFIG_TXT, 0o644)
        self.assertEqual(self.run_helper("apply", "gpu")[0], 0)
        self.assertEqual(os.stat(self.root + zbo.CONFIG_TXT).st_mode & 0o777, 0o644)

    def test_gpu_is_not_recorded_when_the_rewrite_fails(self):
        put(self.root, zbo.CONFIG_TXT, "gpu_mem=128\n")
        real = self.fake.write_atomic

        def failing(path, data, mode=0o644):
            if path == zbo.CONFIG_TXT:
                raise OSError(30, "Read-only file system")
            return real(path, data, mode=mode)

        self.fake.write_atomic = failing
        try:
            self.assertNotEqual(self.run_helper("apply", "gpu")[0], 0)
        finally:
            self.fake.write_atomic = real
        self.assertEqual(get(self.root, zbo.CONFIG_TXT), "gpu_mem=128")
        self.assertNotIn("gpu", self.state()["items"])
        self.assertEqual(self.status()["gpu"][:2], ("off", "0"))

    def test_uuid_pattern_is_strict(self):
        self.assertTrue(zbo.UUID_RE.match(WIFI_UUID))
        self.assertFalse(zbo.UUID_RE.match("-" * 36))


class SessionOnlyTest(HelperBase):
    """The default: nothing that is applied outlasts a restart."""

    def reboot(self):
        """What a restart does to the machine, as far as the fake goes."""
        put(self.root, zbo.BOOT_ID_FILE, "boot-2\n")
        shutil.rmtree(self.root + "/run")
        os.makedirs(self.root + "/run")
        for st in self.fake.units.values():
            st["active"] = st["enabled"] == "enabled"

    def test_keep_is_off_by_default(self):
        self.assertEqual(self.status()["_autostart"], ["off"])

    def test_units_are_stopped_but_stay_enabled(self):
        self.assertEqual(self.run_helper("apply", "bt,services")[0], 0)
        self.assertEqual(self.fake.units["bluetooth.service"], {"enabled": "enabled", "active": False})
        self.assertEqual(self.fake.units["avahi-daemon.socket"]["enabled"], "enabled")
        self.assertFalse(any(call[:2] == ["systemctl", "disable"] for call in self.fake.calls))
        status = self.status()
        self.assertEqual(status["bt"][:2], ("on", "1"))
        self.assertEqual(status["services"][:2], ("on", "1"))
        self.assertEqual(self.run_helper("undo", "bt")[0], 0)
        self.assertTrue(self.fake.units["bluetooth.service"]["active"])

    def test_nothing_permanent_is_written(self):
        put(self.root, zbo.CONFIG_TXT, "gpu_mem=128\n")
        items = ",".join(zbo.ITEMS)
        self.assertEqual(self.run_helper("apply", items)[0], 0)
        self.assertFalse(os.path.exists(self.root + zbo.JOURNAL_DROPIN))
        self.assertTrue(os.path.exists(self.root + zbo.JOURNAL_RUNTIME_DROPIN))
        self.assertEqual(get(self.root, zbo.CONFIG_TXT), "gpu_mem=128")
        self.assertEqual(self.fake.powersave[WIFI_UUID], "0")
        self.assertEqual(self.fake.radio, "enabled")
        for call in self.fake.calls:
            self.assertNotIn(call[:2], (["systemctl", "disable"], ["systemctl", "enable"]))
            self.assertNotEqual(call[:3], ["nmcli", "connection", "modify"])
            self.assertNotEqual(call, ["nmcli", "radio", "wifi", "off"])
        status = self.status()
        self.assertEqual(status["gpu"][0], "na")
        self.assertEqual(status["wifi_radio"][:2], ("on", "1"))
        self.assertEqual(status["journal"][:2], ("on", "1"))

    def test_a_restart_clears_everything(self):
        self.assertEqual(self.run_helper("apply", "bt,journal,leds,wifi_radio")[0], 0)
        self.reboot()
        status = self.status()
        for item in ("bt", "journal", "leds", "wifi_radio"):
            self.assertEqual(status[item][1], "0", item)
        self.assertEqual(status["bt"][0], "off")
        # the boot unit, should it run anyway, changes nothing
        put(self.root, "/sys/class/leds/ACT/brightness", "255\n")
        self.assertEqual(self.run_helper("boot")[0], 0)
        self.assertEqual(get(self.root, "/sys/class/leds/ACT/brightness"), "255")
        self.assertEqual(self.state()["items"], {})

    def test_wifi_power_save_goes_back_to_the_live_state(self):
        self.fake.iw_power_save = "off"
        self.assertEqual(self.run_helper("apply", "wifi_ps")[0], 0)
        self.assertEqual(self.fake.iw_power_save, "on")
        self.assertEqual(self.status()["wifi_ps"][:2], ("on", "1"))
        self.assertEqual(self.run_helper("undo", "wifi_ps")[0], 0)
        self.assertEqual(self.fake.iw_power_save, "off")

    def test_wifi_radio_session_round_trip(self):
        self.assertEqual(self.run_helper("apply", "wifi_radio")[0], 0)
        self.assertIn(["nmcli", "device", "set", "wlan0", "managed", "no"], self.fake.calls)
        self.assertIn(["ip", "link", "set", "wlan0", "down"], self.fake.calls)
        self.assertEqual(self.run_helper("undo", "wifi_radio")[0], 0)
        self.assertIn(["nmcli", "device", "set", "wlan0", "managed", "yes"], self.fake.calls)
        self.assertEqual(self.status()["wifi_radio"][:2], ("off", "0"))

    def test_switching_keep_on_makes_applied_tweaks_permanent(self):
        self.assertEqual(self.run_helper("apply", "bt,journal,wifi_ps,wifi_radio,leds")[0], 0)
        code, out, _ = self.run_helper("autostart", "on")
        self.assertEqual(code, 0, out)
        self.assertEqual(self.fake.units["bluetooth.service"], {"enabled": "disabled", "active": False})
        self.assertEqual(self.fake.units[zbo.BOOT_UNIT]["enabled"], "enabled")
        self.assertTrue(os.path.exists(self.root + zbo.JOURNAL_DROPIN))
        self.assertFalse(os.path.exists(self.root + zbo.JOURNAL_RUNTIME_DROPIN))
        self.assertEqual(self.fake.powersave[WIFI_UUID], "3")
        self.assertEqual(self.fake.radio, "disabled")
        self.assertEqual(self.status()["_autostart"], ["on"])
        self.reboot()
        self.fake.units["bluetooth.service"]["active"] = False
        status = self.status()
        for item in ("bt", "journal", "wifi_ps", "wifi_radio", "leds"):
            self.assertEqual(status[item][1], "1", item)
        # and restore still puts everything back
        self.assertEqual(self.run_helper("restore")[0], 0)
        self.assertEqual(self.fake.units["bluetooth.service"], {"enabled": "enabled", "active": True})
        self.assertFalse(os.path.exists(self.root + zbo.JOURNAL_DROPIN))
        self.assertEqual(self.fake.powersave[WIFI_UUID], "0")
        self.assertEqual(self.fake.radio, "enabled")

    def test_switching_keep_off_removes_everything_permanent(self):
        put(self.root, zbo.CONFIG_TXT, "gpu_mem=128\n")
        self.assertEqual(self.run_helper("autostart", "on")[0], 0)
        self.assertEqual(self.run_helper("apply", "bt,journal,wifi_ps,wifi_radio,gpu")[0], 0)
        code, out, _ = self.run_helper("autostart", "off")
        self.assertEqual(code, 0, out)
        self.assertEqual(self.fake.units["bluetooth.service"], {"enabled": "enabled", "active": False})
        self.assertEqual(self.fake.units[zbo.BOOT_UNIT]["enabled"], "disabled")
        self.assertFalse(os.path.exists(self.root + zbo.JOURNAL_DROPIN))
        self.assertTrue(os.path.exists(self.root + zbo.JOURNAL_RUNTIME_DROPIN))
        self.assertEqual(self.fake.powersave[WIFI_UUID], "0")
        self.assertEqual(self.fake.radio, "enabled")
        self.assertEqual(get(self.root, zbo.CONFIG_TXT), "gpu_mem=128")
        status = self.status()
        self.assertEqual(status["bt"][:2], ("on", "1"))
        self.assertEqual(status["wifi_radio"][:2], ("on", "1"))
        self.assertEqual(status["_autostart"], ["off"])

    def test_state_from_before_0_1_5_counts_as_kept(self):
        put(self.root, zbo.STATE_FILE, json.dumps(
            {"version": 1, "items": {"leds": {"orig": {}, "at": 1}}}))
        self.assertEqual(self.status()["_autostart"], ["on"])
        self.reboot()
        self.assertEqual(self.status()["leds"][1], "1")

    def autostart(self):
        code, out, _ = self.run_helper("status")
        self.assertEqual(code, 0)
        lines = [line for line in out.splitlines() if line.startswith("autostart|")]
        self.assertEqual(len(lines), 1)
        return lines[0].split("|")[1]

    def boot_unit_calls(self):
        return [c for c in self.fake.calls if c[-1] == zbo.BOOT_UNIT and c[1] != "is-enabled"]

    def test_autostart_is_off_until_asked_for(self):
        self.assertEqual(self.autostart(), "off")
        self.run_helper("apply", ",".join(zbo.ITEMS))
        self.run_helper("sync", "governor,leds")
        self.run_helper("set", "backlight", "40")
        self.run_helper("boot")
        self.assertEqual(self.autostart(), "off")
        self.assertEqual(self.boot_unit_calls(), [])

    def test_autostart_on_and_off(self):
        code, out, _ = self.run_helper("autostart", "on")
        self.assertEqual((code, out.strip()), (0, "autostart: on"))
        self.assertEqual(self.autostart(), "on")
        # Enabled for the next boot only: nothing is started now.
        self.assertEqual(self.boot_unit_calls(), [["systemctl", "enable", zbo.BOOT_UNIT]])
        self.assertFalse(self.fake.units[zbo.BOOT_UNIT]["active"])
        self.assertEqual(self.run_helper("autostart", "on")[0], 0)  # already on: no-op
        self.assertEqual(len(self.boot_unit_calls()), 1)
        code, out, _ = self.run_helper("autostart", "off")
        self.assertEqual((code, out.strip()), (0, "autostart: off"))
        self.assertEqual(self.autostart(), "off")
        self.assertEqual(self.boot_unit_calls()[-1], ["systemctl", "disable", zbo.BOOT_UNIT])

    def test_autostart_rejects_anything_but_on_or_off(self):
        for args in (["autostart"], ["autostart", "yes"], ["autostart", "on", "x"],
                     ["autostart", "bluetooth.service"], ["autostart", "--now"]):
            self.assertEqual(self.run_helper(*args)[0], 2, args)
        self.assertEqual(self.boot_unit_calls(), [])

    def test_autostart_needs_root(self):
        self.fake.root_user = False
        self.assertEqual(self.run_helper("autostart", "on")[0], 77)
        self.assertEqual(self.fake.units[zbo.BOOT_UNIT]["enabled"], "disabled")

    def test_autostart_unavailable_unit_is_left_alone(self):
        for odd in ("masked", "static"):
            self.fake.units[zbo.BOOT_UNIT]["enabled"] = odd
            self.assertEqual(self.autostart(), "na")
            code, _, err = self.run_helper("autostart", "on")
            self.assertEqual(code, 1)
            self.assertIn("not available", err)
        del self.fake.units[zbo.BOOT_UNIT]
        self.assertEqual(self.autostart(), "na")
        self.assertEqual(self.run_helper("autostart", "on")[0], 1)
        self.assertEqual(self.boot_unit_calls(), [])

    def test_autostart_failure_is_reported(self):
        self.fake.fail_verbs.add("enable")
        code, _, err = self.run_helper("autostart", "on")
        self.assertEqual(code, 1)
        self.assertIn("could not enable", err)
        self.assertEqual(self.autostart(), "off")

    def test_restore_switches_autostart_off(self):
        self.run_helper("apply", "governor,leds")
        self.run_helper("autostart", "on")
        code, out, _ = self.run_helper("restore")
        self.assertEqual(code, 0)
        self.assertIn("autostart: off", out)
        self.assertEqual(self.autostart(), "off")



if __name__ == "__main__":
    unittest.main()
