# A50Pkg — EDK2 platform for the Galaxy A50 (SM-A505F, Exynos 9610)

Built by `scripts/build-edk2.sh` (edk2-stable202511, clang/CLANGDWARF, no cross gcc). Output `dist/a50-uefi-payload.bin` is
a small shim (gives EDK2 a minimal DTB) followed by the relocatable ArmVirt PrePi FD. stage0 (boot.img "kernel", entered by s-boot at
EL1, MMU/cache off) copies it to 0x90000000 and jumps there.

## What runs on the real phone (status in `docs/STATUS.md`)

| Component | State |
|---|---|
| PrePi, DXE core, GIC, timer, watchdog, emulated variable store, BDS | **verified on device** |
| `Drivers/A50GopDxe` — GOP on the s-boot framebuffer 0xCA000000 (1080x2340), exposed as a rotated 1170x540 landscape mode, 2x scaled | **verified** |
| Console wiring (ConOut/ErrOut NV variables + GOP reconnect, timer based) | **verified**, still a workaround, not clean platform code |
| `Drivers/A50KeyDxe` — Vol+/Vol-/Power as Up/Down/Enter, Vol+&Vol- = Esc | **verified** |
| UiApp boot menu, Device Manager, Boot Manager, UEFI Shell | **verified** |
| `Drivers/A50UfsProbe` — UFS host controller bring-up experiments (build with `A50_UFS_PROBE=TRUE`) | **not working yet**: link and wake work, data DMA fails |
| Storage (UFS), Linux boot from UEFI, USB, touch | not done |
| Windows ARM64 | doubtful (Samsung secure monitor owns EL2) |

Everything else in the tree (`A50EmuFvb`, `A50ResetSystemLib`, `A50FbSerialPortLib`) is the minimum needed to get that far.
Nothing was guessed silently: see `docs/HONESTY.md`.
