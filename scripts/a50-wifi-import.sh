#!/bin/bash
# a50-wifi-import [FILE]: add every network listed in FILE (default: userdata/a50/wifi.txt) to /etc/a50-wpa.conf.
# One network per line:  SSID|PASSWORD|PRIORITY     (password empty = open network, priority optional, '#' = comment)
# Re-running is harmless: a network with the same SSID is replaced, not duplicated. SSIDs containing '|' are not supported.
F=${1:-/proc/1/root/mnt/d/a50/wifi.txt}
ADD=${A50_WIFI_ADD:-a50-wifi-add}
[ -f "$F" ] || exit 0
ok=0; bad=0
while IFS='|' read -r ssid psk prio || [ -n "$ssid" ]; do
  ssid=${ssid%$'\r'}; psk=${psk%$'\r'}; prio=${prio%$'\r'}
  case "$ssid" in ''|'#'*) continue ;; esac
  if "$ADD" "$ssid" "$psk" "$prio" >/dev/null 2>&1; then ok=$((ok+1)); else bad=$((bad+1)); echo "wifi.txt: skipped \"$ssid\" (bad password length? needs 8..63)"; fi
done < "$F"
echo "wifi.txt: $ok network(s) loaded, $bad skipped"
exit 0
