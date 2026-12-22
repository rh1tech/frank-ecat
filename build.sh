#!/bin/bash
# frank-ecat — build for one frank-sdk board and video output
#
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Usage: ./build.sh [--board ID] [--video hdmi|vga] [--console none|uart|usb]
#                   [--driver hstx|pio] [--host native|pio|none] [--cpu MHz]
#                   [family ...]
#   --board    M1 M2 PB NA NB FZ FN Z0 OP AF OL (default M2)
#   --video    hdmi (every board) or vga (M1, M2, PB, OP)
#   --driver   the HDMI driver: hstx (1024x768) or pio (640x480), on any HDMI board;
#              the default is hstx, and pio on M1 and Z0, whose pins HSTX does not reach
#   --console  the board's default unless given (see CMakeLists.txt); usb is
#              for the bench: the console on the USB port, no USB keyboard
#   --host     the USB keyboard's port; the board's default unless given
#   --cpu      clk_sys in MHz: 504 unless given
#   family     rk86 agat bk dvk uknc e85 poisk orion irisha unior pravetz (default: all)
#
# The images: build/<board>-<video>[-pio]-<console>/<board>_frank-ecat-<family>.uf2
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
board=M2 video=hdmi driver= console= host= cpu= families=()
usage() { sed -n '6,20p' "$0" | sed 's/^# \{0,1\}//'; }

while (($#)); do
    case "$1" in
        -h|--help) usage; exit 0 ;;
        -b|--board|-v|--video|--driver|--console|--host|-c|--cpu)
            if (($# < 2)); then usage >&2; exit 1; fi
            case "$1" in
                -b|--board) board="$(printf '%s' "$2" | tr '[:lower:]' '[:upper:]')" ;;
                -v|--video) video="$2" ;;
                --driver) driver="$2" ;;
                --console) console="$2" ;;
                --host) host="$2" ;;
                -c|--cpu) cpu="$2" ;;
            esac
            shift 2 ;;
        -*) echo "Unknown option: $1" >&2; usage >&2; exit 1 ;;
        *) families+=("frank-ecat-${1#frank-ecat-}"); shift ;;
    esac
done

[[ "$board" == PC ]] && board=OP   # Olimex PICO-PC: frank-sdk's OP
[[ "$board" =~ ^(M1|M2|PB|NA|NB|FZ|FN|Z0|OP|AF|OL)$ ]] || { echo "Unsupported board: $board" >&2; exit 1; }
case "$video" in
    hdmi) ;;
    vga) [[ "$board" =~ ^(M1|M2|PB|OP)$ ]] || { echo "VGA is on M1, M2, PB and OP only" >&2; exit 1; } ;;
    *) echo "Invalid video output: $video" >&2; exit 1 ;;
esac
case "$driver" in
    "") ;;
    hstx) [[ ! "$board" =~ ^(M1|Z0)$ ]] || { echo "$board's HDMI pins are out of HSTX's reach: --driver pio" >&2; exit 1; } ;;
    pio) [[ "$video" == hdmi ]] || { echo "--driver is for HDMI" >&2; exit 1; } ;;
    *) echo "Invalid HDMI driver: $driver" >&2; exit 1 ;;
esac
if [[ -z "${PICO_SDK_PATH:-}" || ! -f "$PICO_SDK_PATH/pico_sdk_init.cmake" ]]; then
    export PICO_SDK_PATH="$HOME/pico/pico-sdk"
fi

board_lc="$(printf '%s' "$board" | tr '[:upper:]' '[:lower:]')"
build="${BUILD_DIR:-$root/build/$board_lc-$video${driver:+-$driver}-${console:-default}${host:+-$host}${cpu:+-$cpu}}"
args=(-DFRANK_BOARD="$board" -DFRANK_VIDEO_OUT="$video" -DCMAKE_BUILD_TYPE=Release)
[[ "$driver" == pio ]] && args+=(-DFRANK_HDMI_BACKEND=pio)
[[ "$driver" == hstx ]] && args+=(-DFRANK_HDMI_BACKEND=hstx)
[[ -n "$console" ]] && args+=(-DFRANK_CONSOLE="$console")
[[ -n "$host" ]] && args+=(-DFRANK_USB_HOST="$host")
[[ -n "$cpu" ]] && args+=(-DFRANK_CPU_MHZ="$cpu")
cmake -S "$root" -B "$build" -G Ninja "${args[@]}"
if ((${#families[@]})); then
    cmake --build "$build" --parallel "${JOBS:-8}" --target "${families[@]}"
else
    cmake --build "$build" --parallel "${JOBS:-8}"
fi
echo "Firmware: $build/${board_lc}_frank-ecat-*.uf2"
