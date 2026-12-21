#!/usr/bin/env python3
"""hwprof.py LD_DIR PROF [PROF2] -- /root/tyr_prof.bin by function.

PROF is what TYR_PROF=1 writes (fgx/port/fgx_trace.c).  LD_DIR is dyn.ld of the
build that ran.  Which segment a bank holds is told by the samples: every
one has to be the start of an instruction in the segment's listing.  With
PROF2 (the same demo, elsewhere) the two are set side by side, in ms a tick
if TICKS=n is given, else in seconds."""
import bisect, glob, os, re, struct, sys
from collections import Counter, defaultdict


def segments(ld):
    segs = {}
    for f in sorted(glob.glob(os.path.join(ld, "seg*_Output.txt"))):
        seg = os.path.basename(f).split("_")[0]
        starts, code = {}, set()
        for line in open(f, errors="replace"):
            c = line.split("|")
            if len(c) < 8:
                continue
            m = re.match(r"\s*[0-9A-F]{2}/([0-9A-F]{4})", c[6])
            if not m:
                continue
            at = int(m.group(1), 16)
            if c[2].strip() == "Code":
                code.add(at)
            t = c[7]
            lab = t.split()[0] if t.split() else ""
            if re.search(r"\sENT\b", t) or (t.startswith(" _fcc_") and not lab.endswith(("_stkok", "_stkovf"))):
                starts[at] = lab
        if code:
            k = sorted(starts)
            segs[seg] = (k, [starts[a] for a in k], code)
    return segs


def read(path):
    b = open(path, "rb").read()
    n, lo, hi, _ = struct.unpack_from("<4H", b)
    pc = struct.unpack_from("<%dH" % n, b, 8)
    bank = [x & 0xFF for x in struct.unpack_from("<%dH" % n, b, 8 + 2 * n)]
    return n, (lo | hi << 16) / 60.0, Counter(zip(bank, pc))


def by_function(path, segs):
    n, secs, c = read(path)
    banks = defaultdict(Counter)
    for (b, o), k in c.items():
        banks[b][o] += k
    where, out = {}, Counter()
    for b, os_ in banks.items():
        best = max(((sum(k for o, k in os_.items() if o in code) / sum(os_.values()), s) for s, (_, _, code) in segs.items()), default=(0, ""))
        if best[0] > 0.97 and sum(os_.values()) >= 10:
            where[b] = best[1]
    for b, os_ in banks.items():
        for o, k in os_.items():
            if b in where:
                a, names, _ = segs[where[b]]
                i = bisect.bisect_right(a, o) - 1
                out[names[i] if i >= 0 else where[b] + "?"] += k
            else:
                out["bank %02X" % b] += k
    per = secs / n
    print("%s: %d samples in %.1f s; %s" % (os.path.basename(path), n, secs, " ".join("%02X=%s" % x for x in sorted(where.items()))))
    return {f: k * per for f, k in out.items()}, secs


def main():
    segs = segments(sys.argv[1])
    a, sa = by_function(sys.argv[2], segs)
    t = float(os.environ.get("TICKS", "0"))
    k, unit = (1000.0 / t, "ms/tick") if t else (1.0, "s")
    top = int(os.environ.get("TOP", "40"))
    if len(sys.argv) < 4:
        for f, v in sorted(a.items(), key=lambda x: -x[1])[:top]:
            print("%8.2f %s %5.1f%%  %s" % (v * k, unit, 100 * v / sa, f))
        return
    b, sb = by_function(sys.argv[3], segs)
    print("%9s %9s %6s %9s   (%s)" % ("first", "second", "ratio", "more", unit))
    for f in sorted(set(a) | set(b), key=lambda f: -(a.get(f, 0)))[:top]:
        x, y = a.get(f, 0), b.get(f, 0)
        print("%9.2f %9.2f %6s %9.2f   %s" % (x * k, y * k, "%.2f" % (x / y) if y else "-", (x - y) * k, f))
    print("%9.2f %9.2f %6.2f             all" % (sa * k, sb * k, sa / sb))


if __name__ == "__main__":
    main()
