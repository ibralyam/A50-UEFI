#!/bin/sh
# Run on the phone (serial or ssh) after boot. Read-only except the optional fb test (set FB=1). Output is redacted.
#   ssh root@a50.local 'sh -s' < scripts/post-boot-test.sh > post-boot.txt
r(){ sed -E 's/([0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}/MAC/g; s/androidboot\.[a-z_.]*=[^ ]*//g; s/(serialno|serial)[=: ]*[A-Za-z0-9]+/\1=REDACTED/g'; }
{
echo "== uname"; uname -a
echo "== nproc"; nproc
echo "== config"; zcat /proc/config.gz 2>/dev/null | grep -E 'USER_NS|SYSVIPC|CGROUP_PIDS|CGROUP_DEVICE|OVERLAY_FS|VETH|BRIDGE|PARANOID|PSI|FRAMEBUFFER_CONSOLE|CONFIG_VT=|CONFIG_DRM=|BINDER_DEVICES|PSTORE'
echo "== cmdline"; cat /proc/cmdline
echo "== fb"; ls -l /dev/fb* 2>&1; cat /sys/class/graphics/fb0/modes /sys/class/graphics/fb0/virtual_size 2>&1
echo "== input"; cat /proc/bus/input/devices 2>&1
echo "== decon"; cat /sys/kernel/debug/decon/event0 2>&1 | tail -n 15
echo "== dmesg decon/dsim/pstore"; dmesg | grep -i -E 'decon|dsim|pstore|ramoops|panic' | tail -n 60
if [ "${FB:-0}" = 1 ] && [ -x /tmp/a50-fb ] && [ -x /tmp/a50-fbinfo ]; then echo "== test-fb"; sh /tmp/test-fb.sh 2>&1; fi
echo "== dmesg (tail 300)"; dmesg | tail -n 300
} 2>&1 | r
