#!/bin/sh
# Feed pending kernel firmware requests (sysfs fallback) from /mnt/vendor/firmware.
# Needed: drivers (abox, tfa98xx) ask for firmware at ~1.6s, before /vendor exists; they wait 60s on the user helper.
i=0
while [ $i -lt 600 ]; do
  for d in /sys/class/firmware/*; do
    [ -e "$d/loading" ] || continue
    n=${d##*/}; n=$(echo "$n" | sed 's/!/\//g')
    f=/mnt/vendor/firmware/$n
    if [ -f "$f" ]; then
      echo 1 > "$d/loading"; cat "$f" > "$d/data"; echo 0 > "$d/loading"
      echo "$(cut -d' ' -f1 /proc/uptime) fed $n" >> /tmp/fwfeed.log
    fi
  done
  sleep 1; i=$((i+1))
done
