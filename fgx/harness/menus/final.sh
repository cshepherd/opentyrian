#!/bin/zsh
# final.sh TAG [names]: the menu scripts against the desktop's pictures; and what a TYR_PAGECHECK build says
S=${TYR_WORK:?source env.sh first}; T=$1; W=${2:-"m2 m3 m4 m5 m7 m8"}; cd $S/hw6/dk
M2="EEEEEEEDEXDEXXDEXDEDDEDEXXXDDEDDXXDEDEE"
{ echo "m2 $M2"; cat $TYR_HARNESS/menus/keys.txt $TYR_HARNESS/menus/keys2.txt; } | while read n k; do [[ " $W " == *" $n "* ]] || continue; [ -s $n.txt ] || $TYR_HARNESS/menus/run.sh $n "$k" > /dev/null 2>&1; $TYR_HARNESS/menus/fgx.sh $T $n "$k" | grep -v "passed\|never"; python3 $TYR_FGX/tools/fgxfs.py cat /tmp/fgx_test_tyrkeys/fgxroot.fs /root/out.txt | grep "PAGE" | sort | uniq -c | head -5; done
