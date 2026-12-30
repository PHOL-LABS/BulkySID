#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
circle=${BULKYSID_BUILD_DIR:-"$root/.build/pi"}/upstream
output="$root/dist/release"
stage=$(mktemp -d)
trap 'rm -rf -- "$stage"' EXIT

mkdir -p "$output"
git -C "$root" archive --prefix=BulkySID/ HEAD | tar -xf - -C "$stage"
vendor="$stage/BulkySID/vendor/circle-stdlib"
mkdir -p "$vendor"
git -C "$circle" archive HEAD | tar -xf - -C "$vendor"
for library in circle circle-newlib; do
    mkdir -p "$vendor/libs/$library"
    git -C "$circle/libs/$library" archive HEAD | tar -xf - -C "$vendor/libs/$library"
done
tar -czf "$stage/BulkySID-source.tar.gz" -C "$stage" BulkySID

for profile in fp4 fp2; do
    stem="BulkySID-${profile^^}"
    bash "$root/scripts/make-sd.sh" "" "$stage/$stem.img" "$profile"
    bash "$root/scripts/check-sd.sh" "$stage/$stem.img" "$profile"
    (
        cd "$stage"
        sha256sum "$stem.img" BulkySID-source.tar.gz > SHA256SUMS
        zip -q -X "$stem.zip" "$stem.img" BulkySID-source.tar.gz SHA256SUMS
        unzip -t "$stem.zip"
    )
done
mv -f -- "$stage/BulkySID-FP4.zip" "$stage/BulkySID-FP2.zip" "$output/"
