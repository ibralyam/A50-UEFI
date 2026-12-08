#!/usr/bin/env bash
# Build a TWRP-flashable zip that writes an Android boot image to boot|recovery.
#   mkflashzip.sh --image X.img --out dist/X.zip [--target boot|recovery]
#                 [--mode flash|restore] [--desc "text"]
# `restore` mode is identical but meant for putting a STOCK image back.
set -euo pipefail

here=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
image="" out="" target="boot" mode="flash" desc=""
while [ $# -gt 0 ]; do
    case "$1" in
        --image)  image=$2;  shift 2 ;;
        --out)    out=$2;    shift 2 ;;
        --target) target=$2; shift 2 ;;
        --mode)   mode=$2;   shift 2 ;;
        --desc)   desc=$2;   shift 2 ;;
        *) echo "unknown arg: $1" >&2; exit 2 ;;
    esac
done
[ -f "$image" ] && [ -n "$out" ] || { sed -n '2,5p' "$0" >&2; exit 2; }
case "$target" in boot|recovery) ;; *) echo "target must be boot|recovery" >&2; exit 2 ;; esac
case "$mode" in flash|restore) ;; *) echo "mode must be flash|restore" >&2; exit 2 ;; esac
[ "$(head -c 8 "$image")" = "ANDROID!" ] || { echo "$image is not an Android boot image" >&2; exit 1; }

codenames=$(sed -n 's/^DEVICE_CODENAMES=\([^#]*\).*/\1/p' "$here/device/a50/device.conf" | sed 's/[[:space:]]*$//')
[ -n "$codenames" ] || { echo "DEVICE_CODENAMES missing in device.conf" >&2; exit 1; }

stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
mkdir -p "$stage/META-INF/com/google/android"
cp "$here/packaging/zip/META-INF/com/google/android/"{update-binary,updater-script} \
   "$stage/META-INF/com/google/android/"
chmod 755 "$stage/META-INF/com/google/android/update-binary"
cp "$image" "$stage/boot.img"

size=$(stat -c %s "$image")
sha=$(sha256sum "$image" | cut -d' ' -f1)
# Values go through the shell in update-binary: keep them to a safe charset.
desc=$(printf '%s' "${desc:-$(basename "$image")}" | tr -c 'A-Za-z0-9 ._-' '_')
cat > "$stage/meta.conf" <<EOF
MODE=$mode
TARGET_PART=$target
CODENAMES="$codenames"
IMAGE_SIZE=$size
IMAGE_SHA256=$sha
ALLOW_NO_BACKUP=0
DESCRIPTION="$desc"
EOF

mkdir -p "$(dirname "$out")"
rm -f "$out"
( cd "$stage" && zip -X -r -q "$(cd "$(dirname "$out")" && pwd)/$(basename "$out")" META-INF meta.conf boot.img )
echo "wrote $out  (target=$target mode=$mode image=${size}B sha256=${sha:0:16}...)"
