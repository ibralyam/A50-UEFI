# Panduan tes A50: dari checkpoint terakhir (a50-fb v71) sampai kernel baru

Tag: [VERIFIED] sudah terbukti di HP, [GUESS] dugaan, TIDAK TAHU = belum ada data.
Satu langkah, satu variabel. Kalau sebuah langkah gagal, berhenti, kirim outputnya, jangan lanjut.

## ATURAN KESELAMATAN (berlaku di semua langkah)
- Backup boot AxionOS di `/sdcard/A50-UEFI/` JANGAN dihapus.
- Recovery: tahan Power + Vol Down, masuk TWRP, restore backup boot AxionOS, balik ke Android.
- Jangan pernah menulis langsung ke `/dev/sd*`.
- Zip masuk ke HP dengan `adb push` ke `/sdcard/`, BUKAN MTP (MTP pernah membuat file 0 byte).
- Jangan bagikan serial, IMEI, MAC, bdaddr, `androidboot.*`, dan jangan pernah menulis Wi-Fi password di chat atau file.

## BAHAN (semua ada di folder kit ini; cek hash dengan SHA256SUMS.txt)
| File | Fungsi |
|---|---|
| `a50-fb-v71` | tool gambar framebuffer (versi `u` = FBIOBLANK nilai 0). JANGAN pakai v69 |
| `a50-fbinfo` | baca info fb, read-only |
| `test-fb.sh` | tes layar bertahap (gambar, unblank, unblank+pan) |
| `post-boot-test.sh` | kumpulkan data pasca-boot (tersensor) |
| `collect-linux-dump.sh` | dump besar (dmesg, config, iomem, dll) |
| `read-pstore-twrp.sh` | di TWRP, ambil pstore + last_kmsg setelah crash |
| `send-file.ps1`, `term.ps1` | kirim file ke HP dan terminal, lewat USB serial |
| `v73-panic5-pstore.zip` | zip flash: kernel lama AxionOS + userland v72 + `panic=5` |
Di laptop butuh: Windows PowerShell, adb, driver serial (COM28 pernah dipakai; port bisa beda, cek Device Manager).
Taruh semua di `C:\a50\`.

## TAHAP 0: pastikan posisi HP sekarang
0.1 Pastikan HP sedang boot via chain kita (UEFI menu, "Boot Linux", Ubuntu/Alpine naik). Kalau baru dinyalakan: Boot Linux dari menu UEFI.
0.2 Di laptop: Device Manager, cari "USB Serial Device (COMxx)" VID 1D6B. Catat nomornya (di bawah dipakai COM28; ganti kalau beda).
0.3 Buka terminal: `cd C:\a50` lalu `.\term.ps1 -Port COM28`. Tekan Enter, harus muncul prompt shell. Keluar: Ctrl+].
Versi yang sedang jalan di HP (v68 / v72 / lain): TIDAK TAHU, tidak masalah untuk tahap 1.
Pastikan autostart layar tidak jalan: flag `/data/a50/no-screen` sebaiknya ada (kamu sudah membuatnya lewat TWRP).

## TAHAP 1: tes layar, pada boot yang sedang jalan (tanpa flash)
1.1 Kirim file (tutup term.ps1 dulu; satu program per COM port):
```
.\send-file.ps1 -Port COM28 -File C:\a50\a50-fb-v71 -Dest /tmp/a50-fb
.\send-file.ps1 -Port COM28 -File C:\a50\a50-fbinfo -Dest /tmp/a50-fbinfo
.\send-file.ps1 -Port COM28 -File C:\a50\test-fb.sh -Dest /tmp/test-fb.sh
```
Cek: hash "Device says: HASH:..." harus sama dengan hash file di SHA256SUMS.txt. Beda = kirim ulang.
Kalau file hasil unduhan namanya `a50-fb-v71.dat`, pakai nama itu di `-File`; isinya sama.
1.2 Buka terminal lagi: `.\term.ps1 -Port COM28`, lalu:
```
chmod +x /tmp/a50-fb /tmp/a50-fbinfo
mount -t debugfs none /sys/kernel/debug 2>/dev/null
ls -l /dev/fb0
```
`/dev/fb0` harus ada. Kalau tidak: berhenti, kirim output `ls /dev | grep fb` dan `dmesg | tail -50`.
1.3 Jalankan: `sh /tmp/test-fb.sh`
- Langkah 1 (gambar saja): aman. Langkah 2 (`u`): unblank, ini yang pertama kali memicu bring-up DECON. Langkah 3 (`u p`): unblank + pan.
- Lihat layar fisik tiap langkah dan catat: berubah / tidak, tulisan muncul / tidak.
- Salin SEMUA output terminal ke file (mis. `tes-fb.txt`).
1.4 Hasil yang mungkin:
- Layar menampilkan teks `STEPn ...` = berhasil. Kirim output, lanjut tahap 2.
- Tidak berubah, tidak crash = kirim output (terutama `event0` dan baris `px`).
- HP reboot/hang = catat baris `STEP` terakhir. Tahan Power + Vol Down, masuk TWRP, lalu:
  `adb shell cat /proc/last_kmsg > klog.txt` dan kirim `klog.txt` + nama langkah. Sebelum boot lagi pastikan `no-screen` masih ada.
Hasil tes ini sekarang: TIDAK TAHU.

## TAHAP 2: touch dan data pasca-boot (masih boot yang sama, kecuali tahap 1 crash)
2.1 `cat /proc/bus/input/devices` (cari nama touchscreen, catat `eventN`).
2.2 `cat /dev/input/eventN | od -tx1 | head`, sentuh layar. Keluar: Ctrl+C. Ada output = touch kirim event.
2.3 Dump (kalau SSH jalan di jaringan yang sama):
```
ssh root@a50.local 'sh -s' < C:\a50\post-boot-test.sh > post-boot.txt
ssh root@a50.local 'sh -s' < C:\a50\collect-linux-dump.sh > a50-linux-dump.txt
```
Kalau SSH belum nyambung, kirim `post-boot-test.sh` lewat `send-file.ps1` ke `/tmp/` lalu jalankan `sh /tmp/post-boot-test.sh > /tmp/pb.txt` dan salin isinya. Boleh dilewati dulu.

## TAHAP 3: flash v73 (kernel lama, hanya `panic=5`)
3.1 Di laptop: `adb push C:\a50\v73-panic5-pstore.zip /sdcard/`
3.2 HP masuk TWRP, Install, pilih zip, flash. Flasher otomatis membuat backup boot ke `/sdcard/A50-UEFI/` dulu dan memverifikasi SHA-256.
3.3 Reboot, UEFI menu, Boot Linux, tunggu COM muncul. Hasil boot v73: TIDAK TAHU. Kalau tidak naik: TWRP, restore boot AxionOS (atau flash zip v68 yang dulu), lalu kirim `klog.txt`.
3.4 Opsional uji pstore: hanya kalau kamu sengaja memicu panic. Jangan memicu panic di HP tanpa alasan. Setelah crash apa pun, di TWRP: `adb push read-pstore-twrp.sh /tmp/` lalu `adb shell sh /tmp/read-pstore-twrp.sh`.

## TAHAP 4: kernel baru (hanya setelah tahap 1 sampai 3 beres)
4.1 Unduh artifact `a50-linux-kernel-1` dari tab Actions fork kamu (berisi Image, config-a50-linux.txt, version.txt, SHA256SUMS). Sandbox saya tidak bisa mengunduhnya.
4.2 Kirim ke saya `version.txt`, `SHA256SUMS`, dan `config-a50-linux.txt` (atau seluruh Image). Saya periksa dulu, belum flash.
4.3 Saya bangun zip v74 dengan `scripts/make-chain.sh` (cek sha256, magic arm64, text_offset 0x80000).
4.4 Flash v74 dengan cara yang sama seperti 3.1 sampai 3.3. Jangan menimpa v68.
4.5 Setelah boot: `sh /tmp/post-boot-test.sh` (FB=1 kalau mau tes layar) dan kirim hasilnya.
Catatan: kernel baru mengaktifkan `VT` dan `FRAMEBUFFER_CONSOLE`; console bisa mulai menggambar di fb0. Efeknya pada layar TIDAK TAHU.

## Yang saya butuhkan dari kamu
1. Output `test-fb.sh` + apakah layar berubah di langkah mana (+ `klog.txt` jika reboot).
2. Hasil touch (ada event / tidak).
3. `post-boot.txt` / `a50-linux-dump.txt` (jika bisa).
4. Apakah v73 boot sampai serial.
5. Untuk tahap 4: `version.txt`, `SHA256SUMS`, config.
