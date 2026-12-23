#!/bin/zsh
# prep.sh -- copy the worktree's UFS image and add OpenTyrian + its data.
set -e
W=~/Desktop/work/fgx-tyrian; M=~/Desktop/work/fgx; D=/tmp/scratch/tyr/img
OUT=${OUT:-$D/tyr.fs}; BIN=${BIN:-$W/bin/tyrian.bin}
cp $W/disk/fgxroot.fs $OUT
F=(python3 $M/tools/fgxfs.py)
$F mkdir $OUT /root/tyrian21
for f in ~/Downloads/tyrian21/*; do
  case "${f:l}" in *.exe|*.ovl|*.doc|*.diz|*.txt) continue;; esac
  $F put $OUT "$f" "/root/tyrian21/${${f:t}:l}" > /dev/null
done
for f in ${D%/img}/snd/doc.mus ${D%/img}/snd/doc.snd; do $F put $OUT $f /root/tyrian21/${f:t} > /dev/null; done
$F put $OUT $BIN /root/tyrian > /dev/null
$F fsck $OUT | tail -2
