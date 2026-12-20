#!/bin/sh
# background job after the gadget is bound: give the USB network interface a static address.
# Host side (Windows): 192.168.137.1/24 (same subnet Windows Internet Connection Sharing uses)
for i in $(seq 1 60); do
  for n in ncm0 rndis0 usb0; do [ -d /sys/class/net/$n ] && IF=$n && break 2; done
  sleep 1
done
[ -n "$IF" ] || { echo "A50NET: no usb net interface"; exit 0; }
for n in ncm0 rndis0 usb0; do [ -d /sys/class/net/$n ] && ip link set $n up && ip addr add 192.168.137.2/24 dev $n && echo "A50NET: $n = 192.168.137.2/24" && break; done
