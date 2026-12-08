import gzip, importlib.util, os, struct, subprocess, sys, tempfile, unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def load_mod(name, rel):
    spec = importlib.util.spec_from_file_location(name, os.path.join(ROOT, rel))
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


bi = load_mod("bootimg", "tools/bootimg.py")
fd = load_mod("fdtdump", "tools/fdtdump.py")


def make_fdt(bootargs: bytes) -> bytes:
    """Minimal valid FDT: / { model = "x"; chosen { bootargs = ...; }; }"""
    strings = b"model\0bootargs\0"
    off_model, off_bootargs = 0, 6
    def prop(nameoff, val):
        return struct.pack(">III", 3, len(val), nameoff) + val + b"\0" * (-len(val) % 4)
    def begin(name):
        n = name + b"\0"
        return struct.pack(">I", 1) + n + b"\0" * (-len(n) % 4)
    st = (begin(b"") + prop(off_model, b"x\0") + begin(b"chosen") + prop(off_bootargs, bootargs + b"\0")
          + struct.pack(">I", 2) + struct.pack(">I", 2) + struct.pack(">I", 9))
    hdr_size = 40
    off_mem = hdr_size + 16          # empty reserve map (one 16-byte terminator entry)
    off_struct = off_mem
    off_strings = off_struct + len(st)
    total = off_strings + len(strings)
    hdr = struct.pack(">10I", 0xD00DFEED, total, off_struct, off_strings, off_mem, 17, 16, 0,
                      len(strings), len(st))
    return hdr + b"\0" * 16 + st + strings


class Fdt(unittest.TestCase):
    def test_parse_and_prop(self):
        blob = make_fdt(b"console=ram androidboot.serialno=ABC123XYZ foo=1")
        nodes, props = fd.load(blob)
        self.assertEqual(nodes, ["/", "/chosen"])
        self.assertIn(b"serialno", props["/chosen"]["bootargs"])

    def test_scrub_masks_ids_keeps_layout(self):
        args = (b"a=1 androidboot.serialno=RR8M606VZZR androidboot.ap_serial=0x12D6CECA9C06 "
                b"androidboot.em.did=2012d6ceca9c0611 androidboot.hardware=exynos9610")
        blob = make_fdt(args)
        out = fd.scrub(blob)
        self.assertEqual(len(out), len(blob))
        for secret in (b"RR8M606VZZR", b"12D6CECA9C06", b"2012d6ceca9c0611"):
            self.assertNotIn(secret, out)
        self.assertIn(b"androidboot.hardware=exynos9610", out)       # non-secret untouched
        fd.load(out)                                                  # still a valid FDT

    def test_rejects_non_fdt(self):
        with self.assertRaises(SystemExit):
            fd.load(b"\0" * 64)


class PackFromHeader(unittest.TestCase):
    def _template(self):
        h = dict(kernel_addr=0x10008000, ramdisk_addr=0, second_addr=0, tags_addr=0x10000100,
                 page_size=2048, header_version=1, os_version=0x18000169, name="",
                 cmdline="androidboot.selinux=permissive", extra_cmdline="", dtb_addr=0,
                 recovery_dtbo_offset=0)
        return bi.build(h, dict(kernel=b"K" * 3000, ramdisk=b"R" * 100, second=b"", recovery_dtbo=b""), False)

    def test_header_only_parse_needs_just_first_page(self):
        blob = self._template()
        h = bi.parse_header(blob[:4096])
        self.assertEqual((h["kernel_addr"], h["tags_addr"], h["page_size"]), (0x10008000, 0x10000100, 2048))

    def test_pack_header_from_with_dummy_ramdisk(self):
        with tempfile.TemporaryDirectory() as d:
            hdr, k, o = (os.path.join(d, n) for n in ("hdr.bin", "k.bin", "o.img"))
            open(hdr, "wb").write(self._template()[:4096])
            open(k, "wb").write(b"\0" * 5000)
            subprocess.check_call([sys.executable, "-I", os.path.join(ROOT, "tools", "bootimg.py"), "pack",
                                   "--header-from", hdr, "--dummy-ramdisk", "--kernel", k, "-o", o],
                                  stdout=subprocess.DEVNULL)
            h, s = bi.parse(open(o, "rb").read())
        self.assertEqual(h["os_version"], 0x18000169)
        self.assertEqual(h["cmdline"], "androidboot.selinux=permissive")
        self.assertEqual(len(s["kernel"]), 5000)
        self.assertFalse(h["samsung_trailer"])
        raw = gzip.decompress(s["ramdisk"])
        self.assertTrue(raw.startswith(b"070701") and b"TRAILER!!!" in raw)   # valid empty initramfs
        self.assertEqual(len(raw) % 4, 0)

    def test_pack_needs_a_header_source(self):
        with tempfile.TemporaryDirectory() as d:
            k = os.path.join(d, "k"); open(k, "wb").write(b"x")
            r = subprocess.run([sys.executable, "-I", os.path.join(ROOT, "tools", "bootimg.py"), "pack",
                                "--kernel", k, "-o", os.path.join(d, "o")], capture_output=True)
        self.assertNotEqual(r.returncode, 0)


if __name__ == "__main__":
    unittest.main()
