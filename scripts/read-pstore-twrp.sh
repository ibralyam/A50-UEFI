#!/bin/sh
# Run inside TWRP (adb shell) after a panic/reboot. Saves what survived in RAM. Read-only.
mkdir -p /sdcard/A50-UEFI/pstore; d=/sdcard/A50-UEFI/pstore/$(date +%s 2>/dev/null || echo x)
mkdir -p $d; mount -t pstore pstore /sys/fs/pstore 2>/dev/null
cp /sys/fs/pstore/* $d/ 2>/dev/null; cp /proc/last_kmsg $d/last_kmsg 2>/dev/null
ls -l $d; cat /proc/cmdline | sed 's/androidboot\.[a-z_]*=[^ ]*//g'
