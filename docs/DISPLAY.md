# Display from Linux: analysis (2026-12-20)

Source: Samsung DPU driver `dpu20` (decon_core.c, decon_dsi.c, cal_9610/decon_reg.c, dsim_reg.c) supplied by the project owner (not in this repo: Samsung GPL source), plus dmesg [L].

## Observed [V/L]
- UEFI draws fine. In Linux the panel stays frozen on the last s-boot/UEFI frame ("Jumping...").
- `/sys/kernel/debug/decon/event0`: `Hibernation(on) BlockMode(on) Window_Update(on)`, enter/exit 0 0, empty log.
- dmesg: `dsim0 PLL is stabled in bootloader, so skip DSIM link/DPHY init.`
- Writes to /dev/fb0 land in memory (readable back) but nothing reaches the panel.

## Why (from source) [source-verified, not yet confirmed on device]
1. `decon_reg_init()`: if DECON is already running (s-boot left it on) it logs "already called by BOOTLOADER", runs `decon_reg_init_probe`, **disables the trigger** (`DECON_TRIG_DISABLE`) and returns -EBUSY; window/DPP setup and `decon_reg_start` are skipped.
2. After probe `decon->state == DECON_STATE_INIT`.
3. `decon_pan_display()` (decon_dsi.c:831) returns 0 with "UNBLANK missed" while state is INIT. So FBIOPAN_DISPLAY alone is a no-op (v70 test).
4. Real bring-up needs `FB_BLANK_UNBLANK`: `decon_blank → decon_update_pwr_state(NORMAL) → decon_enable → _decon_enable` (wakelock, BTS, TE pinctrl, DSIM state, decon_reg_init, black window, decon_reg_start, state ON), then a pan programs window0/DPP with `smem_start` (ABGR8888).
5. Hence hibernation/event counters stay 0: no power-state transition ever happened.

## Test plan (needs the phone) UNKNOWN result
`scripts/test-fb.sh` with `a50-fb` v71: step 1 draw only; step 2 `a50-fb 2 u` (FBIOBLANK, value 0); step 3 `a50-fb 2 u p` (+pan). Read `/sys/kernel/debug/decon/event0`, dmesg, and after any crash `/proc/last_kmsg` in TWRP.

## Lesson (bug of ours)
`FBIOBLANK` takes the mode by VALUE. v69 passed a pointer; the Samsung `decon_fb_notifier_event` indexed a table with a garbage negative value → oops at t≈43 s → watchdog reset (x6=0x4611, x19=0xffffffffec2052ec in last_kmsg). Fixed in `a50-fb.c` (v71, `u` flag).
Autostart (`a50-shell.sh`) runs the status screen WITHOUT `u`/`p`; `/data/a50/no-screen` disables it.
