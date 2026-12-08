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
