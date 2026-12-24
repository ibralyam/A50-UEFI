#!/bin/sh
# a50-ctl: small helper (runs in Ubuntu chroot). Usage: a50-ctl bright [0-365|up|down] | batt | sensors | beep | suspend [sec] | cpu
BL=/sys/class/backlight/panel
case "$1" in
 bright)
  cur=$(cat $BL/brightness); max=$(cat $BL/max_brightness)
  case "$2" in
   up) v=$((cur+40)); [ $v -gt $max ] && v=$max; echo $v > $BL/brightness;;
   down) v=$((cur-40)); [ $v -lt 5 ] && v=5; echo $v > $BL/brightness;;
   "") ;;
   *) echo "$2" > $BL/brightness;;
  esac
  echo "brightness $(cat $BL/brightness) / $(cat $BL/max_brightness)";;
 batt)
  B=/sys/class/power_supply/battery
  echo "capacity $(cat $B/capacity)%  status $(cat $B/status)  temp $(cat $B/temp)  v $(cat $B/voltage_now)";;
 sensors)
  for d in /sys/class/sensors/*; do
    echo "-- $d"
    for f in name vendor raw_data lux; do [ -r "$d/$f" ] && echo "$f: $(cat $d/$f 2>/dev/null | head -c 120)"; done
  done;;
 beep)
  timeout 4 speaker-test -D hw:0,0 -c 2 -t sine -f ${2:-440} -l 1 >/dev/null 2>&1; echo done;;
 cpu)
  for c in /sys/devices/system/cpu/cpu[0-7]; do echo "$(basename $c) $(cat $c/cpufreq/scaling_cur_freq) kHz"; done
  for t in /sys/class/thermal/thermal_zone*; do echo "$(cat $t/type) $(cat $t/temp)"; done;;
 suspend)
  # EXPERIMENT: s2idle only, timer wake. Serial/Wi-Fi may drop. Needs rtc.
  S=${2:-20}
  [ -e /sys/class/rtc/rtc0 ] || { echo "no /sys/class/rtc/rtc0: refusing"; exit 1; }
  command -v rtcwake >/dev/null || { echo "no rtcwake"; exit 1; }
  echo "s2idle for $S s ..."; sync
  rtcwake -m freeze -s "$S"; echo "back"; dmesg | tail -15 | cut -c1-150;;
 *) echo "bright [0-365|up|down] | batt | sensors | beep [hz] | cpu | suspend [sec]";;
esac
