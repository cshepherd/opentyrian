#!/bin/zsh
# mkdisk.sh TAG OUT.fs: a disk to give away: FGX's release image, the game and its files, the network test (net/hw),
# in /etc/manifest like the system's own, and /root/show with the demos of $TYR_WORK/lv/data (levels/mk.py), which share the game's files but for tyrian4.lvl
set -e
S=${TYR_WORK:?source env.sh first}; O=$2; F=(python3 $TYR_FGX/tools/fgxfs.py); cp $TYR_BUILD/disk/fgxrelease.fs $O
$F mkdir $O /root/tyrian21; $F mkdir $O /root/levels
for f in $TYR_DATA/* $S/snd/{doc.mus,doc.snd,card.dat}; do n=${${f:t}:l}
  case $n in *.exe|*.ovl|*.doc|*.diz|*.txt) continue;; esac
  $F put $O "$f" "/root/tyrian21/$n" > /dev/null
  case $n in demo.*|tyrian4.lvl) ;; *) $F link $O "/root/tyrian21/$n" "/root/levels/$n" > /dev/null;; esac
done
for f in $S/lv/data/demo.* $S/lv/data/tyrian4.lvl; do $F put $O $f /root/levels/${f:t} > /dev/null; done
$F put $O $S/tyrian_$1.bin /root/tyrian 755 > /dev/null
$F put $O $TYR_HARNESS/net/hw/nettest /root/nettest > /dev/null
$F put $O $TYR_HARNESS/guest/show.sh /root/show > /dev/null
$F put $O $TYR_HARNESS/guest/hitch.sh /root/hitch > /dev/null
$F put $O $TYR_HARNESS/guest/play.sh /root/play > /dev/null
$F put $O $TYR_HARNESS/guest/skip.sh /root/skip > /dev/null
python3 $TYR_FGX/tools/reimage.py --manifest $O > $S/manifest.$$; $F put --replace $O $S/manifest.$$ /etc/manifest > /dev/null; rm $S/manifest.$$
$F fsck $O | tail -1
