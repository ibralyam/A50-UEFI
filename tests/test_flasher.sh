#!/usr/bin/env bash
# Exercises packaging/zip/.../update-binary against FAKE partitions (plain files)
# with a stubbed `getprop`. Runs the flasher with dash if present (closest to
# TWRP's busybox ash), otherwise sh.
set -uo pipefail
here=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
SH=$(command -v dash || command -v sh)
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fails=0
ok()   { echo "ok    $1"; }
fail() { echo "FAIL  $1"; fails=$((fails + 1)); }

mkdir -p "$T/bin" "$T/by" "$T/sd"
cat > "$T/bin/getprop" <<'EOF'
#!/bin/sh
case "$1" in
  ro.product.device) echo "${FAKE_DEVICE:-a50}" ;;
  ro.product.model)  echo "${FAKE_MODEL:-SM-A505F}" ;;
esac
EOF
chmod +x "$T/bin/getprop"
export PATH="$T/bin:$PATH"

# payload: a real boot image built by our own tool around the real stage0
python3 "$here/tools/bootimg.py" pack --conf "$here/device/a50/device.conf" \
    --kernel "$here/stage0/build/stage0.bin" -o "$T/uefi.img" >/dev/null 2>&1 || { echo "pack failed"; exit 1; }
"$here/scripts/mkflashzip.sh" --image "$T/uefi.img" --out "$T/flash.zip" --target boot >/dev/null || { echo "zip failed"; exit 1; }

fresh_part() { head -c 8388608 /dev/urandom > "$T/by/boot"; cp "$T/by/boot" "$T/stock.orig"; rm -rf "$T/sd"/*; }
run() { # extra env assignments via "$@"
    env A50_WORK="$T/work" A50_BYNAME="$T/by" A50_BACKUP_DIRS="$T/sd" "$@" \
        "$SH" "$here/packaging/zip/META-INF/com/google/android/update-binary" 3 1 "$T/flash.zip" >"$T/log" 2>&1
}
isize=$(stat -c %s "$T/uefi.img")

# 1. happy path
fresh_part
run FAKE_DEVICE=a50; rc=$?
[ $rc -eq 0 ] && ok "happy path exits 0" || { fail "happy path rc=$rc"; cat "$T/log"; }
cmp -n "$isize" "$T/uefi.img" "$T/by/boot" >/dev/null && ok "partition starts with image" || fail "image not written"
cmp -s -i "$isize" "$T/by/boot" "$T/stock.orig" 2>/dev/null; # tail untouched check below
cmp -s <(tail -c +$((isize + 1)) "$T/by/boot") <(tail -c +$((isize + 1)) "$T/stock.orig") \
    && ok "bytes after image untouched" || fail "tail modified"
bk=$(ls "$T/sd/A50-UEFI"/stock-boot-*.img 2>/dev/null | head -n1)
[ -n "$bk" ] && cmp -s "$bk" "$T/stock.orig" && ok "backup identical to stock" || fail "backup missing/different"

# 2. wrong device -> abort, partition untouched
fresh_part
run FAKE_DEVICE=beyond1 FAKE_MODEL=SM-G973F; rc=$?
[ $rc -eq 1 ] && cmp -s "$T/by/boot" "$T/stock.orig" && ok "wrong device refused, untouched" || fail "wrong device rc=$rc"

# 3. codename a50dd accepted (user-reported codename)
fresh_part
run FAKE_DEVICE=a50dd FAKE_MODEL=XX; rc=$?
[ $rc -eq 0 ] && ok "codename a50dd accepted" || fail "a50dd rc=$rc"

# 4. no backup location -> abort, partition untouched
fresh_part
env A50_WORK="$T/work" A50_BYNAME="$T/by" A50_BACKUP_DIRS="$T/does-not-exist" \
    "$SH" "$here/packaging/zip/META-INF/com/google/android/update-binary" 3 1 "$T/flash.zip" >"$T/log" 2>&1; rc=$?
[ $rc -eq 1 ] && cmp -s "$T/by/boot" "$T/stock.orig" && ok "no backup -> refused, untouched" || fail "no-backup rc=$rc"

# 5. partition smaller than image -> abort
head -c $((isize - 1)) /dev/urandom > "$T/by/boot"; cp "$T/by/boot" "$T/stock.orig"
run; rc=$?
[ $rc -eq 1 ] && cmp -s "$T/by/boot" "$T/stock.orig" && ok "oversize image refused" || fail "oversize rc=$rc"

# 6. missing partition -> abort
fresh_part; rm "$T/by/boot"
run; rc=$?
[ $rc -eq 1 ] && ok "missing partition refused" || fail "missing part rc=$rc"

# 7. corrupted zip payload -> checksum abort
fresh_part
mkdir "$T/z" && (cd "$T/z" && unzip -q ../flash.zip && printf 'X' | dd of=boot.img bs=1 seek=3000 conv=notrunc 2>/dev/null && rm ../flash.zip && zip -X -q -r ../flash.zip .)
run; rc=$?
[ $rc -eq 1 ] && cmp -s "$T/by/boot" "$T/stock.orig" && ok "tampered image refused" || fail "tampered rc=$rc"

# 8. write failure (read-only partition file) -> exit 2, no crash
"$here/scripts/mkflashzip.sh" --image "$T/uefi.img" --out "$T/flash.zip" --target boot >/dev/null
fresh_part; chmod 444 "$T/by/boot"
if [ "$(id -u)" = 0 ]; then echo "skip  write-failure test (running as root ignores 0444)"; else
    run; rc=$?; [ $rc -eq 2 ] && ok "write failure -> rc 2" || fail "write failure rc=$rc"; fi

# 8b/8c. dd stub: first write to the partition fails / silently corrupts -> rollback
cat > "$T/bin/dd" <<'EOF2'
#!/bin/sh
case "$*" in
  *of=*/by/boot*)
    n=$(cat "$DDCOUNT" 2>/dev/null || echo 0); n=$((n + 1)); echo "$n" > "$DDCOUNT"
    if [ "$n" = 1 ] && [ "$DDMODE" = fail ]; then exit 1; fi
    /bin/dd "$@"; rc=$?
    if [ "$n" = 1 ] && [ "$DDMODE" = corrupt ]; then
        printf 'Z' | /bin/dd of="$DDPART" bs=1 seek=100 conv=notrunc 2>/dev/null
    fi
    exit $rc ;;
  *) exec /bin/dd "$@" ;;
esac
EOF2
chmod +x "$T/bin/dd"
for mode in fail corrupt; do
    fresh_part; rm -f "$T/ddcount"
    run DDMODE=$mode DDCOUNT="$T/ddcount" DDPART="$T/by/boot"; rc=$?
    [ $rc -eq 2 ] && cmp -s "$T/by/boot" "$T/stock.orig" \
        && ok "dd $mode -> rc 2 and stock restored" || fail "dd $mode rc=$rc"
done
rm -f "$T/bin/dd"

# 9. refuses non-whitelisted target at zip build time
"$here/scripts/mkflashzip.sh" --image "$T/uefi.img" --out "$T/x.zip" --target efs >/dev/null 2>&1 \
    && fail "efs target accepted" || ok "efs target rejected by mkflashzip"

echo "failures: $fails"
exit $((fails > 0))
