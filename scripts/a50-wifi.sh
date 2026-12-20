#!/bin/bash
# Runs INSIDE the Ubuntu chroot, started in the background by a50-shell.sh at every boot.
# Wi-Fi (networks from /etc/a50-wpa.conf, manage them with: a50-wifi-add "SSID" "PASSWORD"), DHCP, sshd, apt fix, first-boot tools.
L=/proc/1/root/lib/ld-musl-aarch64.so.1; B=/proc/1/root/bin/busybox
bb() { $L $B "$@"; }
# --- base setup (runs even without Wi-Fi) ---
mkdir -p /etc/apt/apt.conf.d /usr/local/sbin /var/run/wpa_supplicant /tmp /var/lib
# Android kernel only lets group "inet" create sockets; apt's sandbox user _apt cannot -> run the sandbox as root
[ -f /etc/apt/apt.conf.d/99a50 ] || echo 'APT::Sandbox::User "root";' > /etc/apt/apt.conf.d/99a50
bb ifconfig lo 127.0.0.1 netmask 255.0.0.0 up
hostname a50; echo a50 > /etc/hostname
[ -s /etc/hosts ] || printf '127.0.0.1 localhost a50\n::1 localhost\n' > /etc/hosts
cp /proc/1/root/a50-wifi-add.sh /usr/local/sbin/a50-wifi-add; chmod +x /usr/local/sbin/a50-wifi-add
cp /proc/1/root/a50-wifi-import.sh /usr/local/sbin/a50-wifi-import; chmod +x /usr/local/sbin/a50-wifi-import
[ -f /etc/a50-wpa.conf ] || printf 'ctrl_interface=/var/run/wpa_supplicant\ncountry=ID\n' > /etc/a50-wpa.conf
# --- networks from userdata/a50/wifi.txt (editable from TWRP too: /data/a50/wifi.txt), loaded before wpa_supplicant starts ---
W=/proc/1/root/mnt/d/a50/wifi.txt
if [ -d /proc/1/root/mnt/d/a50 ] && [ ! -e "$W" ]; then
  printf '%s\n' '# One network per line:  SSID|PASSWORD|PRIORITY' '# password empty = open network; priority optional (higher wins); lines starting with # are ignored.' \
    '# Example:  MyHotspot|secret123|10' '# The phone reads this file at every boot. The passwords here are plain text.' > "$W"
fi
/usr/local/sbin/a50-wifi-import "$W" > /tmp/a50-wifi-import.log 2>&1
# --- ssh server (key-only when /root/.ssh/authorized_keys has a key) ---
if [ -x /usr/sbin/sshd ]; then
  mkdir -p /run/sshd /etc/ssh/sshd_config.d
  if [ -s /root/.ssh/authorized_keys ]; then printf 'PasswordAuthentication no\nPermitRootLogin prohibit-password\n' > /etc/ssh/sshd_config.d/99-a50.conf
  else rm -f /etc/ssh/sshd_config.d/99-a50.conf; fi
  if ! { [ -s /run/sshd.pid ] && kill -0 "$(cat /run/sshd.pid)" 2>/dev/null; }; then /usr/sbin/sshd; fi
fi
# --- Wi-Fi ---
command -v wpa_supplicant >/dev/null || { echo "wpasupplicant not installed"; exit 0; }
if ! wpa_cli -i wlan0 status >/dev/null 2>&1; then
  rm -f /var/run/wpa_supplicant/wlan0
  bb ip link set wlan0 up || { sleep 3; bb ip link set wlan0 up; }
  wpa_supplicant -B -i wlan0 -D nl80211 -c /etc/a50-wpa.conf -f /tmp/wpa.log
fi
cat > /tmp/udhcpc.script <<'EOF'
#!/bin/bash
L=/proc/1/root/lib/ld-musl-aarch64.so.1; B=/proc/1/root/bin/busybox
bb() { $L $B "$@"; }
case "$1" in
  bound|renew)
    bb ifconfig wlan0 "$ip" netmask "${subnet:-255.255.255.0}" up
    for r in $router; do bb route add default gw "$r" dev wlan0 2>/dev/null; break; done
    : > /etc/resolv.conf
    for d in $dns; do echo "nameserver $d" >> /etc/resolv.conf; done
    [ -s /etc/resolv.conf ] || echo "nameserver 1.1.1.1" > /etc/resolv.conf
    ;;
esac
EOF
chmod +x /tmp/udhcpc.script
# watchdog: connect -> DHCP -> (once) install handy tools
while true; do
  if wpa_cli -i wlan0 status 2>/dev/null | grep -q 'wpa_state=COMPLETED'; then
    if ! bb ifconfig wlan0 | grep -q 'inet addr'; then
      { [ -s /tmp/udhcpc.pid ] && kill -0 "$(cat /tmp/udhcpc.pid)" 2>/dev/null; } && kill "$(cat /tmp/udhcpc.pid)" 2>/dev/null
      bb udhcpc -i wlan0 -s /tmp/udhcpc.script -b -t 10 -T 2 -p /tmp/udhcpc.pid
    fi
    if [ ! -f /var/lib/a50-firstboot.done ] && bb ping -c 1 -W 3 1.1.1.1 >/dev/null 2>&1; then
      export DEBIAN_FRONTEND=noninteractive
      { apt-get update && apt-get install -y iproute2 iputils-ping curl nano less; } > /tmp/a50-firstboot.log 2>&1 && touch /var/lib/a50-firstboot.done
    fi
    # mDNS: lets you ssh root@a50.local. Installed once (max 3 tries), started on every boot
    if [ ! -x /usr/sbin/avahi-daemon ] && [ "$(cat /var/lib/a50-avahi.try 2>/dev/null || echo 0)" -lt 3 ] && [ -f /var/lib/a50-firstboot.done ] \
       && bb ping -c 1 -W 3 1.1.1.1 >/dev/null 2>&1; then
      echo $(( $(cat /var/lib/a50-avahi.try 2>/dev/null || echo 0) + 1 )) > /var/lib/a50-avahi.try
      printf '#!/bin/sh\nexit 101\n' > /usr/sbin/policy-rc.d; chmod +x /usr/sbin/policy-rc.d   # no service auto-start inside the chroot
      DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends avahi-daemon > /tmp/a50-avahi-install.log 2>&1
    fi
    if [ -x /usr/sbin/avahi-daemon ] && ! pidof avahi-daemon >/dev/null 2>&1; then
      mkdir -p /etc/avahi /run/avahi-daemon
      [ -f /etc/avahi/a50.done ] || {
        [ -f /etc/avahi/avahi-daemon.conf ] && sed -i -e 's/^#\?enable-dbus=.*/enable-dbus=no/' -e 's/^#\?allow-interfaces=.*/allow-interfaces=wlan0/' -e 's/^#\?use-ipv6=.*/use-ipv6=no/' /etc/avahi/avahi-daemon.conf
        touch /etc/avahi/a50.done; }
      # root + no chroot: the Android kernel only allows group inet to open sockets
      avahi-daemon --no-drop-root --no-chroot -D >> /tmp/a50-avahi.log 2>&1
    fi
  fi
  sleep 10
done
