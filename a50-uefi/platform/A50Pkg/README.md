# A50Pkg (EDK2 platform) — intentionally not a buildable DSC yet

There is no `A50.dsc` on purpose (see `scripts/build-edk2.sh`). A DSC that compiles with guessed
addresses is worse than none: it produces a firmware that hangs silently. Phase 1 adds it once
`Config/a50-memory-map.yaml` is filled from real data.

## Intended layout (Phase 1)

```
A50Pkg/
  A50.dsc / A50.fdf            DXE-only, PcdFdBaseAddress == device.conf CHAIN_LOAD_ADDR
  Config/a50-memory-map.yaml   machine-readable map (template below); generates MemoryMap + PCDs
  Library/PlatformMemoryMapLib RAM/reserved descriptors consumed by ArmPlatformLib
  Library/PlatformBootShim     x0=DTB handoff from stage0
  Drivers/SimpleFbDxe          GOP on the verified framebuffer (lineage: Lumia950XLPkg)
  Drivers/ExynosTimerFix       program CNTFRQ_EL0 if CurrentEL value row == 0
  Drivers/ExynosUfs / Mmc      Phase 2 (storage)
```
Reference lineages to read (not verified for 9610): edk2-msm BootShim, edk2-exynos, Mu-Silicium, edk2-exynos7570, exynos9810-woa.

## `Config/a50-memory-map.yaml` template (fill from `iomem` + memblock + live DT)

```yaml
# status per field: verified (>=2 sources) | single-source | guess
dram:
  - {base: 0x80000000, size: null, status: guess}      # fill from memblock-memory
reserved:                                              # firmware/TZ/modem/ION; DO NOT overlap UEFI
  - {name: null, base: null, size: null, source: null}
framebuffer: {base: null, width: 1080, height: 2340, stride: null, format: null, status: unknown}
uefi:
  fd_base: null           # must lie in dram and outside reserved[]
  fd_size: null
  stage0_load: null       # observed PC row from the Phase 0 screen
timer: {cntfrq_hz: null}
gic: {version: null, gicd: null, gicr_or_gicc: null}
uart: {present: unknown, base: null}
```
