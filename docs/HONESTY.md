# Verified vs. unverified (read this before flashing anything)

Status legend: **V** = confirmed by a cited source · **P** = partially / by analogy · **U** = unverified assumption · **?** = unknown.
"Tested on device" is **No** for everything in this repository until you report otherwise.

## Update 2026-12-08 — facts read from YOUR phone (collector log + live.dtb)

Source: `a50-groundtruth-20261207-235339.txt` and `a50-live.dtb` from your TWRP session. Status **V** = read directly from the device.

| Fact | Status | Evidence |
|---|---|---|
| Model SM-A505F, `ro.product.device=a50` (TWRP build), bootloader `A505FDDU9CVG2`, 6 GB LPDDR4 | V | getprop, `sec_debug.dram_info=01,06,01,6G` |
| **`a50dd` is not a device name**; "DD" appears inside the firmware string | V | getprop. The flasher still accepts it harmlessly |
| TWRP 3.7.1_12 UNOFFICIAL, Android-12L-based tree | V | `ro.twrp.version`, sdk 32 |
| Storage is **UFS** at `13520000.ufs`; by-name nodes exist for boot/recovery/vbmeta/dtbo | V | iomem, fstab, `by-name` listing |
| boot + recovery headers: v1, page 2048, kernel_addr `0x10008000`, tags `0x10000100`; recovery ramdisk `0x11000000`, boot ramdisk addr 0 | V | decoded from the partitions |
| **Neither image has the `SEANDROIDENFORCE` trailer**; recovery boots fine without it | V (recovery) | decode + the fact that TWRP is running |
| `boot` currently holds a **custom** kernel (uncompressed arm64 Image, cmdline `androidboot.selinux=permissive`) | V | header decode — it is not stock; back it up |
| **vbmeta flags = 3** (hashtree + verification disabled) | V | AVB header @120 |
| Bootloader is unlocked: DT `/chosen/bootargs` says `verifiedbootstate=orange`, `warranty_bit=1` | V | live DT. (`/proc/cmdline` in TWRP shows green/0: that tail is overridden by the TWRP kernel, trust the DT) |
| KG STATE / RMM STATE / OEM LOCK screen values | ? | still only readable on the Download-mode screen |
| RAM (kernel view): `80000000-baafffff`, `c0000000-dfffffff`, `e1900000-ffffffff`, `880000000-97fffffff` | V | `/proc/iomem`, memblock |
| DT `memory@880000000` says 2 GB but the kernel sees 4 GB there | V | do not trust DT memory nodes alone |
| s-boot places the **DTB at 0x8a000000** (size 218915 = live.dtb) and the **initrd at 0x89000000** | V/P | memblock reserved range + `linux,initrd-start`; stage0 will confirm `x0` |
| Interrupt controller **GICv2** (`arm,cortex-a15-gic`): GICD `0x12301000`, GICC `0x12302000`, GICH `0x12304000`, GICV `0x12306000` | V | live DT |
| Generic timer **26 MHz** from DT `clock-frequency`; physical timer used; Cortex-A73 erratum 858921 on CPU4-7 | V | DT, dmesg. Whether firmware programs `CNTFRQ_EL0` is still unknown (stage0 row 9) |
| PSCI via **SMC**, v0.1 function IDs supplied by DT (`cpu_on 0xc4000003`, `cpu_off 0x84000002`, `cpu_suspend 0xc4000001`); no SYSTEM_RESET id listed | V | live DT, dmesg |
| Kernel entered at **EL1**; Samsung **hypervisor (`el2,uh`)** owns EL2: reserved `0x87000000`+2 MB and `0x97de00000`+0x2200000 | V | dmesg "started at EL1", DT reserved-memory |
| Display: panel **EA8076**, DSIM in **command mode**, DECON `psr_mode=2`, `trig_mode=0`; s-boot already brought the DSIM link up | V | DT + dmesg "dsim: command mode / PLL is stabled in bootloader" |
| DECON_F `0x148b0000`, DSIM `0x148e0000`, disp SysMMU `0x14820000`, PMU `0x11860000`; kernel's own FB is an IOVA behind the SysMMU | V | live DT + `/proc/iomem` + dmesg (round 2) |
| `/dev/mem` absent (`# CONFIG_DEVMEM is not set`) in the TWRP kernel; pstore/ramoops present at `0xf9d10000` (2 MiB) and kept data across the reboot | V | collector round 2 |
| DECON trigger = `HW_SW_TRIG_CONTROL` (0x70): `HW_TRIG_EN` bit0, `HW_TRIG_MASK_DECON` bit4; per frame `SHADOW_REG_UPDATE_REQ` bit31 then trigger enable; trig_mode 0 = HW (TE) | V (source) | `cal_9610/decon_reg.c`, `regs-decon.h` from your dpu20 zip |
| That this sequence makes s-boot's pipeline show stage0's buffer | **U** | only the `-TRIGGER` zip tries it; the `-readonly` zip reads registers only |
| ramoops zones: record/console/ftrace/pmsg = 512 KiB each in 2 MiB at 0xf9d10000 | V | `/sys/module/ramoops/parameters` (round 3) |
| 4 ramoops zones, 512 KiB each, order dump/console/ftrace/pmsg; our DBGC header intact at +0x100000 (ftrace) | **V (mostly)** | round 6 dmesg shows 4 zones, third sig == our DBGC |
| ftrace zone sig = DBGC ^ LINUX_VERSION_CODE; zone order dump/console/ftrace/pmsg; ftrace not per-cpu (only 4 zones logged) | **V (source)** | `fs/pstore/ram.c` + `ram_core.c` from your tree; whether v2.2's report is then accepted is still untested |
| Recovery reboot = PANIC_INFORM <- 0x12345674, MAGIC_INFORM byte16 <- 0x4E, then ACPM notify + PMU+0x400 <- 1 | V (source) | `sec_reboot.c`, `exynos-reboot.c`; the two INFORM register offsets are NOT known yet |
| RAM survives the forced reboot after stage0 | **partly** | round 5: zone headers came back with single 1->0 bit flips; content mostly retained |
| stage0 executed on the phone and finished its register reads without a fault | **inferred** | zone length 812 = 780/804 + one bit each; register values themselves NOT yet read |
| Bootloader framebuffer **`0xca000000`** (`s3cfb.bootloaderfb`); fb0 1080×2340, stride 4320, 32 bpp, virtual height 4680 (double buffer) | V (address single-source) | cmdline + `/sys/class/graphics/fb0`. Note this equals the Tab S6 Lite value in mainline: same s-boot convention, not a copy-paste |
| FB region is inside normal `System RAM`, not in any reserved-memory node | V | iomem vs DT |
| UART controller `samsung,exynos-uart` @ `0x13820000` enabled (`ttySAC0`, 256-byte FIFO); kernel console is `console=ram` | V | DT + dmesg. **Physical access to the pads: unknown** |

### Consequences (what this changes)
1. **A black screen from the Phase 0 probe is ambiguous.** In DSIM command mode the panel keeps its own image and only updates when DECON sends a frame. Writing pixels to `0xca000000` may change nothing. Do not read "black" as "stage0 did not run".
2. **EL2 is taken by Samsung's hypervisor.** UEFI/Linux run at EL1 under it. A Windows-style own-hypervisor-at-EL2 plan is off the table, and uH may trap or restrict what EL1 can do. Not verified beyond the DT/dmesg evidence.
3. **PSCI is v0.1-style IDs**; clean reset/power-off from UEFI cannot assume PSCI 0.2 SYSTEM_RESET.
4. verification is already off (vbmeta flags 3) and the trailer is not required: two of the biggest earlier unknowns are resolved.
5. Earlier assumptions now corrected: `a50dd` (not a getprop value), `SEANDROIDENFORCE` (not needed), base/offsets (now read from your header).

### Privacy note on the files you sent
`a50-live.dtb` embeds `androidboot.serialno`, `ap_serial` and `em.did` in `/chosen/bootargs` (the text log was redacted, the binary was not). Use `python3 tools/fdtdump.py a50-live.dtb --scrub clean.dtb` before sharing it anywhere public (e.g. a GitHub issue). The collector also had two redaction bugs (it mangled 16-digit hex addresses and missed `ro.boot.em.did` / `ap_serial`); both are fixed and covered by tests.

## What is actually tested (in the CI sandbox, not on a phone)

| Item | How tested |
|---|---|
| `stage0` compiles, links, is position-independent | `make -C stage0 pic-check` (relink at 0x0 and 0x40000000, byte-identical) |
| Hex/colour renderer logic | host unit test `stage0/test/render_test.c` (ASAN/UBSAN) |
| boot.img v0/v1/v2 pack/unpack/repack | `tests/test_bootimg.py` (round-trips; header sizes 1632/1648/1660 match AOSP) |
| TWRP flasher logic (device check, size check, backup, write, SHA-256 verify, rollback) | `tests/test_flasher.sh` against fake partitions with `dash` |
| **Not tested** | execution of stage0 on any ARM CPU (no emulator/hardware here), s-boot accepting the image, display output, TWRP's real busybox |

## Hardware / platform facts

| Claim | Status | Source / note |
|---|---|---|
| SoC Exynos 9610 (4×A73 + 4×A53, Mali-G72 MP3), ARM64 | V | Notebookcheck, GSMArena, WikiChip |
| Panel 1080×2340 FHD+ Super AMOLED | V | specs pages |
| Stock bootloader is Samsung's proprietary **s-boot**, not LK/U-Boot | P | Quarkslab documents s-boot for Exynos Galaxy S6; the A-series talk (A225F) covers **MediaTek** models that use LK — don't conflate them. A50 = Exynos ⇒ s-boot presumed |
| Bootloader unlock = OEM unlock toggle + Download-mode confirm, wipes data; device must be online or you get "RMM prenormal" | V | phh Treble wiki (A50), consumingtech guide |
| Unlock sets Knox warranty bit, boot shows an "unlocked" warning | P | general Samsung behaviour; not A50-specific source |
| TWRP for A50 exists (3.7.x thread on XDA) | V | postmarketOS A50 wiki links it |
| Stock kernel is 4.14-based; mainline Linux does **not** support A50 | V | pmOS: `linux-samsung-a50 4.14.194`, "Mainline: no" |
| boot.img header v1, page 2048 | V | decoded from your partitions (see update above) |
| Partition names `boot`/`recovery`/`vbmeta`/`dtbo` exist, non-A/B | V | `by-name` listing |
| DRAM base 0x80000000 | V | your live DT `memory@80000000` |
| `BOOTIMG_BASE/OFFSETS/PAGESIZE` in device.conf | V | now match your real headers |
| Samsung trailer `SEANDROIDENFORCE` needed | V: no | recovery boots without it |
| s-boot accepts a modified `boot` | P | vbmeta verification already disabled and `boot` already holds a custom kernel on your phone; a trailer-less custom image is evidently accepted. Our stage0 image is still untested |
| Kernel entry exception level | V: EL1 | dmesg; stage0 will re-confirm via `CurrentEL` |
| `CNTFRQ_EL0` set by firmware | ? | Exynos 9810 Windows port needed a shellcode because it was **not**; stage0 displays it |
| Framebuffer address / stride | V (address single-source) | `0xca000000`, stride 4320. Pixel/colour order still unknown |
| UART controller @0x13820000 enabled | V | DT. Pad access / retail routing: ? |
| GIC v2 / PSCI (smc, v0.1 IDs) / reserved carve-outs | V | live DT, memblock |
| Storage type on your unit | V: UFS | iomem `13520000.ufs` |

## Prior art that bounds expectations

| Project | What it shows | Status for A50 |
|---|---|---|
| edk2-exynos7570 (Galaxy J2 Core) | Recipe: dump `boot.img` from TWRP, replace kernel with EDK2 image, keep original header, flash via Odin/heimdall/TWRP; boots to UEFI Shell | **V** as a recipe; J4 hit a synchronous exception in the GIC init — expect per-SoC surprises |
| exynos9810-woa (Galaxy S9+, Exynos 9810) | Windows 11 ARM64 booting end-to-end with custom UEFI, boot shim from edk2-msm, `CNTFRQ_EL0` shellcode, custom UFS/I2C/touch drivers, **per-Windows-build kernel patches**; GPU/cellular/camera/audio not working | **V** — proves feasibility class, **not** that 9610 works |
| edk2arm-porting/edk2-exynos9609_old | An old EDK2 port for the Exynos 9609 family exists (repo title only) | ? content/status not verified (page fetch was rate-limited) |
| Mu-Silicium | Credits Exynos code and an Exynos 9810 Windows-boot reference | ? Exynos 9610 coverage not verified (page not fetchable) |

## What this repo will NOT claim
* That any of it boots. The first honest milestone is Phase 0 evidence from *your* phone.
* That Windows is feasible on 9610. See `docs/PLAN.md` Phase 3 for the actual blockers.

| Scan-out = IDMA2 @ 0xca000000, 1080x2340, DECON in command mode | **V (damaged read, consistent)** | round 9 decayed pmsg copy; v3 votes 12 copies for exact values |
| Scan-out path = DECON_F window 3 -> IDMA2 -> 0xca000000 (1080x2340), command mode, panel TE alive | **V** | round 14, exact values from a 15-copy bit vote |
| HW trigger is masked (HW_SW_TRIG_CONTROL=0x3010) = why stage0's pixels never appear | V (state) / **U (cause)** | state read; the `-TRIGGER` zip tests the explanation |
| stage0 runs at EL1, MMU/caches off, SCTLR=0x30c5083a, load PC 0x80148000 | **V** | same read |
