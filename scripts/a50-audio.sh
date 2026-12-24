#!/bin/sh
# Speaker test v2. Plays on PCM0 (RDMA0), NOT RDMA7 (RDMA7 oopses in abox_hw_params_fixup_helper).
# Usage: sh a50-audio.sh [pcm_device_number, default 0]
DEV=${1:-0}
c() { amixer -c0 cset name="$1" "$2" >/dev/null 2>&1 && echo "ok   $1=$2" || echo "FAIL $1=$2"; }
echo "== firmware =="; cat /proc/1/root/tmp/fwfeed.log 2>&1 | tail -3
dmesg | grep -E 'Calliope|tfa98xx_container_loaded' | tail -3
echo "== init (from mixer_paths.xml) =="
c "ABOX Sampling Rate Mixer Min" 48000
for u in UAIF0 UAIF2; do c "ABOX $u width" 16; c "ABOX $u channel" 2; c "ABOX $u rate" 48000; done
for n in 0 1 2 3 4 5 6 7; do c "ABOX SPUS ASRC$n" On; done
for n in 0 1 2 3 4 5; do c "ABOX SPUS OUT$n" SIFS0; done
c "ABOX SPUS OUT6" SIFS2
c "ABOX Audio Mode" NORMAL
echo "== media-speaker route =="
c "ABOX SPUS OUT7" SIFS1
c "ABOX SIFS1" "SPUS OUT7"
c "ABOX UAIF0 SPK" SIFS0
c "ABOX UAIF2 SPK" SIFS1
c "ABOX ERAP info DSM On" 1
c "ABOX NSRC2" UAIF4
c "ABOX SIFM2" WDMA
c "ABOX NSRC3" UAIF2
c "ABOX SIFM3" WDMA
sync
echo "== play 3s on hw:0,$DEV =="
timeout 6 speaker-test -D hw:0,$DEV -c 2 -t sine -f 440 -l 1 2>&1 | tail -6
echo "== dmesg =="
dmesg | tail -12 | cut -c1-160
echo "== done =="
