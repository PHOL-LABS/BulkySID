#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
firmware=${1:-"$root/.build/pi-boot"}
output=${2:-"$root/dist/BulkySID-test.img"}
case "${3:-fp4}" in
    fp4) panel=PANEL.INI ;;
    fp2) panel=FP2.INI ;;
    *) echo "Panel must be fp4 or fp2." >&2; exit 2 ;;
esac
boot="$root/platform/pi/boot"
mkfs=${BULKYSID_MKFS:-mkfs.fat}
mcopy=${BULKYSID_MCOPY:-mcopy}
mmd=${BULKYSID_MMD:-mmd}
mkdir -p "$(dirname "$output")"
temp=$(mktemp "$output.XXXXXX")
trap 'rm -f -- "$temp"' EXIT

# 64 MiB image with an aligned, active FAT32-LBA partition.
python3 - "$temp" <<'PY'
import struct
import sys

start, end = 2048, 131072
mbr = bytearray(512)
struct.pack_into("<B3sB3sII", mbr, 446, 0x80, b"\x20\x21\x00",
                 0x0C, b"\xfe\xff\xff", start, end - start)
mbr[-2:] = b"\x55\xaa"
with open(sys.argv[1], "wb") as disk:
    disk.truncate(end * 512)
    disk.write(mbr)
PY
"$mkfs" -F 32 -s 1 -h 2048 --offset=2048 -n BULKYSID "$temp" 64512
volume="$temp@@1048576"
for file in bootcode.bin start.elf fixup.dat start4.elf fixup4.dat LICENCE.broadcom COPYING.linux; do
    "$mcopy" -i "$volume" "$firmware/$file" ::
done
for dtb in "$firmware"/bcm*.dtb; do
    if [[ -f "$dtb" ]]; then "$mcopy" -i "$volume" "$dtb" ::; fi
done
for file in kernel8.img kernel8-rpi4.img kernel_2712.img armstub8-rpi4.bin; do
    "$mcopy" -i "$volume" "$root/dist/$file" ::
done
"$mcopy" -i "$volume" "$boot/config.txt" "$boot/cmdline.txt" "$boot/FP2.INI" \
    "$root/LICENSE" "$root/THIRD_PARTY.md" ::
"$mcopy" -i "$volume" "$boot/$panel" ::PANEL.INI
"$mmd" -i "$volume" ::USER ::MB ::overlays
"$mcopy" -i "$volume" "$firmware/overlays/bcm2712d0.dtbo" ::overlays/
mv -f -- "$temp" "$output"
printf 'Created %s\n' "$output"
