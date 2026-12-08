#!/usr/bin/env bash
# EDK2 build driver (Phase 1+). Deliberately REFUSES to run until the platform
# package has real, device-derived values: see platform/A50Pkg/README.md.
#
#   EDK2_TAG=edk2-stable202411   edk2 release tag to pin (verify it exists upstream!)
#   GCC5_AARCH64_PREFIX=aarch64-linux-gnu-
set -euo pipefail
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
pkg="$root/platform/A50Pkg"
EDK2_TAG=${EDK2_TAG:-edk2-stable202411}
ws="$root/build-edk2"

if [ ! -f "$pkg/A50.dsc" ]; then
    cat >&2 <<EOF
platform/A50Pkg/A50.dsc does not exist yet.
That is intentional: a DSC with guessed RAM/FB/UART addresses would "build" and then
hang on the phone with no way to tell why. Finish Phase 0 first (docs/PLAN.md),
fill platform/A50Pkg/Config/a50-memory-map.yaml from your collected data, then add the DSC.
EOF
    exit 3
fi

command -v "${GCC5_AARCH64_PREFIX:-aarch64-linux-gnu-}gcc" >/dev/null || { echo "need aarch64 cross gcc"; exit 1; }
mkdir -p "$ws"; cd "$ws"
[ -d edk2 ] || git clone --depth 1 --branch "$EDK2_TAG" --recurse-submodules --shallow-submodules https://github.com/tianocore/edk2.git
export PACKAGES_PATH="$ws/edk2:$root/platform"
export GCC5_AARCH64_PREFIX=${GCC5_AARCH64_PREFIX:-aarch64-linux-gnu-}
cd edk2
# shellcheck disable=SC1091
. edksetup.sh
make -C BaseTools -j"$(nproc)"
build -a AARCH64 -t GCC5 -b "${BUILD_TARGET:-RELEASE}" -p A50Pkg/A50.dsc
fd=$(find Build -name 'A50*.fd' | head -n1)
[ -n "$fd" ] || { echo "no .fd produced"; exit 1; }
mkdir -p "$root/dist"; cp "$fd" "$root/dist/A50_UEFI.fd"
echo "UEFI FD: $root/dist/A50_UEFI.fd"
echo "next: UEFI_FD=dist/A50_UEFI.fd CHAIN_LOAD_ADDR=<PcdFdBaseAddress> scripts/build.sh package"
