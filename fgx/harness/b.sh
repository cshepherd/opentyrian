#!/bin/zsh
# b.sh TAG [flags]: build and say what went wrong
S=${TYR_WORK:?source env.sh first}; T=$1; zsh $TYR_HARNESS/build_card.sh $* | grep -v "^manifest leftovers: 0\|fsck"; grep -iE " error|too long|Bad |[1-9][0-9]* violation|overflow|does not fit" $S/card/ninja_$T.log | grep -v "^rm -f" | cut -c1-250 | head -12; [ -f $S/tyrian_$T.bin ] && grep "dyn tyrian" $TYR_BUILD/bin/tyrian.bin.log | cut -c1-200
