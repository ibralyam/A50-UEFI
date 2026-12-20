#!/bin/sh
# Read-only dump from the RUNNING Linux on the A50 (our UEFI-booted Ubuntu). Run from the laptop:
#   ssh root@a50.local 'sh -s' < collect-linux-dump.sh > a50-linux-dump.txt
# Redacts MAC addresses and serial-like values.
S() { echo; echo "######## $* ########"; }
{
S uname; uname -a; cat /proc/cmdline | sed -E 's/androidboot\.[A-Za-z_.0-9]+=[^ ]*/androidboot.<redacted>/g'
S cpuinfo; cat /proc/cpuinfo; nproc
S cpufreq; for c in /sys/devices/system/cpu/cpu[0-7]; do echo "$c $(cat $c/online 2>&1) $(cat $c/cpufreq/scaling_cur_freq 2>&1) $(cat $c/cpufreq/scaling_governor 2>&1)"; done
S meminfo; head -5 /proc/meminfo; S iomem; cat /proc/iomem; S interrupts; cat /proc/interrupts
S partitions; cat /proc/partitions; S lsblk; lsblk 2>&1 || true; S mounts; cat /proc/mounts
S modules; cat /proc/modules; echo "(empty = everything built in)"
S config; zcat /proc/config.gz 2>&1 | head -c 400000
S devicetree; ls /sys/firmware/devicetree/base 2>&1 | head -50; ls -l /sys/firmware/fdt 2>&1
S efi; ls /sys/firmware/efi 2>&1; echo "efibootmgr: $(command -v efibootmgr || echo not installed)"
S graphics; cat /proc/fb; for f in /sys/class/graphics/fb0/*; do [ -f $f ] && echo "$f: $(cat $f 2>&1 | head -2)"; done
S input; cat /proc/bus/input/devices
S thermal; for z in /sys/class/thermal/thermal_zone*; do echo "$z $(cat $z/type) $(cat $z/temp 2>&1)"; done
S power_supply; for p in /sys/class/power_supply/*; do echo "== $p"; cat $p/uevent 2>&1; done
S net; ip -br link 2>&1; ip -br addr 2>&1
S wifi; dmesg | grep -iE "wlbt|mx140|scsc|wlan" | head -60
S dmesg_full; dmesg
} 2>&1 | sed -E -e 's/([0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}/XX:XX:XX:XX:XX:XX/g' -e 's/(serial|imei)[^ ]*[ =:]+[^ ]{6,}/\1 <redacted>/Ig'
