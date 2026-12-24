# a50-uefi: UEFI → Linux on Samsung Galaxy A50 (SM-A505F, Exynos 9610)

A work-in-progress port: Samsung s-boot → our stage0 → EDK2 (UEFI) → menu → downstream Linux 4.14.194 → own init → Ubuntu 24.04 arm64 on userdata, with Wi-Fi + SSH.
Windows ARM64 was dropped (Samsung uH hypervisor owns EL2). Android is only used as a tester/rescue.

**Honesty rule:** every claim in `docs/` is tagged `[VERIFIED]` (seen on the phone), `[LOG]` (from a captured log), `[GUESS]`, or `UNKNOWN`. See `docs/HONESTY.md`.

## Status in one table (0–100%, honest)

| Area | State |
|---|---|
| stage0 chainloader (s-boot → EDK2) | VERIFIED on device |
| EDK2 reaches BDS, GOP console, button input, menu | VERIFIED |
| Boot Linux 4.14.194 (Samsung "Mint Beta 1413" kernel) from the UEFI menu | VERIFIED (v54+) |
| Own static init, USB CDC-ACM serial shell (COM port), file transfer | VERIFIED |
| Ubuntu 24.04.5 rootfs.img on userdata (persistent) | VERIFIED |
| Wi-Fi (SLSI mx140, needs `/vendor` bind in the chroot), DHCP, SSH key login | VERIFIED (v68) |
| `wifi.txt` import, avahi, hotspot/sync scripts | written, not tested |
| Display from Linux (ION BUFFER window, DECON format 3, 1080x2340) | VERIFIED |
| Touch (sec_touchscreen), on-screen keyboard, terminal UI, launcher layer | VERIFIED |
| Speaker audio (firmware feed, PCM0 to SIFS0 to UAIF2 TFA9872, abox kernel patch) | VERIFIED |
| s2idle suspend | VERIFIED |
| Deep suspend | HANGS |
| Sensors (sensorhub), camera, modem, Bluetooth | NOT WORKING |
| UFS access from UEFI (DMA) | NOT WORKING (parked; Linux sees UFS fine) |
| USB networking (RNDIS Code 10, NCM host→device dropped) | NOT WORKING (serial/Wi-Fi used instead) |
| Self-built kernel | CI workflow defined (kernel/), not run |
| Mainline kernel, GPU (Mali-G72), Waydroid | see docs/ROADMAP.md and docs/KERNEL-CONFIG.md |
| CI (GitHub Actions) | reported green (run 50639150083) by another session; not independently checked |

## Boot chain

```
s-boot ─► boot.img "kernel" field = [stage0 | EDK2 FD | pad | "A50LINUX" 4 KiB hdr | arm64 Image]
stage0 ─► restores DECON trigger state, copies EDK2 FD to 0x90000000, jumps
EDK2   ─► BDS menu (A50LinuxBoot.efi): copies Image to 0x80080000, initrd 0x89000000, DTB (s-boot's, 0x8a000000), ExitBootServices, jump with x0=DTB
Linux  ─► own /init (payload/initramfs/init.c) → USB gadget serial → mount userdata → chroot Ubuntu → Wi-Fi/ssh
```
Details: `docs/ARCHITECTURE.md`.

## Build (laptop or any Linux; needs clang, lld, python3, zip; EDK2 build needs the edk2 checkout)

```bash
# 0. test suite (no phone, no blobs needed except stage0/test/sample.dtb which is NOT tracked)
bash scripts/build.sh test
# 1. userland → initramfs  (alpine minirootfs tarball is NOT in the repo; download Alpine 3.25.0 aarch64)
python3 -I scripts/mkcpio.py alpine-minirootfs-3.25.0-aarch64.tar.gz payload/initramfs/init payload/initramfs/a50-net.sh out.cpio.gz \
  a50-shell.sh=payload/initramfs/a50-shell.sh a50-wifi.sh=payload/initramfs/a50-wifi.sh \
  a50-wifi-add.sh=payload/initramfs/a50-wifi-add.sh a50-wifi-import.sh=payload/initramfs/a50-wifi-import.sh \
  a50-status.sh=payload/initramfs/a50-status.sh [a50-fb=<built a50-fb>]
#    init:  clang -target aarch64-linux-gnu -nostdlib -static -ffreestanding -fno-stack-protector -O2 -fuse-ld=lld -Wl,-e,_start payload/initramfs/init.c -o payload/initramfs/init
# 2. EDK2 payload (dist/a50-uefi-payload.bin):  A50_UFS_PROBE=FALSE bash scripts/build-edk2.sh   (edk2 tag edk2-stable202511)
# 3. flashable zip (your own boot header + kernel, from YOUR phone's boot backup; none are in this repo)
A50_CMDLINE="androidboot.selinux=permissive loop.max_part=7 panic=5" \
LINUX_IMAGE=/path/Image LINUX_RAMDISK=out.cpio.gz CHAIN_LOAD_ADDR=0x90000000 \
UEFI_FD=dist/a50-uefi-payload.bin DECON_TRIGGER=1 HEADER_FROM=bk/hdr4k.bin bash scripts/build.sh package
#    → dist/a50-stage0-boot-devicehdr-TRIGGER.zip
```
`scripts/build-kernel.sh [fetch|config|build|package|all]` automates the kernel rebuild + swap (needs `KERNEL_REPO`, Proton clang 13.0.0; never run yet).

## Flash / recovery (READ BEFORE FLASHING)
1. `adb push <zip> /sdcard/` (NOT MTP) → TWRP → Install. The flasher backs up the current boot to `/sdcard/A50-UEFI/` first and verifies by SHA-256.
2. **Never delete the AxionOS boot backup in `/sdcard/A50-UEFI/`.**
3. Stuck? Hold Power + Vol Down → TWRP → restore the AxionOS boot backup → back to Android.
4. Never write `/dev/sd*` directly. `docs/RECOVERY.md` has the Odin fallback.
5. After a panic/reboot, in TWRP: `sh scripts/read-pstore-twrp.sh` (copies `/sys/fs/pstore` + `/proc/last_kmsg` to `/sdcard/A50-UEFI/pstore/`).

## Layout
| Path | What |
|---|---|
| `stage0/` | freestanding AArch64 chainloader/probe (clang+lld) |
| `platform/A50Pkg/`, `scripts/build-edk2.sh` | EDK2 platform (SoC lib, GOP, buttons, menu app) |
| `payload/initramfs/` | `init.c` (static no-libc init), Wi-Fi/net/status scripts, `a50-fb.c` fb text tool |
| `tools/` | `bootimg.py` (pack/chain), `mkpayload.py`, `fdtdump.py`, `a50-fbinfo.c` (read-only fb ioctls), collectors |
| `scripts/` | build, flash-zip, serial `term.ps1`/`send-file.ps1`, `collect-linux-dump.sh`, `test-fb.sh`, `build-kernel.sh`, `read-pstore-twrp.sh`, Wi-Fi sync/hotspot PowerShell |
| `packaging/` | TWRP flash zip + collector zip templates |
| `tests/` | unit tests (bootimg, mkcpio, flasher, wifi-add, collector) |
| `docs/` | ARCHITECTURE, HISTORY, DISPLAY, KERNEL-REBUILD, KNOWN-ISSUES, STATUS, HONESTY, PLAN, RECOVERY, GROUND_TRUTH, PHASE0 |

## What is deliberately NOT in this repo
Samsung boot images, kernels, ramdisks, DTBs, Ubuntu/Alpine tarballs, built zips, the EDK2 checkout, any Wi-Fi SSID/password, serials/IMEI/MAC. Provide your own from your own device.

## License
MIT (see `LICENSE`). Third-party: EDK2 (BSD-2-Clause-Patent), font in `third_party/font/`. Samsung kernel sources are GPL-2.0 and live elsewhere.

## Docs
HISTORY, STATUS, ROADMAP, KERNEL-CONFIG, KERNEL-REBUILD, AUDIO, DISPLAY, ARCHITECTURE, RECOVERY, KNOWN-ISSUES, TEST-GUIDE in `docs/`.
