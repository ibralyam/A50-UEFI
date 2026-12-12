# Status (2026-12-12) - what is verified on the physical SM-A505F

Everything below was observed on the phone (photos/videos), not only compile-tested.

## Verified
- stage0 chainloads EDK2 at 0x90000000; EDK2 reaches BDS (DXE, GIC 0x12301000/0x12302000, timer, variable store, capsule arch protocol).
- Display: s-boot's scan-out buffer 0xCA000000, 1080x2340, stride 4320. GOP draws into it; the panel refreshes (DECON HW-trigger unmask in stage0).
- Console: BDS leaves ConOut without a graphics child; setting NV|BS|RT ConOut/ErrOut to the GOP path and reconnecting makes GraphicsConsole bind.
- Buttons: ALIVE pinctrl 0x11850000 word +0x44, idle 0xE2, active low. Vol+ bit5, Vol- bit6, Power bit7. UiApp and Shell are fully usable.
- Landscape UI: virtual 1170x540 GOP (rotated 90 degrees, 2x), shadow buffer, A50_GOP_FLIP selects direction.

## UFS (Exynos UFSHCI 2.1 at 0x13520000) - partly verified
- s-boot leaves the controller enabled (CAP 0x1303FF0F, VER 0x210, link FAST). Its last command was START STOP UNIT power condition 3 (device power-down).
- Our START STOP UNIT (Active) to W-LUN 0xD0 succeeds. NOP OUT never completes in any variant (unexplained).
- FMP/SMU SMC calls 0xC2001810 and 0xC2001850 return 0; SMU window already open (0, 0xFFFFFFFF, 0xFF, 0xF1).
- Data commands: with 16-byte PRDT entries the HC dies with a bus error; with 128-byte entries (descriptor type 3) the command completes with a good response UPIU
  but IS.SBFES is set and the data buffer stays zero. Coherency bits (sysreg-fsys+0x1010 bits 9:8) made no difference.
- Open: why the data DMA write fails. v45 tries several buffer/PRDT layouts in one boot.

## Not done
Reading partitions, booting Linux from UEFI (needs UFS or an initramfs inside boot.img), Windows ARM64, proper (non-timer) console wiring,
PMU reset verification, cold-reset path.
