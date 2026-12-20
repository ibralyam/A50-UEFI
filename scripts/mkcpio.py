#!/usr/bin/env python3
"""mkcpio.py <rootfs.tar.gz> <init> <a50-net.sh> <out.cpio.gz>: Alpine minirootfs + our init -> newc cpio.gz"""
import sys, tarfile, gzip
tar, init, net, outp = sys.argv[1:5]
extra = [a.split('=',1) for a in sys.argv[5:]]   # name=path, added as executable files
out = bytearray(); ino = [1]
def ent(name, mode, data=b'', link=None, rdev=(0, 0)):
    if link is not None: data = link.encode()
    nm = name.encode() + b'\0'
    h = b'070701' + b''.join(b'%08X' % v for v in [ino[0], mode, 0, 0, 1, 0, len(data), 0, 0, rdev[0], rdev[1], len(nm), 0])
    ino[0] += 1
    out.extend(h + nm); out.extend(b'\0' * ((-len(out)) % 4))
    out.extend(data); out.extend(b'\0' * ((-len(out)) % 4))
seen = set(); tf = tarfile.open(tar)
for m in tf:
    n = m.name.lstrip('./')
    if not n or n in ('init', 'a50-net.sh'): continue
    seen.add(n)
    if m.isdir(): ent(n, 0o040000 | m.mode)
    elif m.issym(): ent(n, 0o120777, link=m.linkname)
    elif m.isreg(): ent(n, 0o100000 | m.mode, tf.extractfile(m).read())
    elif m.islnk(): ent(n, 0o100000 | m.mode, tf.extractfile(tf.getmember(m.linkname)).read())
for d in ['dev', 'proc', 'sys', 'config', 'root']:
    if d not in seen: ent(d, 0o040755)
ent('dev/console', 0o020600, rdev=(5, 1))
ent('init', 0o100755, open(init, 'rb').read())
ent('a50-net.sh', 0o100755, open(net, 'rb').read())
for nm, pth in extra: ent(nm, 0o100755, open(pth, 'rb').read())
ent('TRAILER!!!', 0)
open(outp, 'wb').write(gzip.compress(bytes(out), 9))
