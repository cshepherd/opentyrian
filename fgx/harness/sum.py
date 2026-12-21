"""sum.py DIR: cmp.txt by demo; pictures not in a level are left out (HUD nothing like)."""
import re,sys
r=[]
for l in open(sys.argv[1]+'/cmp.txt'):
    m=re.match(r'(\S+) demo (\d) tick (\d+)/(\d+) playfield (\d+) hud (\d+) outside (\d+) box (\S+)',l)
    if m: r.append((int(m[2]),int(m[3]),int(m[5]),int(m[6]),int(m[7]),m[8],m[1]))
g=[x for x in r if x[3]<8000 and x[2]<30000]; print(len(r),'pictures,',len(g),'in a level')
for d in range(1,6):
    v=[x for x in g if x[0]==d]; print('demo',d,len(v),'exact',sum(x[2]+x[3]==0 for x in v),'playfield exact',sum(x[2]==0 for x in v),'worst playfield',sorted((x[2] for x in v),reverse=True)[:8])
for x in sorted(g):
    if x[2]+x[3]: print(x)
