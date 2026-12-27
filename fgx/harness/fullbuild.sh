#!/bin/zsh
# fullbuild.sh LABEL -- image + kernel checks, regenerating stale tracked patch tables until stable.
S=${TYR_WORK:?source env.sh first}/img; L=$S/build_$1.log
cd $TYR_BUILD
for i in 1 2 3 4 5 6; do
  ninja -k 0 disk/fgxrelease.fs build/.kernel_checked > $L 2>&1
  cmds=$(grep -A1 "is STALE" $L | grep "^  python3" | sort -u)
  [ -z "$cmds" ] && break
  echo "round $i: regenerating $(echo $cmds | wc -l | tr -d ' ') table(s)"
  echo "$cmds" | while read -r line; do eval "$line" >/dev/null; done
done
echo "$1: FAILED lines: $(grep -c FAILED $L)"; grep FAILED $L | head -3
