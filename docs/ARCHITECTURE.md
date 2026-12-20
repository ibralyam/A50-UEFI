# Architecture

Tags: [V]=verified on device, [L]=from log, [G]=guess.

## Hardware [V/L]
SM-A505F, Exynos 9610, 6 GB RAM, UFS at 0x13520000, GICv2 (0x12301000 dist), arch timer 26 MHz, PSCI v0.1 (DT).
CPU: cpuinfo shows cpu0-3 = Cortex-A53 (0xd03), cpu4-7 = A73 (0xd09); the DT labels them the other way round [unresolved].
RAM map (iomem): 80000000-baafffff, c0000000-dfffffff, e1900000-ffffffff, 880000000-97fffffff.
Panel: EA8076 AMOLED, 1080x2340, DSI command mode, lcdtype 904003. Samsung uH hypervisor owns EL2 (so no KVM, no EL2 OS).

## Boot flow [V]
1. s-boot reads boot.img (Android header v0-style, 4 KiB header kept from the device via `HEADER_FROM`). Its "kernel" blob is ours:
   `[stage0 | EDK2 FD | pad | A50LINUX header (4 KiB) | arm64 Image]`.
2. **stage0** (`stage0/src`): minimal AArch64 code. Restores DECON `HW_SW_TRIG_CONTROL` to 0x3010 (s-boot's value) before jumping; v51-v53 failed because HW_TRIG_EN set by an earlier stage0 made the kernel's sysmmu fault (read page fault at 0xca52c200) [L from last_kmsg]. Copies the EDK2 FD to 0x90000000, jumps.
3. **EDK2** (`platform/A50Pkg`): DXE to BDS, GIC/timer/variable store, GOP on s-boot's scan-out buffer 0xCA000000 (1080x2340, stride 4320), buttons via ALIVE pinctrl 0x11850000+0x44 (Vol+ bit5, Vol- bit6, Power bit7, active low), landscape UI. Menu app `A50LinuxBoot.efi` ("Boot Linux", manual).
4. Loader copies Image to 0x80080000 (text_offset 0x80000), initrd 0x89000000, passes s-boot's DTB at 0x8a000000 in x0, ExitBootServices, jumps. Cmdline comes from the boot.img header: `androidboot.selinux=permissive loop.max_part=7 panic=5` (panic=0 until v72).
5. **Kernel**: Samsung downstream 4.14.194 "Mint Beta 1413" (AxionOS boot; clang Proton 13.0.0). Embedded config byte-identical to TWRP's kernel.
6. **/init** (`payload/initramfs/init.c`, static, no libc): mounts proc/sys/devtmpfs/configfs, builds USB configfs gadget (CDC-ACM; VID 1D6B), waits for the UDC (appears seconds after boot), starts `/bin/sh` on `/dev/ttyGS0`; mounts userdata (sda32) at /mnt/d, loops `/data/a50/rootfs.img` (Ubuntu 24.04.5), chroots. Flags on userdata: `/a50/no-chroot` (stay in Alpine), `/a50/no-screen` (no fb status screen), `/a50/wifi.txt` (SSID|PASS|PRIO list).
7. **Userland**: Wi-Fi (`a50-wifi.sh`): the SLSI mx140 firmware loads from `/vendor/etc/wifi` only if `/vendor` (ro bind of sda26) exists inside the root of the process opening wlan0; wpa_supplicant + busybox udhcpc; sshd (ed25519); apt needs sandbox user root because Android `PARANOID_NETWORK` allows sockets only for gid 3003 (inet).

## Debug channels [V/L]
USB serial (COM, 115200) is the main one. `/proc/last_kmsg` read in TWRP after a crash (bit-decay garbling). pstore/ramoops: `pstore: Registered ramoops`, console [pstore-1] enabled; region 0xf9d10000, 2 MiB (DT node `log_pstore`, debug-snapshot driver): console/ftrace/pmsg/record 512 KiB each, dump_oops=1.

## Memory/IOVA facts [L]
fb0 = `148b0000.decon_f`, 1080x4680 virtual, 32 bpp BGRA, line_length 4320, smem_start 0x10000000 (an IOVA in the DPU IOMMU domain, not physical), smem_len 0x1347f00. Kernel allocates its own 20,217,856 B fb; s-boot's fb at 0xCA000000 is not reused.
