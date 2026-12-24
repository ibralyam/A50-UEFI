# History

Each entry: date, version, result. Tags: VERIFIED (device), LOG (captured log), UNKNOWN.

## 0. Scaffolding
- Repo scaffold: stage0 probe, bootimg.py, TWRP flash zip, CI, docs. Target SM-A505F (a50dd), Exynos 9610. Test device runs AxionOS (Android 16) with KernelSU and TWRP.
- Kernel headers supplied (sec_debug.h, exynos-pmu*.h); DECON registers mapped.

## 1. stage0 (s-boot to our code)
- stage0 v1-v4: colour bars + hex table on the panel after unmasking the DECON HW trigger. VERIFIED.
- stage0 v4 countdown then reboot to recovery lands in TWRP. VERIFIED.

## 2. EDK2 bring-up (2026-12-10..12)
- First light: PrePi and DXE core run, debug text on the panel.
- EmuVariableFvb hang: NV storage PCD sizes were 0 (alloc size 0). Fixed by setting PCDs (v13).
- ResetSystem ASSERT, no PSCI conduit: replaced with a PMU-based ResetSystemLib (v14).
- DxeMain ASSERT, missing Capsule Arch Protocol: added CapsuleRuntimeDxe (v15).
- BDS reached (v15). A50GopDxe added: fixed 1080x2340 GOP at 0xCA000000 (v16).
- Console never drew: ConOut was a ConSplitter with no GraphicsConsole child; SetVariable ConOut needed NV attributes (0x7); GOP reconnect at tick 4. Console and Shell prompt draw (v23). VERIFIED.
- Keys: ALIVE pinctrl word +0x44, idle 0xE2, Vol+ 0xC2, Vol- 0xA2, Power 0x62, active low bits 5/6/7. Vol+ Up, Vol- Down, Power Enter, Esc = Vol+ and Vol- (v26). UiApp menu works. VERIFIED.
- Landscape virtual GOP 1170x540, rotated, 2x scaled, shadow buffer, A50_GOP_FLIP=1 (v44, v45). VERIFIED.

## 3. UFS from UEFI (v28-v47, parked)
- HCI 0x13520000 already enabled by s-boot (VER 0x210), link FAST, device powered down by s-boot (START STOP UNIT cond 3); our SSU Active works.
- First data command: System Bus Fatal Error. Tried: PRDT length in bytes, 128 B PRDT entries, skipping NOP OUT, FMP/SMU SMC calls (0xC2001810, 0xC2001850), SMU window regs (already open), sysreg-fsys+0x1010 coherency bits 9:8 (0x11, set 0x311).
- 128 B PRDT: command completes, no bus error, data buffer stays zero, IS=0x20001. s-boot leftover PRDT area all zero.
- Result: data DMA unsolved. Parked. Linux sees UFS normally.

## 4. Linux from UEFI (v48-v62)
- v48: kernel found, copy to 0x80080000, ASSERT in ArmCacheMaintenanceLib (whole cache clean unsupported).
- v49: own set/way clean+invalidate; loader reaches the jump; screen frozen.
- v50: progress bands prove the loader jumps.
- v51: log viewer (debug-snapshot RAM 0xF9010000); kernel runs 1.5 s then panics.
- Root cause: exynos-sysmmu 14820000 READ PAGE FAULT at 0xca52c200; stage0 had left DECON HW_TRIG_EN set. v54 clears HW_TRIG_EN (0x148b0070) before the jump. AxionOS boots from the UEFI menu. VERIFIED (2026-12-13).
- v56/v57: own raw-syscall init; no evidence of run; panic=5 reboots to TWRP.
- v60: s-boot DTB bootargs contain skip_initramfs, root=/dev/sda25, console=ram; boot.img cmdline not visible in /proc/cmdline. Ramdisk padded to 1504768 B, loader blanks skip_initramfs. Own PID 1 runs for minutes. VERIFIED (LOG, grep A50INIT in last_kmsg).
- v61: init waits for UDC; USB CDC-ACM serial appears as COM27 (VID 1D6B PID 0104). VERIFIED.
- v62: Alpine 3.25.0 aarch64 minirootfs as initramfs; shell on /dev/ttyGS0. /proc/partitions shows full UFS (sda ~119 GiB, sda14 boot, sda25 system, sda32 userdata). VERIFIED.

## 5. Userland (2026-12-14..16)
- Ubuntu Base 24.04.5 arm64 sent over serial (send-file.ps1, 29.9 MB, sha256 verified), chroot from initramfs. VERIFIED.
- RNDIS gadget: Windows Code 10. NCM: host to device path drops. Abandoned; serial and Wi-Fi used.
- Wi-Fi (SLSI mx140): firmware via /vendor bind inside chroot; wpa_supplicant debs over serial; DHCP via busybox udhcpc. VERIFIED (2026-12-16).
- apt: sandbox user set to root (Android kernel allows sockets only for group inet). openssh-server installed; key login from laptop works. v68 all-in-one: hostname, lo, Wi-Fi watchdog, sshd, first-boot tools. VERIFIED.
- Persistent rootfs.img on userdata.

## 6. Display from Linux (2026-12-17..23)
- v69 crash: FBIOBLANK pointer bug. DPU driver source analysis in DISPLAY.md.
- Findings: decon_set_par is #if 0; FBIOPAN_DISPLAY never enables a window; pan as first action = sysmmu fault panic; unblank, wait ~5 s, then window config works.
- Solid colour via S3CFB_WIN_CONFIG COLOR window (a50-color). VERIFIED (2026-12-22).
- ION buffer: only the new ABI works (ION_IOC_NEW_ALLOC 0xC0184900, heap mask 1). BUFFER window with BGRA format 3 shows text and bars (a50-win, a50-fb2). VERIFIED (2026-12-22).
- Boot-time status screen (host, Wi-Fi IP, uptime, load, memory, battery). VERIFIED (2026-12-23).

## 7. Touch UI (2026-12-23..24)
- sec_touchscreen = /dev/input/event4. a50-ui: no-libc pty terminal, VT100-subset emulator, on-screen keyboard. VERIFIED.
- Autostart flag /mnt/d/a50/ui. VERIFIED.
- v82 launcher layer (Menu key): Bri-, Bri+, Beep, Batt, IP, Cpu, Clr, Mem, Ping, Sus, Reb!. VERIFIED (2026-12-24).

## 8. Audio (2026-12-23)
- drivers abox and tfa98xx request firmware at ~1.6 s, before /vendor exists. a50-fwfeed.sh feeds /sys/class/firmware/<name> from /mnt/vendor/firmware at ~43 s. "Calliope is ready to sing".
- Route: PCM0 (RDMA0) to SIFS0 to UAIF2 (TFA9872, i2c 7-0034). Opening RDMA7 directly oopses.
- Oops in abox_hw_params_fixup_helper+0x830 (NULL path entry). Binary patch in Image: offset 18639604, F8510128 to F8530128. VERIFIED (v80).
- Boot-time routing a50-audio-setup, helper a50-ctl. VERIFIED (v81).

## 9. Power, sensors
- s2idle (rtcwake -m freeze) works. VERIFIED.
- Deep suspend (rtcwake -m mem) hangs; phone does not reboot. Cause UNKNOWN.
- Sensorhub CHUB_EXYNOS9610 answers mcu_name; sensor nodes return EINVAL; writing ssp_sensor/enable reboots the phone (contexthub reset, download os fails). Do not write it.
- Camera nodes need proprietary HAL. Modem nodes need RIL. No Bluetooth nodes.

## 10. Kernel config and roadmap (2026-12-24)
- Device config captured (docs/KERNEL-CONFIG.md): USER_NS, OVERLAY_FS, VETH, BRIDGE absent; binder, ashmem present.
- CI kernel rebuild defined (kernel/, .github/workflows/kernel-build.yml). Not run yet.
- ROADMAP.md: downstream rebuild, backport, mainline.
