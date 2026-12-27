#!/bin/bash
#
# frank-ecat — eCat3 (retro computers emulator) on the FRANK boards (RP2350)
#
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# https://github.com/rh1tech/frank-ecat
# SPDX-License-Identifier: GPL-3.0-or-later
#
# release.sh — the release files of frank-ecat
#
# Usage: ./release.sh [VERSION] [--publish]
#   VERSION    e.g. 1.01, written to version.txt (default: the one there)
#   --publish  also tag vVERSION, push the tag and create the GitHub release
#              (gh CLI) with the ZIPs and release/notes_A_BB.md
# Environment: CONFIGS="M2:hdmi PB:vga" builds only these
#
# Output, in release/, all at 504 MHz:
#   frank_ecat_<board>_<video>_A_BB.zip   the eleven families' UF2s for a board:
#                                         HDMI on every board, VGA on M1 M2 PB OP
#   <board>_frank-ecat-<family>_<video>_A_BB.uf2
#                                         the same UF2s one by one: the hub and
#                                         frank-kickstart cannot look into ZIPs
#   frank-ecat-sdcard_A_BB.zip            /ecat/software/<machine type>/ for the card
#
# Needs the host console build of eCat3 in build-host (see README).

set -e
cd "$(dirname "$0")"

FAMILIES="rk86 agat bk dvk uknc e85 poisk orion irisha unior pravetz"
CONFIGS="${CONFIGS:-M1:hdmi M2:hdmi PB:hdmi NA:hdmi NB:hdmi FZ:hdmi FN:hdmi Z0:hdmi OP:hdmi AF:hdmi OL:hdmi M1:vga M2:vga PB:vga OP:vga}"

PUBLISH=0
VERSION_DOT=
for a in "$@"; do
    case "$a" in
        --publish) PUBLISH=1 ;;
        *) VERSION_DOT="$a" ;;
    esac
done
[ -n "$VERSION_DOT" ] || VERSION_DOT="$(sed 's/ /./' version.txt)"
MAJOR=$((10#${VERSION_DOT%%.*}))
MINOR=$((10#${VERSION_DOT##*.}))
VERSION_DOT="${MAJOR}.$(printf '%02d' $MINOR)"
VERSION="${MAJOR}_$(printf '%02d' $MINOR)"

[ -x build-host/eCat3-headless ] || { echo "no build-host/eCat3-headless: build eCat3 for the host first (README)" >&2; exit 1; }

[ "$(cat version.txt)" = "$MAJOR $(printf '%02d' $MINOR)" ] || echo "$MAJOR $(printf '%02d' $MINOR)" > version.txt
echo "frank-ecat $VERSION_DOT"

mkdir -p release
FAILED=
for c in $CONFIGS; do
    board=$(printf '%s' "${c%:*}" | tr '[:upper:]' '[:lower:]') video=${c#*:}
    dir="build/release-$board-$video"
    echo "=== $board $video"
    if ! log=$(BUILD_DIR="$PWD/$dir" ./build.sh --board "$board" --video "$video" 2>&1); then
        printf '%s\n' "$log" | grep -E "error|FAILED|overflow" | head -20
        FAILED="$FAILED $c"
        continue
    fi
    name="frank_ecat_${board}_${video}_${VERSION}"
    STAGE=$(mktemp -d)
    mkdir "$STAGE/$name"
    for f in $FAMILIES; do
        cp "$dir/${board}_frank-ecat-$f.uf2" "$STAGE/$name/frank_ecat_${f}_${board}_${video}_${VERSION}.uf2"
        cp "$dir/${board}_frank-ecat-$f.uf2" "release/${board}_frank-ecat-${f}_${video}_${VERSION}.uf2"
    done
    rm -f "release/$name.zip"
    (cd "$STAGE" && zip -rqX "$OLDPWD/release/$name.zip" "$name")
    rm -rf "$STAGE"
done
[ -z "$FAILED" ] || { echo "Failed:$FAILED" >&2; exit 1; }

ZIP="$PWD/release/frank-ecat-sdcard_${VERSION}.zip"
STAGE=$(mktemp -d)
# the folders only: the disks and tapes belong to their authors, and are the user's to bring
for m in ecat3/deploy/computers/*/; do mkdir -p "$STAGE/ecat/software/$(basename "$m")"; done
cat > "$STAGE/README.txt" <<EOF
frank-ecat $VERSION_DOT, SD card
================================

Copy the "ecat" folder to the root of a FAT32 microSD card:

  /ecat/software/<machine type>/   your disk and tape images, opened with F11

The machines' ROMs and configurations are in the firmware (UF2), except the
Pravetz ones and the Agat's 140 KB drive's, which you supply (the README has the
list: /ecat/computers/<machine type>/files/). No software is included. The firmware writes its own files there too: /ecat/frank.ini (the settings) and /ecat/<family>.last (the last model used).

https://github.com/rh1tech/frank-ecat
EOF
find "$STAGE" -name .DS_Store -delete
rm -f "$ZIP"
(cd "$STAGE" && COPYFILE_DISABLE=1 zip -rqX "$ZIP" README.txt ecat)
rm -rf "$STAGE"

ls -l release/*_"${VERSION}".*

if [ "$PUBLISH" = 1 ]; then
    NOTES="release/notes_${VERSION}.md"
    [ -f "$NOTES" ] || { echo "write $NOTES first" >&2; exit 1; }
    git tag -a "v$VERSION_DOT" -m "frank-ecat $VERSION_DOT"
    git push origin "v$VERSION_DOT"
    gh release create "v$VERSION_DOT" --title "frank-ecat $VERSION_DOT" --notes-file "$NOTES" \
        release/frank_ecat_*_"${VERSION}".zip release/*_frank-ecat-*_"${VERSION}".uf2 "$ZIP"
fi
