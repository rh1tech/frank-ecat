#!/bin/bash
# frank-ecat — flash a firmware with picotool, with nobody at the board
#
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Usage: ./flash.sh FILE.uf2
# Environment: CONSOLE=/dev/cu.usbmodemXXXX (default: every one there is asked)
#
# A firmware with its console up (frank-sdk's, USB or UART) is sent "~BOOT~"
# and reboots into BOOTSEL; one that hung gets there by itself (watchdog, safe
# mode, BOOTSEL), and this waits for it.
set -u
UF2="${1:?usage: ./flash.sh FILE.uf2}"
[ -f "$UF2" ] || { echo "no $UF2" >&2; exit 1; }

# "info" fails on a half-written image too, so the device answering is what counts
in_bootsel() { ! timeout 5 picotool info 2>&1 | grep -q "No accessible RP"; }

if ! in_bootsel; then
    for port in ${CONSOLE:-/dev/cu.usbmodem*}; do
        [ -e "$port" ] || continue
        timeout 3 python3 -c "import serial,time,sys; s=serial.Serial(sys.argv[1],115200,timeout=0.2); s.write(b'~BOOT~'); time.sleep(1.5)" "$port" 2>/dev/null
    done
    echo "waiting for BOOTSEL..."
    for _ in $(seq 1 60); do in_bootsel && break; sleep 2; done
fi
in_bootsel || { echo "the board is not in BOOTSEL" >&2; exit 1; }
timeout 180 picotool load -v -x "$UF2" 2>&1 | tr '\r' '\n' | grep -v "^Loading\|^Verifying\|^$" | tail -2
