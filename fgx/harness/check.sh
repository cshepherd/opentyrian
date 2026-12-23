#!/bin/zsh
# check.sh TAG: state check (tyrst5) + 16/12 MHz timing of img/tyr_TAG.fs
T=$1; S=${TYR_WORK:?source env.sh first}; R=$TYR_HARNESS/run.sh
cd $TYR_FGX
(FGX_DISK_BASE=$S/img/tyr_$T.fs $R tyrst5 > $S/st5/run_$T.log 2>&1) &
(FGX_DISK_BASE=$S/img/tyr_$T.fs $R tyrt5a > $S/t5/${T}16.log 2>&1) &
(A2CFG=5 FGX_DISK_BASE=$S/img/tyr_$T.fs $R tyrt5b > $S/t5/${T}12.log 2>&1) &
wait
X=/tmp/fgx_test_tyrst5/extracted/root; grep -h "expects" $X/out*.txt | head -2
echo "== state ($T)"
for d in 1 2 3 4 5; do cp $X/st$d.txt $S/st5/fgx$d.txt 2>/dev/null; python3 - $d <<'EOF'
import os,sys
S=os.environ['TYR_WORK']+'/st5/'; d=sys.argv[1]
a=open(S+'desk%s.txt'%d).read().splitlines(); b=open(S+'fgx%s.txt'%d).read().splitlines()
for i,(x,y) in enumerate(zip(a,b)):
    if x!=y: print("demo %s DIVERGES at line %d\n D: %s\n F: %s" % (d,i+1,x,y)); break
else: print("demo %s identical for %d lines (desktop %d, fgx %d)" % (d,min(len(a),len(b)),len(a),len(b)))
EOF
done
for c in a:16 b:12; do t=${c%%:*}; mhz=${c##*:}; X=/tmp/fgx_test_tyrt5$t/extracted/root; mkdir -p $S/t5/$T$mhz; echo "== $mhz MHz"; for d in 1 2 3 4 5; do cp $X/fr$d.txt $S/t5/$T$mhz/ 2>/dev/null; printf "demo $d: "; python3 $TYR_HARNESS/frames.py $S/t5/$T$mhz/fr$d.txt 2>&1 | grep "tick ms\|Error"; done; done
