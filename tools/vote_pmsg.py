#!/usr/bin/env python3
"""Recover the stage0 report from the replicated pmsg dump in a collector log.

stage0 stores N back-to-back copies of its text in the pmsg zone.  After a forced reboot DRAM bits decay,
so every copy is slightly different.  This finds the copy length by trying periods, then takes a
bit-wise majority vote over all copies and prints the recovered text plus how many bits were contested.

usage: vote_pmsg.py LOGFILE [PERIOD]   (PERIOD = report size in bytes; the zone size the kernel logged,
       e.g. 'size 1042' for a single copy, overrides the automatic period search)
"""
import re
import sys


def grab_hex(log, name="pmsg-ramoops-0"):
    i = log.index("== HEX /sys/fs/pstore/" + name)
    out = bytearray()
    for l in log[i:].split("\n")[1:]:
        l = l.strip()
        if re.fullmatch(r"([0-9a-f]{2} ?)+", l):
            out += bytes.fromhex(l.replace(" ", ""))
        else:
            break
    return bytes(out)


def grab_ftrace(log):
    """Invert the kernel's text view of the ftrace zone: 'CPU:c ts:T ip  parent ...' is one 24-byte record
    ip(8,LE) parent_ip(8,LE) word(8,LE) with word == (T << 8) | c  (checked against round-13 data)."""
    i = log.index("== FTRACE /sys/fs/pstore/")
    out = bytearray()
    for l in log[i:].split("\n")[1:]:
        m = re.match(r"CPU:(\d+) ts:(\d+) ([0-9a-f]{16})\s+([0-9a-f]{16})", l)
        if not m:
            if l.startswith("$ ") or l.startswith("== "):
                break
            continue
        c, t = int(m[1]), int(m[2])
        out += int(m[3], 16).to_bytes(8, "little") + int(m[4], 16).to_bytes(8, "little")
        out += (((t << 8) | c) & (2**64 - 1)).to_bytes(8, "little")
    return bytes(out)


def vote(data, period):
    n = len(data) // period
    out = bytearray(period)
    contested = 0
    for off in range(period):
        col = [data[c * period + off] for c in range(n)]
        v = 0
        for bit in range(8):
            ones = sum((x >> bit) & 1 for x in col)
            if ones * 2 > n:
                v |= 1 << bit
            if 0 < ones < n:
                contested += 1
        out[off] = v
    return bytes(out), n, contested


def best_period(data, lo=300, hi=3000):
    """Smallest period whose neighbouring-copy disagreement is within 10% of the best score.
    (Multiples of the true period score about the same, so plain argmin can pick 2x or 3x.)"""
    scores = []
    for p in range(lo, min(hi, len(data) // 3) + 1):
        n = len(data) // p
        if n < 3:
            continue
        d = sum(bin(data[i] ^ data[i + p]).count("1") for i in range(0, (n - 1) * p))
        scores.append((d / ((n - 1) * p), p))
    best = min(scores)[0]
    for sc, p in scores:
        if sc <= best * 1.1:
            return sc, p


def run(name, data, period=None):
    print("== %s: %d bytes" % (name, len(data)))
    if len(data) < 900:
        print("too short to vote\n")
        return
    score, p = (0.0, period) if period else best_period(data)
    text, n, contested = vote(data, p)
    print("best period %d (neighbouring-copy bit disagreement per byte %.3f), copies %d, contested bits %d\n" % (p, score, n, contested))
    print(text.decode("latin1"))
    print()


def main():
    log = open(sys.argv[1], errors="replace").read()
    period = int(sys.argv[2]) if len(sys.argv) > 2 else None
    for name, fn in (("pmsg", lambda: grab_hex(log)), ("ftrace", lambda: grab_ftrace(log))):
        try:
            run(name, fn(), period)
        except ValueError:
            print("== %s: not present in this log\n" % name)


if __name__ == "__main__":
    main()
