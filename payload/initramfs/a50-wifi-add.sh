#!/bin/bash
# a50-wifi-add "SSID" ["PASSWORD" [priority]]   -> add/replace a Wi-Fi network in /etc/a50-wpa.conf and reload (no password = open network)
# a50-wifi-add -d "SSID"                         -> delete that network
CONF=${A50_WPA_CONF:-/etc/a50-wpa.conf}
DEL=0; if [ "$1" = "-d" ]; then DEL=1; shift; fi
SSID="$1"; PSK="$2"; PRIO="$3"
[ -n "$SSID" ] || { echo 'usage: a50-wifi-add "SSID" ["PASSWORD" [priority]]   |   a50-wifi-add -d "SSID"'; exit 1; }
if [ "$DEL" = 0 ] && [ -n "$PSK" ]; then
  n=${#PSK}; { [ "$n" -ge 8 ] && [ "$n" -le 63 ]; } || { echo "password must be 8..63 characters (got $n). Nothing changed."; exit 1; }
fi
[ -f "$CONF" ] || printf 'ctrl_interface=/var/run/wpa_supplicant\ncountry=ID\n' > "$CONF"
grep -q '^ctrl_interface=' "$CONF" || sed -i '1i ctrl_interface=/var/run/wpa_supplicant' "$CONF"
cp "$CONF" "$CONF.bak"
# drop an existing block for the same ssid, keep everything else
awk -v want="ssid=\"$SSID\"" '/^network=\{/{inb=1; buf=$0 ORS; next} inb{buf=buf $0 ORS; if($0 ~ /^\}/){inb=0; if(index(buf,want)==0) printf "%s", buf; buf=""} next} {print}' "$CONF.bak" > "$CONF.new" || { echo "awk failed, nothing changed"; exit 1; }
if [ "$DEL" = 1 ]; then
  : > "$CONF.blk"
elif [ -n "$PSK" ]; then
  wpa_passphrase "$SSID" "$PSK" | grep -v '#psk' > "$CONF.blk" || { echo "wpa_passphrase failed, nothing changed"; rm -f "$CONF.new" "$CONF.blk"; exit 1; }
else
  printf 'network={\n\tssid="%s"\n\tkey_mgmt=NONE\n}\n' "$SSID" > "$CONF.blk"
fi
[ "$DEL" = 0 ] && [ -n "$PRIO" ] && sed -i "s/^}\$/\tpriority=$PRIO\n}/" "$CONF.blk"
cat "$CONF.new" "$CONF.blk" > "$CONF"; rm -f "$CONF.new" "$CONF.blk"
echo "saved. networks now: $(grep -c '^network=' "$CONF")"; grep -E '^\s*ssid=' "$CONF"
command -v wpa_cli >/dev/null && wpa_cli -i wlan0 reconfigure >/dev/null 2>&1 && echo "reloaded; the phone connects in a few seconds"
exit 0
