#!/bin/zsh
# release.sh TAG: everything a disk is checked for: the demos' pictures first (what is not a sprite is only seen there), state, sprites, menus, misses
S=/tmp/scratch/tyr; T=$1
zsh $S/card/full.sh $T > $S/card/full_$T.txt 2>&1; grep "^state" $S/card/full_$T.txt | tr '\n' ' '; tail -1 $S/card/full_$T.txt
zsh $S/card/spr.sh sc3 $T 1 2 3 4 5
$S/hw6/final.sh $T "m2 m3 m4 m5 m7 m8"
$S/place/miss.sh $T 1 2 3 4 5
