#!/usr/bin/env bash
# Build the A50 UEFI firmware (EDK2, clang, no cross-gcc needed) and wrap it as a stage0 payload.
#   EDK2_TAG=edk2-stable202511   edk2 release to pin
#   EDK2_DIR=/path/to/edk2       reuse an existing checkout (with submodules) instead of cloning
#   BUILD_TARGET=DEBUG|RELEASE   DEBUG draws firmware log text on the screen (default, we have no UART)
# Output: dist/A50_UEFI.fd  and  dist/a50-uefi-payload.bin (= shim + FD, what stage0 copies to CHAIN_LOAD_ADDR)
# Needs: git, clang, ld.lld, llvm-objcopy, python3, make, gcc (BaseTools host build), uuid-dev. NOT needed: iasl.
set -euo pipefail
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
EDK2_TAG=${EDK2_TAG:-edk2-stable202511}
BUILD_TARGET=${BUILD_TARGET:-DEBUG}
ws="${EDK2_DIR:-$root/build-edk2/edk2}"
conf() { sed -n "s/^$1=\([^ \t#]*\).*/\1/p" "$root/device/a50/device.conf" | head -n1; }

if [ ! -d "$ws/.git" ] && [ ! -f "$ws/edksetup.sh" ]; then
    mkdir -p "$(dirname "$ws")"
    git clone --depth 1 --branch "$EDK2_TAG" https://github.com/tianocore/edk2.git "$ws"
fi
cd "$ws"
# Submodules the DEC files point at must exist for the build to even start (verified list; shallow is enough)
[ -f MdePkg/Library/BaseFdtLib/libfdt/libfdt/fdt.c ] || git submodule update --init --depth 1 --jobs 8
export WORKSPACE="$ws" PACKAGES_PATH="$ws:$root/platform"
# shellcheck disable=SC1091
set +u; . ./edksetup.sh >/dev/null; set -u
make -C BaseTools -j"$(nproc)" >/dev/null
build -a AARCH64 -t CLANGDWARF -b "$BUILD_TARGET" -p A50Pkg/A50.dsc -n "$(nproc)" \
    -D FB_BASE="$(conf FB_BASE)" -D FB_WIDTH="$(conf FB_WIDTH)" -D FB_HEIGHT="$(conf FB_HEIGHT)" \
    -D FB_STRIDE_BYTES="$(conf FB_STRIDE_BYTES)" -D A50_UFS_PROBE="${A50_UFS_PROBE:-FALSE}"
fd=$(find "$ws/Build/A50-AARCH64" -name 'A50_EFI.fd' | head -n1)
[ -n "$fd" ] || { echo "no A50_EFI.fd produced"; exit 1; }
mkdir -p "$root/dist"
cp "$fd" "$root/dist/A50_UEFI.fd"
python3 "$root/tools/mkpayload.py" "$root/dist/A50_UEFI.fd" "$root/dist/a50-uefi-payload.bin"
echo "next: UEFI_FD=dist/a50-uefi-payload.bin CHAIN_LOAD_ADDR=0x90000000 DECON_TRIGGER=1 scripts/build.sh package"
