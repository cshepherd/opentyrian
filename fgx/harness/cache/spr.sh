#!/bin/zsh
# spr.sh REF TAG DEMO...: is every tick's sprite list (places, modes, pixels) and scroll the same?
S=${TYR_WORK:?source env.sh first}; A=$1; B=$2; shift 2
for n in $*; do for t in $A $B; do [ $t = $A -a -s $S/place/spr_$t$n.txt ] || A2SPR=$S/place/spr_$t$n.txt FGX_DISK_BASE=$S/img/tyr_$t.fs $TYR_HARNESS/run.sh tyrhp$n > /dev/null 2>&1; done
python3 - $A $B $n <<'P'
import os,sys
S=os.environ['TYR_WORK']+'/place/spr_';A,B,n=sys.argv[1:]
a,b=[open(S+t+n+'.txt').read().split('\n')[:-1] for t in(A,B)]
bad=[i for i,(x,y) in enumerate(zip(a,b)) if x!=y];print('demo',n,len(a),len(b),'ticks;',len(bad),'differ',[(i,a[i].split()[0],b[i].split()[0]) for i in bad[:6]])
P
done
