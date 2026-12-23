#!/bin/zsh
# run_card.sh TAG: demo 1 on the card (tyrcard1) from img/tyr_TAG.fs; timing + card log
T=$1; S=${TYR_WORK:?source env.sh first}; R=$TYR_HARNESS/run.sh
cd $TYR_FGX; X=/tmp/fgx_test_tyrcard1/extracted/root; rm -rf /tmp/fgx_test_tyrcard1
FGX_DISK_BASE=$S/img/tyr_$T.fs $R tyrcard1 > $S/cardrun/run_$T.log 2>&1
mkdir -p $S/cardrun/$T; cp $X/fr1.txt $X/out1.txt $S/cardrun/$T/; cp $X/cd1.txt $S/cardrun/$T/ 2>/dev/null; cp /tmp/fgx_test_tyrcard1/s*_card.png $S/cardrun/$T/ 2>/dev/null
echo "== $T"; tail -1 $X/out1.txt; printf "   "; python3 $TYR_HARNESS/frames.py $S/cardrun/$T/fr1.txt | grep "tick ms"
[ -f $S/cardrun/$T/cd1.txt ] && awk '{r+=$1;t+=$2;d+=$3;u+=$4;l+=$5;n++} END {printf "   card: mean %.0f reg bytes, %.1f descriptors, %d tiles uploaded in all, %.1f lines sending+uploading\n", r/n, d/n, u, l/n}' $S/cardrun/$T/cd1.txt
