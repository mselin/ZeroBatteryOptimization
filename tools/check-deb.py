#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 mselin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Checks a built .deb before it can be released.

    tools/check-deb.py dist/ZeroBatteryOpt_*_arm64.deb

Looks at the package itself, not the source tree: what a device would get.
Exits non-zero and lists every problem found.
"""
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# path -> mode, for everything the package must ship.
EXPECTED = {
    "etc/sudoers.d/zero-battery-opt": 0o440,
    "etc/zero-battery-opt.conf": 0o644,
    "usr/bin/zero_battery_opt": 0o755,
    "usr/libexec/zero-battery-opt/zbo-helper": 0o755,
    "usr/lib/systemd/system/zero-battery-opt.service": 0o644,
    "usr/share/APPLaunch/applications/zero_battery_opt.desktop": 0o644,
    "usr/share/APPLaunch/share/images/zero-battery-opt.png": 0o644,
    "usr/share/APPLaunch/share/images/zero-battery-opt_100.png": 0o644,
    "usr/share/APPLaunch/share/images/zero-battery-opt_80.png": 0o644,
    "usr/share/doc/zero_battery_opt/copyright": 0o644,
}


def run(*args):
    return subprocess.run(args, check=True, capture_output=True, text=True).stdout


def mode_of(text):
    """'-rwxr-xr-x' -> 0o755"""
    bits = 0
    for i, c in enumerate(text[1:10]):
        if c != "-":
            bits |= 1 << (8 - i)
    return bits


def check(deb):
    problems = []

    def bad(message):
        problems.append(message)

    version = re.search(r"^project\(.* VERSION ([0-9.]+)", (ROOT / "CMakeLists.txt").read_text(), re.M).group(1)
    field = lambda name: run("dpkg-deb", "-f", str(deb), name).strip()
    if field("Package") != "zerobatteryopt":
        bad(f"Package is {field('Package')!r}")
    if field("Architecture") != "arm64":
        bad(f"Architecture is {field('Architecture')!r}")
    if not field("Version").startswith(version):
        bad(f"Version {field('Version')!r} does not match CMakeLists.txt ({version})")
    if field("Recommends") or field("Pre-Depends"):
        bad("package must not have Recommends or Pre-Depends (apt would pull packages in)")

    listing = {}
    for line in run("dpkg-deb", "-c", str(deb)).splitlines():
        parts = line.split(None, 5)
        perms, owner, path = parts[0], parts[1], parts[5].split(" -> ")[0].lstrip("./")
        listing[path.rstrip("/")] = (perms, owner)
        if owner != "root/root":
            bad(f"{path}: owned by {owner}")
        if perms[0] == "l":
            bad(f"{path}: symlink in package")
        if perms[0] == "-" and mode_of(perms) & 0o022:
            bad(f"{path}: writable by group or others ({perms})")
        if "s" in perms.lower() or "t" in perms.lower():
            bad(f"{path}: setuid/setgid/sticky bit ({perms})")
        if path.startswith("etc/systemd/"):
            bad(f"{path}: package must not enable units by shipping links")
    for path, mode in EXPECTED.items():
        if path not in listing:
            bad(f"missing {path}")
        elif mode_of(listing[path][0]) != mode:
            bad(f"{path}: mode {mode_of(listing[path][0]):o}, expected {mode:o}")

    with tempfile.TemporaryDirectory() as tmp:
        run("dpkg-deb", "-R", str(deb), tmp)
        tree = Path(tmp)

        # The launcher decodes every icon at start; older builds crash on
        # anything but 8-bit RGBA.
        for png in tree.rglob("*.png"):
            data = png.read_bytes()
            if data[:8] != b"\x89PNG\r\n\x1a\n":
                bad(f"{png.name}: not a PNG")
                continue
            _, _, depth, colour, _, _, interlace = struct.unpack(">IIBBBBB", data[16:29])
            if (depth, colour, interlace) != (8, 6, 0):
                bad(f"{png.name}: depth {depth}, colour type {colour}, interlace {interlace}; want 8-bit RGBA")

        elf = (tree / "usr/bin/zero_battery_opt").read_bytes()[:20]
        if elf[:4] != b"\x7fELF" or elf[4] != 2 or struct.unpack("<H", elf[18:20])[0] != 183:
            bad("usr/bin/zero_battery_opt is not a 64-bit ARM ELF binary")

        helper = tree / "usr/libexec/zero-battery-opt/zbo-helper"
        source = helper.read_text()
        if not source.startswith("#!/usr/bin/python3 -I"):
            bad("zbo-helper: shebang must be '#!/usr/bin/python3 -I'")
        try:
            compile(source, str(helper), "exec")
        except SyntaxError as error:
            bad(f"zbo-helper: {error}")
        if f'VERSION = "{version}"' not in source:
            bad(f"zbo-helper: VERSION is not {version}")

        sudoers = (tree / "etc/sudoers.d/zero-battery-opt").read_text()
        rules = [l for l in sudoers.splitlines() if l.strip() and not l.startswith("#")]
        if rules != ["%sudo ALL=(root) NOPASSWD: /usr/libexec/zero-battery-opt/zbo-helper"]:
            bad(f"sudoers: unexpected rules {rules}")

        unit = (tree / "usr/lib/systemd/system/zero-battery-opt.service").read_text()
        after = set(" ".join(re.findall(r"^After=(.*)$", unit, re.M)).split())
        wanted = set(" ".join(re.findall(r"^WantedBy=(.*)$", unit, re.M)).split())
        if after & wanted:
            bad(f"unit: ordering cycle with {sorted(after & wanted)}")
        for needed in ("Type=oneshot", "TimeoutStartSec=", "ConditionPathExists="):
            if needed not in unit:
                bad(f"unit: no {needed}")

        for script in ("preinst", "postinst", "prerm", "postrm"):
            path = tree / "DEBIAN" / script
            if not path.exists():
                continue
            text = path.read_text()
            if subprocess.run(["sh", "-n", str(path)], check=False).returncode:
                bad(f"{script}: shell syntax error")
            for forbidden in ("systemctl enable", "systemctl start", "systemctl restart", "reboot", "apt"):
                if re.search(rf"^\s*[^#\n]*\b{re.escape(forbidden)}\b", text, re.M):
                    bad(f"{script}: must not run '{forbidden}'")

        desktop = (tree / "usr/share/APPLaunch/applications/zero_battery_opt.desktop").read_text()
        entries = dict(l.split("=", 1) for l in desktop.splitlines() if "=" in l)
        if entries.get("Exec") != "/usr/bin/zero_battery_opt":
            bad(f"desktop: Exec is {entries.get('Exec')!r}")
        icon = entries.get("Icon", "")
        if not (tree / "usr/share/APPLaunch" / icon).is_file():
            bad(f"desktop: Icon {icon!r} is not in the package")

    return problems


def main(argv):
    if len(argv) != 2:
        print(__doc__, file=sys.stderr)
        return 2
    problems = check(Path(argv[1]))
    for problem in problems:
        print(f"FAIL: {problem}")
    print(f"{argv[1]}: {'%d problem(s)' % len(problems) if problems else 'ok'}")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
