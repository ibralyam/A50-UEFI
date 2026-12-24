# Audio (speaker) on Linux — status 2026-12-23

**WORKS (device-verified, user: "Working fine!"):** speaker tone via TFA9872 amp, kernel 4.14.194 Mint Beta 1413 + v80 patch.

## Chain
1. Drivers (abox, tfa98xx) request firmware at ~1.6 s; `/vendor` not mounted yet; kernel fw path = `/vendor/firmware`; 60 s sysfs-fallback wait.
2. `a50-fwfeed.sh` (initramfs, started right after /mnt/vendor mount, fed at ~43 s) writes pending firmware into `/sys/class/firmware/<name>/{loading,data}`: Tfa9872.cnt, calliope_sram/dram.bin, tfadsp.bin, AP_AUDIO_SLSI.bin, APBargeIn/APBiBF. -> "Calliope is ready to sing".
3. Routing (mixer_paths.xml media-speaker is for the Android HAL; RDMA7 must NOT be opened from userspace): PCM0 (RDMA0) -> SIFS0 -> UAIF2 (TFA9872). `scripts/a50-audio2.sh`: UAIF0 SPK=RESERVED, UAIF2 SPK=SIFS0, SPUS OUT0=SIFS0, ERAP DSM On=0; `speaker-test -D hw:0,0`.
4. Kernel binary patch (v80, `scripts/kpatch-abox.md`): `abox_hw_params_fixup_helper` NULL-derefs on a DAPM path entry when UAIF2 is in the path (oops at +0x830, pc ffffff8009246b00). Patch: Image offset 18639604, F8510128 -> F8530128.

## Open
- Why the path entry is NULL: unknown. The patch drops the `[x9-240]==0` skip test (side effects unknown).
- dmesg: `[SYNC_IPC] tfadsp_write: wait_event timeout`, `RDMA disable timeout[0]` — not yet understood.
- Volume control, headphone/receiver (UAIF0/rt5665 path), capture, speaker-test amplitude not limited.
- RDMA7 direct open still oopses on unpatched kernel (also oopsed before patch).
