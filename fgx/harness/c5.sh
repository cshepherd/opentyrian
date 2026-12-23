#!/bin/zsh
# c5.sh TAG: demos 1-5 on the card at 16 and 12 MHz from img/tyr_TAG.fs
T=$1; S=${TYR_WORK:?source env.sh first}; R=$TYR_HARNESS/run.sh
cd $TYR_FGX; rm -rf /tmp/fgx_test_tyrc5a /tmp/fgx_test_tyrc5b
(FGX_DISK_BASE=$S/img/tyr_$T.fs $R tyrc5a > $S/cardrun/${T}_16.log 2>&1) &
(A2CFG=5 FGX_DISK_BASE=$S/img/tyr_$T.fs $R tyrc5b > $S/cardrun/${T}_12.log 2>&1) &
wait
for c in a:16 b:12; do t=${c%%:*}; mhz=${c##*:}; X=/tmp/fgx_test_tyrc5$t/extracted/root; D=$S/cardrun/$T$mhz; mkdir -p $D; echo "== $mhz MHz"; cat $X/rc.txt | tr '\n' ' '; echo
 for d in 1 2 3 4 5; do cp $X/fr$d.txt $X/cd$d.txt $X/out$d.txt $D/ 2>/dev/null; done; python3 $TYR_HARNESS/net.py $D; grep -h "^card" $D/out?.txt; done
