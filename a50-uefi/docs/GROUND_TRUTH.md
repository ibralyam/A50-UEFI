# What I need from your SM-A505F

Fastest path: boot **TWRP**, connect USB, run

```bash
tools/collect_a50_info.sh            # add --no-images to skip pulling boot/recovery/vbmeta/dtbo
```

It writes a folder `a50-ground-truth-<timestamp>/`. It is read-only, redacts serial/IMEI-like strings
(best-effort, skim before sending) and never touches efs/modem/persist. **Send me:**

| # | File | Why I need it |
|---|---|---|
| 1 | `text/bootimg-info-boot.txt` and `-recovery.txt` | real header v?, page size, base/kernel/ramdisk/tags addresses, Samsung trailer, cmdline → lets `repack --template` reproduce a header s-boot accepts. (You do **not** need to send the images themselves.) |
| 2 | `text/iomem.txt`, `text/memblock-memory.txt`, `text/memblock-reserved.txt` | usable RAM vs firmware/TZ carve-outs → `CHAIN_LOAD_ADDR`, UEFI memory map |
| 3 | `img/live.dtb` (or `device-tree.tar`) | GIC, timer, UART, UFS, DECON/DSIM, **reserved-memory (splash/FB)**, PSCI nodes — the single most valuable file |
| 4 | `fb/fbdev.txt`, `fb/dmesg-display-grep.txt`, `text/of-chosen.txt` | FB size/stride/bpp + where the splash buffer lives |
| 5 | `text/dmesg-boot-grep.txt` (+ `dmesg.txt` if you're fine sharing) | `arch_timer` frequency, GIC/PSCI/SMCCC, reserved memory lines |
| 6 | `text/by-name.txt`, `text/partitions.txt` | confirm `boot`/`recovery` names, sizes, UFS vs eMMC |
| 7 | `text/cmdline.txt`, `text/getprop.txt`, `text/version.txt` | `ro.product.device` (is it `a50` or `a50dd`?), `ro.bootloader`, lock/warranty state (`ro.boot.flash.locked`, `ro.boot.warranty_bit`, `ro.boot.vbmeta.*`), kernel version |
| 8 | `text/tty-drivers.txt`, `text/sysfs-uart.txt`, `text/interrupts.txt` | UART candidates |
| 9 | `img/config.gz` | kernel config (if exposed) |

Also tell me (can't be collected automatically):

1. **Bootloader state**: is OEM unlock done? what does Download mode show (`KG STATE`, `RMM STATE`, `OEM LOCK`)?
2. **Which TWRP** (version/source) and whether `adb` works inside it.
3. **Android version / firmware build** currently on the phone (`ro.build.display.id`).
4. Do you have a **known-good full stock firmware** (AP/BL/CP/CSC) downloaded for Odin? Please get it *before* we flash anything.
5. Is **UART access** realistic (are you willing to open the phone / do you own a Samsung 301k/jig-style adapter)? If not, on-screen debug only.
6. The local reference files you mentioned (kernel source tree, device tree sources, a50 TWRP tree, aboot/s-boot dumps) — names and where they came from.

If `collect_a50_info.sh` fails on something, send the error text and run these by hand in `adb shell`:

```sh
cat /proc/iomem; cat /proc/cmdline; ls -l /dev/block/by-name
cat /sys/firmware/fdt > /tmp/live.dtb     # then: adb pull /tmp/live.dtb
dd if=/dev/block/by-name/boot of=/tmp/boot.img   # then adb pull; run tools/bootimg.py info boot.img
dmesg | grep -i -E 'fb|decon|splash|reserved|arch_timer|psci|gic'
```

---

## Round 2 (after your 2026-12-08 log)

Already received and used: identity, header decode, vbmeta flags, iomem/memblock, live DT, display, timer/GIC/PSCI, UART node.

Still needed:

| # | Item | Why |
|---|---|---|
| 1 | Photo of the **Download-mode screen** (Vol Up + Vol Down while plugging USB, then Vol Up to continue): `KG STATE`, `RMM STATE`, `OEM LOCK`, `WARRANTY VOID` | the only place those values are shown |
| 2 | **Re-run the (updated) collector zip** and send the new `.txt` + `a50-kernel-config.gz` | new section "DEBUG CHANNELS": is `/dev/mem` present, pstore/last_kmsg, kernel config. Decides whether stage0 can leave a report in RAM that TWRP reads back |
| 3 | The **Samsung open-source kernel for SM-A505F** (opensource.samsung.com) or your local copy: at least the DECON/DSIM driver directory (find it with `grep -r "psr_mode" drivers/video`) and `arch/arm64/configs/*a50*` | the panel is command mode; I will not guess display registers |
| 4 | What **ROM/boot image** is in `boot` right now (custom kernel, selinux permissive) and whether you want to keep it | the flasher backs it up first, but this is your daily boot |
| 5 | Do you have full **stock firmware (AP/BL/CP/CSC)** on a PC? yes/no | required before flashing the probe |
| 6 | UART: willing to open the phone / have a jig? | otherwise on-screen + RAM-report only |
