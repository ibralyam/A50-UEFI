#!/bin/sh
# Escalating, read/draw-only framebuffer test. Needs /tmp/a50-fb and /tmp/a50-fbinfo (chmod +x). Stops being useful if the phone resets:
# the last "STEP" line printed tells which step did it.
sync
echo "STEP 1: draw only (no ioctl)";           printf 'STEP1 draw only\n' | /tmp/a50-fb 2; /tmp/a50-fbinfo | grep px; sleep 3
sync
echo "STEP 2: unblank (value 0)";               printf 'STEP2 unblank\n'  | /tmp/a50-fb 2 u; /tmp/a50-fbinfo | grep px; sleep 3
cat /sys/class/graphics/fb0/state /sys/class/graphics/fb0/blank 2>&1
cat /sys/kernel/debug/decon/event0 2>&1 | tail -n 15
sync
echo "STEP 3: unblank + pan";                   printf 'STEP3 pan\n'      | /tmp/a50-fb 2 u p; sleep 3
cat /sys/kernel/debug/decon/event0 2>&1 | tail -n 15
echo "== done"
