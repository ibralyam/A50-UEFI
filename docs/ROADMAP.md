# ROADMAP — A50 Linux (kernel modern / mainline / Waydroid)
Tag: VERIFIED (device/web) · GUESS · TIDAK TAHU.

## Fakta
- VERIFIED(device): kernel 4.14.194 downstream, DRM off, USER_NS/OVERLAY_FS/VETH/BRIDGE off, ANDROID_BINDER_IPC=y.
- VERIFIED(web): postmarketOS samsung-a50 = "archived", mainline "no" (wiki.postmarketos.org/wiki/Samsung_Galaxy_A50_(samsung-a50)).
- VERIFIED(web): Exynos 9610 mainline "no"; hanya WIP patch di LKML (wiki.postmarketos.org/wiki/Samsung_Exynos_9610).
- VERIFIED(web): A51 (Exynos 9611) pmOS = downstream kernel, hanya boot internal storage + XFCE/console (gitlab pmaports linux-samsung-a51).
- VERIFIED(web): Mint kernel (TenSeventy7 / ezera23) = basis kernel A50 yang bisa di-build ulang.
- VERIFIED(web): Waydroid butuh binder (ANDROID_BINDER_IPC, BINDERFS), memfd (ashmem dihapus 5.18), PSI, loop, netfilter masquerade/checksum/comment (ebuild Gentoo waydroid).
- VERIFIED(web): Waydroid = Android userspace di container lewat namespaces (LWN 901459).
- GUESS: Mali-G72 butuh panfrost mainline (Bifrost) — belum dicek. Downstream GPU driver ada di kernel 4.14.

## Jalur
### A. Downstream 4.14 build ulang (REKOMENDASI, risiko rendah)
1. Ambil Mint source, build dengan config sekarang → harus identik (cek boot + audio).
2. Aktifkan: USER_NS, PID_NS, NET_NS, OVERLAY_FS, VETH, BRIDGE, NETFILTER (MASQUERADE, nft/iptables), BINDERFS, PSI, MEMFD, CGROUPS penuh.
3. Terapkan patch abox (nullskip) di source, bukan binary.
4. Hasil: Docker/LXC + Waydroid kandidat. Risiko: Waydroid LineageOS 13+ vs binder 4.14 (GUESS, perlu tes).
5. GPU: Waydroid butuh GL. Tanpa DRM → software render (lambat). Cek Mali kbase + Wayland compositor (TIDAK TAHU).

### B. Kernel 5.x/6.x downstream-backport (sedang)
- Banyak driver Samsung (abox, decon, fimc-is) hardcode ABI 4.14. Backport mahal. Tidak disarankan sebelum A selesai.

### C. Mainline (tinggi, jangka panjang)
- Belum ada SoC support 9610 di mainline. Contoh pola: Exynos 9810 (starlte) patchset di LKML (patchwork.kernel.org, v1–v4 Okt 2024).
- Butuh: DTS, clock, pinctrl, UFS, DWC3, panel DSI, ABOX (tanpa upstream), Mali panfrost.
- Realistis: puluhan bulan kerja. Mulai hanya jika A mentok.

## Blocker hardware (semua jalur)
Sensor (sensorhub OS load gagal), kamera (HAL proprietary), modem/RIL, Bluetooth (no node), deep suspend (hang), volume speaker, DRM/GPU.

## Urutan kerja
1. v82 launcher tes (sekarang).
2. Tarik Mint source → build ulang identik.
3. Config namespaces/overlay/veth/bridge → tes Docker.
4. Tes binder + Waydroid headless.
5. GPU path (kbase/Wayland atau software).
6. Selesaikan blocker: deep suspend, sensor, BT.
7. Evaluasi mainline.

## Sumber
- wiki.postmarketos.org/wiki/Samsung_Galaxy_A50_(samsung-a50)
- wiki.postmarketos.org/wiki/Samsung_Exynos_9610
- gitlab.postmarketos.org pmaports device/testing/linux-samsung-a51
- github.com/TenSeventy7/android_kernel_samsung_exynos9610_fresh
- patchwork.kernel.org Exynos9810 series
- lwn.net/Articles/901459; Gentoo waydroid ebuild (gpo.zugaina.org)
