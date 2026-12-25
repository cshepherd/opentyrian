#!/bin/zsh
# relayout.sh TAG OUTTAG [SECONDS]: search from the build now in fgx-tyrian (img/tyr_TAG.fs), build the best as OUTTAG
# NET=72: two network games too (../net), where the game's first bank is 72
S=${TYR_WORK:?source env.sh first}; T=$1; O=$2; SEC=${3:-900}; W=$TYR_BUILD;
rm -rf $S/ld_$T $S/ld_$T.split; cp -R $W/tools/tyrian-fgx2/dyn.ld $S/ld_$T; cp -R $W/tools/tyrian-fgx2/dyn.ld.split $S/ld_$T.split
cd $S/place; e=(100000000 75000000 40000000 28000000 40000000); export GSTRACE GSTRACE_EVERY GSTRACE_N=1200000
for n in 1 2 3 4 5; do GSTRACE=$S/hw3/tl$n.bin; GSTRACE_EVERY=$e[$n]; $TYR_HARNESS/cache/misss.sh $T $n; python3 $TYR_HARNESS/cache/model.py $S/ld_$T $S/ld_$T.split ../hw3/tl$n.bin d$n.bin > /dev/null || exit 1; done; unset GSTRACE GSTRACE_EVERY GSTRACE_N
# the shop, too: tl6
rm -rf $S/ld_m6; cp -R $S/ld_$T $S/ld_m6; A=$(cd $S/hw6; python3 $TYR_HARNESS/menus/addr.py m6 fgx_card_showvga)
rm -f $S/hw3/tl6.bin; GSTRACE=$S/hw3/tl6.bin GSTRACE_EVERY=1500000 GSTRACE_N=1200000 GSTICKS=60-250 $TYR_HARNESS/menus/cost.sh $T m6 $A "EEEEEEEDDDDUUEDDUUDEDEEXXXXDDEDDXXDEDEE" | tail -1
python3 $TYR_HARNESS/cache/model.py $S/ld_$T $S/ld_$T.split ../hw3/tl6.bin d6.bin > /dev/null || exit 1
if [ -n "$NET" ]; then for n in 1 2; do rm -f $S/hw3/tl$((6+n)).bin
JOB=$n SEED=$n NOSTATE=1 GUEST=TYR_PROF=1 GSCACHE=$S/net/gst.bin GSTRACE=$S/hw3/tl$((6+n)).bin GSTRACE_EVERY=5000000 GSTRACE_N=1200000 zsh $TYR_HARNESS/net/run.sh $T tr$n 1200 | tail -5
TYR_BANK=$NET python3 $TYR_HARNESS/cache/model.py $S/ld_$T $S/ld_$T.split ../hw3/tl$((6+n)).bin d$((6+n)).bin > /dev/null || exit 1; done; fi
python3 - $NET <<'P'
import struct,sys
W=[];head=None
for n in range(1,9 if sys.argv[1:] else 7):
    b=open('d%d.bin'%n,'rb').read();nu,ns,nr,_=struct.unpack_from('<4I',b);h=16+ns*12+nu*64
    head=head or (nu,ns,b[16:h]);d=b[h:];st=[i for i in range(0,len(d),12) if d[i:i+4]==b'\xf7\xff\xff\xff']
    W.append([d[x:y] for x,y in zip(st,st[1:]+[len(d)])][:-1])
print('windows',[len(w) for w in W])
d=b''.join(w[(k*len(w))//13] for k in range(13) for w in W[:5])+b''.join(W[5][(k*len(W[5]))//5] for k in range(5))+b''.join(w[(k*len(w))//13] for k in range(13) for w in W[6:])
open('all3.bin','wb').write(struct.pack('<4I',*head[:2],len(d)//12,0)+head[2]+d)
P
rm -f c?.txt; for i in 1 2 3 4; do ./place all3.bin $SEC $i c$i.txt 2> cl$i.txt & done; for i in 5 6 7; do COOL=1 ./place all3.bin $SEC $i c$i.txt 2> cl$i.txt & done; wait
head -1 cl1.txt; tail -qn1 cl?.txt; B=$(tail -qn1 cl?.txt | sed 's/:.*end \([0-9]*\).*/ \1/' | sort -k2n | head -1 | cut -d' ' -f1); echo best $B
F=$W/src/userland/tyrian/link.order; cp $F $S/place/link.order.$T; { grep '^#' $S/place/link.order.$T; cat $B; } > $F
$TYR_HARNESS/build_card.sh $O; grep -v WARN $W/bin/tyrian.bin.log | cut -c1-200; $TYR_HARNESS/cache/misss.sh $O 1 2 3 4 5
