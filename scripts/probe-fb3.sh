#!/bin/sh
# read-only display probe #3 (serial-friendly, compact). Needs /tmp/a50-fbinfo (chmod +x).
D=/sys/kernel/debug/decon
echo "== fbinfo"; /tmp/a50-fbinfo
echo "== fb0 attrs"; for f in state blank power pan rotate; do echo "$f: $(cat /sys/class/graphics/fb0/$f 2>&1)"; done
echo "== psr_info"; cat /sys/devices/platform/148b0000.decon_f/psr_info 2>&1
echo "== panel"; echo "actual=$(cat /sys/class/backlight/panel/actual_brightness) bl_power=$(cat /sys/class/backlight/panel/bl_power)"
echo "== decon recovery/lp"; for f in recovery_cnt cmd_lp_ref low_persistence; do echo "$f: $(cat $D/$f 2>&1)"; done
echo "== decon event0 (tail)"; tail -n 25 $D/event0 2>&1
echo "== decon dump0 (head)"; head -n 70 $D/dump0 2>&1
echo "== dmesg decon/dsim/fb"; dmesg | grep -iE "decon|dsim|fb0|framebuffer|panel|ea8076" | tail -n 25
echo "== done"
