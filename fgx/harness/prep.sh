#!/bin/zsh
# prep.sh -- copy the worktree's UFS image and add OpenTyrian + its data.
set -e
W=$TYR_BUILD; M=$TYR_FGX; D=${TYR_WORK:?source env.sh first}/img
OUT=${OUT:-$D/tyr.fs}; BIN=${BIN:-$W/bin/tyrian.bin}
cp $W/disk/fgxrelease.fs $OUT
F=(python3 $M/tools/fgxfs.py)
$F mkdir $OUT /root/tyrian21
for f in $TYR_DATA/*; do
  case "${f:l}" in *.exe|*.ovl|*.doc|*.diz|*.txt) continue;; esac
  $F put $OUT "$f" "/root/tyrian21/${${f:t}:l}" > /dev/null
done
for f in ${D%/img}/snd/{doc.mus,doc.snd,card.dat}(N); do $F put $OUT $f /root/tyrian21/${f:t} > /dev/null; done
$F put $OUT $BIN /root/tyrian > /dev/null
$F fsck $OUT | tail -2
