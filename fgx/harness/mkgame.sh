#!/bin/zsh
# mkgame.sh PROGRAM SOUNDS OUT COMMIT: the directory OUT, named tyrian, for FGX's games disk (tools/make_games.sh there):
# the program, the game's files, those made from them (doc.mus, doc.snd and card.dat, in SOUNDS), and fgx/games
set -e
G=${TYR_HARNESS:?source env.sh first}/../games; O=$3; mkdir -p $O
for f in $TYR_DATA/* $2/{doc.mus,doc.snd,card.dat}; do n=${${f:t}:l}
  case $n in license.doc|manual.doc) ;; *.exe|*.ovl|*.doc|*.diz|*.txt) continue;; esac
  cp $f "$O/$n"; chmod 644 "$O/$n"
done
cp $1 $O/tyrian; chmod 755 $O/tyrian
cp $G/title $G/start $TYR_SRC/COPYING $O; sed "s/@COMMIT@/$4/" $G/README > $O/README
