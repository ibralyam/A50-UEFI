#!/usr/bin/env bash
# Build a flashable chain zip around a given arm64 Image. Never overwrites existing zips (refuses if OUT exists).
#   IMAGE=Image SUMS=SHA256SUMS RAMDISK=out.cpio.gz HEADER_FROM=hdr4k.bin OUT=v74-newkernel.zip bash scripts/make-chain.sh
set -euo pipefail
cd "$(dirname "$0")/.."
: "${IMAGE:?}" "${RAMDISK:?}" "${HEADER_FROM:?}" "${OUT:?}"
[ ! -e "$OUT" ] || { echo "refusing to overwrite $OUT"; exit 2; }
h=$(sha256sum "$IMAGE" | cut -d' ' -f1); echo "Image sha256 $h"
if [ -n "${SUMS:-}" ]; then grep -q "$h" "$SUMS" && echo "matches $SUMS" || { echo "MISMATCH vs $SUMS"; exit 3; }; else echo "WARN: no SUMS given, hash unchecked"; fi
# sanity: arm64 Image magic at 0x38 = "ARM\x64", report text_offset/size
python3 -I - "$IMAGE" <<'PY'
import sys,struct
d=open(sys.argv[1],'rb').read(64)
assert d[56:60]==b'ARM\x64', "not an arm64 Image"
to,sz=struct.unpack('<QQ',d[8:24]); print("text_offset 0x%x image_size 0x%x"%(to,sz))
assert to==0x80000, "text_offset != 0x80000: loader assumes Image at 0x80080000"
PY
A50_CMDLINE="${A50_CMDLINE:-androidboot.selinux=permissive loop.max_part=7 panic=5}" LINUX_IMAGE="$IMAGE" LINUX_RAMDISK="$RAMDISK" \
 CHAIN_LOAD_ADDR=0x90000000 UEFI_FD=${UEFI_FD:-dist/a50-uefi-payload.bin} DECON_TRIGGER=1 HEADER_FROM="$HEADER_FROM" bash scripts/build.sh package
cp dist/a50-stage0-boot-devicehdr-TRIGGER.zip "$OUT"; sha256sum "$OUT"
