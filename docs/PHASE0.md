# Phase 0 probe: how to read the screen

`FB_BASE=0xca000000` is now set in `device/a50/device.conf` (from `s3cfb.bootloaderfb`).

> **Black screen ≠ failure.** The A50 panel is in DSIM *command mode*: the panel holds its own image and only
> updates when DECON sends a frame. stage0 writes pixels but does not (yet) trigger DECON, so a correctly
> running stage0 may show nothing. See `docs/PLAN.md` Phase 0.3 for how to read the outcomes.

```
 ┌────────────────────────────┐
 │ ███ RED ███ GREEN ███ BLUE │  colour-order test: if "red" looks blue, set FB_PIXEL_FORMAT=xbgr8888
 │                            │
 │ ■ 0000000000000004         │  row 0  CurrentEL      4 = EL1, 8 = EL2, C = EL3
 │ ■ 00000000xxxxxxxx         │  row 1  PC             where s-boot actually loaded stage0
 │ ■ x0                       │  row 2  x0             arm64 protocol: DTB physical address
 │ ■ x1  ■ x2  ■ x3           │  rows 3-5              should be 0; non-zero = Samsung-specific handoff info
 │ ■ D00DFEED:xxxxxxxx        │  row 6  FDT magic : totalsize read from x0 (0 = x0 not a DTB pointer)
 │ ■ MIDR_EL1                 │  row 7  CPU id (Cortex-A53 = 0x410FD034, A73 = 0x410FD092)
 │ ■ MPIDR_EL1                │  row 8  which core we run on
 │ ■ CNTFRQ_EL0               │  row 9  0 = firmware never programmed the timer frequency (matters for Windows/EDK2 timer)
 │ ■ SCTLR_ELx                │  row 10 bit0 = MMU, bit2 = D-cache, bit12 = I-cache
 │ ■ ID_AA64MMFR0_EL1         │  row 11 PA range etc.
 │ ■ FB_BASE (compiled in)    │  row 12 sanity check that the right build was flashed
 └────────────────────────────┘
```

**Red screen** = an exception was taken: rows are vector index (0-15), `ESR_ELx` (EC = bits 31:26),
`ELR_ELx` (faulting PC; subtract PC row from phase-0 run to get an offset), `FAR_ELx`.
EC `0x25` = data abort at current EL, `0x21` = instruction abort; row-3 FAR tells which address.

Take a straight-on photo of the screen and send it. The 16 hex digits per row are big on purpose.
The probe never returns: force a reboot with the hardware combo (`docs/RECOVERY.md`).

## Round 4: stage0 v2 (read DECON/IDMA, report through ramoops)
Two zips, same image except one compile flag:
- `a50-stage0-boot-devicehdr-readonly.zip`: draws as before, READS DECON/IDMA registers (no writes to them),
  writes the report text into the pstore zones. Flash this first.
- `a50-stage0-boot-devicehdr-TRIGGER.zip`: same plus the documented DECON frame request. Flash only after
  the read-only report was read and looks sane (DECON RUN_STATUS set, IDMA0 address plausible).

Reading the result without a screen: after the probe runs, force a reboot (hold Power+Vol Down ~7 s, then
immediately Vol Up+Power into TWRP) and flash the collector (round 4). Its "STAGE0 REPORT" section prints the
lines between `A50S0-REPORT-BEGIN` and `A50S0-REPORT-END`. pstore is read-once, so flash the collector
before anything else reboots the phone. Empty section = RAM was lost, or the zone layout guess is wrong.
A report that stops after `step=decon_read` or `step=idma_read` means that read hung the bus.

## Round 5 result (real device, TWRP log after the first probe run)
- The readonly probe flashed fine; s-boot accepted it and the screen stayed on the Samsung logo.
- After the forced reboot the TWRP kernel logged `persistent_ram: found existing invalid buffer, size 780, start 804`.
  The full report is 812 bytes (0x32C); 780 and 804 are 812 with ONE bit cleared each (1->0 DRAM decay).
  So stage0 most likely ran to `A50S0-REPORT-END` (no fault on any DECON/IDMA read). This is an inference
  from the byte count, not a read of the register values: the kernel rejected the zone and zapped it.
- Two other zone signatures also had single 1->0 bit flips. RAM survives the forced reset only partially.
- Fix in stage0 v2.1: header written as start=0,size=N (a decayed size stays valid), report copied to all
  4 zone starts. Logo staying up supports the DSIM command-mode hypothesis (panel keeps its last frame).

## Round 6 result and stage0 v2.2
- Boot header again shows the probe (kernel_size 27888), so v2.1 ran. Collector v5: pstore still empty.
- The TWRP kernel now logs FOUR "no valid data" zones = 4 zones confirmed (dump, console, ftrace, pmsg order).
  Zone 3 printed sig 0x43474244 = exactly our "DBGC" header, intact. The kernel rejected it only because the
  ftrace zone expects `DBGC ^ LINUX_VERSION_CODE` (Linux 4.14 ramoops.c, from memory, not verified on the phone).
  That also supports the +0x100000 ftrace offset (nothing else would have written DBGC there).
- The other three zone headers had bit flips again (zone1/zone4 same flip as round 5: not random).
- v2.2: ftrace zone header sig = DBGC ^ 0x040EC2 (kernel 4.14.194 from your uname). If the guess is right the report
  shows up as `ftrace-ramoops-0` and the round-5 collector prints it. If not, same empty result and we need
  the real sig (ask the kernel source: fs/pstore/ramoops.c + ram_core.c).

## Round 9 result (collector v6 raw dump) and stage0 v3
Readable parts of the decayed pmsg copy (values judged from the text itself; flips are mostly 1->0 but 0->1 also occurs):
- x0 = 0x000000008a000000 (DTB pointer), dtb magic d00dfeed, midr 0x410fd034 (Cortex-A53), CNTFRQ_EL0 = 0x018cba80 = 26 MHz
  (firmware programs it), FB_BASE compiled 0xca000000.
- IDMA2.SRC_SIZE ~ 0x09240438 = 2340 x 1080 and IDMA2.BASE_ADDR_Y = 0xca000000: the active scan-out channel is IDMA2 and
  its buffer is the one stage0 draws to. DECON GLOBAL_CONTROL bit 8 set = command mode (matches DT psr_mode=2).
- Many other digits are damaged; do NOT trust single values from this round.
stage0 v3 stores 12 copies of the report in the pmsg zone and `tools/vote_pmsg.py LOG` recovers it by bit-wise majority
(synthetic test: exact recovery at 5% random bit flips). It also reads more DECON regs and samples HW_TE_CNT twice.

## Round 13 result and stage0 v3.1
- v3 ran (kernel_size 28496). The ftrace zone header was accepted a third time in a row (size 1042 = whole report with the
  extra registers), the pmsg header was rejected (a signature bit decayed: 0x43434244), so the 12-copy pmsg dump never reached
  the log. The collector only dumped 1 KiB of the ftrace TEXT view, i.e. ~10 records = the first ~240 bytes.
- Decoded those 10 records (record = ip, parent_ip, (ts<<8)|cpu, little endian; first ~10 report bytes are skipped by the
  kernel's view): midr 0x410fd034, mpidr 0x80000000, x0 0x8a000000, cntfrq 0x018cba80 (26 MHz), sctlr 0x30c1xx3a (damaged).
- v3.1: 16 copies in the ftrace zone as well; collector v8 dumps up to 96 KiB of the ftrace text view; `tools/vote_pmsg.py LOG`
  votes both channels (synthetic 5% bit-flip test recovers the text exactly).

## Round 14: exact values (see device.conf "round 14" block)
Recovered by `tools/vote_pmsg.py LOG 1042` from the pmsg dump (15 copies). Summary: s-boot leaves DECON_F in command mode
with window 3 -> IDMA2 -> 0xca000000 and the HW trigger MASKED (the exact state `decon_reg_set_trigger(DISABLE)` writes).
Next experiment: the `-TRIGGER` zip = `decon_reg_update_req_global()` + `decon_reg_set_trigger(ENABLE)`, both copied from cal_9610.
Expected if the explanation is right: colour bars + hex table appear on the panel. Collector round-8 also prints the
post-trigger registers.

## Round 16: reset-to-recovery symbols (from user-supplied sec_debug.h)

- `SEC_DEBUG_MAGIC_INFORM = EXYNOS_PMU_INFORM2`, `SEC_DEBUG_PANIC_INFORM = EXYNOS_PMU_INFORM3` (sec_debug.h lines 31-32).
- The numeric PMU offsets of `EXYNOS_PMU_INFORM2/3` are NOT in the supplied files (the three exynos-pmu*.h headers only declare APIs).
  They live in `include/soc/samsung/regs-pmu.h` (or the exynos9610 variant). UNVERIFIED: do not hard-code a guess.
- Needed to finish stage0 reset-to-TWRP: those two offsets, then recovery = INFORM3 <- 0x12345674 and INFORM2 byte 16 <- 0x4E (from sec_reboot.c), then SWRESET at PMU+0x400.

### Round 16b: offsets found
`sec_ext.h` defines EXYNOS_PMU_INFORM2=0x0808, INFORM3=0x080C, PS_HOLD_CONTROL=0x330C (header says "MUST MODIFY ACCORDING TO SoC",
so UNVERIFIED for Exynos 9610). stage0 now READS these three (no writes) and reports them; plausible values (not random garbage /
bus error) support the offsets. Writing them is a later step.

## Round 17 (gt9, stage0 v3.2 TRIGGER photo)
- Photo rows: EL=4, PC=0x80258000, x0=0x8A000000, x1=0x80000000, x2=0x258000, x3=0x80258000, FDT D00DFEED:3572F, IDMA0 scan-out row=0,
  INFORM3 (PMU+0x80C) read by stage0 = 0x25B7CE71.
- 0x25B7CE71 matches no SEC_RESET_REASON (0x1234567x). So either the offset is wrong for this device or s-boot reuses the register. UNVERIFIED; no write to it.
- PC differs per run (0x80148000, 0x80200000, 0x80258000); in all runs x2 == PC - x1 and x3 == PC. Cause unknown (observation only). Do not hard-code a load address.
- ftrace-ramoops-0 text view in gt9 (17792 bytes) could not be decoded with vote_pmsg.py; report lines (PMU.*) not recovered from it.
- Collector v9 adds a read-only /dev/mem probe of PMU+0x808/0x80C/0x330C to cross-check the on-screen value.

## Round 18 (gt10, collector v9)
- Running kernel is `4.14.194 Mint-user` (the same 9610 tree the user grepped), CONFIG_SEC_REBOOT=y, SEC_DEBUG=y, CONFIG_DEVMEM unset -> no /dev/mem, so the PMU cross-check probe could not run. Not a stage0 problem.
- DTB: `/system-controller@11860000` compatible `samsung,exynos9610-pmu`, reg 0x11860000 size 0x10000 (covers 0x808/0x80C/0x330C). The running kernel uses INFORM2=0x808/INFORM3=0x80C on this SoC (sec_ext.h in that tree). The 0x25B7CE71 value stage0 saw is therefore s-boot's own leftover, not evidence the offset is wrong. s-boot honouring a stage0 write is still UNVERIFIED.
- stage0 v4 adds opt-in `RESET_ACTION` (1 recovery, 2 download): after RESET_WAIT_S (12 s, countdown bar) it does the sec_reboot.c writes (INFORM2 byte16 = 0x4E, INFORM3 = 0x12345674 / 0x12345671) then PMU+0x400 SWRESET. exynos_acpm_reboot() and the 9610 DFD check are NOT replicated.

## Round 19: stage0 v4 RESET_ACTION=1 on device (video, user-provided)
- Sequence seen in the video: Samsung logo -> stage0 screen (bars + hex table, countdown bar shrinking) -> Samsung logo -> TWRP 3.7.1_12-0 UNOFFICIAL splash. VERIFIED: stage0 can hand a reboot reason to s-boot via PMU INFORM2/INFORM3 + SWRESET and land in recovery, WITHOUT exynos_acpm_reboot().
- Screen again showed INFORM3 = 0x25B7CE71 before the write, PC varied again (0x80138000 in this run; also 0x80148000, 0x80200000, 0x80258000 earlier). Still no explanation for the varying PC.
- Not verified: DOWNLOAD reason (RESET_ACTION=2), repeatability across runs, behaviour from a cold boot with charger attached.

## Round 20: why does PC vary? (HYPOTHESIS, untested)
- Observed PC: 0x80138000, 0x80148000, 0x80200000, 0x80258000 across runs; x2 == PC - 0x80000000, x3 == PC.
- stage0's arm64 Image header had flags=0xa (bit3 = "kernel may be placed anywhere"), text_offset=0x80000. Hypothesis: s-boot honours that and randomises the physical load address.
- Experiment: build with `IMAGE_FLAGS=0x2` (placement fixed at DRAM_BASE + text_offset). If PC becomes constant (expected 0x80080000), the hypothesis holds; if PC still varies, it does not. Zip: `a50-stage0-boot-v4.1-FIXEDLOAD-RESET-RECOVERY.zip`.

## Round 21 (photo of v4.1, IMAGE_FLAGS=0x2)
- PC = 0x80188000 (x2 = 0x188000, x3 = PC). If s-boot honoured flags=0x2 PC would be DRAM_BASE+text_offset = 0x80080000. It is not, so the "placement-anywhere flag" hypothesis is REFUTED for this s-boot (either it ignores the flag or randomises regardless).
- Observed PCs so far: 0x80138000, 0x80148000, 0x80188000, 0x80200000, 0x80258000 (all within 3 MiB of DRAM_BASE, no pattern established). Treat the load address as unpredictable; stage0 is PIE so it is harmless, but any payload address must not overlap [PC, PC+image_size).
- The DTB s-boot passes (x0, FDT totalsize 0x3572F = 218927 B) is within 12 bytes of the live /proc/device-tree blob (218915 B), so the live DTB (a50-live.dtb) is a good proxy for the memory map. NOT byte-compared.
- Memory (live DTB): 0x80000000+0x3ab00000, 0xc0000000+0x20000000, 0xe1900000+0x1e700000, 0x880000000+(see DTB). Reserved-memory incl. sec_debug_magic 0x80000000+0x1000, seclog 0xc0000000+0x80000, vipx fw @0xB8000000.., modem_if 0xed000000+0x8a00000, debug_snapshot 0xf9000000.., pstore 0xf9d10000+0x200000.
- Candidate CHAIN_LOAD_ADDR for the next stage: 0x90000000 (inside memory@80000000, above DTB at 0x8A000000+0x36000, clear of every reserved node listed). UNVERIFIED that s-boot has not put something there.

## Round 22: stage0 v5 (memory map + RAM test), host-tested only
- Parser: `fdt_scan()` (stage0/src/main.c) walks the DTB at x0, lists /memory* and /reserved-memory subtree `reg` entries on screen (green = RAM, orange = reserved, red = overlaps the test window). Host test `stage0/test/fdt_test.c` runs it on the scrubbed live DTB: 5 RAM + 19 reserved entries, matching an independent Python count.
- Live DTB RAM: 0x80000000+0x3ab00000, 0xc0000000+0x20000000, 0xe1900000+0x1e700000, 0x880000000+0x80000000, 0x900000000+0x80000000 (root #size-cells = 1 for the first three? the parser reads it from the root).
- Kernel cmdline carve-outs (from s-boot, not reserved-memory nodes): sec_avc_log 0x91202000, sec_tsp_log 0x91244000, sec_disp_log 0x91286000, sec_debug_next 0x91388000 (+0x800000), `s3cfb.bootloaderfb=0xca000000` (independently confirms FB_BASE). 0x90000000..0x90100000 is clear of all of them.
- RAM test: 1 MiB pattern write/read at 0x90000000 (skipped if it overlaps PC). Screen rows 15 = (#RAM<<32 | #reserved), 16 = (mismatches<<32 | non-zero words before).

## Round 23 (photo of stage0 v5 on device)
- Row 15 = 0x00000005_00000013: on-device parser found 5 RAM + 19 reserved entries, identical to the host test. VERIFIED.
- Row 16 = 0x00000000_0002BF66: 0 mismatches writing/reading 1 MiB at 0x90000000 -> that window is plain, working RAM. 0x2BF66 (180070 of 262144) words were non-zero before; DRAM is not cleared across a warm reset (we arrive from TWRP/Android), so this is stale data, NOT evidence that s-boot uses the area.
- PC this run = 0x80108000 (sixth distinct value). The listed entries (reserved ones in orange, first 22 shown) did not flag the 0x90000000 window; the two 0x8_8000_0000/0x9_0000_0000 RAM banks fell off the 22-line cap (counted, not drawn).
- Next: v6 chain test. stage0 copies a 1680-byte payload (payload/, linked at 0x90000000) there and jumps to it; payload paints the screen green, shows its own PC (expect 0x90000000), x0 and EL, then reset-to-recovery after ~10 s. Not yet run on device; no emulator available here, so only the build and the embedded-descriptor check were done.

## Round 24 (photo during the v6 chain test)
- Photo shows the stage0 screen only (PC 0x80248000, rows 15/16 = 5:0x13 and 0:0x40000). It does NOT show the green payload screen, so the chain result is unknown from this photo (it may have been taken before the chain fired).
- Row 16 right half = 0x40000 = every one of the 262144 words in the 1 MiB window was non-zero: they are the pattern v5 wrote before the TWRP round trip, i.e. DRAM at 0x90000000 survived a warm reset + TWRP boot intact. Useful fact, but it also means "non-zero before" is meaningless as an "in use" signal.
- Suspected cause of a long wait: the chain delay was an iteration-count loop (400M) run with MMU + I-cache off; it can take minutes. v6.1 replaces it with a 6 s CNTPCT-based wait. The probe's own `delay(60000000)` is unchanged (it demonstrably finishes).

## Round 25: chainload VERIFIED (v6.0 and v6.1)
- User: the green payload screen appeared already with v6.0 (he was too slow to photograph it); photo of v6.1 shows it: row1 marker C0DEC0DE00000001, row2 = 0x90000000 (payload runs at CHAIN_LOAD_ADDR), row3 = 0x8A000000 (DTB passed through intact), row4 = 4 (EL1), countdown bar running.
- So: stage0 (loaded by s-boot at an unpredictable address) can copy a second image to 0x90000000 and run it with x0 = DTB, at EL1, MMU/caches off. This is the mechanism an EDK2 FD will use.
- Not yet verified: that the payload's reset to TWRP after its countdown works (the user did not say), payload size beyond 1.7 KB, anything larger than 1 MiB at 0x90000000 (tested window was 1 MiB; an EDK2 FD is several MiB).
