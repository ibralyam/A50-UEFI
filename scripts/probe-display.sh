#!/bin/bash
# Read-only probe of the display stack of the running A50 Linux.  Usage (from the PC):
#   ssh root@<ip> 'bash -s' < probe-display.sh > probe-display.txt
echo "== kernel"; uname -a
echo "== /sys/class/graphics"; ls -l /sys/class/graphics 2>&1
for f in /sys/class/graphics/fb*; do [ -e "$f" ] || continue; echo "-- $f"; for k in name virtual_size bits_per_pixel stride modes mode; do [ -r "$f/$k" ] && echo "$k: $(cat $f/$k 2>/dev/null | head -3 | tr '\n' ' ')"; done; done
echo "== /dev/fb* /dev/dri /dev/graphics"; ls -l /dev/fb* /dev/dri /dev/graphics 2>&1 | head -20
echo "== /proc/fb"; cat /proc/fb 2>&1
echo "== /sys/class/drm"; ls /sys/class/drm 2>&1
echo "== kernel config (display related)"
if [ -r /proc/config.gz ]; then zcat /proc/config.gz | grep -E '^(CONFIG_FB|CONFIG_FRAMEBUFFER|CONFIG_FONT|CONFIG_VT|CONFIG_VGA_CONSOLE|CONFIG_DRM|CONFIG_EXYNOS|CONFIG_DECON|CONFIG_MCD|CONFIG_PANEL|CONFIG_SIMPLEFB|CONFIG_DUMMY_CONSOLE|CONFIG_LOGO|CONFIG_INPUT_EVDEV|CONFIG_HID|CONFIG_USB_HID|CONFIG_TOUCHSCREEN|CONFIG_INPUT_TOUCH)' | head -80; else echo "no /proc/config.gz"; fi
echo "== dmesg (display)"; dmesg | grep -iE 'decon|dsim|dpp|panel|lcd|framebuffer|fbcon|drm|display|ss_dsi|mcd|simplefb|fb0|bootargs' | head -60
echo "== platform devices"; ls /sys/bus/platform/devices | grep -iE 'decon|dsim|dpp|drm|fb|panel|display|dpu|lcd' | head -30
echo "== drivers"; ls /sys/bus/platform/drivers | grep -iE 'decon|dsim|dpp|drm|fb|panel|display|dpu|lcd' | head -30
echo "== input devices"; cat /proc/bus/input/devices 2>&1 | grep -E '^(N:|H:)' | head -30
echo "== chosen / reserved memory"; ls /proc/device-tree/reserved-memory 2>&1 | head -30; ls /proc/device-tree/chosen 2>&1 | head
echo "== iomem (framebuffer region)"; grep -iE 'ca000000|framebuffer|fb|decon|display|reserved' /proc/iomem 2>&1 | head -20
