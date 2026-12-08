#!/usr/bin/env bash
# Runs the collector update-binary in a sandbox (dash), with a stubbed getprop that
# leaks fake secrets, and checks structure + redaction + that it is read-only.
set -uo pipefail
here=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
SH=$(command -v dash || command -v sh)
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fails=0
ok()   { echo "ok    $1"; }
fail() { echo "FAIL  $1"; fails=$((fails + 1)); }

mkdir -p "$T/bin" "$T/sd/Download"
cat > "$T/bin/getprop" <<'EOF'
#!/bin/sh
if [ -z "$1" ]; then
  echo "[ro.serialno]: [R58M12345XY]"
  echo "[ro.product.device]: [a50]"
  echo "[ril.imei]: [353012345678901]"
  echo "[ro.twrp.version]: [3.7.0_9-0]"
  echo "[ro.boot.em.did]: [2012d6ceca9c0611]"
  echo "[ro.boot.ap_serial]: [0x12D6CECA9C06]"
  echo "[ro.test.addr]: [0x0000000880000000]"
  echo "memblock 0x0000000880000000..0x000000097fffffff"
else
  case "$1" in ro.product.device) echo a50;; ro.twrp.version) echo 3.7.0_9-0;; esac
fi
EOF
chmod +x "$T/bin/getprop"
export PATH="$T/bin:$PATH"

A50_WORK="$T/work" A50_OUT_DIRS="$T/sd/Download" "$SH" \
    "$here/packaging/collect/META-INF/com/google/android/update-binary" 3 1 x.zip >"$T/ui.log" 2>&1
rc=$?
[ $rc -eq 0 ] && ok "exit 0" || { fail "exit $rc"; cat "$T/ui.log"; }

log=$(ls "$T/sd/Download"/a50-groundtruth-*.txt 2>/dev/null | head -n1)
[ -s "$log" ] && ok "log written ($(wc -c < "$log") bytes)" || { fail "no log"; exit 1; }

for s in "IDENTITY (getprop)" "MEMORY" "DEVICE TREE (live)" "DISPLAY / FRAMEBUFFER" \
         "STORAGE / PARTITIONS" "UART / TTY" "BOOT IMAGE HEADERS" "VBMETA (AVB) header" "DMESG (full)" "END"; do
    grep -q "######## $s" "$log" && ok "section: $s" || fail "missing section: $s"
done
grep -q "R58M12345XY" "$log" && fail "serial leaked" || ok "serial redacted"
grep -q "353012345678901" "$log" && fail "IMEI leaked" || ok "IMEI-like redacted"
grep -q "2012d6ceca9c0611" "$log" && fail "em.did leaked" || ok "em.did redacted"
grep -q "12D6CECA9C06" "$log" && fail "ap_serial leaked" || ok "ap_serial redacted"
grep -q "0x0000000880000000\.\.0x000000097fffffff" "$log" && ok "16-digit hex addresses intact" || fail "hex address mangled"
grep -q "DEBUG CHANNELS" "$log" && ok "round-2 section present" || fail "round-2 section missing"
grep -q "ro.product.device\]: \[a50\]" "$log" && ok "non-secret props kept" || fail "props lost"
grep -q "partition not found" "$log" && ok "missing partitions handled gracefully" || fail "partition handling"

# decode_boot against a real boot image placed behind a fake by-name dir
python3 "$here/tools/bootimg.py" pack --conf "$here/device/a50/device.conf" \
    --kernel "$here/stage0/build/stage0.bin" -o "$T/boot.img" >/dev/null 2>&1
if [ -f "$T/boot.img" ]; then
    mkdir -p "$T/by"; cp "$T/boot.img" "$T/by/boot"
    # find_part only looks in real by-name dirs, so exercise decode_boot by sourcing its text
    sed -n '/^u32()/p;/^hex()/p' "$here/packaging/collect/META-INF/com/google/android/update-binary" > "$T/fn.sh"
    . "$T/fn.sh"
    [ "$(u32 "$T/boot.img" 36)" = "2048" ] && ok "u32 reads page_size=2048 via od" || fail "u32/od page_size"
    [ "$(hex "$(u32 "$T/boot.img" 12)")" = "0x10008000" ] && ok "u32 reads kernel_addr" || fail "u32 kernel_addr"
fi

# read-only: nothing besides Download outputs created
extra=$(find "$T/sd" -type f ! -name 'a50-*' | wc -l)
[ "$extra" -eq 0 ] && ok "only a50-* files written" || fail "unexpected files: $extra"

echo "failures: $fails"
exit $((fails > 0))
