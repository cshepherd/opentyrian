#!/usr/bin/env python3
"""mxcheck.py FILE.c...: in __asm blocks, is a label reached with the
accumulator as wide as the assembler takes it to be there?  (A LDA #0 of the
wrong width eats the next instruction.)"""
import re, sys
bad = 0
for f in sys.argv[1:]:
    s = open(f).read()
    for m in re.finditer(r'__asm\((.*?)\);', s, re.S):
        ops = re.findall(r'"((?:[^"\\]|\\.)*)"', re.sub(r'/\*.*?\*/', '', m[1], flags=re.S))
        line = s.count('\n', 0, m.start()) + 1
        w, want, src = '00', {}, []
        for i, o in enumerate(ops):
            if o.startswith('@'):
                n = next((x for x in ops[i + 1:] if not x.startswith('@')), '')
                want[o] = n.split('%')[1] if n.startswith('MX') else '?' if re.match(r'(REP|SEP) #\$[23]', n) else w
            elif o.startswith('MX'):
                w2 = o.split('%')[1]
                w = w2
            else:
                p = o.split()
                if p[0] == 'REP' and int(p[1][2:], 16) & 0x20: w = '0' + w[1]
                if p[0] == 'SEP' and int(p[1][2:], 16) & 0x20: w = '1' + w[1]
                if p[0] in ('BEQ','BNE','BCC','BCS','BMI','BPL','BRA','BRL','BVC','BVS') and p[1].startswith('@'): src.append((p[1], w, o))
        for l, ws, o in src:
            if l in want and len(l) > 1 and want[l][0] not in ('?', ws[0]):
                print('%s:%d: %s: M is %s there and %s here' % (f, line, o, want[l][0], ws[0])); bad = 1
sys.exit(bad)
