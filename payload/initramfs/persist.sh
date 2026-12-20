#!/bin/sh
# ONE-TIME setup, run from the Alpine shell (type "exit" in the Ubuntu chroot first).
# Creates /data/a50/rootfs.img (12 GiB sparse ext4) on userdata and copies the running Ubuntu rootfs into it.
# Only the new folder a50/ is created; existing Android files are not touched.
set -e
[ -d /newroot/usr ] || { echo "no Ubuntu rootfs in /newroot - run pivot.sh first"; exit 1; }
[ -x /newroot/sbin/mke2fs ] || [ -x /newroot/usr/sbin/mke2fs ] || { echo "mke2fs missing in Ubuntu rootfs"; exit 1; }
mkdir -p /mnt/d /mnt/img
umount /mnt/d 2>/dev/null || true
mount -t ext4 -o rw,noatime /dev/sda32 /mnt/d
mkdir -p /mnt/d/a50
IMG=/mnt/d/a50/rootfs.img
[ ! -e "$IMG" ] || { echo "$IMG already exists, refusing to overwrite"; exit 1; }
dd if=/dev/zero of="$IMG" bs=1M count=0 seek=12288
mkdir -p /newroot/mnt/d
mount --bind /mnt/d /newroot/mnt/d
chroot /newroot mke2fs -q -t ext4 -F -L a50root /mnt/d/a50/rootfs.img
umount /newroot/mnt/d
for m in dev/pts dev proc sys; do umount /newroot/$m 2>/dev/null || true; done
mount -o loop "$IMG" /mnt/img
echo "copying rootfs ..."
tar -C /newroot -cf - . | tar -C /mnt/img -xpf -
sync
df -h /mnt/img
umount /mnt/img
sync
umount /mnt/d
sync
echo "DONE: persistent rootfs ready at userdata/a50/rootfs.img"
