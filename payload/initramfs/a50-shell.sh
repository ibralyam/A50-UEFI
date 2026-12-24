#!/bin/sh
# Started by init on the USB serial tty. Mounts the persistent rootfs (userdata/a50/rootfs.img) and enters it.
# Falls back to the plain Alpine shell on any problem. To force Alpine: create userdata/a50/no-chroot.
PATH=/usr/sbin:/usr/bin:/sbin:/bin; export PATH
fallback() { echo "[a50] Alpine shell ($1)"; exec /bin/sh; }
mkdir -p /mnt/d /newroot
if ! mountpoint -q /newroot; then
  i=0; while [ ! -b /dev/sda32 ] && [ $i -lt 40 ]; do sleep 1; i=$((i+1)); done
  [ -b /dev/sda32 ] || fallback "no /dev/sda32"
  mountpoint -q /mnt/d || mount -t ext4 -o rw,noatime /dev/sda32 /mnt/d || fallback "cannot mount userdata"
  [ ! -e /mnt/d/a50/no-chroot ] || fallback "no-chroot flag"
  [ -f /mnt/d/a50/rootfs.img ] || fallback "no rootfs.img yet"
  mount -o loop /mnt/d/a50/rootfs.img /newroot || fallback "loop mount failed"
fi
mountpoint -q /newroot/proc || mount -t proc proc /newroot/proc
mountpoint -q /newroot/sys || mount -t sysfs sysfs /newroot/sys
mountpoint -q /newroot/dev || mount --bind /dev /newroot/dev
mkdir -p /newroot/dev/pts; mountpoint -q /newroot/dev/pts || mount -t devpts devpts /newroot/dev/pts 2>/dev/null
echo "nameserver 1.1.1.1" > /newroot/etc/resolv.conf 2>/dev/null
# Phone screen status (needs /dev/fb0 in the initramfs root)
if [ -x /a50-fb ] && [ -e /dev/fb0 ] && [ ! -e /mnt/d/a50/no-screen ]; then
  /bin/sh /a50-status.sh 2>/dev/null | /a50-fb >/dev/null 2>&1 &
fi
# Touch terminal (a50-ui): always installed into the chroot; autostarts only if userdata/a50/ui exists
if [ -x /a50-ui ] && [ -d /newroot/usr/local/bin ]; then
  cp /a50-ui /newroot/usr/local/bin/a50-ui 2>/dev/null && chmod 755 /newroot/usr/local/bin/a50-ui
  if [ -e /mnt/d/a50/ui ] && [ -e /dev/fb0 ]; then
    ( sleep 25; exec chroot /newroot /usr/bin/env -i HOME=/root TERM=vt100 PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin /usr/local/bin/a50-ui >/newroot/tmp/a50-ui.log 2>&1 ) &
  fi
fi
# Wi-Fi: vendor firmware must exist inside the chroot (the driver stat()s /vendor from the opener's root)
mkdir -p /mnt/vendor /newroot/vendor
mountpoint -q /mnt/vendor || mount -o ro /dev/sda26 /mnt/vendor 2>/dev/null
mountpoint -q /newroot/vendor || mount --bind /mnt/vendor /newroot/vendor 2>/dev/null
[ -x /a50-fwfeed.sh ] && [ -d /mnt/vendor/firmware ] && /bin/sh /a50-fwfeed.sh >/dev/null 2>&1 &
# helpers + audio routing in the chroot
for f in a50-ctl a50-audio-setup; do [ -f /$f.sh ] && [ -d /newroot/usr/local/bin ] && cp /$f.sh /newroot/usr/local/bin/$f && chmod 755 /newroot/usr/local/bin/$f; done
[ -x /newroot/usr/local/bin/a50-audio-setup ] && ( chroot /newroot /usr/bin/env -i PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin /bin/sh /usr/local/bin/a50-audio-setup ) >/dev/null 2>&1 &
if [ -x /newroot/bin/bash ]; then
  chroot /newroot /usr/bin/env -i PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin /bin/bash /proc/1/root/a50-wifi.sh >/newroot/tmp/a50-wifi.log 2>&1 &
fi
[ -x /newroot/bin/bash ] || fallback "no bash in rootfs"
echo "[a50] entering Ubuntu (rootfs.img). Alpine fallback: touch /mnt/d/a50/no-chroot and reboot"
exec chroot /newroot /usr/bin/env -i HOME=/root TERM=vt100 PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin /bin/bash -l
