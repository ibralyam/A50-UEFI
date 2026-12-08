import os, struct, subprocess, sys, tempfile, unittest, importlib.util

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
spec = importlib.util.spec_from_file_location("bootimg", os.path.join(ROOT, "tools", "bootimg.py"))
bi = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bi)

CONF = os.path.join(ROOT, "device", "a50", "device.conf")


def fake_template(version=1, trailer=True, page=2048):
    h = dict(kernel_addr=0x10008000, ramdisk_addr=0x11000000, second_addr=0x10f00000,
             tags_addr=0x10000100, page_size=page, header_version=version,
             os_version=0x12345678, name="SRPQA", cmdline="console=null androidboot.x=y",
             extra_cmdline="", dtb_addr=0x11f00000, recovery_dtbo_offset=0)
    secs = dict(kernel=b"K" * 5000, ramdisk=b"R" * 3000, second=b"",
                recovery_dtbo=b"D" * 100 if version >= 1 else b"",
                dtb=b"T" * 700 if version >= 2 else b"")
    return bi.build(h, secs, trailer), h, secs


class BootImg(unittest.TestCase):
    def test_header_sizes(self):
        self.assertEqual(bi.V0.size + bi.V1_EXT.size, 1648)
        self.assertEqual(bi.V0.size + bi.V1_EXT.size + bi.V2_EXT.size, 1660)

    def test_roundtrip_all_versions(self):
        for ver in (0, 1, 2):
            for page in (2048, 4096):
                blob, h, secs = fake_template(ver, True, page)
                h2, s2 = bi.parse(blob)
                self.assertEqual(h2["header_version"], ver)
                self.assertTrue(h2["samsung_trailer"])
                for k in ("kernel", "ramdisk"):
                    self.assertEqual(s2[k], secs[k], (ver, page, k))
                if ver >= 1:
                    self.assertEqual(s2["recovery_dtbo"], secs["recovery_dtbo"])
                if ver >= 2:
                    self.assertEqual(s2["dtb"], secs["dtb"])
                self.assertEqual(h2["header_size"], {0: 1632, 1: 1648, 2: 1660}[ver])

    def test_repack_preserves_everything_but_kernel(self):
        blob, h, secs = fake_template(2)
        with tempfile.TemporaryDirectory() as d:
            t, k, o = (os.path.join(d, n) for n in ("t.img", "k.bin", "o.img"))
            open(t, "wb").write(blob); open(k, "wb").write(b"NEWKERNEL" * 10)
            subprocess.check_call([sys.executable, os.path.join(ROOT, "tools", "bootimg.py"),
                                   "repack", "--template", t, "--kernel", k, "-o", o],
                                  stdout=subprocess.DEVNULL)
            h2, s2 = bi.parse(open(o, "rb").read())
        self.assertEqual(s2["kernel"], b"NEWKERNEL" * 10)
        self.assertEqual(s2["ramdisk"], secs["ramdisk"])
        self.assertEqual(s2["dtb"], secs["dtb"])
        for k in ("kernel_addr", "ramdisk_addr", "tags_addr", "os_version", "page_size",
                  "dtb_addr", "name", "cmdline"):
            self.assertEqual(h2[k], h[k], k)
        self.assertTrue(h2["samsung_trailer"])

    def test_no_trailer_when_template_has_none(self):
        blob, _, _ = fake_template(1, trailer=False)
        h2, _ = bi.parse(blob)
        self.assertFalse(h2["samsung_trailer"])

    def test_pack_from_conf(self):
        with tempfile.TemporaryDirectory() as d:
            k, o = os.path.join(d, "k.bin"), os.path.join(d, "o.img")
            open(k, "wb").write(b"\0" * 4096)
            subprocess.check_call([sys.executable, os.path.join(ROOT, "tools", "bootimg.py"),
                                   "pack", "--conf", CONF, "--kernel", k, "-o", o],
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            blob = open(o, "rb").read()
        h, s = bi.parse(blob)
        self.assertEqual(h["page_size"], 2048)
        self.assertEqual(h["kernel_addr"], 0x10008000)
        # device.conf: BOOTIMG_SAMSUNG_TRAILER=0 (neither boot nor recovery on the real phone has one)
        self.assertFalse(h["samsung_trailer"])
        self.assertEqual(len(s["kernel"]), 4096)

    def test_chain_patch(self):
        stage0 = b"\0" * 64 + bi.CHAIN_MAGIC + b"\0" * 8 + b"\0" * 100
        with tempfile.TemporaryDirectory() as d:
            s, p, o = (os.path.join(d, n) for n in ("s.bin", "p.fd", "o.bin"))
            open(s, "wb").write(stage0); open(p, "wb").write(b"UEFI" * 100)
            subprocess.check_call([sys.executable, os.path.join(ROOT, "tools", "bootimg.py"),
                                   "chain", "--stage0", s, "--payload", p, "-o", o],
                                  stdout=subprocess.DEVNULL)
            out = open(o, "rb").read()
        off, size = struct.unpack_from("<II", out, 72)
        self.assertEqual((off, size), (4096, 400))
        self.assertEqual(out[off:off + size], b"UEFI" * 100)

    def test_rejects_garbage_and_gki(self):
        with self.assertRaises(SystemExit):
            bi.parse(b"nope" * 1000)
        blob, _, _ = fake_template(1)
        bad = bytearray(blob); struct.pack_into("<I", bad, 40, 4)  # header_version=4
        with self.assertRaises(SystemExit):
            bi.parse(bytes(bad))

    def test_real_stage0_is_arm64_image(self):
        p = os.path.join(ROOT, "stage0", "build", "stage0.bin")
        if not os.path.exists(p):
            self.skipTest("stage0 not built")
        k = open(p, "rb").read()
        self.assertEqual(k[56:60], b"ARM\x64")
        self.assertEqual(struct.unpack_from("<Q", k, 16)[0], len(k))  # image_size == file size


if __name__ == "__main__":
    unittest.main()
