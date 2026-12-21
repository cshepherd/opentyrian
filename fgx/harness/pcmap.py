#!/usr/bin/env python3
"""pcmap.py SAMPLES.json [BANKMAP] -- fold pc samples into Tyrian functions.

BANKMAP is "70=seg0,71=seg2,..." (default: the map seen in MAME runs).
Each listing's Global ... ENT lines give function starts; a sample is charged
to the nearest start at or below its offset in that segment."""
import bisect, glob, json, os, re, sys
from collections import Counter

LD = os.environ.get("LD_DIR") or os.path.expanduser("~/Desktop/work/fgx-tyrian/tools/tyrian-fgx2/dyn.ld")
DEFAULT = "70=seg0,71=seg2,72=seg3,73=seg4,74=seg5,75=seg6,76=seg7"
ENT = re.compile(r"\|\s*Global\s*\|.*?\|\s*0B/([0-9A-F]{4})\s*\|\s*(\S+)\s+ENT\b")

def load(seg):
    starts = []
    for line in open(os.path.join(LD, seg + "_Output.txt"), errors="replace"):
        m = ENT.search(line)
        if m:
            starts.append((int(m.group(1), 16), m.group(2)))
            continue
        # the runtime's helpers, copied into every segment (fcc_runtime.s):
        # labels, not ENTs, so without this they were charged to whatever
        # game function preceded them
        f = line.split("|")
        if len(f) > 7 and f[7].startswith(" _fcc_"):
            m2 = re.match(r"\s*0B/([0-9A-F]{4})", f[6])
            lab = f[7].split()[0]
            if m2 and not lab.endswith(("_stkok", "_stkovf")):
                starts.append((int(m2.group(1), 16), lab))
    starts.sort()
    return [s[0] for s in starts], [s[1] for s in starts]

def main():
    d = json.load(open(sys.argv[1]))
    bm = dict(kv.split("=") for kv in (sys.argv[2] if len(sys.argv) > 2 else DEFAULT).split(","))
    tabs = {int(b, 16): load(s) for b, s in bm.items()}
    fn, bank = Counter(), Counter()
    total = d["total"]
    for k, n in d["samples"].items():
        b, o = k.split(":"); b = int(b, 16); o = int(o, 16)
        bank[b] += n
        if b in tabs:
            offs, names = tabs[b]
            i = bisect.bisect_right(offs, o) - 1
            fn[names[i] if i >= 0 else "%02X:?" % b] += n
        else:
            fn["bank %02X" % b] += n
    print("total samples", total, "wall_s", d.get("wall_s"), "kernel_bank %02X" % d.get("kernel_bank", 0))
    print("-- by bank")
    for b, n in bank.most_common(12):
        print("  %02X %6d %5.1f%%" % (b, n, 100.0 * n / total))
    print("-- by function")
    for f, n in fn.most_common(int(os.environ.get("TOP", "40"))):
        print("  %6d %5.1f%%  %s" % (n, 100.0 * n / total, f))

main()
