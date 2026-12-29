#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
work=${BULKYSID_BUILD_DIR:-"$root/.build/pi"}
prefix=${BULKYSID_ARM_PREFIX:-aarch64-none-elf-}
circle_rev=3d081d2888f48f1d416917363b13baaacf35062e
jobs=${BULKYSID_JOBS:-4}
mkdir -p "$work" "$root/dist"

if [[ -f "$root/vendor/circle-stdlib/configure" ]]; then
    upstream="$root/vendor/circle-stdlib"
else
    upstream="$work/upstream"
    if [[ ! -d "$upstream/.git" ]]; then
        git clone --filter=blob:none https://github.com/smuehlst/circle-stdlib.git "$upstream"
    fi
    git -C "$upstream" checkout --detach "$circle_rev"
    git -C "$upstream" submodule update --init --depth 1 libs/circle libs/circle-newlib
fi

if [[ $# == 0 ]]; then set -- 3 4 5; fi
for pi in "$@"; do
    case "$pi" in
        3) kernel=kernel8 ;;
        4) kernel=kernel8-rpi4 ;;
        5) kernel=kernel_2712 ;;
        *) echo "Unsupported Circle target: $pi" >&2; exit 1 ;;
    esac
    runtime="$work/pi$pi"
    if [[ ! -e "$runtime/.bulkysid-runtime" ]]; then
        mkdir -p "$runtime"
        cp -a "$upstream/." "$runtime/"
        (
            cd "$runtime"
            ./configure -r "$pi" -p "$prefix" -n -o SAVE_VFP_REGS_ON_IRQ -o REALTIME -o KERNEL_MAX_SIZE=0x800000
            (cd libs/circle && ./makeall --nosample)
            make -C libs/circle/addon/SDCard -j "$jobs"
            make -C libs/circle/addon/fatfs -j "$jobs"
            make -C libs/circle/addon/display -j "$jobs"
            make newlib -j "$jobs"
            touch .bulkysid-runtime
        )
    fi

    obj="$work/obj$pi"
    mkdir -p "$obj"
    make -C "$obj" -f "$root/platform/pi/Makefile" -j "$jobs" CIRCLE_STDLIB="$runtime" PREFIX="$prefix"
    cp "$obj/$kernel.img" "$root/dist/$kernel.img"
    if [[ "$pi" == 4 ]]; then
        make -C "$runtime/libs/circle/boot/armstub" PREFIX64="$prefix" armstub8-rpi4.bin
        cp "$runtime/libs/circle/boot/armstub/armstub8-rpi4.bin" "$root/dist/"
    fi
done
