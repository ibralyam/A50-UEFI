#!/usr/bin/env bash
# Build the read-only ground-truth collector zip (flash in TWRP, log lands in Download/).
#   scripts/mkcollectzip.sh [out.zip]      default: dist/A50-GroundTruth-Collector.zip
set -euo pipefail
here=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
out=${1:-$here/dist/A50-GroundTruth-Collector.zip}
mkdir -p "$(dirname "$out")"
out=$(cd "$(dirname "$out")" && pwd)/$(basename "$out")
rm -f "$out"
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
cp -r "$here/packaging/collect/META-INF" "$stage/"
chmod 755 "$stage/META-INF/com/google/android/update-binary"
( cd "$stage" && zip -X -r -q "$out" META-INF )
echo "wrote $out"
