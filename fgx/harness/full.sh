#!/bin/zsh
# full.sh TAG: five demos against the desktop's state and pictures
S=/tmp/scratch/tyr; zsh ~/Desktop/work/opentyrian/fgx/harness/cmp5.sh $1 > $S/cardrun/cmp5_$1.out 2>&1
for d in 1 2 3 4 5; do cmp $S/cardrun/cmp_$1/st$d.txt $S/pics/st$d.txt && echo state $d ok; grep "card:" $S/cardrun/cmp_$1/out$d.txt; done
python3 - $1 <<'P'
import re,collections,sys
S='/tmp/scratch/tyr/cardrun/'
for t in('sc3',sys.argv[1]):
    c=collections.defaultdict(lambda:[0,0,0]);w=0
    for l in open(S+'cmp_%s/cmp.txt'%t):
        m=re.search(r'demo (\d) tick (\d+)/\d+ playfield (\d+) hud (\d+) outside (\d+)',l)
        if not m:continue
        d,k,p,h,o=map(int,m.groups())
        if k==0:w+=1;continue
        z=c[d];z[0]+=1;z[1]+=p==0 and h==0;z[2]=max(z[2],p+h)
    print(t,'between demos',w,{d:'%d pictures, %d exact, worst %d px'%tuple(v) for d,v in sorted(c.items())})
P
