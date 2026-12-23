#!/bin/zsh
# prof_card.sh TAG: FCC_LINES card build, PC-sampled demo 1 on the card, by function and card lines
T=$1; FL=${FL:-"-fno-safepoints -DTYR_NODRAW -DTYR_CARD"}; S=${TYR_WORK:?source env.sh first}
cd $TYR_BUILD; M=tools/ninja/manifest.json; fl="$FL"
sed -i '' "s|\"flags\": \"--explicit-signed-char -DNDEBUG|\"flags\": \"--explicit-signed-char $fl -DNDEBUG|" $M
touch $TYR_SRC/src/*.c $TYR_SRC/fgx/port/*.c; rm -f bin/tyrian.bin
FCC_LINES=1 ninja bin/tyrian.bin > $S/card/ninja_$T.log 2>&1 || { echo BUILD FAILED; sed -i '' "s| $fl||" $M; exit 1; }
cp bin/tyrian.bin $S/tyrian_$T.bin; rm -rf $S/ld_$T; cp -R tools/tyrian-fgx2/dyn.ld $S/ld_$T
sed -i '' "s| $fl||" $M; echo "manifest leftovers: $(grep -c 'TYR_CARD' $M)"; touch $TYR_SRC/src/*.c $TYR_SRC/fgx/port/*.c
OUT=$S/img/tyr_$T.fs BIN=$S/tyrian_$T.bin $TYR_HARNESS/prep.sh > /dev/null
cd $TYR_FGX; FGX_DISK_BASE=$S/img/tyr_$T.fs $TYR_HARNESS/run.sh tyrcardp > $S/cardrun/prof_$T.log 2>&1
cp /tmp/fgx_test_tyrcardp/pc_samples.json $S/cardrun/pc_$T.json
LD_DIR=$S/ld_$T TOP=100000 python3 $TYR_HARNESS/pcline.py $S/cardrun/pc_$T.json | python3 -c "
import sys,re,collections
c=collections.Counter();tot=0;lines=[]
for l in sys.stdin:
    m=re.match(r'\s*(\d+)\s+[\d.]+%\s+(.*)',l)
    if not m: continue
    n=int(m.group(1)); k=m.group(2); tot+=n; lines.append((n,k))
    g=re.search(r' in (\S+)',k); g=g.group(1) if g else k.strip('()')
    c[g]+=n
for k,n in c.most_common(12): print('%6d %5.1f%%  %s'%(n,100*n/tot,k))
print('--- card and sprite.c lines')
for n,k in lines[:400]:
    if ('fgx_card' in k or 'sprite.c' in k) and n*1000>tot*3: print('%6d %5.1f%%  %s'%(n,100*n/tot,k))
"
