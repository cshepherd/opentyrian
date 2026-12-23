#!/bin/zsh
# [REF=TAG] release.sh TAG: everything a disk is checked for: the demos' pictures first (what is not a sprite is only seen there), state, sprites, menus, misses
S=${TYR_WORK:?source env.sh first}; T=$1
zsh $TYR_HARNESS/full.sh $T > $S/card/full_$T.txt 2>&1; grep "^state" $S/card/full_$T.txt | tr '\n' ' '; tail -1 $S/card/full_$T.txt
[ -n "$REF" ] && zsh $TYR_HARNESS/cache/spr.sh $REF $T 1 2 3 4 5
$TYR_HARNESS/menus/final.sh $T "m2 m3 m4 m5 m7 m8"
$TYR_HARNESS/cache/miss.sh $T 1 2 3 4 5
