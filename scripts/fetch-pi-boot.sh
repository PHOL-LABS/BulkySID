#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
destination=${1:-"$root/.build/pi-boot"}
# The firmware revision used by the pinned Circle boot-file recipe.
revision=4bb9d889a9d48c7335ebe53c0b8be83285ea54b1
base="https://raw.githubusercontent.com/raspberrypi/firmware/$revision"
files=(bootcode.bin start.elf fixup.dat start4.elf fixup4.dat LICENCE.broadcom
       COPYING.linux bcm2710-rpi-zero-2-w.dtb bcm2711-rpi-4-b.dtb
       bcm2711-rpi-400.dtb bcm2711-rpi-cm4.dtb bcm2712-rpi-5-b.dtb
       bcm2712d0-rpi-5-b.dtb overlays/bcm2712d0.dtbo)
mkdir -p "$destination/overlays"
for file in "${files[@]}"; do
    curl --fail --silent --show-error --location "$base/boot/$file" --output "$destination/$file"
done
curl --fail --silent --show-error --location "$base/extra/git_hash" --output "$destination/linux-revision.txt"
