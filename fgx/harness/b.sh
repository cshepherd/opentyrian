#!/bin/zsh
# b.sh TAG [flags]: build and say what went wrong
S=/tmp/scratch/tyr; T=$1; zsh $S/card/build_card.sh $* | grep -v "^manifest leftovers: 0\|fsck"; grep -iE " error|too long|Bad |[1-9][0-9]* violation|overflow|does not fit" $S/card/ninja_$T.log | grep -v "^rm -f" | cut -c1-250 | head -12; [ -f $S/tyrian_$T.bin ] && grep "dyn tyrian" ~/Desktop/work/fgx-tyrian/bin/tyrian.bin.log | cut -c1-200
