# Kernel config (device, /proc/config.gz)

Source: `kernel/config-a50.txt`, read from the running kernel. Header says 4.14.113; running kernel reports 4.14.194.

## Present
- ARM64, 4K pages, VA 39, NR_CPUS 8, PREEMPT, HZ 250
- SOC_EXYNOS9610, EXYNOS_DPU20, EXYNOS_DPP, EXYNOS_MIPI_DSIM, panel EA8076_A50
- GPU: Mali Bifrost r26p0 (CONFIG_MALI_BIFROST_R26P0_R, MALI_MIDGARD), platform exynos
- ION (system, carveout, CMA, HPA heaps), DMA_BUF, SYNC_FILE, SW_SYNC
- ANDROID_BINDER_IPC, BINDER_DEVICES="binder,hwbinder,vndbinder", ASHMEM, LMK
- NAMESPACES, UTS_NS, PID_NS, NET_NS; CGROUPS, MEMCG, CPUSETS, CGROUP_SCHED, CGROUP_FREEZER, CGROUP_BPF
- NETFILTER, NF_NAT, MASQUERADE, REDIRECT, XT conntrack/comment/state/mark, TUN, PPP
- SECCOMP_FILTER, SELINUX, F2FS, EXT4, FUSE, SDFAT, CONFIGFS, PSTORE_RAM
- USB gadget: configfs, ACM, NCM, RNDIS, FFS, MTP, PTP
- Sound: ABOX, TFA9872, RT5665, CS35L41, SND_USB_AUDIO
- Wi-Fi/BT/FM: SCSC (mx140), SCSC_BT, SCSC_ANT
- Camera: FIMC_IS2 v6.10, sensors 2X5, 4HA, IMX576, GC5035
- Sensors: SENSORS_SSP_A50 (ICM42605M, AK09918C, STK3X3X, TCS3701), TC3XXK grip
- Display debug: DEBUG_SNAPSHOT, SEC_DEBUG, LAST_KMSG
- Security hypervisor: CONFIG_UH, UH_RKP, RKP_KDP, UH_LKMAUTH, UH_LKM_BLOCK
- Wireless: CFG80211, no MAC80211

## Absent (blockers)
| Option | Needed for |
|---|---|
| USER_NS | LXC unprivileged, Docker rootless, Waydroid |
| OVERLAY_FS | Docker, LXC |
| VETH, BRIDGE | Docker, LXC, Waydroid network |
| FHANDLE | systemd |
| SYSVIPC, POSIX_MQUEUE | Docker, many daemons |
| CGROUP_DEVICE, CGROUP_PIDS, BLK_CGROUP, CFS_BANDWIDTH | Docker, LXC |
| NETFILTER_XT_MATCH_ADDRTYPE, MULTIPORT, TARGET_CHECKSUM | Docker, Waydroid iptables |
| BINFMT_MISC | qemu-user, foreign binaries |
| DRM | Wayland compositors with GPU |
| DEVMEM | /dev/mem debugging |
| BT, RFKILL | Bluetooth userspace |
| MAC80211 | not required, vendor cfg80211 driver used |
| PSI, BINDERFS | do not exist in 4.14 |

## Waydroid assessment
- binder + ashmem present: satisfied.
- USER_NS, VETH, BRIDGE, OVERLAY_FS, netfilter extras: missing, buildable.
- GPU: Mali kbase present, no DRM, so Wayland compositor with GL needs a framebuffer-based path. UNKNOWN.
- Samsung uH/RKP present; effect on binder/containers UNKNOWN.

## Rebuild
`kernel/a50-extra.config` is merged over `kernel/config-a50.txt` by `.github/workflows/kernel-build.yml`.
