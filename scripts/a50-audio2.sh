#!/bin/sh
# Speaker test v3: PCM0 -> SIFS0 -> UAIF2 (TFA9872 amp), UAIF0 (rt5665 codec) off.
c() { amixer -c0 cset name="$1" "$2" >/dev/null 2>&1 && echo "ok   $1=$2" || echo "FAIL $1=$2"; }
echo "== tfa/amp controls =="
amixer -c0 controls | grep -iE 'tfa|profile|spk|amp|aif|mute' | head -30
echo "== route =="
c "ABOX UAIF0 SPK" RESERVED
c "ABOX UAIF2 SPK" SIFS0
c "ABOX SPUS OUT0" SIFS0
c "ABOX ERAP info DSM On" 0
n=$(dmesg | wc -l)
echo "== play 3s hw:0,0 =="
timeout 6 speaker-test -D hw:0,0 -c 2 -t sine -f 440 -l 1 2>&1 | tail -3
echo "== dmesg during play =="
dmesg | tail -n +$((n+1)) | grep -vE 'sm5713|sec_bat|sec-battery|etspi|NDP|ncm_unwrap|request_cpu_gear|pm qos|pll clock' | cut -c1-170 | head -70
echo "== done =="
