# a50-uefi — UEFI bring-up for Samsung Galaxy A50 (SM-A505F, Exynos 9610)

Status: **Phase 0 scaffolding. Nothing here has run on a phone yet.** Read `docs/HONESTY.md` first.

Goals (in order): early memory/display (GOP) investigation → UEFI Shell / chainloader / ARM64 Linux
boot menu → *feasibility study* for Windows ARM64.

## Quick start

```bash
# 1. gather ground truth from your phone: no PC needed
#    flash dist/A50-GroundTruth-Collector.zip in TWRP -> log appears in internal Download/
#    (or, with adb: tools/collect_a50_info.sh)   files to send: docs/GROUND_TRUTH.md

# 2. build + test everything locally (clang, lld, llvm, zip, python3, dash)
scripts/build.sh all                 # tests + dist/*.zip

# 3. real-device build: copy YOUR real boot header (a50-boot-hdr4k.bin from the collector)
HEADER_FROM=a50-boot-hdr4k.bin scripts/build.sh package      # FB_BASE=0xca000000 already in device.conf
# or, with a full boot.img dump:  TEMPLATE_BOOTIMG=~/a50/boot.img scripts/build.sh package
#    -> dist/a50-stage0-boot-devicehdr.zip   (flash in TWRP)
#    -> dist/a50-RESTORE-stock-boot.zip      (your rollback; only with TEMPLATE_BOOTIMG).
#       The flasher always backs up the current partition to /sdcard/A50-UEFI/ first.
```

## Layout

| Path | What |
|---|---|
| `device/a50/device.conf` | single source of truth; every value tagged VERIFIED / UNVERIFIED / UNKNOWN |
| `stage0/` | freestanding AArch64 probe + tiny chainloader (clang+lld only). Draws CurrentEL, load PC, x0/DTB, timer, MIDR… on the framebuffer, installs an exception screen, can copy an appended UEFI FD to `CHAIN_LOAD_ADDR` and jump |
| `tools/bootimg.py` | boot.img v0/v1/v2 `info/unpack/repack/pack/chain` (stdlib only) |
| `tools/collect_a50_info.sh` | read-only data collector over adb (redacts serials/IMEI) |
| `packaging/zip/` + `scripts/mkflashzip.sh` | TWRP zip: device check, whitelist `boot|recovery`, backup, write, SHA-256 verify, auto-rollback |
| `scripts/build.sh` | test / stage0 / package / all (used by CI) |
| `scripts/build-edk2.sh`, `platform/A50Pkg/` | EDK2 driver + plan; refuses to run until a real memory map exists |
| `.github/workflows/build.yml` | CI: shellcheck → unit/PIC/flasher tests → build → artifact → release on `v*` tags; manual inputs `fb_base`, `chain_load_addr`, `build_edk2` |
| `docs/` | `PLAN.md` (phases), `HONESTY.md` (verified matrix), `GROUND_TRUTH.md` (what I need from you), `PHASE0.md`, `RECOVERY.md` |

## Packaging model

`stage0` is an arm64 `Image` (valid header, position-independent) placed in the **kernel** slot of
your own boot.img header. s-boot loads it like a kernel. Later `bootimg.py chain` appends the EDK2 FD
and stage0 relocates it. Flash UEFI to `boot`, keep TWRP in `recovery` as the rescue path.

## Hard rules

* Never flash anything not built from **your** boot.img header without reading `docs/HONESTY.md`.
* Keep full stock firmware for Odin on your PC before the first flash.
* Do not commit Samsung images (`.gitignore` blocks them).
