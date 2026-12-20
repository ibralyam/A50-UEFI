# Rebuilding the kernel (not started)

## What we know [V]
- Running kernel string: `Linux version 4.14.194 - Mint Beta 1413 (Clembot@Lumiose-CI) (Proton clang version 13.0.0 (https://github.com/llvm/llvm-project b4fd512c36ca344a3ff69350219e8b0a67e9472a)) #1 SMP PREEMPT Wed Jul 30 03:56:39 PST 2025`
- TWRP's kernel: `4.14.194 - Mint-user 1746051820 (louis@ProArt-P16) ... Thu May 1 00:24:39 CEST 2025`. Embedded configs are byte-identical (154,536 B, sha256 d2fa6992…130ea; header says "Linux/arm64 4.14.113 Kernel Configuration").
- `CONFIG_LOCALVERSION=""`; the " - Mint Beta 1413" suffix comes from outside the config [G: EXTRAVERSION/env].
- No kernel git hash in the binary. Mint source URL: UNKNOWN. Proton clang 13.0.0 is not on this build host (clang 18.1.3 there will probably not build 4.14) [G].
- Config extraction: find `IKCFG_ST`, zlib-decompress (see `scripts/build-kernel.sh config`).

## Config gaps (for Linux userland / Waydroid)
Present: ANDROID_BINDER_IPC, BINDER_DEVICES="binder,hwbinder,vndbinder", ASHMEM, ION, PSTORE(+CONSOLE/RAM/PMSG), DEBUG_FS, KALLSYMS, SEC_DEBUG, DEBUG_SNAPSHOT, MODULES (none loaded).
Missing/unset: BINDERFS, FRAMEBUFFER_CONSOLE, VT, PSI, SYSVIPC, USER_NS, CGROUP_PIDS, CGROUP_DEVICE, OVERLAY_FS, VETH, BRIDGE, DRM, PSTORE_FTRACE. PARANOID_NETWORK=y (why apt needs sandbox=root).
PANIC_TIMEOUT=5, PANIC_ON_OOPS unset, hard/soft-lockup and hung-task panic = y.

## Script
`KERNEL_REPO=<url> REF_KERNEL=<boot kernel> TOOLCHAIN=<proton-clang> RAMDISK=<cpio.gz> HEADER_FROM=<hdr4k.bin> bash scripts/build-kernel.sh all`
Untested. Toolchain flags (CLANG_TRIPLE, ld.lld, CROSS_COMPILE=aarch64-linux-gnu-) are [G] from the usual Samsung/clang convention.

## pstore on panic
ramoops already registered by the kernel (see ARCHITECTURE). Cmdline now `panic=5`. NOT proven that a clean panic (without watchdog) keeps RAM through reset to TWRP: test it. Read with `scripts/read-pstore-twrp.sh` in TWRP.
