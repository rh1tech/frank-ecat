#!/bin/bash
# frank-ecat — the menu screens rendered on this machine (no board needed),
# through the firmware's own drawing code, as PNGs.
#
#   [FAMILY=bk] [RU=name] [SD=/path/to/card] tools/host_render.sh [OUT_DIR]   (default build-host-ui/)
#
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
cd "$(dirname "$0")/.."
OUT=${1:-build-host-ui}
export SD=${SD:-build-host-sd}   # a folder with images of your own
mkdir -p "$SD"
mkdir -p "$OUT"
cc -O1 -g -Wall -Wno-unused-function -Itools/host -Iui -Iui/fonts tools/host_render.c \
    ui/{gfx,palette,fonts,pixfont,theme,ui_core,fileinfo,browser_view,browser,settings_ui,ingame,models,wire,welcome}.c \
    -lm -o "$OUT/host_render"
"$OUT/host_render" "$OUT"
python3 - "$OUT" <<'PY'
import glob, os, sys
from PIL import Image
for p in glob.glob(os.path.join(sys.argv[1], "*.ppm")):
    Image.open(p).save(p[:-4] + ".png")
    os.remove(p)
PY
echo "PNGs in $OUT/"
