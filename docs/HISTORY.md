# Project history (condensed; dates from the session)
- Phase 0: scaffolding, ground-truth collector, stage0 probe, TWRP flasher (nothing on device yet).
- 2026-12-12: stage0 → EDK2 reaches BDS; GOP on 0xCA000000; buttons; landscape UI. UFS partly probed.
- 2026-12-13: v51-v53 Linux boot panics (sysmmu fault, DECON HW trigger); v54 fix → AxionOS boots from the UEFI menu; v62 own init + USB-serial shell.
- 2026-12-14: Ubuntu 24.04 over serial transfer (RAM only); RNDIS Code 10.
- 2026-12-16: Wi-Fi works (vendor bind trick); v66-v68 auto Wi-Fi, ssh, persistent rootfs on userdata, all-in-one.
- 2026-12-17..19: v69 fb status screen crashed (FBIOBLANK pointer bug), v70/v71 fb tools, display probes (fb geometry, smem_start IOVA, decon debugfs), v72 wifi.txt + avahi, hotspot/sync scripts.
- 2026-12-20: DPU driver source analysis (DISPLAY.md); git repo; kernel build/swap script; panic=5 chain (v73 zip); full technical report/dump delivered.
