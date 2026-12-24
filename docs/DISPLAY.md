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

---

# UPDATE 2026-12-22/23: display from Linux WORKS (device-verified)

The analysis above was right about "pan alone cannot work", but incomplete. What actually works on the A50 (kernel 4.14.194 Mint Beta 1413):

## Working recipe [V = photo/video + dmesg]
1. `FBIOBLANK(0)` on /dev/fb0 (value, not pointer). DECON state INIT -> NORMAL. First call logs `dsim_enable already ON state`.
2. Wait about 5 s. (Not proven necessary, but every working run did it.)
3. `S3CFB_WIN_CONFIG` ioctl on /dev/fb0 (`_IOW('F', 209, struct decon_win_config_data)`, sizeof 1040 on arm64). Verified layouts are in `payload/initramfs/a50-color.c` (static asserts).
   - COLOR window (state 1, no DMA): `payload/initramfs/a50-color.c` -> solid green on the panel [V photo]. DSIM re-enabled (`dsim_reg_set_clocks`), dmesg shows `EVENT_FRAME` / `EVENT_FRAME_SEND`.
   - BUFFER window (state 2) with an ION dma-buf: `a50-win.c` shows picture + text [V photo]; `a50-fb2.c` is a text console [V video, v77 status screen [V photo]].
4. ION: `/dev/ion`, only the NEW ABI works: `ION_IOC_NEW_ALLOC` = 0xC0184900 {len, heap_mask=1, flags=0, fd}. Legacy 0xC0204900 = "unknown ioctl". Buffer 1080x2340x4, mmap the returned fd, write pixels.
5. Window config: idma_type 2 (IDMA_GF = DPU_DMA2), src/dst 0,0,1080,2340, plane_alpha 255, blending NONE, acq/rel fence -1. Close the returned retire_fence fd after each update.
6. Pixel format: DECON format 3 (BGRA_8888) = little-endian word 0xAARRGGBB [GUESS from the colour test: format 0 (ARGB_8888) read our bytes as A,R,G,B; v77 with format 3 shows white text on dark blue correctly [V photo]].

## What does NOT work
- `FBIOPAN_DISPLAY` and mmap of fb0 as a drawing surface: `decon_set_par` is `#if 0` in the source, so pan never enables a window. fb0 mmap fails after unblank.
- Pan/window state left by s-boot as the FIRST display action after boot -> exynos-sysmmu "Unrecoverable System MMU Fault" panic (3x, also with v75 which clears WIN_EN in the loader). Cause not proven (the first fault line is lost in the panic flood; s-boot leaves WIN3 -> IDMA2 -> base 0xca000000 and DPATH0=0x1000, DPATH1=0x2000 [V photo]). The BUFFER-window path as first display action after a fresh boot did NOT crash (v77 run, 2026-12-22 20:11 and boot-time status screen 2026-12-23).
- Do not kill a process that owns the ION buffer while DECON still shows it (freeing it could fault the sysmmu) [GUESS, never tested]. a50-fb2 therefore sleeps forever after stdin closes.

## Debug aids
- `decon_log_level` module parameter defaults to 0 (even `decon_err` is silent): `echo 7 > /sys/module/decon/parameters/decon_log_level`.
- `/sys/kernel/debug/decon/dump0` (mount debugfs first) prints the DECON/DSIM/DPP SFR dump to dmesg; /dev/mem is disabled in this kernel.
- pstore cannot capture Linux panics through our chain (stage0 overwrites the ramoops zones every boot); `/proc/last_kmsg` read from TWRP is the working path.
- v75 loader prints `DECON DPATH0/DPATH1 WINEN-clear` before the jump.

## Files
`a50-fb.c` (v76: prints ioctl results; legacy), `a50-color.c`, `a50-win.c`, `a50-fb2.c` (console, used by the boot status screen since v77).
