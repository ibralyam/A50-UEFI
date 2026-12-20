#!/bin/sh
# Status screen on the phone display: feeds a50-fb every few seconds. Runs in the initramfs root (needs /dev/fb0).
# Backlight: try every backlight device, full brightness is not forced (use 50%).
for b in /sys/class/backlight/*; do
  [ -d "$b" ] || continue
  m=$(cat "$b/max_brightness" 2>/dev/null) || continue
  echo $((m / 2)) > "$b/brightness" 2>/dev/null
done
ip4() { # busybox-only, no iproute2 needed
  /bin/busybox ifconfig wlan0 2>/dev/null | sed -n 's/.*inet addr:\([0-9.]*\).*/\1/p'
}
while :; do
  printf '\f'
  echo "A50 LINUX  4.14.194"
  echo "--------------------------"
  echo "host : $(cat /proc/sys/kernel/hostname)"
  ip=$(ip4); echo "wifi : ${ip:-no IP yet}"
  echo "up   : $(cut -d. -f1 /proc/uptime) s"
  echo "load : $(cut -d' ' -f1-3 /proc/loadavg)"
  echo "mem  : $(sed -n 's/^MemAvailable: *\([0-9]*\) kB/\1/p' /proc/meminfo) kB free"
  for p in /sys/class/power_supply/battery; do
    [ -d "$p" ] && echo "batt : $(cat $p/capacity 2>/dev/null)% $(cat $p/status 2>/dev/null)"
  done
  echo
  echo "ssh root@${ip:-<ip>}"
  sleep 5
done
