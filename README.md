# Zero Battery Optimization

A keyboard-driven power control app for the **M5Stack Cardputer Zero**
(Raspberry Pi CM0, 320x170 screen). It shows what the battery is doing right
now, lets you switch individual power tweaks on and off, and applies whole
sets of tweaks with one key.

| Status | Tweaks |
| --- | --- |
| ![Status page](docs/screenshots/status.png) | ![Tweaks page](docs/screenshots/tweaks.png) |
| **Sets** | **Measure** |
| ![Sets page](docs/screenshots/sets.png) | ![Measure page](docs/screenshots/measure.png) |

*Screenshots are from the desktop simulator with simulated battery data.*

> **Do not install v0.1.2 or older.** v0.1.2 left a Cardputer Zero stuck on
> the launcher's M5 STACK start screen. Its launcher icons were 16-bit PNGs,
> which overflow a buffer in the PNG decoder of older APPLaunch builds, and
> its boot unit had a systemd ordering cycle and was enabled at install.
> Both are fixed in 0.1.3. If you are stuck, see [Recovery](#recovery).
>
> **Status: the current version has not been run on real hardware yet.** It was built and
> exercised in the desktop simulator, and the arm64 `.deb` builds and has the
> expected contents. Sysfs paths (battery gauge, backlight, 5 V rail GPIOs,
> LEDs) are detected at run time and anything not found is shown as `n/a`
> instead of guessed. Back up your SD card before the first install and read
> [Install](#install); please open an issue with the output of
> `sudo /usr/libexec/zero-battery-opt/zbo-helper status`.

## What it does

**Status** shows battery current (mA), charge, voltage, estimated runtime,
SoC temperature, CPU governor, a 60-second current graph, and the backlight
level (`,` and `/` change it by 10 %).

**Tweaks** lists every optimization with its current state: the box is filled when the
tweak is on. Mark several with `Space` (a `+` appears) and
apply or undo them together, or toggle one directly.

| Tweak | What it changes | Notes |
| --- | --- | --- |
| Wi-Fi power save | Lets the Wi-Fi chip sleep between beacons | |
| Bluetooth off | Stops and disables `bluetooth.service` | |
| Journal in RAM | Keeps the system log off the SD card | Logs are lost at power-off |
| Background services | Disables cloud-init, avahi, cups, apt timers and similar | |
| CPU governor | Selects a power-saving governor (choose which with `,` `/`) | |
| Board LEDs off | Turns the status LEDs off | |
| GPU memory 64M | Smaller GPU split in `config.txt` | Takes effect after a reboot |
| Ext 5V rail off | Cuts the external 5 V output | Asks first |
| Grove 5V off | Cuts power to the Grove port | Asks first |
| Desktop off | Disables the display manager | Asks first |
| Automount off | Stops `udisks2` | |
| Wi-Fi radio off | Turns Wi-Fi off completely | Asks first; drops SSH |
| Ethernet sleep | Lets the USB Ethernet chip (and its hub) suspend when unused | It wakes up when a cable is plugged in |

State column: `ON` = applied by this app, `on` = already in that state before
the app touched it (left alone by undo/restore), `off`, or `n/a` when the
device does not have the feature.

**Sets** are pre-selected groups applied with one key from any page:

| Key | Set | Contents |
| --- | --- | --- |
| `1` | Light | Wi-Fi power save, CPU governor, LEDs off |
| `2` | Balanced | Light + Bluetooth off, journal in RAM, background services, automount off, Ethernet sleep |
| `3` | Max battery | Everything except Wi-Fi radio off |
| `9` | Custom A | Yours: mark tweaks, press `S` |
| `0` | Custom B | Yours |
| `R` | Restore all | Undoes everything this app changed |
| `B` | At boot | Keep tweaks after a restart: off by default, asks before switching on |

Applying a set makes the device match it: tweaks in the set are applied and
tweaks this app applied earlier that are not in the set are undone. Custom
sets are stored in `sets.conf` next to the app's user config.

**Measure** averages battery current over 30 seconds and compares the last
two runs, so you can see what a change actually saved.

### The USB hub switch

The largest saving on this device is not software. With the hardware USB hub
switch on, the reference measurements showed roughly 423 mA idle against
about 275 mA with it off. The app detects the powered hub from the `dwc2`
interrupt rate (about 8000/s when on) and shows a reminder on the Status
page. Switch it off when you are not using USB devices.

## Keys

| Key | Action |
| --- | --- |
| `4` `5` `6` `7` | Status, Tweaks, Sets, Measure: the key under each label of the bottom bar |
| `8` (or `H`) | Help for the page you are on |
| `1` `2` `3` | Apply Light, Balanced, Max battery (asks to confirm) |
| `9` `0` | Apply Custom A, Custom B (asks to confirm) |
| `R` | Restore all (asks to confirm) |
| `F` `X` (or `K` `J`) | Up / down |
| `Z` `C` | Left / right (backlight, governor choice) |
| `Space` | Mark or unmark a tweak (`+`) |
| `Enter` | Toggle the tweak under the cursor / apply the selected set / start a measurement |
| `A` `U` `N` | Apply marked, undo marked, clear marks (on Measure, `N` clears the results, but not during a run) |
| `S` | Save marked tweaks as a custom set |
| `L` | (Sets page) load a set into the marks |
| `B` | Keep tweaks after restart on / off (asks before switching on) |
| `T` | Light / dark theme |
| `Esc` | Back to Status; hold on Status to quit |

No key needs `fn`. The arrow keys (`fn` + `F` `X` `Z` `C`) and `;` `.` `,` `/`
work as arrows too.

## Install

Download the `.deb` from the
[Releases](https://github.com/mselin/ZeroBatteryOptimization/releases) page
(or build it, below), copy it to the device and run:

```bash
sudo apt install ./ZeroBatteryOpt_*_arm64.deb
```

The app appears in the launcher as **Battery Opt**. To remove it and undo
every tweak it applied: `sudo apt remove zerobatteryopt` (`purge` also
deletes its saved state, unless the restore at removal failed: then
`/var/lib/zero-battery-opt` is kept, because it holds the original values).

Installing changes nothing about power or boot: no tweak is applied and no
service is enabled until you ask for it.

If you want to look before you install, unpack the package somewhere
harmless and run the read-only parts by hand:

```bash
dpkg-deb -x ZeroBatteryOpt_*_arm64.deb /tmp/zbo
sudo python3 -I /tmp/zbo/usr/libexec/zero-battery-opt/zbo-helper status
```

### Tweaks end at the next restart (default)

By default nothing this app applies outlives a reboot. Services are stopped
but stay enabled, Wi-Fi settings are changed only on the running system, the
journal drop-in lives under `/run`, and no boot unit is enabled. If a tweak
turns out badly, restarting the device gives you the original system back.

The GPU memory tweak only works through `config.txt` and a reboot, so it is
unavailable until you switch keeping on.

### Keeping tweaks across reboots (opt-in)

Press **B** in the app (the **At boot** row on the Sets page). It asks for confirmation, then:

- stores the tweaks that are applied now permanently (services disabled,
  NetworkManager profiles, journald drop-in in `/etc`),
- enables `zero-battery-opt.service`, a oneshot that re-applies governor,
  LED and 5 V rail tweaks at boot (30 second timeout, never reboots).

While keeping is on, every apply asks for confirmation and says that the
change is kept. Press **B** again, or restore all, to switch it off: permanent changes are
taken back, the unit is disabled, and what is applied stays on until the
next restart. The Status page shows `until restart` or `kept at boot`.

Installing or upgrading the package never switches keeping on. One
exception when upgrading from 0.1.4 or older: tweaks that were already
applied were permanent, so they are treated as kept until you restore them
or press **B**.

From a shell: `sudo /usr/libexec/zero-battery-opt/zbo-helper autostart on|off`.

### Recovery

If the launcher does not come up after an install and SSH is not reachable,
power off, put the SD card in another computer and delete these from the
root partition:

```
usr/share/APPLaunch/applications/zero_battery_opt.desktop
usr/share/APPLaunch/share/images/zero-battery-opt*.png
etc/systemd/system/multi-user.target.wants/zero-battery-opt.service
```

Alternatively add `systemd.mask=zero-battery-opt.service` to `cmdline.txt`
on the boot partition to keep the unit from running. Once the device is
back, clean up with `sudo apt remove zerobatteryopt`.

## Security model

The GUI runs as your normal user and never as root. Privileged changes go
through one small helper:

- `/usr/libexec/zero-battery-opt/zbo-helper` is a root-owned Python script
  (run with `-I`, so it ignores the environment and user site packages). It
  accepts a fixed list of verbs and tweak names and nothing else: no paths,
  no shell strings, no free-form values. Governor names are checked against
  what the kernel offers; backlight is clamped to a safe range.
- `/etc/sudoers.d/zero-battery-opt` allows members of the `sudo` group to
  run **only that binary** without a password. The package validates the
  file with `visudo` at install time and removes it if validation fails.
  Narrow it to a single user if you prefer.
- Before changing anything the helper records the previous state in
  `/var/lib/zero-battery-opt/`, so undo and "Restore all" put things back as
  they were, and things that were already off are not turned on by a restore.
- `zero-battery-opt.service` is shipped disabled and no package script
  enables it. Only `zbo-helper autostart on` does, which the app runs after
  you confirm it on the Sets page; the verb takes `on` or `off` and can only
  touch that one unit, without starting or stopping anything. When enabled,
  the unit, once keeping is switched on, re-applies the tweaks that do not
  survive a reboot on their own (governor, LEDs, 5 V rails, Ethernet sleep, backlight). It never reboots the device.

Bear in mind that anyone who can run commands as a `sudo`-group user can use
the helper to switch these specific things on and off, including Wi-Fi.

You can use the helper directly:

```bash
sudo /usr/libexec/zero-battery-opt/zbo-helper status
sudo /usr/libexec/zero-battery-opt/zbo-helper apply wifi_ps,leds
sudo /usr/libexec/zero-battery-opt/zbo-helper restore
```

## Build

Requires CMake 3.31 or newer, Ninja and a C++17 compiler.

### Desktop simulator (Linux)

```bash
sudo apt install build-essential ninja-build libsdl2-dev libfreetype-dev \
    libpng-dev libjpeg-dev libfmt-dev zlib1g-dev
cmake --preset linux-x86-64
cmake --build --preset linux-x86-64-dbg
tools/run-simulator.sh
```

`run-simulator.sh` starts the app against a fake sysfs tree and a mock helper
(`tools/mock-helper`), so nothing on your machine is changed and no sudo is
needed. Set `ZBO_SIM_HUB=off` to simulate the hub switched off.

### Tests

```bash
ctest --test-dir build/linux-x86-64 -C Debug --output-on-failure
```

This runs the model unit tests and the helper tests (the helper is exercised
against a temporary fake root).

After building the arm64 package, `tools/check-deb.py dist/*.deb` checks the
package itself: files, modes and ownership, the icon format the launcher
needs, the boot unit, the install scripts and the sudoers rule. CI runs it
before a package is uploaded or released.

### SBOM, vulnerability scan and dependency updates

CI writes a CycloneDX SBOM with [syft](https://github.com/anchore/syft) and
scans it with [grype](https://github.com/anchore/grype) on every pull request,
on every push to `main` and once a week. The job fails on a known
vulnerability of severity high or critical, and a release is not published
while it fails. The SBOM lists the build inputs kept in this repository: the
GitHub Actions, the pip and npm tools for CI, and the sources CMake downloads
(LVGL, fmt and the SDK archive, added by `tools/sbom-add-pinned.py`). It does
not list Debian packages on the build machine or on the device. Each release
carries the SBOM as `zero-battery-opt.cdx.json`.

Dependabot (`.github/dependabot.yml`) proposes updates of the GitHub Actions
and the pip and npm tools once a week, and only after a release has been
public for 14 days (30 for a new major version). LVGL, fmt and the SDK archive are
updated by hand.

### arm64 package

```bash
sudo apt install crossbuild-essential-arm64
cmake --workflow --preset cp0-cross-package
```

The package is written to `dist/`. The first run downloads the Cardputer Zero
BSP sysroot and LVGL. `deploy.sh` builds and copies the package to a device
over SSH (`REMOTE_USER=... REMOTE_HOST=... ./deploy.sh`). Building on the
device itself works with the `cp0-native` presets.

## Layout

```
helper/zbo-helper     privileged helper (Python, standard library only)
packaging/            sudoers rule, systemd unit, maintainer scripts
src/model/            tweak list, sets, helper protocol parsing (no LVGL)
src/platform/         helper client, sysfs readers, input and display
src/viewmodel/        background helper calls, state for the screens
src/view/             LVGL screens and widgets
tools/                simulator runner and mock helper
tests/                model and helper tests
```

One change from the upstream template worth knowing about: on the device the
main loop sleeps between LVGL timer runs instead of calling `lv_delay_ms`,
which has no delay callback under the framebuffer driver and would keep one
core busy, a poor trait for a battery app.

The app does not grab the keyboard (`EVIOCGRAB`). The launcher shares the
device with the app it started and keeps watching it, so that holding `ESC`
can close an app that has stopped responding; a grab would disable that.
The root helper is started with stdin, stdout and stderr only: every other
open file descriptor of the app is closed before the helper is executed.

## Credits

- The choice of tweaks follows
  [vasilpetrov/cardputerzero-batt-opt](https://github.com/vasilpetrov/cardputerzero-batt-opt),
  which also provided the hub-switch measurements. This is an independent
  implementation; no code from that script is included.
- Built on the [CardputerZero app template](https://github.com/CardputerZero/template)
  by the M5Stack CardputerZero Community (MIT) and [LVGL](https://lvgl.io).
- Fonts: see `assets/fonts/LICENSE.txt`.

## License

Copyright (C) 2026 mselin.

This program is free software: you can redistribute it and/or modify it
under the terms of the GNU General Public License as published by the Free
Software Foundation, either version 3 of the License, or (at your option)
any later version. It is distributed without any warranty. See
[LICENSE](LICENSE).

Files that come from the CardputerZero app template keep their original MIT
licence and M5Stack copyright headers; that licence text is in
[LICENSES/MIT.txt](LICENSES/MIT.txt). Each source file states its licence in
an SPDX header.
