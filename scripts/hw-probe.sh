#!/bin/sh
# hw-probe.sh: READ-ONLY hardware survey of the A50 under our Linux (audio, suspend, camera, sensors, modem, BT, thermal, GPU...).
# Run inside the Ubuntu chroot:   sh /tmp/hw-probe.sh | tee /tmp/hw.txt
# Writes nothing outside /tmp. Redacts MAC addresses, serial/IMEI-like strings and androidboot.* values.
red() { sed -E 's/([0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}/xx:xx:xx:xx:xx:xx/g; s/(serial|imei|meid|androidboot\.[a-z_.]*)[=: ]+[A-Za-z0-9._-]+/\1=<redacted>/Ig'; }
sec() { printf '\n=== %s ===\n' "$1"; }
cat_() { for f in "$@"; do [ -r "$f" ] && { printf '%s: ' "$f"; head -c 300 "$f" | tr '\n' ' '; echo; }; done; }
ls_() { for p in "$@"; do ls -l $p 2>/dev/null; done; }
{
sec "kernel"; uname -a; head -c 200 /proc/version >/dev/null
sec "audio: ALSA cards / devices"
cat /proc/asound/cards 2>&1 | head -20; ls /dev/snd 2>&1 | head; cat /proc/asound/pcm 2>&1 | head -20
sec "audio: related dmesg"
dmesg 2>/dev/null | grep -i -E 'abox|tfa98|snd|asoc|audio|sound|codec|cs35|madera|aud' | head -40
sec "audio: firmware files the kernel asked for (vendor partition bind)"
ls /vendor/firmware 2>&1 | head -40; ls /vendor/etc 2>&1 | grep -i -E 'tfa|audio|abox|mixer' | head
sec "suspend / power"
cat_ /sys/power/state /sys/power/mem_sleep /sys/power/autosleep /sys/power/wake_lock
cat /sys/kernel/debug/wakeup_sources 2>/dev/null | head -15 || true
ls /sys/class/wakeup 2>/dev/null | head -5
cat_ /sys/devices/system/cpu/online /sys/devices/system/cpu/possible
for c in /sys/devices/system/cpu/cpu[0-9]*; do cat_ $c/cpufreq/scaling_governor $c/cpufreq/scaling_cur_freq $c/cpufreq/cpuinfo_max_freq; done 2>/dev/null | head -30
ls /sys/devices/system/cpu/cpuidle 2>&1 | head -3
sec "thermal"
for z in /sys/class/thermal/thermal_zone*; do [ -r $z/type ] && echo "$(cat $z/type) $(cat $z/temp 2>/dev/null)"; done | head -20
sec "battery / charger"
for p in /sys/class/power_supply/*; do echo "-- $p"; for f in type status capacity voltage_now current_now temp health online present; do [ -r $p/$f ] && echo "$f=$(cat $p/$f 2>/dev/null)"; done; done 2>/dev/null | head -50
sec "display / backlight / leds"
ls /sys/class/backlight 2>&1; for b in /sys/class/backlight/*; do cat_ $b/brightness $b/max_brightness $b/actual_brightness; done 2>/dev/null
ls /sys/class/leds 2>&1 | head -10; ls /sys/class/graphics 2>&1; cat_ /sys/class/graphics/fb0/name /sys/class/graphics/fb0/virtual_size
sec "camera / video"
ls_ /dev/video* /dev/v4l-subdev* /dev/media*; ls /sys/class/video4linux 2>&1 | head; for v in /sys/class/video4linux/*; do cat_ $v/name; done 2>/dev/null | head -20
dmesg 2>/dev/null | grep -i -E 'camera|fimc|exynos-is|is-ischain|imx|s5k|sensor.*probe|flash-led|mfc|jpeg' | head -25
sec "input devices"
for i in /sys/class/input/input*; do echo "$(basename $i): $(cat $i/name 2>/dev/null)"; done | head -30
sec "sensors / iio / sensorhub"
ls /sys/class/sensors 2>&1 | head -20; ls /sys/bus/iio/devices 2>&1 | head; ls /sys/class/sensorhub 2>&1 | head -3
dmesg 2>/dev/null | grep -i -E 'sensorhub|accel|gyro|proximity|light sensor|geomag|hall' | head -15
sec "modem / telephony"
ls_ /dev/umts* /dev/ttyS* /dev/modem* /dev/ttyACM* /dev/dpram* /dev/link_pm* 2>/dev/null | head -20
ls /sys/class/net 2>&1; ls /sys/devices/platform 2>/dev/null | grep -i -E 'shannon|modem|cp|mif|exynos-ss' | head
dmesg 2>/dev/null | grep -i -E 'shannon|modem|mif|cpif|rild|sim' | head -15
sec "bluetooth / wifi / nfc / gps"
ls /sys/class/bluetooth 2>&1; ls /sys/class/rfkill 2>&1; for r in /sys/class/rfkill/*; do echo "$(cat $r/type 2>/dev/null) $(cat $r/name 2>/dev/null) soft=$(cat $r/soft 2>/dev/null) hard=$(cat $r/hard 2>/dev/null)"; done 2>/dev/null
ls_ /dev/nfc* /dev/pn5* /dev/gps* /dev/ttyGS* 2>/dev/null | head
sec "GPU"
ls /sys/devices/platform 2>/dev/null | grep -i -E 'mali|gpu|g3d' ; ls_ /dev/mali* /dev/kbase* /dev/dri/* 2>/dev/null
cat_ /sys/devices/platform/*mali*/utilization /sys/devices/platform/*gpu*/gpu_clock 2>/dev/null
sec "vibrator / misc"
ls /sys/class/timed_output /sys/class/leds/vibrator 2>&1 | head -5; ls /sys/class/sec 2>&1 | head -20
sec "usb"
ls /sys/class/udc 2>&1; cat_ /sys/class/udc/*/state
sec "storage / memory"
grep -E 'MemTotal|MemFree|SwapTotal' /proc/meminfo; df -h / 2>/dev/null | tail -2; ls /sys/block 2>&1 | tr '\n' ' '; echo
sec "loaded modules / config bits"
wc -l < /proc/modules 2>/dev/null; zcat /proc/config.gz 2>/dev/null | grep -E '^CONFIG_(SND|SOUND|USER_NS|OVERLAY_FS|DRM|V4L2|VIDEO_V4L2|MEDIA_SUPPORT|IIO|BT|CFG80211|PM_SLEEP|SUSPEND|CPU_IDLE|ANDROID_BINDER_IPC|NAMESPACES|CGROUPS|SECCOMP|FUSE_FS|TUN|VETH|BRIDGE|IP_NF|NETFILTER)=' | head -40
} 2>&1 | red
echo; echo "=== done ==="
