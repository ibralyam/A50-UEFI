#!/bin/sh
# Runs in the Ubuntu chroot at boot: wait for abox firmware, apply speaker routing (PCM0 -> SIFS0 -> UAIF2 amp).
LOG=/tmp/a50-audio.log
exec >$LOG 2>&1
command -v amixer >/dev/null || { echo "no amixer (apt-get install -y alsa-utils)"; exit 0; }
i=0
while [ $i -lt 150 ]; do
  dmesg | grep -q 'Calliope is ready to sing' && break
  sleep 2; i=$((i+1))
done
dmesg | grep -q 'Calliope is ready to sing' || { echo "abox not ready"; exit 0; }
c() { amixer -c0 cset name="$1" "$2" >/dev/null 2>&1 && echo "ok $1=$2" || echo "FAIL $1=$2"; }
c "ABOX Sampling Rate Mixer Min" 48000
for u in UAIF0 UAIF2; do c "ABOX $u width" 16; c "ABOX $u channel" 2; c "ABOX $u rate" 48000; done
for n in 0 1 2 3 4 5 6 7; do c "ABOX SPUS ASRC$n" On; done
for n in 0 1 2 3 4 5; do c "ABOX SPUS OUT$n" SIFS0; done
c "ABOX SPUS OUT6" SIFS2
c "ABOX UAIF0 SPK" RESERVED
c "ABOX UAIF2 SPK" SIFS0
c "ABOX ERAP info DSM On" 0
echo "audio routed"
