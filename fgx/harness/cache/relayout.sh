#!/bin/zsh
# relayout.sh TAG OUTTAG [SECONDS]: search from the build now in fgx-tyrian (img/tyr_TAG.fs), build the best as OUTTAG
S=/tmp/scratch/tyr; T=$1; O=$2; SEC=${3:-900}; W=~/Desktop/work/fgx-tyrian; export PATH=$S/../bin:$PATH
rm -rf $S/ld_$T $S/ld_$T.split; cp -R $W/tools/tyrian-fgx2/dyn.ld $S/ld_$T; cp -R $W/tools/tyrian-fgx2/dyn.ld.split $S/ld_$T.split
cd $S/place; e=(100000000 75000000 40000000 28000000 40000000); export GSTRACE GSTRACE_EVERY GSTRACE_N=1200000
for n in 1 2 3 4 5; do GSTRACE=$S/hw3/tl$n.bin; GSTRACE_EVERY=$e[$n]; ./miss.sh $T $n; python3 model.py $S/ld_$T $S/ld_$T.split ../hw3/tl$n.bin d$n.bin > /dev/null || exit 1; done; unset GSTRACE GSTRACE_EVERY GSTRACE_N
python3 - <<'P'
import struct
W=[];head=None
for n in range(1,6):
    b=open('d%d.bin'%n,'rb').read();nu,ns,nr,_=struct.unpack_from('<4I',b);h=16+ns*12+nu*64
    head=head or (nu,ns,b[16:h]);d=b[h:];st=[i for i in range(0,len(d),12) if d[i:i+4]==b'\xf7\xff\xff\xff']
    W.append([d[x:y] for x,y in zip(st,st[1:]+[len(d)])][:-1])
d=b''.join(w[(k*len(w))//13] for k in range(13) for w in W)
open('all3.bin','wb').write(struct.pack('<4I',*head[:2],len(d)//12,0)+head[2]+d)
P
rm -f c?.txt; for i in 1 2 3 4; do ./place5 all3.bin $SEC $i c$i.txt 2> cl$i.txt & done; for i in 5 6 7; do ./place6 all3.bin $SEC $i c$i.txt 2> cl$i.txt & done; wait
head -1 cl1.txt; tail -qn1 cl?.txt; B=$(tail -qn1 cl?.txt | sed 's/:.*end \([0-9]*\).*/ \1/' | sort -k2n | head -1 | cut -d' ' -f1); echo best $B
F=$W/src/userland/tyrian/link.order; cp $F $S/place/link.order.$T; { grep '^#' $S/place/link.order.$T; cat $B; } > $F
$S/card/build_card.sh $O; grep -v WARN $W/bin/tyrian.bin.log | cut -c1-200; ./miss.sh $O 1 2 3 4 5
