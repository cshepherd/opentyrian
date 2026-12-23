#!/bin/zsh
# setup.sh: once, after env.sh: the folders in TYR_WORK, the C helpers, and the manifests in FGX's harness
H=${TYR_HARNESS:?source env.sh first}; S=$TYR_WORK; set -e
mkdir -p $S/{card,cardrun,hw3,hw6/dk,img,pics,place,rt,snd,st5,t5}
cc -O2 -w $H/cmp.c -o $S/cmp; cc -O2 -w $H/cache/place.c -o $S/place/place -lm
for x in align onset cmpwav; do cc -O2 -w $H/sound/$x.c -o $S/snd/$x -lm; done
for f in $H/manifests/*.json; do sed -e "s|@TYR_HARNESS@|$H|" -e "s|@TYR_WORK@|$S|" $f > $TYR_FGX/tools/mame_test/tests/${f:t}; done
echo "work in $S, $(ls $H/manifests | wc -l | tr -d ' ') manifests in $TYR_FGX"
