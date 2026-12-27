#!/bin/zsh
# build_card.sh TAG [extra flags]: the game as FGX's manifest has it, for the card -> tyrian_TAG.bin, img/tyr_TAG.fs
T=$1; shift; X="$*"
S=${TYR_WORK:?source env.sh first}
cd $TYR_BUILD; M=tools/ninja/manifest.json
grep -q 'DTYR_CARD' $M || { echo "$TYR_BUILD's manifest does not build for the card: it wants #92 as of 2026-12-27"; exit 1; }
flags() { [ -z "$X" ] || sed -i '' "$1" $M; }  # the extra ones are in the manifest while it builds
flags "s|\"flags\": \"--explicit-signed-char |&$X |"
touch $TYR_SRC/src/*.c $TYR_SRC/fgx/port/*.c
rm -f bin/tyrian.bin
ninja bin/tyrian.bin > $S/card/ninja_$T.log 2>&1; rc=$?
grep -E "error|FAILED|data ends" $S/card/ninja_$T.log | head
[ $rc = 0 ] && cp bin/tyrian.bin $S/tyrian_$T.bin
flags "s|\(--explicit-signed-char \)$X |\1|"
n=0; [ -z "$X" ] || n=$(grep -cF -- "--explicit-signed-char $X " $M); echo "manifest leftovers: $n"
touch $TYR_SRC/src/*.c $TYR_SRC/fgx/port/*.c
[ $rc = 0 ] || { echo "BUILD FAILED"; exit 1; }
OUT=$S/img/tyr_$T.fs BIN=$S/tyrian_$T.bin $TYR_HARNESS/prep.sh | tail -1 | cut -c1-40
