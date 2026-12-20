#!/usr/bin/env bash
# One entry point for local builds and CI.
#   scripts/build.sh test       unit tests + pic-check + flasher simulation
#   scripts/build.sh stage0     build stage0.bin (+ optional chain payload)
#   scripts/build.sh package    stage0 -> boot image -> TWRP zips in dist/
#   scripts/build.sh collect    read-only ground-truth collector zip (TWRP) -> dist/
#   scripts/build.sh all        test + package + collect
#
# Environment (all optional):
#   FB_BASE, CHAIN_LOAD_ADDR, FB_STRIDE_BYTES   override device.conf
#   HEADER_FROM        file whose first 4 KiB is your real boot header (e.g. a50-boot-hdr4k.bin
#                      from the collector zip) -> header copied, tiny dummy ramdisk, kernel = stage0
#   TEMPLATE_BOOTIMG   path to YOUR dumped boot.img -> header fields copied from it
#                      (without it, a from-scratch image is made from UNVERIFIED defaults)
#   LINUX_IMAGE / LINUX_RAMDISK  arm64 Image + ramdisk (from your own boot.img) to boot from the UEFI menu
#   UEFI_FD            payload to append for chain-loading (needs CHAIN_LOAD_ADDR != 0)
#   TARGET             boot (default) | recovery
#   DECON_TRIGGER      1 = stage0 also requests a DECON frame (documented sequence, UNVERIFIED on device)
set -euo pipefail
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
cd "$root"
dist="$root/dist"
TARGET=${TARGET:-boot}

make_args=()
for v in FB_BASE CHAIN_LOAD_ADDR FB_STRIDE_BYTES DECON_TRIGGER RESET_ACTION IMAGE_FLAGS IMAGE_TEXT_OFFSET; do
    [ -n "${!v:-}" ] && make_args+=("$v=${!v}")
done

do_test() {
    make -C stage0 clean >/dev/null
    make -C stage0 test
    make -C stage0 "${make_args[@]}"
    make -C stage0 "${make_args[@]}" pic-check
    python3 -I -m unittest discover -s tests -v
    bash tests/test_flasher.sh
    bash tests/test_collect.sh
}

do_stage0() {
    make -C stage0 clean >/dev/null
    make -C stage0 "${make_args[@]}"
}

do_package() {
    do_stage0
    mkdir -p "$dist"   # keep dist/*.fd: it may be the UEFI_FD input
    rm -f "$dist"/*.zip "$dist"/*.img "$dist"/stage0-chain.bin "$dist"/SHA256SUMS
    local kernel="stage0/build/stage0.bin" tag="generic"
    if [ -n "${UEFI_FD:-}" ]; then
        python3 tools/bootimg.py chain --stage0 stage0/build/stage0.bin --payload "$UEFI_FD" ${LINUX_IMAGE:+--linux "$LINUX_IMAGE"} -o "$dist/stage0-chain.bin"
        kernel="$dist/stage0-chain.bin"
    fi
    local img="$dist/a50-stage0.img"
    if [ -n "${TEMPLATE_BOOTIMG:-}" ]; then
        python3 tools/bootimg.py repack --template "$TEMPLATE_BOOTIMG" --kernel "$kernel" -o "$img"
        tag="devicehdr"
    elif [ -n "${HEADER_FROM:-}" ]; then
        if [ -n "${LINUX_RAMDISK:-}" ]; then
            python3 tools/bootimg.py pack --header-from "$HEADER_FROM" --ramdisk "$LINUX_RAMDISK" ${A50_CMDLINE:+--cmdline "$A50_CMDLINE"} --kernel "$kernel" -o "$img"
        else
            python3 tools/bootimg.py pack --header-from "$HEADER_FROM" --dummy-ramdisk --kernel "$kernel" -o "$img"
        fi
        tag="devicehdr"
    else
        python3 tools/bootimg.py pack --conf device/a50/device.conf --kernel "$kernel" -o "$img"
    fi
    [ "${DECON_TRIGGER:-0}" = 1 ] && tag="$tag-TRIGGER" || tag="$tag-readonly"
    [ "${RESET_ACTION:-0}" = 1 ] && tag="$tag-RESET-RECOVERY"
    [ "${RESET_ACTION:-0}" = 2 ] && tag="$tag-RESET-DOWNLOAD"
    [ "${IMAGE_FLAGS:-0xa}" != 0xa ] && tag="$tag-FLAGS${IMAGE_FLAGS}"
    local zip="$dist/a50-stage0-$TARGET-$tag.zip"
    scripts/mkflashzip.sh --image "$img" --out "$zip" --target "$TARGET" --mode flash \
        --desc "stage0 probe ($tag header) -> $TARGET"
    if [ -n "${TEMPLATE_BOOTIMG:-}" ]; then
        scripts/mkflashzip.sh --image "$TEMPLATE_BOOTIMG" --out "$dist/a50-RESTORE-stock-$TARGET.zip" \
            --target "$TARGET" --mode restore --desc "restore stock $TARGET"
    fi
    ( cd "$dist" && sha256sum ./*.zip ./*.img > SHA256SUMS )
    ls -l "$dist"
}

do_collect() { mkdir -p "$dist"; scripts/mkcollectzip.sh "$dist/A50-GroundTruth-Collector.zip"; }

case "${1:-}" in
    test) do_test ;;
    stage0) do_stage0 ;;
    package) do_package ;;
    collect) do_collect ;;
    all) do_test; do_package; do_collect ;;
    *) sed -n '2,7p' "$0"; exit 2 ;;
esac
