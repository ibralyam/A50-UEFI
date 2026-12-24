# kernel patch: abox_hw_params_fixup_helper NULL skip (EXPERIMENTAL, GUESS)
Image offset 18639604 (vaddr 0xffffff8009246af4): `ldur x8,[x9,#-240]` (F8510128) -> `ldur x8,[x9,#-208]` (F8530128).
Next insn `cbz x8, loop` then skips list entries whose [x9-208] is NULL (the crashing deref `ldr x0,[x8,#16]`, x8=0).
Side effect: the original `[x9-240]==0` skip test is dropped. Source: klog oops, pc=abox_hw_params_fixup_helper+0x830.
Base kernel sha256 aa0c47390aae3eb8...57ad
