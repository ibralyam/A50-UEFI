#!/usr/bin/env python3
"""fdtdump.py -- tiny dependency-free FDT (flattened device tree) dumper.
  fdtdump.py DTB                      print every node/property (strings decoded, cells as hex)
  fdtdump.py DTB --grep REGEX         only nodes whose path or compatible matches
  fdtdump.py DTB --prop PATH PROP     print one property of one node
  fdtdump.py DTB --scrub OUT          write a copy with device identifiers masked (same length, FDT stays valid):
                                      androidboot.serialno / ap_serial / em.did inside /chosen/bootargs
Not a replacement for dtc; exists so CI/sandboxes without dtc can inspect a live.dtb."""
import re, struct, sys

FDT_BEGIN, FDT_END_NODE, FDT_PROP, FDT_NOP, FDT_END = 1, 2, 3, 4, 9


def load(blob):
    magic, total, off_struct, off_strings, _, ver, _, _, sz_strings, sz_struct = struct.unpack_from(">10I", blob, 0)
    if magic != 0xD00DFEED:
        raise SystemExit("not an FDT (magic %#x)" % magic)
    strings = blob[off_strings:off_strings + sz_strings]
    nodes, props, path = [], {}, []
    p = off_struct
    end = off_struct + sz_struct
    while p < end:
        tag = struct.unpack_from(">I", blob, p)[0]
        p += 4
        if tag == FDT_BEGIN:
            e = blob.index(b"\0", p)
            name = blob[p:e].decode("latin1")
            p = (e + 4) & ~3
            path.append(name)
            full = "/" + "/".join(x for x in path if x)
            nodes.append(full)
            props[full] = {}
        elif tag == FDT_PROP:
            ln, nameoff = struct.unpack_from(">II", blob, p)
            p += 8
            val = blob[p:p + ln]
            p = (p + ln + 3) & ~3
            n = strings[nameoff:strings.index(b"\0", nameoff)].decode("latin1")
            props["/" + "/".join(x for x in path if x)][n] = val
        elif tag == FDT_END_NODE:
            path.pop()
        elif tag in (FDT_NOP,):
            pass
        elif tag == FDT_END:
            break
        else:
            raise SystemExit("bad tag %d at %#x" % (tag, p))
    return nodes, props


def fmt(name, val):
    if not val:
        return "<empty>"
    if re.fullmatch(rb"(?:[\x20-\x7e]+\0)+", val) and name not in ("reg", "ranges"):
        return " ".join('"%s"' % s.decode() for s in val[:-1].split(b"\0"))
    if len(val) % 4 == 0:
        return "<" + " ".join("0x%x" % x for x in struct.unpack(">%dI" % (len(val) // 4), val)) + ">"
    return "[" + val.hex() + "]"


SECRET_RX = re.compile(rb"(androidboot\.(?:serialno|ap_serial|em\.did)=)([^ \x00\"]+)")


def scrub(blob):
    """Length-preserving mask, so every offset in the blob stays valid."""
    return SECRET_RX.sub(lambda m: m.group(1) + b"X" * len(m.group(2)), blob)


def main():
    a = sys.argv[1:]
    if not a:
        raise SystemExit(__doc__)
    if len(a) == 3 and a[1] == "--scrub":
        blob = open(a[0], "rb").read()
        load(blob)                      # validate input
        out = scrub(blob)
        load(out)                       # validate output
        open(a[2], "wb").write(out)
        print("scrubbed %d identifier(s) -> %s" % (len(SECRET_RX.findall(blob)), a[2]))
        return
    nodes, props = load(open(a[0], "rb").read())
    if len(a) >= 4 and a[1] == "--prop":
        v = props.get(a[2], {}).get(a[3])
        print(fmt(a[3], v) if v is not None else "(no such property)")
        return
    rx = re.compile(a[2]) if len(a) >= 3 and a[1] == "--grep" else None
    for n in nodes:
        comp = fmt("compatible", props[n].get("compatible", b""))
        if rx and not (rx.search(n) or rx.search(comp)):
            continue
        print(n)
        for k, v in props[n].items():
            print("    %s = %s" % (k, fmt(k, v)))


if __name__ == "__main__":
    main()
