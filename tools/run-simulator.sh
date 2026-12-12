#!/bin/sh
# SPDX-FileCopyrightText: 2026 mselin
# SPDX-License-Identifier: GPL-3.0-or-later
# Runs the desktop simulator against a fake battery/sysfs tree and the mock
# helper, so the whole UI can be exercised without a device and without root.
#
#   cmake --preset linux-x86-64 && cmake --build --preset linux-x86-64-dbg
#   tools/run-simulator.sh            # ZBO_SIM_HUB=off hides the USB hub hint
set -eu

here=$(cd "$(dirname "$0")" && pwd)
binary=${ZBO_SIM_BINARY:-$here/../build/linux-x86-64/Debug/zero_battery_opt}
work=${ZBO_SIM_DIR:-$(mktemp -d)}
root=$work/root
battery=$root/sys/class/power_supply/bq27220-0

mkdir -p "$battery" "$root/sys/class/thermal/thermal_zone0" \
    "$root/sys/devices/system/cpu/cpu0/cpufreq" "$root/proc"
echo Battery > "$battery/type"
echo Discharging > "$battery/status"
echo 76 > "$battery/capacity"
echo 3912000 > "$battery/voltage_now"
echo 1140000 > "$battery/charge_now"
echo 423000 > "$battery/current_now"
echo 47200 > "$root/sys/class/thermal/thermal_zone0/temp"
echo performance > "$root/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor"

export ZBO_SYSROOT=$root
export ZBO_HELPER=$here/mock-helper
export ZBO_MOCK_STATE=$work/mock-state.json
export ZBO_SETS_FILE=${ZBO_SETS_FILE:-$work/sets.conf}

# Feed the fake gauge: each applied tweak shaves a little off the draw, and
# the USB controller interrupt counter runs fast while the "hub" is on.
(
    irq=100000
    tick=0
    while :; do
        managed=$(grep -o '"managed": *\[[^]]*\]' "$ZBO_MOCK_STATE" 2>/dev/null | grep -o '"[a-z0-9_]*"' | grep -vc managed || true)
        tick=$(( (tick + 7) % 23 ))
        if [ "${ZBO_SIM_HUB:-on}" = on ]; then
            base=423; irq=$((irq + 8000))
        else
            base=275; irq=$((irq + 40))
        fi
        echo $(( (base - managed * 9 + tick - 11) * 1000 )) > "$battery/current_now.tmp"
        mv "$battery/current_now.tmp" "$battery/current_now"
        printf '           CPU0       CPU1\n 56: %10d %10d  GICv2  dwc2_hsotg:usb1\n' "$irq" 0 > "$root/proc/interrupts.tmp"
        mv "$root/proc/interrupts.tmp" "$root/proc/interrupts"
        sleep 1
    done
) &
feeder=$!
trap 'kill $feeder 2>/dev/null || true' EXIT INT TERM

"$binary" "$@"
