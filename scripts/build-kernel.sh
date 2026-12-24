#!/usr/bin/env bash
# Rebuild the downstream Samsung 4.14.194 "Mint" kernel and swap the Image into the A50 chain.
# Does NOT modify kernel sources. Repo URL is NOT known to us: you must pass KERNEL_REPO.
#   KERNEL_REPO=<url> [KERNEL_REF=<branch/tag/commit>] [TOOLCHAIN=<dir with bin/clang>] \
#   [REF_KERNEL=<known-good boot kernel for IKCONFIG>] [RAMDISK=<cpio.gz>] bash scripts/build-kernel.sh [fetch|config|build|package|all]
set -euo pipefail
HERE=$(cd "$(dirname "$0")/.." && pwd)
W=${WORK:-$HERE/build-kernel}; SRC=$W/src; OUT=$W/out
KERNEL_REPO=${KERNEL_REPO:-https://github.com/ibralyam/android_kernel_samsung_exynos9610_mint}
KERNEL_REF=${KERNEL_REF:-a50-linux}   # source is newer than "Beta 1413": DECON/DSIM may differ from dpu20.zip
TOOLCHAIN=${TOOLCHAIN:-$W/proton-clang}
REF_KERNEL=${REF_KERNEL:-}
step=${1:-all}
# Expected (from the running kernel's version string): Proton clang 13.0.0, LLVM commit b4fd512c36ca344a3ff69350219e8b0a67e9472a
WANT_CLANG_COMMIT=b4fd512c36ca344a3ff69350219e8b0a67e9472a
fetch(){ mkdir -p "$W"; [ -d "$SRC/.git" ] || git clone --depth 1 ${KERNEL_REF:+-b "$KERNEL_REF"} "$KERNEL_REPO" "$SRC"; git -C "$SRC" rev-parse HEAD; }
check_tc(){
  [ -x "$TOOLCHAIN/bin/clang" ] || { echo "no clang at $TOOLCHAIN/bin/clang: put Proton clang 13.0.0 there (TOOLCHAIN=)"; exit 2; }
  v=$("$TOOLCHAIN/bin/clang" --version | head -1); echo "$v"
  echo "$v" | grep -q "13\.0\.0" || echo "WARN: clang is not 13.0.0 (original build used Proton clang 13.0.0, LLVM $WANT_CLANG_COMMIT)"
}
mkcfg(){ # prefer defconfig in repo; else IKCONFIG of a known-good kernel
  mkdir -p "$OUT"
  if [ -n "$REF_KERNEL" ]; then
    python3 -I - "$REF_KERNEL" "$OUT/.config" <<'PY'
import sys,zlib
d=open(sys.argv[1],'rb').read(); i=d.index(b'IKCFG_ST')+8
open(sys.argv[2],'wb').write(zlib.decompressobj(31).decompress(d[i:]))
PY
  else echo "set REF_KERNEL=<known-good kernel> or place a defconfig: make <defconfig> manually"; exit 2; fi
}
mk(){ make -C "$SRC" O="$OUT" ARCH=arm64 SUBARCH=arm64 CC="$TOOLCHAIN/bin/clang" CLANG_TRIPLE=aarch64-linux-gnu- \
        CROSS_COMPILE=${CROSS_COMPILE:-aarch64-linux-gnu-} LD="$TOOLCHAIN/bin/ld.lld" -j"$(nproc)" "$@"; }
build(){ check_tc; mk olddefconfig; mk Image; sha256sum "$OUT/arch/arm64/boot/Image"; }
package(){ # swap into the chain; kernel must be the raw arm64 Image (what s-boot's kernel field holds for the A50LINUX header)
  : "${RAMDISK:?set RAMDISK=<initramfs cpio.gz>}"
  ( cd "$HERE" && A50_CMDLINE="${A50_CMDLINE:-androidboot.selinux=permissive loop.max_part=7 panic=5}" \
    LINUX_IMAGE="$OUT/arch/arm64/boot/Image" LINUX_RAMDISK="$RAMDISK" CHAIN_LOAD_ADDR=0x90000000 \
    UEFI_FD=dist/a50-uefi-payload.bin DECON_TRIGGER=1 HEADER_FROM=${HEADER_FROM:?set HEADER_FROM=hdr4k.bin} bash scripts/build.sh package ); }
case $step in fetch) fetch;; config) mkcfg;; build) build;; package) package;; all) fetch; mkcfg; build; package;; esac
