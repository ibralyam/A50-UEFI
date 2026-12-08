# Recovery / un-bricking

Key combos below are the commonly documented Samsung ones — confirm on your unit; they are **not** verified here.

| Situation | Action |
|---|---|
| Phone hung on the probe/UEFI screen | Hold **Vol Down + Power** ~7–10 s to force reboot (common Samsung behaviour) |
| Want TWRP | Power off, connect USB cable, wait for battery icon, then hold **Vol Up + Power** until the Samsung logo, keep Vol Up until TWRP (pattern described on the postmarketOS A50 page) — works only while `recovery` still holds TWRP |
| Put stock `boot` back | In TWRP: install `a50-RESTORE-stock-boot.zip` (generated when you build with `TEMPLATE_BOOTIMG`), **or** `adb push` your own backup from `/sdcard/A50-UEFI/` and `dd` it back, **or** Odin the stock AP tar |
| Totally stuck | Download mode (**Vol Up + Vol Down** while plugging USB) → Odin full stock firmware (AP/BL/CP/CSC) |

Rules this project follows:
1. The flasher only ever writes `boot` or `recovery`, backs up first, verifies by SHA-256, rolls back on mismatch.
2. Prefer flashing UEFI to **`boot`** and leaving TWRP in **`recovery`** — your rescue path stays intact.
3. Alternative (not default): put UEFI in `recovery` (`TARGET=recovery`) so Android boots normally and UEFI is on the recovery combo. You lose TWRP unless you reflash it; only do this once a second rescue path (Odin + stock firmware) is proven.
4. Keep the full stock firmware for SM-A505F on your PC before the first flash.
