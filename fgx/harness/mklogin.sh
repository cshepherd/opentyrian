#!/bin/zsh
# mklogin.sh OUT GAME...: FGX to give away with games on its login panel, which it starts at (fdm(8), bootscreen(8)).  GAME is
# a directory for FGX's games disk (mkgame.sh; games(5)).
#     OUT.fs       a system's disk with the games in it: for `reimage -b' or a SmartPort disk.  Not made when they have no room
#     OUT-sd.img   a whole SD card: the system, room for the next one, and the games' disk
# SNESMAX=4 in the environment puts that slot into /etc/games.conf: for one's own machine, not for a disk to give away
set -e
F=(python3 ${TYR_BUILD:?source env.sh first}/tools/fgxfs.py); O=$1; shift; T=$(mktemp -d); S=$T/sys.fs
finish() { python3 $TYR_BUILD/tools/reimage.py --manifest $1 > $T/manifest; $F put --replace $1 $T/manifest /etc/manifest > /dev/null; $F fsck $1 | tail -1; }
cp $TYR_BUILD/disk/fgxrelease.fs $S
$F cat $S /etc/ttys | sed 's,^console /bin/sh           ,console /usr/libexec/fdm  ,' > $T/ttys
grep -q '^console /usr/libexec/fdm' $T/ttys
$F put --replace $S $T/ttys /etc/ttys > /dev/null
echo 'a picture while the machine starts: bootscreen(8)' > $T/bootscreen
$F put $S $T/bootscreen /etc/bootscreen > /dev/null
if [ -n "$SNESMAX" ]; then
  $F cat $S /etc/games.conf | sed "s/^#SNESMAX=.*/SNESMAX=$SNESMAX/" > $T/games.conf
  $F put --replace $S $T/games.conf /etc/games.conf > /dev/null
fi
$TYR_BUILD/tools/make_games.sh $T/games.fs "$@"
cp $S $O.fs
if (for g in "$@"; do
      $F mkdir $O.fs /usr/fgx/lib/games/${g:t}
      for f in $g/*(.); do m=644; [ -x $f ] && m=755; $F put $O.fs "$f" "/usr/fgx/lib/games/${g:t}/${f:t}" $m; done
    done) > /dev/null 2>$T/why
then finish $O.fs; else tail -1 $T/why; echo "no $O.fs: the games have no room on a system's disk"; rm $O.fs; fi
finish $S
python3 $TYR_HARNESS/sdcard.py $S $O-sd.img $T/games.fs
rm -r $T
