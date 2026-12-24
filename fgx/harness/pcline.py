"""pcline.py SAMPLES.json -- samples per C source line (FCC_LINES=1 builds), from the listing's `; @L n' comments."""
import json, os, re, sys, bisect
from collections import Counter
LD = os.environ.get("LD_DIR") or os.environ['TYR_BUILD']+'/tools/tyrian-fgx2/dyn.ld'
BM = {int(os.environ.get('TYR_BANK','70'),16)+i:s for i,s in enumerate(('seg0','seg2','seg3','seg4','seg5','seg6','seg7'))}
def load(seg):
    rows = []; func = None; cur = None
    for ln in open(os.path.join(LD, seg + "_Output.txt"), errors="replace"):
        f = ln.split("|")
        if len(f) < 8: continue
        m = re.match(r"\s*[0-9A-F]{2}/([0-9A-F]{4})", f[6])
        if not m: continue
        addr = int(m.group(1), 16); kind = f[2].strip(); src = f[1].split()
        lab = f[7][:52].strip()
        cfile = re.sub(r"\.\d+\.s$|\.s$", ".c", src[-2]) if len(src) >= 2 else "?"
        if lab and (kind == "Global" or re.search(r"\sENT\b", f[7])): func = lab.split()[0]; cur = None
        mm = re.search(r";\s*@L (\d+)", f[7])
        if mm: cur = "%s:%s" % (os.path.basename(cfile), mm.group(1))
        if kind == "Code": rows.append((addr, (cur + " in " + str(func)) if cur else ("(%s)" % func)))
    rows.sort(); return rows
d = json.load(open(sys.argv[1])); total = d["total"]; c = Counter(); other = Counter()
tabs = {b: load(s) for b, s in BM.items()}
for k, n in d["samples"].items():
    bb, o = k.split(":"); b = int(bb, 16); o = int(o, 16)
    if b not in tabs: other["bank %02X" % b] += n; continue
    rows = tabs[b]; i = bisect.bisect_right([r[0] for r in rows], o) - 1
    c[rows[i][1] if i >= 0 else "?"] += n
top = int(os.environ.get("TOP", "40"))
for key, n in c.most_common(top): print("%7d %5.1f%%  %s" % (n, 100.0 * n / total, key))
print("-- outside the program:", ", ".join("%s %.1f%%" % (k, 100.0 * v / total) for k, v in other.most_common(6)))
