# align2.py CARD_DIR BASE_DIR: per tick, card build (less its prefetch) against the no-draw baseline
import sys
LINE_MS = 0.0637
def ticks(p):
    out, acc, started = [], 0, False
    for ln in open(p):
        t = ln.split()
        if len(t) == 2 and t[0] in "01":
            acc += int(t[1])
            if t[0] == "1":
                if started: out.append(acc * LINE_MS)
                started, acc = True, 0
    return out
def pct(v, p): v = sorted(v); return v[min(len(v)-1, int(round(p*(len(v)-1))))]
C, B = sys.argv[1], sys.argv[2]
print("ms at 16 MHz         baseline med/p99   card med/p99   card-prefetch med/p99   over 28.75 (base/card)   cost med/p99   desc med/p99  in-tick uploads  prefetched")
for d in range(1, 6):
    c, b = ticks(C+'/fr%d.txt' % d), ticks(B+'/fr%d.txt' % d)
    cd = [list(map(int, l.split())) for l in open(C+'/cd%d.txt' % d)]
    n = min(len(c), len(b), len(cd) - 1)
    ok = [i for i in range(n) if c[i] < 1000 and b[i] < 1000]
    eff = {i: c[i] - cd[i+1][5]*LINE_MS for i in ok}
    cost = [eff[i] - b[i] for i in ok]
    print("demo %d:             %5.1f / %5.1f      %5.1f / %5.1f      %5.1f / %5.1f             %4d / %4d            %4.1f / %4.1f    %3d / %3d       %5d          %5d" % (
        d, pct([b[i] for i in ok], .5), pct([b[i] for i in ok], .99), pct([c[i] for i in ok], .5), pct([c[i] for i in ok], .99),
        pct(list(eff.values()), .5), pct(list(eff.values()), .99),
        sum(b[i] > 28.75 for i in ok), sum(eff[i] > 28.75 for i in ok), pct(cost, .5), pct(cost, .99),
        pct([r[2] for r in cd], .5), pct([r[2] for r in cd], .99), sum(r[3] for r in cd), sum(r[6] for r in cd)))
