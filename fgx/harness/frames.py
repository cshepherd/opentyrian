#!/usr/bin/env python3
"""frames.py TYR_FRAMES.txt [DESKTOP.csv] -- per-tick timing from fgx_trace.

Each record is `flag lines': scanlines (63.7 us) since the previous marker;
flag 1 = the game loop's marker, 0 = JE_showVGA's.  An in-game tick is the
time from one flag-1 marker to the next (the 0-markers between are summed in).
Deadlines from the plan: 13.33 ms (p99 at 60 Hz), 16.67 ms, and the game's
own cadence 28.75 ms (34.8 Hz)."""
import sys

LINE_MS = 0.0637


def pct(v, p):
    s = sorted(v)
    return s[min(len(s) - 1, int(round(p / 100.0 * (len(s) - 1))))]


def main():
    recs = []
    for ln in open(sys.argv[1]):
        t = ln.split()
        if len(t) == 2 and t[0] in "01":
            recs.append((int(t[0]), int(t[1])))
    ticks, acc, started = [], 0, False
    for flag, lines in recs:
        acc += lines
        if flag == 1:
            if started:
                ticks.append(acc * LINE_MS)
            started, acc = True, 0
    print("records %d, in-game markers %d, ticks %d" % (len(recs), sum(f for f, _ in recs), len(ticks)))
    if not ticks:
        return
    print("tick ms: median %.1f  p95 %.1f  p99 %.1f  max %.1f  mean %.1f" % (
        pct(ticks, 50), pct(ticks, 95), pct(ticks, 99), max(ticks), sum(ticks) / len(ticks)))
    for dl in (13.33, 16.67, 28.75):
        print("  over %.2f ms: %d (%.1f%%)" % (dl, sum(t > dl for t in ticks), 100.0 * sum(t > dl for t in ticks) / len(ticks)))
    print("  effective rate %.2f ticks/s" % (1000.0 * len(ticks) / sum(ticks)))
    if len(sys.argv) > 2:
        n = sum(1 for ln in open(sys.argv[2])) - 1
        print("desktop trace: %d gameplay frames" % n)


main()
