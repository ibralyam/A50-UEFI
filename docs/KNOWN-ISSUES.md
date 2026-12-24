# Known issues / open questions
1. Display from Linux: see DISPLAY.md; unconfirmed fix.
2. Touch: UNKNOWN (`/dev/input/event4` not verified as the touchscreen).
3. UFS DMA in UEFI: data commands complete but SBFES set and buffer stays zero; NOP OUT never completes. Parked.
4. USB networking: RNDIS Code 10; NCM host→device frames dropped. Serial + Wi-Fi used.
5. Wi-Fi at the time of last check: wlan0 NO-CARRIER/SCANNING on a different network than the laptop; unresolved.
6. `a50-wifi-add` earlier wrote placeholder networks (`NAMA_SSID_SEKOLAH`); remove with `a50-wifi-add -d "SSID"`.
7. v72 (wifi.txt + avahi), `sync-wifi.ps1`, `a50-hotspot.ps1`: untested.
8. CPU cluster labelling mismatch (cpuinfo vs DT).
9. CI never run; shellcheck never run; `stage0/test/sample.dtb` (Samsung live DTB) is not tracked; `make test` now falls back to a synthetic fixture (`tests/gen_sample_dtb.py`, 5 RAM + 19 reserved, made-up addresses). Remote CI reportedly skips fdt_test instead: both changes touch stage0/Makefile, expect a merge conflict.
10. Privacy: never share serial/IMEI/MAC/bdaddr/androidboot.*; never commit Wi-Fi credentials.
11. Reports corrected: px[0]=0 in fbinfo was not an anomaly (probe after reboot); binder devices ARE configured; MODULES=y but none loaded.
