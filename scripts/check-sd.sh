#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
image=${1:?Supply the SD image path.}
case "${2:?Supply the panel profile, fp4 or fp2.}" in
    fp4) panel=PANEL.INI ;;
    fp2) panel=FP2.INI ;;
    *) echo "Panel must be fp4 or fp2." >&2; exit 2 ;;
esac
firmware=${3:-"$root/.build/pi-boot"}
partition=$(mktemp)
trap 'rm -f -- "$partition"' EXIT

python3 - "$image" <<'PY'
import os
import struct
import sys

with open(sys.argv[1], "rb") as image:
    mbr = image.read(512)
    if len(mbr) != 512 or mbr[510:] != b"\x55\xaa":
        sys.exit("Missing MBR signature")
    bootable, kind, start, sectors = struct.unpack_from("<B3xB3xII", mbr, 446)
    if (bootable, kind, start, sectors) != (0x80, 0x0C, 2048, 129024):
        sys.exit("Unexpected boot partition layout")
    if (start + sectors) * 512 != os.fstat(image.fileno()).st_size:
        sys.exit("Image size does not match the boot partition")
PY

dd if="$image" of="$partition" bs=1048576 skip=1 status=none
fsck.fat -n "$partition"
volume="$image@@1048576"
for file in kernel8.img kernel8-rpi4.img kernel_2712.img armstub8-rpi4.bin; do
    mtype -i "$volume" "::$file" | cmp - "$root/dist/$file"
done
for file in config.txt cmdline.txt FP2.INI; do
    mtype -i "$volume" "::$file" | cmp - "$root/platform/pi/boot/$file"
done
mtype -i "$volume" ::PANEL.INI | cmp - "$root/platform/pi/boot/$panel"
for file in bootcode.bin start.elf fixup.dat start4.elf fixup4.dat LICENCE.broadcom COPYING.linux \
    bcm2710-rpi-zero-2-w.dtb bcm2711-rpi-4-b.dtb bcm2712-rpi-5-b.dtb overlays/bcm2712d0.dtbo; do
    mtype -i "$volume" "::$file" | cmp - "$firmware/$file"
done
mdir -i "$volume" ::USER ::MB > /dev/null
printf 'Verified %s for %s\n' "$image" "${2^^}"
