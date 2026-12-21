#!/bin/zsh
# build_card.sh TAG [extra flags]: Tyrian with TYR_CARD (+NODRAW, no safepoints) -> img/tyr_TAG.fs
T=$1; shift; X="$*"
S=/tmp/scratch/tyr
cd ~/Desktop/work/fgx-tyrian; M=tools/ninja/manifest.json
fl="-fno-safepoints -DTYR_NODRAW -DTYR_CARD $X"
sed -i '' "s|\"flags\": \"--explicit-signed-char -DNDEBUG|\"flags\": \"--explicit-signed-char $fl -DNDEBUG|" $M
touch ~/Desktop/work/opentyrian/src/*.c ~/Desktop/work/opentyrian/fgx/port/*.c
rm -f bin/tyrian.bin
ninja bin/tyrian.bin > $S/card/ninja_$T.log 2>&1; rc=$?
grep -E "error|FAILED|data ends" $S/card/ninja_$T.log | head
[ $rc = 0 ] && cp bin/tyrian.bin $S/tyrian_$T.bin
sed -i '' "s| $fl||" $M
echo "manifest leftovers: $(grep -c 'TYR_NODRAW\|TYR_CARD\|safepoints' $M)"
touch ~/Desktop/work/opentyrian/src/*.c ~/Desktop/work/opentyrian/fgx/port/*.c
[ $rc = 0 ] || { echo "BUILD FAILED"; exit 1; }
OUT=$S/img/tyr_$T.fs BIN=$S/tyrian_$T.bin $S/img/prep.sh | tail -1 | cut -c1-40
