#!/usr/bin/env python3
"""Synthetic stand-in for the (untracked) Samsung live DTB: 5 RAM entries + 19 reserved entries, made-up addresses.
usage: gen_sample_dtb.py OUT.dtb   (used by stage0/Makefile when test/sample.dtb is absent)"""
import sys, os
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
from mkfdt import B
b = B(); b.begin("")
b.u32("#address-cells", 2); b.u32("#size-cells", 2)
b.begin("memory@80000000"); b.str("device_type", "memory")
b.u64s("reg", *[x for i in range(5) for x in (0x80000000 + i * 0x20000000, 0x10000000)]); b.end()
b.begin("reserved-memory"); b.u32("#address-cells", 2); b.u32("#size-cells", 2); b.prop("ranges")
for i in range(19):
    b.begin("res%d@%x" % (i, 0xE0000000 + i * 0x100000)); b.u64s("reg", 0xE0000000 + i * 0x100000, 0x80000); b.end()
b.end(); b.end()
open(sys.argv[1], "wb").write(b.blob())
