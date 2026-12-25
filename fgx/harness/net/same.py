"""same.py A B: two state logs of one network game, tick by tick."""
import sys
def ticks(p):
    r = {}
    for l in open(p):
        w = l.split()
        if not l.startswith(' '):
            t = int(w[0]); r[t] = [l]
        elif w[0] in ('2', 'w') or w[0][0] == 's' and w[1][0] == 'a' and w[-1][0] == 't':
            r[t].append(l)
    return r
a, b = map(ticks, sys.argv[1:3])
n = min(len(a), len(b))
bad = [t for t in range(n) if a[t] != b[t]]
print('%d and %d ticks, %d differ%s' % (len(a), len(b), len(bad), ': the first is %d' % bad[0] if bad else ''))
if bad:
    import difflib
    for t in (bad[0] - 1, bad[0], bad[0] + 1):
        print(''.join(difflib.ndiff(a[t], b[t])) if t in a and t in b else '')
sys.exit(bool(bad) or n == 0)
