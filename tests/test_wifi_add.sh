#!/usr/bin/env bash
# Unit test for payload/initramfs/a50-wifi-add.sh with a fake wpa_passphrase and a temp config (no device needed).
set -euo pipefail
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
cat > "$t/wpa_passphrase" <<'EOF'
#!/bin/sh
printf 'network={\n\tssid="%s"\n\t#psk="%s"\n\tpsk=0123abcd\n}\n' "$1" "$2"
EOF
chmod +x "$t/wpa_passphrase"
export PATH="$t:$PATH" A50_WPA_CONF="$t/conf"
add() { bash "$root/payload/initramfs/a50-wifi-add.sh" "$@"; }
add "Open Net" >/dev/null
add "Home Net" "secret123" 10 >/dev/null
if add "Home Net" "short" >/dev/null 2>&1; then echo "FAIL: short password accepted"; exit 1; fi
[ "$(grep -c '^network=' "$A50_WPA_CONF")" = 2 ] || { echo "FAIL: expected 2 networks"; exit 1; }
grep -q 'priority=10' "$A50_WPA_CONF" || { echo "FAIL: priority missing"; exit 1; }
add "Home Net" "newpass999" >/dev/null          # replace, not duplicate
[ "$(grep -c 'ssid="Home Net"' "$A50_WPA_CONF")" = 1 ] || { echo "FAIL: duplicate block"; exit 1; }
grep -q 'ssid="Open Net"' "$A50_WPA_CONF" && grep -q 'key_mgmt=NONE' "$A50_WPA_CONF" || { echo "FAIL: open net lost"; exit 1; }
grep -q '#psk' "$A50_WPA_CONF" && { echo "FAIL: plaintext password stored"; exit 1; }
add -d "Open Net" >/dev/null                      # delete
grep -q 'ssid="Open Net"' "$A50_WPA_CONF" && { echo "FAIL: delete did not remove"; exit 1; }
grep -q 'ssid="Home Net"' "$A50_WPA_CONF" || { echo "FAIL: delete removed too much"; exit 1; }
# a50-wifi-import: CRLF file, comment, open net, bad password skipped, priority
printf '# c\r\nCafe Wifi|\r\nHotspot|secret123|10\r\nBad|x|\r\n\r\n' > "$t/wifi.txt"

out=$(A50_WIFI_ADD="$root/payload/initramfs/a50-wifi-add.sh" bash "$root/payload/initramfs/a50-wifi-import.sh" "$t/wifi.txt")
echo "$out" | grep -q '2 network(s) loaded, 1 skipped' || { echo "FAIL: import summary: $out"; exit 1; }
grep -q 'ssid="Hotspot"' "$A50_WPA_CONF" && grep -q 'ssid="Cafe Wifi"' "$A50_WPA_CONF" && ! grep -q 'ssid="Bad"' "$A50_WPA_CONF" || { echo "FAIL: import content"; exit 1; }
bash "$root/payload/initramfs/a50-wifi-import.sh" "$t/none.txt" >/dev/null || { echo "FAIL: missing file must be ok"; exit 1; }
echo "a50-wifi-add: OK"
