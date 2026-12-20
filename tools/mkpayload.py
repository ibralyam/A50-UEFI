#!/usr/bin/env python3
"""payload = shim(4 KiB: code + minimal DTB) + A50_EFI.fd  ->  the blob stage0 copies to CHAIN_LOAD_ADDR.
usage: mkpayload.py A50_EFI.fd OUT.bin [--mem-base 0x88000000 --mem-size 0x30000000]"""
import argparse, os, subprocess, sys, tempfile
here = os.path.dirname(os.path.abspath(__file__)); root = os.path.dirname(here)
ap = argparse.ArgumentParser(); ap.add_argument("fd"); ap.add_argument("out")
ap.add_argument("--mem-base", default="0x88000000"); ap.add_argument("--mem-size", default="0x30000000")
a = ap.parse_args()
fd = open(a.fd, "rb").read()
if fd[0x38:0x3C] != b"ARM\x64":
    sys.exit("FD has no arm64 Image magic at 0x38: not an ArmVirt-style relocatable FD")
with tempfile.TemporaryDirectory() as t:
    dtb = os.path.join(t, "shim.dtb")
    subprocess.check_call([sys.executable, os.path.join(here, "mkfdt.py"), dtb, "--mem-base", a.mem_base, "--mem-size", a.mem_size], stdout=subprocess.DEVNULL)
    o = os.path.join(t, "shim.o"); e = os.path.join(t, "shim.elf"); b = os.path.join(t, "shim.bin")
    subprocess.check_call(["clang", "--target=aarch64-none-elf", "-c", '-DSHIM_DTB="%s"' % dtb, os.path.join(root, "platform/A50Pkg/Shim/shim.S"), "-o", o])
    subprocess.check_call(["ld.lld", "-nostdlib", "-Ttext=0", "-o", e, o])
    subprocess.check_call(["llvm-objcopy", "-O", "binary", e, b])
    shim = open(b, "rb").read()
if len(shim) != 0x1000:
    sys.exit("shim is %d bytes, expected 4096" % len(shim))
open(a.out, "wb").write(shim + fd)
print("payload %s: shim 4096 + FD %d = %d bytes" % (a.out, len(fd), 4096 + len(fd)))
