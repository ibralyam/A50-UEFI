# Status (2026-12-12) — what is verified on the physical SM-A505F

Everything below was observed on the phone (photos/videos), not only compile-tested.

## Verified
- stage0 chainloads EDK2 at 0x90000000; EDK2 reaches BDS (DXE, GIC 0x12301000/0x12302000, timer, variable store, capsule arch protocol).
- Display: s-boot's scan-out buffer 0xCA000000, 1080x2340, stride 4320. GOP draws into it; the panel refreshes (DECON HW-trigger unmask in stage0).
- Console: BDS leaves ConOut without a graphics child; setting NV|BS|RT `ConOut`/`ErrOut` to the GOP path and reconnecting makes GraphicsConsole bind.
- Buttons: ALIVE pinctrl 0x11850000 word +0x44, idle 0xE2, active low. Vol+ bit5, Vol- bit6, Power bit7. UiApp and Shell are fully usable.
- Landscape UI: virtual 1170x540 GOP (rotated 90 degrees, 2x), shadow buffer, A50_GOP_FLIP selects direction.

## UFS (Exynos UFSHCI 2.1 at 0x13520000) — partly verified
- s-boot leaves the controller enabled (CAP 0x1303FF0F, VER 0x210, link FAST). Its last command was START STOP UNIT power condition 3 (device power-down).
- Our START STOP UNIT (Active) to W-LUN 0xD0 succeeds. NOP OUT never completes in any variant (unexplained).
- FMP/SMU SMC calls 0xC2001810 and 0xC2001850 return 0; SMU window already open (0, 0xFFFFFFFF, 0xFF, 0xF1).
- Data commands: with 16-byte PRDT entries the HC dies with a bus error; with 128-byte entries (descriptor type 3) the command completes with a good response UPIU
  but IS.SBFES is set and the data buffer stays zero. Coherency bits (sysreg-fsys+0x1010 bits 9:8) made no difference.
- Open: why the data DMA write fails. v45 tries several buffer/PRDT layouts in one boot.

## Not done
Reading partitions, booting Linux from UEFI (needs UFS or an initramfs inside boot.img), Windows ARM64, proper (non-timer) console wiring,
PMU reset verification, cold-reset path.

## Update 2026-12-13: Linux/Android boots from UEFI (v54) - VERIFIED ON DEVICE
- Menu "Boot Linux (kernel from boot.img)" loads the 4.14.194 kernel + ramdisk from the boot.img, hands over the s-boot DTB and boots AxionOS to the lock screen (adb works).
- v51-v53 failure root cause (from /proc/last_kmsg read in TWRP): exynos-sysmmu 14820000 READ PAGE FAULT at 0xca52c200 -> panic. Our stage0 had set DECON HW_TRIG_EN; s-boot leaves HW_SW_TRIG_CONTROL=0x3010. v54 restores that before the jump.
- Log retrieval that works: after a failed boot, restart into TWRP, `adb shell cat /proc/last_kmsg > /sdcard/Download/klog.txt` (text has bit-decay garbling).
- Open: UFS data DMA inside UEFI (parked), default boot entry/timeout, Windows ARM64 (doubtful: Samsung EL2/uH).

## Update 2026-12-13 (late): own userspace shell over USB - VERIFIED ON DEVICE (v62)
- Chain: s-boot -> stage0 -> EDK2 -> "Boot Linux" -> kernel 4.14.194 + gzip initramfs (Alpine minirootfs 3.25.0 aarch64, our static /init).
- /init mounts proc/sys/devtmpfs/configfs, builds a CDC-ACM gadget (VID 1D6B PID 0104), waits for the UDC (appears a few seconds after boot), spawns /bin/sh on /dev/ttyGS0.
- Windows: new COM port, 115200; `uname -a` and /proc/partitions answered (full UFS visible to the kernel: sda14 boot, sda25 system, sda32 userdata).
- Notes: s-boot adds skip_initramfs but this kernel ignores it; the kernel has no fbcon (screen stays frozen); CONFIG_PANIC_TIMEOUT=5 (cmdline panic=0 used for debugging).

## Update 2026-12-14: Ubuntu 24.04 arm64 userland running - VERIFIED ON DEVICE
- File transfer PC->phone over the USB-serial gadget (scripts/send-file.ps1, 30 MB in 9 s, sha256 verified), scripts/pivot.sh unpacks into tmpfs and chroots, scripts/term.ps1 is the interactive terminal.
- Result: Ubuntu 24.04.5 on the 4.14.194 kernel (RAM only, nothing written to flash).
- RNDIS in the same gadget enumerates but Windows reports Code 10 (CM_PROB_FAILED_START), also with RNDIS as first function (v63c). Not solved; serial is the working channel.
- Open: network for apt, persistent rootfs, display output, mainline kernel.

## Update 2026-12-16: Wi-Fi + internet from the phone itself - VERIFIED ON DEVICE
- WLBT (Samsung SLSI mx140) firmware loads from /vendor/etc/wifi when /vendor (ro bind of sda26) exists INSIDE the root of the process opening wlan0 (our chroot); wlan0 up, scan works (2.4+5 GHz).
- wpa_supplicant + deps installed from debs sent over serial; connected to an open SSID, DHCP via busybox udhcpc (Alpine busybox run through the musl loader from inside the chroot), ping 1.1.1.1 OK.
- v66 starts Wi-Fi automatically at boot when /etc/a50-wpa.conf exists in the Ubuntu image.
- USB networking (RNDIS Code 10; NCM host->device drops) is still unsolved; not needed now.

## Update 2026-12-16 (evening): v68 all-in-one - VERIFIED ON DEVICE
- Boot chain: UEFI menu -> Boot Linux -> kernel 4.14.194 -> own init -> chroot into Ubuntu 24.04 on userdata/a50/rootfs.img.
- At boot: Wi-Fi (SLSI mx140, /vendor bind inside the chroot) from /etc/a50-wpa.conf, DHCP, sshd, apt sandbox=root (Android only lets group inet open sockets), one-time install of iproute2/iputils-ping/curl/nano/less.
- Manage networks with: a50-wifi-add "SSID" "PASSWORD" [priority].
- SSH from the laptop with an ed25519 key works (no password).
- Still open: kernel framebuffer / display, USB network (RNDIS Code 10, NCM host->device drops), UFS DMA in UEFI, mainline kernel, GitHub Actions CI never run.

## Update 2026-12-20: see README status table
- v69 crashed (FBIOBLANK pointer bug); v71 `a50-fb` fixes it; display root cause analysed in docs/DISPLAY.md (fix untested).
- v72 (wifi.txt + avahi) built, flash result UNKNOWN. v73 = v72 userland + cmdline `panic=5`, same AxionOS kernel; NOT flashed yet.
- Kernel rebuild: docs/KERNEL-REBUILD.md; scripts/build-kernel.sh (never run).
