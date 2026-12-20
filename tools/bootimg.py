#!/usr/bin/env python3
"""bootimg.py -- minimal Android boot.img (header v0/v1/v2) tool, stdlib only.

Sub-commands
  info    IMG                         print header fields (+ Samsung trailer / ramdisk / dtb sizes)
  unpack  IMG OUTDIR                  split into kernel/ramdisk/second/recovery_dtbo/dtb + header.json
  repack  --template IMG --kernel K -o OUT [--drop-ramdisk] [--cmdline S]
                                      REAL-DEVICE PATH: keep every header field of your own dump,
                                      swap only the kernel (and optionally drop the ramdisk).
  pack    (--header-from HDR4K | --conf device.conf) --kernel K -o OUT [--dummy-ramdisk]
                                      image from a real header (first 4 KiB of your partition) or,
                                      failing that, from device.conf defaults.
  chain   --stage0 BIN --payload FD -o OUT
                                      append a payload to stage0 and patch its A50CHAIN descriptor.

Header layout follows AOSP system/tools/mkbootimg/include/bootimg/bootimg.h
(boot_img_hdr_v0/v1/v2). v3/v4 (GKI) are rejected: not used by Android 9 era devices.
"""
import argparse, hashlib, json, os, struct, sys

MAGIC = b"ANDROID!"
SAMSUNG_TRAILER = b"SEANDROIDENFORCE"
CHAIN_MAGIC = b"A50CHAIN"

# magic, kernel_size, kernel_addr, ramdisk_size, ramdisk_addr, second_size, second_addr,
# tags_addr, page_size, header_version, os_version, name[16], cmdline[512], id[32], extra[1024]
V0 = struct.Struct("<8s10I16s512s32s1024s")
V1_EXT = struct.Struct("<IQI")      # recovery_dtbo_size, recovery_dtbo_offset, header_size
V2_EXT = struct.Struct("<IQ")       # dtb_size, dtb_addr
assert V0.size == 1632


def align(n, a):
    return (n + a - 1) // a * a


def parse_header(blob):
    """Header fields only (needs just the first page); sections are not touched."""
    if blob[:8] != MAGIC:
        raise SystemExit("not an Android boot image (missing ANDROID! magic)")
    if len(blob) < V0.size:
        raise SystemExit("header truncated")
    f = V0.unpack_from(blob, 0)
    h = dict(
        kernel_size=f[1], kernel_addr=f[2], ramdisk_size=f[3], ramdisk_addr=f[4],
        second_size=f[5], second_addr=f[6], tags_addr=f[7], page_size=f[8],
        header_version=f[9], os_version=f[10],
        name=f[11].split(b"\0")[0].decode("latin1"),
        cmdline=f[12].split(b"\0")[0].decode("latin1"),
        id=f[13].hex(),
        extra_cmdline=f[14].split(b"\0")[0].decode("latin1"),
        recovery_dtbo_size=0, recovery_dtbo_offset=0, header_size=V0.size,
        dtb_size=0, dtb_addr=0,
    )
    if h["header_version"] > 2:
        raise SystemExit("header_version %d (GKI) not supported" % h["header_version"])
    if h["header_version"] >= 1:
        h["recovery_dtbo_size"], h["recovery_dtbo_offset"], h["header_size"] = \
            V1_EXT.unpack_from(blob, V0.size)
    if h["header_version"] >= 2:
        h["dtb_size"], h["dtb_addr"] = V2_EXT.unpack_from(blob, V0.size + V1_EXT.size)
    if h["page_size"] not in (2048, 4096, 8192, 16384):
        raise SystemExit("implausible page_size %d" % h["page_size"])
    return h


def parse(blob):
    h = parse_header(blob)
    ps = h["page_size"]
    off = ps
    secs = {}
    for key in ("kernel", "ramdisk", "second"):
        n = h[key + "_size"]
        secs[key] = blob[off:off + n]
        off += align(n, ps)
    if h["header_version"] >= 1:
        n = h["recovery_dtbo_size"]
        secs["recovery_dtbo"] = blob[off:off + n]
        off += align(n, ps)
    if h["header_version"] >= 2:
        n = h["dtb_size"]
        secs["dtb"] = blob[off:off + n]
        off += align(n, ps)
    tail = blob[off:]
    h["trailer"] = tail.rstrip(b"\0")[:64].decode("latin1") if tail.strip(b"\0") else ""
    h["samsung_trailer"] = blob.rstrip(b"\0").endswith(SAMSUNG_TRAILER)
    h["total_size"] = len(blob)
    return h, secs


def dummy_ramdisk():
    """Smallest valid initramfs (gzip'd empty newc cpio) so s-boot never sees ramdisk_size == 0."""
    name = b"TRAILER!!!\0"
    fields = [0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, len(name), 0]
    raw = b"070701" + b"".join(b"%08X" % v for v in fields) + name
    raw = raw.ljust(align(len(raw), 4), b"\0")
    import gzip
    return gzip.compress(raw, mtime=0)


def build(h, secs, samsung_trailer):
    ps = h["page_size"]
    ver = h["header_version"]
    kernel, ramdisk = secs.get("kernel", b""), secs.get("ramdisk", b"")
    second = secs.get("second", b"")
    dtbo, dtb = secs.get("recovery_dtbo", b""), secs.get("dtb", b"")
    sha = hashlib.sha1()
    for blob in (kernel, ramdisk, second) + ((dtbo,) if ver >= 1 else ()) + ((dtb,) if ver >= 2 else ()):
        sha.update(blob)
        sha.update(struct.pack("<I", len(blob)))
    ident = sha.digest().ljust(32, b"\0")
    cmd = h["cmdline"].encode("latin1")
    extra = h.get("extra_cmdline", "").encode("latin1")
    if len(cmd) > 511:                      # spill into extra_cmdline like mkbootimg
        cmd, extra = cmd[:511], cmd[511:] + extra
    if len(extra) > 1023:
        raise SystemExit("cmdline too long")
    hdr = V0.pack(MAGIC, len(kernel), h["kernel_addr"], len(ramdisk), h["ramdisk_addr"],
                  len(second), h["second_addr"], h["tags_addr"], ps, ver, h["os_version"],
                  h["name"].encode("latin1")[:15], cmd, ident, extra)
    if ver >= 1:
        hdr += V1_EXT.pack(len(dtbo), h.get("recovery_dtbo_offset", 0),
                           V0.size + V1_EXT.size + (V2_EXT.size if ver >= 2 else 0))
    if ver >= 2:
        hdr += V2_EXT.pack(len(dtb), h["dtb_addr"])
    out = hdr.ljust(ps, b"\0")
    for blob in (kernel, ramdisk, second) + ((dtbo,) if ver >= 1 else ()) + ((dtb,) if ver >= 2 else ()):
        out += blob.ljust(align(len(blob), ps), b"\0")
    if samsung_trailer:
        out += SAMSUNG_TRAILER
    return out


def hexint(s):
    return int(s, 0)


def read_conf(path):
    conf = {}
    for line in open(path):
        line = line.split("#", 1)[0].strip()
        if "=" in line:
            k, v = line.split("=", 1)
            conf[k.strip()] = v.strip()
    return conf


def cmd_info(a):
    blob = open(a.img, "rb").read()
    h, secs = parse(blob)
    base_guess = h["kernel_addr"] - 0x8000
    for k in ("kernel_size", "ramdisk_size", "second_size", "recovery_dtbo_size", "dtb_size"):
        print("%-20s %d (0x%x)" % (k, h[k], h[k]))
    for k in ("kernel_addr", "ramdisk_addr", "second_addr", "tags_addr", "dtb_addr"):
        print("%-20s 0x%08x" % (k, h[k]))
    for k in ("page_size", "header_version", "header_size", "os_version", "total_size"):
        print("%-20s %s" % (k, h[k] if k != "os_version" else hex(h[k])))
    print("%-20s %r" % ("name", h["name"]))
    print("%-20s %r" % ("cmdline", h["cmdline"] + h["extra_cmdline"]))
    print("%-20s %s" % ("samsung_trailer", h["samsung_trailer"]))
    print("%-20s %r" % ("trailing_bytes", h["trailer"]))
    k = secs["kernel"]
    is_img = len(k) > 64 and k[56:60] == b"ARM\x64"
    print("%-20s %s" % ("kernel_is_arm64_Image", is_img))
    print("%-20s %s" % ("kernel_gzip", k[:2] == b"\x1f\x8b"))
    print("# offsets if base=0x%08x: kernel_off=0x%x ramdisk_off=0x%x tags_off=0x%x" % (
        base_guess, h["kernel_addr"] - base_guess, h["ramdisk_addr"] - base_guess,
        h["tags_addr"] - base_guess))


def cmd_unpack(a):
    blob = open(a.img, "rb").read()
    h, secs = parse(blob)
    os.makedirs(a.outdir, exist_ok=True)
    for name, data in secs.items():
        if data:
            open(os.path.join(a.outdir, name), "wb").write(data)
    json.dump(h, open(os.path.join(a.outdir, "header.json"), "w"), indent=2)
    print("unpacked ->", a.outdir, sorted(n for n, d in secs.items() if d))


def cmd_repack(a):
    blob = open(a.template, "rb").read()
    h, secs = parse(blob)
    secs["kernel"] = open(a.kernel, "rb").read()
    if a.drop_ramdisk:
        secs["ramdisk"] = b""
    if a.cmdline is not None:
        h["cmdline"], h["extra_cmdline"] = a.cmdline, ""
    out = build(h, secs, h["samsung_trailer"])
    open(a.output, "wb").write(out)
    print("repacked %s: %d bytes, samsung_trailer=%s, header_version=%d, page_size=%d" % (
        a.output, len(out), h["samsung_trailer"], h["header_version"], h["page_size"]))


def cmd_pack(a):
    if not a.header_from and not a.conf:
        raise SystemExit("pack needs --header-from or --conf")
    if a.header_from:
        h = parse_header(open(a.header_from, "rb").read(4096))
        h["name"] = ""
        if a.cmdline is not None:
            h["cmdline"], h["extra_cmdline"] = a.cmdline, ""
        h["recovery_dtbo_size"] = 0
        h["dtb_addr"] = h.get("dtb_addr", 0)
        trailer = a.samsung_trailer
        src = "header copied from %s" % a.header_from
    else:
        c = read_conf(a.conf)
        base = hexint(c["BOOTIMG_BASE"])
        h = dict(kernel_addr=base + hexint(c["BOOTIMG_KERNEL_OFFSET"]),
                 ramdisk_addr=base + hexint(c["BOOTIMG_RAMDISK_OFFSET"]),
                 second_addr=base + 0x00f00000, tags_addr=base + hexint(c["BOOTIMG_TAGS_OFFSET"]),
                 page_size=int(c["BOOTIMG_PAGESIZE"]), header_version=int(c["BOOTIMG_HEADER_VERSION"]),
                 os_version=0, name="", cmdline=c.get("BOOTIMG_CMDLINE", ""), extra_cmdline="",
                 dtb_addr=0, recovery_dtbo_offset=0)
        trailer = c.get("BOOTIMG_SAMSUNG_TRAILER", "0") == "1" or a.samsung_trailer
        src = "header from device.conf"
    ramdisk = open(a.ramdisk, "rb").read() if a.ramdisk else (dummy_ramdisk() if a.dummy_ramdisk else b"")
    secs = {"kernel": open(a.kernel, "rb").read(), "ramdisk": ramdisk, "second": b""}
    out = build(h, secs, trailer)
    open(a.output, "wb").write(out)
    if not a.header_from:
        sys.stderr.write("NOTE: header values come from device.conf; prefer --header-from <partition dump>.\n")
    print("packed %s: %d bytes (%s, ramdisk=%dB, samsung_trailer=%s)" % (a.output, len(out), src, len(ramdisk), trailer))


def cmd_chain(a):
    stage0 = bytearray(open(a.stage0, "rb").read())
    payload = open(a.payload, "rb").read()
    pos = stage0.find(CHAIN_MAGIC)
    if pos < 0 or stage0.find(CHAIN_MAGIC, pos + 1) >= 0:
        raise SystemExit("A50CHAIN descriptor not found exactly once in stage0")
    off = align(len(stage0), 4096)
    struct.pack_into("<II", stage0, pos + 8, off, len(payload))
    out = bytes(stage0).ljust(off, b"\0") + payload
    if a.linux:
        # [ ... payload ][pad to 4 KiB][ "A50LINUX" u32 size u32 0 ... (4 KiB page) ][ arm64 Image ]; found by A50LinuxBoot.efi scanning RAM
        img = open(a.linux, "rb").read()
        if img[0x38:0x3c] != b"ARM\x64":
            raise SystemExit("--linux file is not an arm64 Image (no ARM\\x64 magic at 0x38)")
        out = out.ljust(align(len(out), 4096), b"\0")
        out += (b"A50LINUX" + struct.pack("<II", len(img), 0)).ljust(4096, b"\0") + img
    open(a.output, "wb").write(out)
    print("chain image %s: stage0=%d payload=%d @0x%x total=%d" % (
        a.output, len(stage0), len(payload), off, len(out)))


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    s = p.add_subparsers(dest="cmd", required=True)
    x = s.add_parser("info"); x.add_argument("img"); x.set_defaults(f=cmd_info)
    x = s.add_parser("unpack"); x.add_argument("img"); x.add_argument("outdir"); x.set_defaults(f=cmd_unpack)
    x = s.add_parser("repack"); x.add_argument("--template", required=True)
    x.add_argument("--kernel", required=True); x.add_argument("-o", "--output", required=True)
    x.add_argument("--drop-ramdisk", action="store_true"); x.add_argument("--cmdline")
    x.set_defaults(f=cmd_repack)
    x = s.add_parser("pack"); x.add_argument("--conf")
    x.add_argument("--header-from", help="any file whose first 4 KiB is a real boot/recovery header (e.g. a50-boot-hdr4k.bin)")
    x.add_argument("--kernel", required=True); x.add_argument("-o", "--output", required=True)
    x.add_argument("--ramdisk"); x.add_argument("--dummy-ramdisk", action="store_true")
    x.add_argument("--samsung-trailer", action="store_true"); x.add_argument("--cmdline")
    x.set_defaults(f=cmd_pack)
    x = s.add_parser("chain"); x.add_argument("--stage0", required=True)
    x.add_argument("--payload", required=True); x.add_argument("-o", "--output", required=True)
    x.add_argument("--linux", help="arm64 Image to append after the payload (booted by A50LinuxBoot.efi)")
    x.set_defaults(f=cmd_chain)
    a = p.parse_args()
    a.f(a)


if __name__ == "__main__":
    main()
