#!/bin/zsh
# cmp5.sh TAG: five demos on the card with pictures and state, both against the desktop's
T=$1; S=${TYR_WORK:?source env.sh first}; cd $TYR_FGX; X=/tmp/fgx_test_tyrcmp; rm -rf $X
FGX_DISK_BASE=$S/img/tyr_$T.fs $TYR_HARNESS/run.sh tyrcmp > $S/cardrun/cmp_$T.log 2>&1
D=$S/cardrun/cmp_$T; rm -rf $D; mkdir -p $D; cp $X/s*_card.png $D/; cp $X/extracted/root/st?.txt $X/extracted/root/out?.txt $D/
for d in 1 2 3 4 5; do cmp $D/st$d.txt $S/pics/st$d.txt && echo "state $d identical, $(wc -l < $D/st$d.txt) lines"; done
python3 $TYR_HARNESS/cmp.py $D $S/pics | tee $D/cmp.txt
