# Bring-up plan (SM-A505F / Exynos 9610)

Principle: **every phase ends with evidence from the physical phone**, and nothing in the next phase
is built on a number that was guessed. Each phase has an exit test and a rollback.

## Boot flow we are working with

```
BootROM → BL1/BL2 (Samsung) → EL3 monitor + TEE → s-boot (proprietary, Download mode lives here)
   → reads `boot` partition (Android boot.img) → loads "kernel" → jumps (x0 = DTB)
                                                     └─ we replace the kernel with stage0 / UEFI
Recovery key combo → s-boot loads `recovery` partition (TWRP) → our rescue path
```
We cannot replace s-boot. UEFI therefore runs as a **second-stage payload wearing a kernel costume**,
exactly the model used by the Exynos 7570 and 9810 ports. Consequences: the display/UFS/clock state we
inherit is whatever s-boot left; EL3 stays Samsung's.

## Phase 0 — Ground truth + "do we get control?"  (REVISED 2026-12-08)

Round 1 is done (see `docs/HONESTY.md` update). New unknown that dominates Phase 0: the panel is in **DSIM command mode**.

| Step | Deliverable | Exit test |
|---|---|---|
| 0.1 ✅ | Collector zip run in TWRP | log + live.dtb received |
| 0.2 ✅ | `device.conf` filled: FB `0xca000000`, stride 4320, header fields from your partitions | cross-checked: cmdline, fb0 sysfs, iomem, DT |
| 0.3 | Flash `a50-stage0-boot-devicehdr.zip` (boot partition; TWRP stays in recovery) | **one of three outcomes** below |
| 0.4 | Round-2 collector (debug channels: `/dev/mem`, pstore, kernel config) | tells us whether a display-independent report channel exists |
| 0.5 | Obtain the DECON/DSIM driver source (Samsung open-source release for SM-A505F or your local tree) | we can write a frame trigger from documented registers instead of guessing |

**0.3 outcomes and how to read them**

| What you see | Meaning | Next |
|---|---|---|
| Blue screen + colour bars + hex table | stage0 ran, FB address and trigger state are good (s-boot left DECON refreshing) | read the table, go to Phase 1 |
| Phone sits on black/unchanged splash, needs force-reboot | **ambiguous**: stage0 may be running with a command-mode panel not being refreshed, OR s-boot jumped somewhere unexpected | do 0.4/0.5; do **not** conclude failure |
| Samsung warning / bootloop / straight back to Download mode | s-boot rejected or crashed on the image | restore `boot` from backup; inspect what differs from the current custom boot image |

Rollback: TWRP (`recovery` untouched) → Install Image → the backup in `/sdcard/A50-UEFI/stock-boot-*.img` → boot. Odin firmware as last resort.

## Phase 1 — Memory map, early debug, minimal UEFI core

| Step | Deliverable |
|---|---|
| 1.1 | `platform/A50Pkg/Config/a50-memory-map.yaml` completed from `iomem` + memblock + live DT (usable RAM, firmware/TZ carve-outs, FB, our load window) |
| 1.2 | Pick `CHAIN_LOAD_ADDR` (= `PcdFdBaseAddress`) inside verified-free RAM; boot-shim-style handoff (x0=DTB) |
| 1.3 | EDK2 `A50Pkg`: SEC/PEI-less ArmPlatformPkg-style or Mu/edk2-msm-style DXE-only layout, `SimpleFbDxe` (from Lumia950XLPkg lineage) on the verified FB, RamDisk/`MemoryInit` from the map, GICv? (type from DT), generic timer (**set CNTFRQ_EL0 if firmware didn't**) |
| 1.4 | Debug channel: (a) on-screen log console (FB text) — default; (b) UART only if Phase 0 evidence shows a usable one; (c) pstore/ramoops region readable from TWRP after reboot **if** a persistent RAM window is confirmed |
| Exit | `memmap` and `dmem` in UEFI Shell match the Phase 1.1 map; Shell reachable on screen |

## Phase 2 — Shell, chainload, ARM64 Linux

| Step | Deliverable |
|---|---|
| 2.1 | UEFI Shell + simple boot menu (volume keys need a GPIO/PMIC key driver: until then, timeout-based default entry) |
| 2.2 | Chainload an ARM64 Linux `Image`/GRUB EFI from a FAT partition on removable storage or a **dedicated partition you create deliberately** (never `userdata` by accident); pass the **vendor DT** (from `live.dtb`) as `fdt` first — Samsung 4.14 kernel is the only known-good Linux for this SoC; it expects Samsung's EL2 hypervisor (`el2,uh`) to be present |
| 2.3 | Reuse the Mint/postmarketOS 4.14 kernel + A50 DT as the first guest; mainline is a separate long project (Exynos9610 mainline DT work exists for the Tab S6 Lite: useful reference, not a drop-in) |
| Exit | Linux reaches initramfs shell with framebuffer console; `/proc/iomem` agrees with Phase 1 map |

## Phase 3 — Windows ARM64: feasibility, not a promise

Evidence from the Exynos 9810 port says "possible with large per-device effort", at the cost of:

| Blocker | Why it matters on 9610 | Current knowledge |
|---|---|---|
| ACPI tables | Windows needs DSDT/MADT/GTDT/FADT(PSCI)/IORT-ish data authored by hand | none yet; derive from DT + PSCI/GIC findings |
| Timer | `CNTFRQ_EL0` must be programmed (9810 needed shellcode). DT gives 26 MHz | stage0 prints the register |
| SMP | Needs PSCI via ACPI | PSCI is present (smc, v0.1 IDs in DT: cpu_on `0xc4000003`); no SYSTEM_RESET id |
| Hypervisor | Samsung `uH` owns EL2 (reserved `0x87000000`, `0x97de00000`) | UEFI/Windows would run at EL1 under it; effect on Windows unknown |
| GIC | GICv2 (GIC-400 class) at `0x12301000`/`0x12302000` | Windows inbox GIC support for v2 not verified; check how exynos9810-woa handled it |
| Storage | No inbox Exynos UFS/eMMC driver → custom driver (9810 project wrote one) | storage type on your unit to confirm |
| Display | GOP framebuffer only; no GPU driver for Mali-G72 ⇒ software rendering; **A50 panel is DSIM command mode** so every frame must be pushed through DECON | confirmed command mode; trigger sequence unknown |
| Input / USB | Touch (I²C) + USB DWC3 drivers needed for a usable system | none |
| Kernel patching | The 9810 port patches the Windows loader/kernel per build | expect the same |
| Test signing | drivers must be test-signed | known |

Gate to start Phase 3: Phase 2 Linux works **and** we can read/write the boot storage from UEFI **and** timer/GIC/PSCI behaviour is documented.
Otherwise Phase 3 is parked; no partial Windows work is worth doing before that.

## Risk register

| Risk | Likelihood | Mitigation |
|---|---|---|
| s-boot rejects modified `boot` (AVB/vbmeta/RMM) | medium–high | collect vbmeta; flash patched vbmeta only after reading its flags; keep Odin stock set offline |
| FB shows nothing though code runs | medium | exception screen + colour bars; try `xbgr8888`; cross-check FB address in 3 sources |
| EL/GIC surprises (cf. J4 exception) | medium | vector table already installed in stage0 |
| Bricking via wrong partition write | low (by design) | whitelist boot|recovery, backup + SHA-256 verify + rollback in the flasher |
| Knox/warranty, data wipe at unlock | certain | user's decision; documented |
