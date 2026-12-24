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

## Update 2026-12-21: fork + CI (reported by the project owner's other AI; tags: [CLAIM] unless noted)
- Boot-chain repo `ibralyam/A50-UEFI` main `ec3fba5e96e9ce93f3e636f15f6f39ded781eaf2`; CI run 50639150083 test/stage0/edk2 OK. CI's `a50-edk2` artifact is an independent build, NOT the zip tested on the phone.
- Kernel fork `ibralyam/android_kernel_samsung_exynos9610_mint`, branch `a50-linux` @ `1a480fdbdd1dd706eaf8297efd202ba99140f199` (fork of FreshROMs/..._mint, HEAD ~Nov 2025, **not** "Beta 1413"). Workflow `a50-linux-kernel.yml`, run 50611311869 success (~11m45s). Artifact `a50-linux-kernel-1` = Image, config-a50-linux.txt, version.txt, SHA256SUMS. We have NOT seen the Image or the config: contents UNKNOWN to us.
- Config delta (workflow-added): USER_NS, SYSVIPC, CGROUP_PIDS, CGROUP_DEVICE, OVERLAY_FS, VETH, BRIDGE, PSI, VT, VT_CONSOLE, FRAMEBUFFER_CONSOLE, NETFILTER_XT_MATCH_{ADDRTYPE,MULTIPORT,CGROUP}, NETFILTER_XT_TARGET_CHECKSUM, IP_NF_TARGET_MASQUERADE = y; ANDROID_PARANOID_NETWORK unset; binder devices kept. DRM stays off; DECON/Wi-Fi SLSI/Mali not checked.
- Consequence of PARANOID_NETWORK off: apt `sandbox=root` workaround becomes unnecessary (untested). VT/FBCON on: the console may now draw on fb0 (may interact with the DECON state, UNKNOWN).
- Risk [GUESS]: newer source => DECON/DSIM may differ from `dpu20.zip`; compare before concluding anything about the display.
- Reference build is the fork's `./build.sh --automated --device a50 --variant aosp --android 11 -p`. `scripts/build-kernel.sh` defaults now point to that repo/branch as a plain-make fallback (untested).
- Procedure: download the artifact yourself (the sandbox proxy blocks artifact hosts), then `IMAGE=Image SUMS=SHA256SUMS RAMDISK=<v72 cpio.gz> HEADER_FROM=hdr4k.bin OUT=v74-newkernel.zip bash scripts/make-chain.sh` (checks sha256, arm64 magic, text_offset 0x80000; refuses to overwrite). Do not overwrite v68. Flash one change at a time; AxionOS boot backup stays.
- Post-boot data: `ssh root@a50.local 'sh -s' < scripts/post-boot-test.sh > post-boot.txt` (`FB=1` also runs test-fb.sh).

## Cheip OS note [CLAIM from `docs/PORTING.md` of cheipstudio-cmyk/cheip-os; we have not read it]
"Downstream (vendor) kernels can't run the shell: it needs DRM/KMS and a Mesa GPU driver." Needs a mainline-ish kernel. The earlier "22+ patches" figure for `xiaomi-sky` is NOT verified (only kernel/0003, 0007, 0014 seen). So the Cheip shell cannot run on this downstream 4.14 (CONFIG_DRM off [VERIFIED for the AxionOS kernel]); "Slint to fb0" would be our own shell, not Cheip.

## Paths
A. Mint kernel + Ubuntu + own fbdev shell (now). B. Mint kernel + Waydroid, software render (after the screen works). C. Mainline 9610 + DRM + Cheip (years; see README).
