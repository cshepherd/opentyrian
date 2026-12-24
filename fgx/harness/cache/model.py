#!/usr/bin/env python3
"""model.py LD_DIR SPLIT_DIR TRACE OUT -- what place.c needs: the units of a
link (names, sizes, order in each bank) and a GSTRACE recording with every
code run given as unit + offset.  MAME puts segment 0 in bank $TYR_BANK and segment
n in the one before + n (the data segment is the last but one of the banks it asks for)."""
import bisect, glob, os, re, struct, sys
from collections import Counter
ld, split, trace, out = sys.argv[1:5]
SEG = {int(os.environ.get('TYR_BANK','70'),16) + i: s for i, s in enumerate((0, 2, 3, 4, 5, 6, 7))}
def sect(p):
    for ln in open(p, errors="replace"):
        t = ln.split()
        if t[:1] == ["FGX_SECT"]: return t[1]
    return None
units, U = [], {}          # name, seg, addr, size
fixed = []
bounds = {}
for bk, s in SEG.items():
    names = []
    for ln in open("%s/seg%d.link.s" % (ld, s)):
        m = re.search(r"PUT\s+\.\./dyn\.ld\.split/(\S+)", ln)
        if m: names.append(sect(split + "/" + m[1]))
    lab, end = {}, 0; want = set(names); rt = None
    for ln in open("%s/seg%d_Output.txt" % (ld, s), errors="replace"):
        c = ln.split("|")
        if len(c) < 8: continue
        m = re.match(r"\s*[0-9A-F]{2}/([0-9A-F]{4})", c[6])
        if not m: continue
        t = c[7].split()
        if t and t[0] in want and t[0] not in lab and c[2].strip() in ("Global", "Empty", "Code"): lab[t[0]] = int(m[1], 16)
        if rt is None and c[1].split()[1:2] and re.search(r"(?:^|[\s/])(?:rt|seg\d_rt)\.s", c[1]): rt = int(m[1], 16)
    size = os.path.getsize("%s/seg%d" % (ld, s))
    miss = [n for n in names if n not in lab]
    if miss: sys.exit("seg%d: no address for %s" % (s, miss[:5]))
    a = [lab[n] for n in names]
    assert a == sorted(a), s
    if rt is None: rt = size
    bounds[s] = (a[0], rt, size)
    for n, x, y in zip(names, a, a[1:] + [rt]):
        U[n] = len(units); units.append((n, s, x, y - x))
print({s: b for s, b in bounds.items()}, len(units), "units")
# trace
segs = sorted(bounds); nu = len(units)
idx = {s: sorted((x[2], i) for i, x in enumerate(units) if x[1] == s) for s in segs}
keys = {s: [a for a, _ in idx[s]] for s in segs}
data = open(trace, "rb").read(); o = bytearray(); last = 0; cnt = Counter(); bad = 0
def emit(base, off, ln, kind): o.extend(struct.pack("<iIHH", base, off, ln, kind))
for a, ln in struct.iter_unpack("<2I", data[:len(data) // 8 * 8]):
    if a == 0xffffffff: emit(-9, 0, 0, 9); continue
    k = a >> 24; bk = a >> 16 & 255; off = a & 0xffff
    if k == 0 and bk in SEG:
        s = SEG[bk]; lo, rt, size = bounds[s]
        while ln:
            if off < lo: n = min(ln, lo - off); emit(-1, a & 0xffffff, n, 0); cnt["fixed"] += n
            elif off >= rt: n = ln; emit(-100 - segs.index(s), off - rt, n, 0); cnt["rt"] += n
            else:
                i = idx[s][bisect.bisect_right(keys[s], off) - 1][1]; u = units[i]
                n = min(ln, u[2] + u[3] - off); emit(i, off - u[2], n, 0); cnt[u[0]] += n
            off += n; ln -= n; a += n
    else: emit(-1, a & 0xffffff, ln, k); cnt["kind%d" % k] += ln
print(cnt.most_common(12))
with open(out, "wb") as f:
    f.write(struct.pack("<4I", nu, len(segs), len(o) // 12, 0))
    for s in segs: f.write(struct.pack("<3I", *bounds[s]))
    for n, s, x, z in units: f.write(struct.pack("<3I52s", segs.index(s), x, z, n.encode()[:51]))
    f.write(o)
