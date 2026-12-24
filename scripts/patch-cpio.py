#!/usr/bin/env python3
"""patch-cpio.py IN.cpio.gz OUT.cpio.gz name=path [name=path ...]
Replace (or add, mode 0755) regular files in a newc cpio.gz. Used to build v77+ from the v72 userland without the Alpine tarball."""
import gzip, sys
src, dst = sys.argv[1:3]
rep = {}
for a in sys.argv[3:]:
    n, p = a.split('=', 1)
    rep[n] = open(p, 'rb').read()
d = gzip.decompress(open(src, 'rb').read())
out = bytearray(); i = 0; ino = 0; done = set()
def pad(): out.extend(b'\0' * ((-len(out)) % 4))
def emit(hdr, name_b, data):
    out.extend(hdr); out.extend(name_b); pad(); out.extend(data); pad()
while i < len(d):
    assert d[i:i + 6] == b'070701', 'not newc'
    f = [int(d[i + 6 + 8 * k:i + 14 + 8 * k], 16) for k in range(13)]
    fs, nl = f[6], f[11]
    name = d[i + 110:i + 110 + nl - 1].decode()
    ds = (i + 110 + nl + 3) & ~3
    data = d[ds:ds + fs]; hdr = bytearray(d[i:i + 110])
    ino = max(ino, f[0])
    if name == 'TRAILER!!!':
        for n, blob in rep.items():
            if n in done: continue
            ino += 1
            h = bytearray(b'070701' + b''.join(b'%08X' % v for v in [ino, 0o100755, 0, 0, 1, 0, len(blob), 0, 0, 0, 0, len(n) + 1, 0]))
            emit(h, n.encode() + b'\0', blob); done.add(n)
        emit(hdr, d[i + 110:i + 110 + nl], data)
        break
    if name in rep:
        data = rep[name]; hdr[6 + 8 * 6:14 + 8 * 6] = b'%08X' % len(data); done.add(name)
    emit(hdr, d[i + 110:i + 110 + nl], data)
    i = (ds + fs + 3) & ~3
open(dst, 'wb').write(gzip.compress(bytes(out), 9))
print('ok, replaced/added:', ', '.join(sorted(done)))
