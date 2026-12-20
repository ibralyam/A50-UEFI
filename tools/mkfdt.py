#!/usr/bin/env python3
"""Build the tiny device tree handed to the EDK2 FD (no dtc needed).

Why not pass s-boot's own 218 KB DTB? ArmVirt's PrePi copies the DTB into the 32 KiB space after the
Linux-style image header of the FD, and it takes /memory from it; s-boot's memory node would put the UEFI
region on top of a reserved range. So the shim hands EDK2 this minimal tree instead (values from the
verified live DTB, see docs/PHASE0.md).

usage: mkfdt.py OUT.dtb [--mem-base 0x88000000 --mem-size 0x30000000]
"""
import struct, sys, argparse

FDT_BEGIN, FDT_END_NODE, FDT_PROP, FDT_END = 1, 2, 3, 9

class B:
    def __init__(self):
        self.s = bytearray(); self.strs = bytearray(); self.off = {}
    def _name(self, n):
        if n not in self.off:
            self.off[n] = len(self.strs); self.strs += n.encode() + b"\0"
        return self.off[n]
    def begin(self, name):
        self.s += struct.pack(">I", FDT_BEGIN) + name.encode() + b"\0"
        while len(self.s) % 4: self.s += b"\0"
    def end(self): self.s += struct.pack(">I", FDT_END_NODE)
    def prop(self, name, data=b""):
        self.s += struct.pack(">III", FDT_PROP, len(data), self._name(name)) + data
        while len(self.s) % 4: self.s += b"\0"
    def u32(self, name, *v): self.prop(name, b"".join(struct.pack(">I", x) for x in v))
    def u64s(self, name, *v):
        self.prop(name, b"".join(struct.pack(">II", x >> 32, x & 0xFFFFFFFF) for x in v))
    def str(self, name, v): self.prop(name, v.encode() + b"\0")
    def blob(self):
        body = bytes(self.s) + struct.pack(">I", FDT_END)
        hdr = 40; rsv = b"\0" * 16                       # one empty reserve entry
        off_rsv = hdr; off_struct = off_rsv + len(rsv); off_str = off_struct + len(body)
        total = off_str + len(self.strs)
        return struct.pack(">IIIIIIIIII", 0xD00DFEED, total, off_struct, off_str, off_rsv, 17, 16, 0,
                           len(self.strs), len(body)) + rsv + body + bytes(self.strs)

def build(mem_base, mem_size):
    b = B()
    b.begin("")
    b.u32("#address-cells", 2); b.u32("#size-cells", 2)
    b.str("compatible", "a50,uefi-shim")
    b.str("model", "Samsung Galaxy A50 (SM-A505F) UEFI shim")
    b.begin("chosen"); b.end()
    b.begin("memory@%x" % mem_base)
    b.str("device_type", "memory"); b.u64s("reg", mem_base, mem_size)
    b.end()
    # GICv2: distributor + CPU interface, exactly as in the live DTB (interrupt-controller@12300000)
    b.begin("interrupt-controller@12301000")
    b.str("compatible", "arm,cortex-a15-gic")
    b.u32("#interrupt-cells", 3); b.prop("interrupt-controller")
    b.u64s("reg", 0x12301000, 0x1000, 0x12302000, 0x1000)
    b.u32("phandle", 1)
    b.end()
    # Architected timer: PPIs sec=13 (0xd), non-sec=14 (0xe), virt=11 (0xb), hyp=10 (0xa), level-low, as in the live DTB
    b.begin("timer")
    b.str("compatible", "arm,armv8-timer")
    b.u32("interrupts", 1, 13, 0xff08, 1, 14, 0xff08, 1, 11, 0xff08, 1, 10, 0xff08)
    b.u32("clock-frequency", 26000000)
    b.end()
    b.end()
    return b.blob()

if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("out")
    ap.add_argument("--mem-base", type=lambda x: int(x, 0), default=0x88000000)
    ap.add_argument("--mem-size", type=lambda x: int(x, 0), default=0x30000000)
    a = ap.parse_args()
    d = build(a.mem_base, a.mem_size)
    open(a.out, "wb").write(d)
    print("wrote %s (%d bytes)" % (a.out, len(d)))
