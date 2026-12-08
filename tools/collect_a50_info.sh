#!/usr/bin/env bash
# Collect ground-truth data from a Galaxy A50 over adb.  RUN IT IN TWRP (adb is root there).
#   tools/collect_a50_info.sh [-o outdir] [--no-images]
# Read-only: it never writes to the phone except mounting debugfs (RAM only).
# It does NOT dump efs/modem/persist/nvitem or anything with IMEI/calibration.
# Serial numbers / IMEI-looking strings are redacted from text output.
set -uo pipefail

out="a50-ground-truth-$(date +%Y%m%d-%H%M%S)"; images=1
while [ $# -gt 0 ]; do
    case "$1" in
        -o) out=$2; shift 2 ;;
        --no-images) images=0; shift ;;
        *) echo "usage: $0 [-o outdir] [--no-images]" >&2; exit 2 ;;
    esac
done
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
command -v adb >/dev/null || { echo "adb not found"; exit 1; }
adb get-state >/dev/null 2>&1 || { echo "no device: boot into TWRP, connect USB, 'adb devices' must list it"; exit 1; }
uid=$(adb shell id 2>/dev/null | tr -d '\r')
case "$uid" in
    *uid=0*) SU="" ;;
    *) if adb shell "su -c id" 2>/dev/null | grep -q uid=0; then SU="su -c"; else
           echo "need root: use TWRP (recommended) or a rooted Android"; exit 1; fi ;;
esac
mkdir -p "$out"/{text,fb,img}

redact() { sed -E \
    -e 's/(androidboot\.(serialno|em\.did|imei[a-z0-9_]*)=)[^ ]+/\1<redacted>/g' \
    -e 's/(\[(ro\.(serialno|boot\.serialno)|ril\.[a-z_.0-9]*(imei|serial)[a-z_.0-9]*|persist\.[a-z_.]*(imei|serial)[a-z_.0-9]*)\]: \[)[^]]*/\1<redacted>/Ig' \
    -e 's/\b[0-9]{15}\b/<15-digit-redacted>/g'; }
sh_() { adb shell "$SU $1" 2>/dev/null | tr -d '\r'; }
txt() { # name  command
    sh_ "$2" | redact > "$out/text/$1.txt"; printf '  %-28s %s bytes\n' "$1" "$(wc -c < "$out/text/$1.txt")"; }

echo "== text data =="
txt getprop            "getprop"
txt cmdline            "cat /proc/cmdline"
txt version            "cat /proc/version"
txt iomem              "cat /proc/iomem"
txt meminfo            "cat /proc/meminfo"
txt cpuinfo            "cat /proc/cpuinfo"
txt partitions         "cat /proc/partitions"
txt mounts             "cat /proc/mounts"
txt by-name            "ls -l /dev/block/by-name /dev/block/bootdevice/by-name /dev/block/platform/*/by-name"
txt dmesg              "dmesg"
txt tty-drivers        "cat /proc/tty/drivers"
txt interrupts         "cat /proc/interrupts"
txt clocksource        "cat /sys/devices/system/clocksource/clocksource0/current_clocksource"
txt sysfs-uart         "ls -l /sys/class/tty /sys/bus/platform/drivers | grep -i -E 'uart|serial|samsung'"
txt reserved-memory-dt "ls -R /proc/device-tree/reserved-memory"
txt of-chosen          "for f in /proc/device-tree/chosen/*; do echo \"== \$f\"; cat \$f | tr -c '[:print:]\\n' '.'; echo; done"
# debugfs memblock = the kernel's own view of RAM + reserved ranges (if the kernel keeps it)
sh_ "mount -t debugfs none /sys/kernel/debug" >/dev/null 2>&1
txt memblock-memory    "cat /sys/kernel/debug/memblock/memory"
txt memblock-reserved  "cat /sys/kernel/debug/memblock/reserved"

echo "== display =="
sh_ 'for d in /sys/class/graphics/fb*; do echo "== $d"; for a in name virtual_size stride bits_per_pixel modes mode; do printf "%s: " $a; cat $d/$a 2>/dev/null; echo; done; done' | redact > "$out/fb/fbdev.txt"
sh_ 'ls -l /dev/graphics /dev/dri 2>&1' > "$out/fb/dev-nodes.txt"
sh_ 'for d in /sys/class/drm/card*; do echo "== $d"; cat $d/modes 2>/dev/null; done' > "$out/fb/drm-modes.txt"
grep -i -E 'fb|framebuffer|decon|splash|panel|lcd|dsim|logo|cont_splash|reserved' "$out/text/dmesg.txt" > "$out/fb/dmesg-display-grep.txt" 2>/dev/null
grep -i -E 'arch_timer|cntfrq|psci|gic|smccc|Reserved memory|memblock|cma' "$out/text/dmesg.txt" > "$out/text/dmesg-boot-grep.txt" 2>/dev/null
echo "  fb/ written"

echo "== firmware blobs =="
adb exec-out "$SU cat /sys/firmware/fdt" > "$out/img/live.dtb" 2>/dev/null
[ -s "$out/img/live.dtb" ] || { adb exec-out "$SU tar -cf - -C /proc/device-tree ." > "$out/img/device-tree.tar" 2>/dev/null; rm -f "$out/img/live.dtb"; }
adb exec-out "$SU cat /proc/config.gz" > "$out/img/config.gz" 2>/dev/null
ls -l "$out/img"

if [ "$images" = 1 ]; then
    echo "== partition images (boot, recovery, vbmeta, dtbo; small, needed to read the header) =="
    for p in boot recovery vbmeta dtbo; do
        dev=$(sh_ "ls /dev/block/by-name/$p /dev/block/bootdevice/by-name/$p /dev/block/platform/*/by-name/$p 2>/dev/null | head -n1" | head -n1)
        [ -n "$dev" ] || { echo "  $p: not found"; continue; }
        adb exec-out "$SU dd if=$dev bs=4096 2>/dev/null" > "$out/img/$p.img"
        printf '  %-9s %s -> %s bytes\n' "$p" "$dev" "$(wc -c < "$out/img/$p.img")"
    done
    for p in boot recovery; do
        [ -s "$out/img/$p.img" ] && python3 "$here/bootimg.py" info "$out/img/$p.img" > "$out/text/bootimg-info-$p.txt" 2>&1
    done
fi

cat > "$out/README.txt" <<EOF
Ground-truth bundle for A50 UEFI bring-up. Created $(date -u +%FT%TZ).
Please send: everything under text/ and fb/ (small, redacted), plus
img/live.dtb (or device-tree.tar) and the two bootimg-info-*.txt files.
You do NOT have to send boot.img / recovery.img themselves; bootimg-info has the header values.
Skim the files first -- redaction is best-effort.
EOF
echo; echo "done -> $out/   (review, then send text/ fb/ img/live.dtb text/bootimg-info-*.txt)"
du -sh "$out"/* 2>/dev/null
