#!/usr/bin/env python3
"""scripts/mkcpio.py: build a tiny rootfs tarball, run the tool, parse the newc cpio back and check the content."""
import gzip, io, os, subprocess, sys, tarfile, tempfile
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
with tempfile.TemporaryDirectory() as d:
    tarp = os.path.join(d, "rootfs.tar.gz")
    with tarfile.open(tarp, "w:gz") as t:
        def add(name, data=b"", mode=0o644, typ=tarfile.REGTYPE, link=""):
            ti = tarfile.TarInfo(name); ti.mode = mode; ti.type = typ; ti.linkname = link
            ti.size = len(data) if typ == tarfile.REGTYPE else 0
            t.addfile(ti, io.BytesIO(data) if typ == tarfile.REGTYPE else None)
        add("./bin", typ=tarfile.DIRTYPE, mode=0o755)
        add("./bin/busybox", b"BUSY", 0o755)
        add("./bin/sh", typ=tarfile.SYMTYPE, link="busybox")
        add("./init", b"OLD-INIT", 0o755)                       # must be replaced by ours
    init = os.path.join(d, "init"); open(init, "wb").write(b"OUR-INIT")
    net = os.path.join(d, "net.sh"); open(net, "wb").write(b"#!/bin/sh\n")
    extra = os.path.join(d, "x.sh"); open(extra, "wb").write(b"EXTRA")
    out = os.path.join(d, "out.cpio.gz")
    subprocess.check_call([sys.executable, "-I", os.path.join(root, "scripts", "mkcpio.py"), tarp, init, net, out, "a50-extra.sh=" + extra])
    data = gzip.open(out).read(); pos = 0; ents = {}
    while True:
        assert data[pos:pos + 6] == b"070701", "bad newc magic"
        f = [int(data[pos + 6 + 8 * i:pos + 14 + 8 * i], 16) for i in range(13)]
        mode, fsize, namesz = f[1], f[6], f[11]
        name = data[pos + 110:pos + 110 + namesz - 1].decode()
        pos = (pos + 110 + namesz + 3) & ~3
        body = data[pos:pos + fsize]; pos = (pos + fsize + 3) & ~3
        if name == "TRAILER!!!": break
        ents[name] = (mode, body)
    assert ents["init"][1] == b"OUR-INIT", "init not replaced"
    assert ents["bin/sh"][0] & 0o170000 == 0o120000 and ents["bin/sh"][1] == b"busybox", "symlink lost"
    assert ents["a50-net.sh"][0] & 0o777 == 0o755 and ents["a50-extra.sh"][1] == b"EXTRA"
    assert ents["dev/console"][0] & 0o170000 == 0o020000, "console node missing"
    for dname in ("dev", "proc", "sys", "config", "root"): assert dname in ents, dname
print("mkcpio: OK")
