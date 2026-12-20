#!/bin/sh
# Run inside the A50 serial shell: unpack /tmp/rootfs.tgz into RAM and chroot into it. Nothing is written to flash.
set -e
SRC=${1:-/tmp/rootfs.tgz}
echo "MemTotal/MemFree (kB):"; grep -E 'MemTotal|MemAvailable' /proc/meminfo
mkdir -p /newroot
mountpoint -q /newroot || mount -t tmpfs -o size=2500m tmpfs /newroot
echo "extracting $SRC ..."
tar -xzf "$SRC" -C /newroot
rm -f "$SRC"
mkdir -p /newroot/proc /newroot/sys /newroot/dev /newroot/dev/pts /newroot/tmp /newroot/root
mount -t proc proc /newroot/proc
mount -t sysfs sysfs /newroot/sys
mount --bind /dev /newroot/dev
mount -t devpts devpts /newroot/dev/pts 2>/dev/null || true
echo "nameserver 1.1.1.1" > /newroot/etc/resolv.conf 2>/dev/null || true
echo a50 > /newroot/etc/hostname 2>/dev/null || true
echo "--- rootfs:"; cat /newroot/etc/os-release 2>/dev/null | head -3
echo "--- entering chroot (type exit to come back to the Alpine shell)"
SH=/bin/bash; [ -x /newroot/bin/bash ] || SH=/bin/sh
exec chroot /newroot /usr/bin/env -i HOME=/root TERM=vt100 PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin PS1='a50-ubuntu:\w# ' $SH -i
