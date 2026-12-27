#!/bin/zsh
# run.sh TAG: mk.py's demos on the card from tyrian_TAG.bin, against the desktop's state and pictures
S=${TYR_WORK:?source env.sh first}; T=$1; F=$S/lv
OUT=$S/img/tyr_lv$T.fs BIN=$S/tyrian_$T.bin TYR_DATA=$F/data zsh $TYR_HARNESS/prep.sh > /dev/null
cd $TYR_FGX; X=/tmp/fgx_test_tyrlv; rm -rf $X
python3 - <<'P'
import json,os
T=os.environ['TYR_FGX']+'/tools/mame_test/tests/';j=json.load(open(T+'tyrcmp.json'));j['name']='tyrlv';j['png_snaps']={'s%d'%k:k for k in range(3000,24000,200)}
json.dump(j,open(T+'tyrlv.json','w'))
P
FGX_DISK_BASE=$S/img/tyr_lv$T.fs $TYR_HARNESS/run.sh tyrlv > $F/run_$T.log 2>&1; tail -1 $F/run_$T.log
D=$F/r_$T; rm -rf $D; mkdir -p $D; cp $X/s*_card.png $X/extracted/root/{st,out,fr,cd}?.txt $D/
for d in 1 2 3 4 5; do [ -s $F/pics/st$d.txt ] && cmp $D/st$d.txt $F/pics/st$d.txt && echo "state $d same"; done
python3 $TYR_HARNESS/cmp.py $D $F/pics > $D/cmp.txt; awk '{print $1,$3,$5,$7}' $D/cmp.txt | column -c 180
