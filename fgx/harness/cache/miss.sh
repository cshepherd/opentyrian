#!/bin/zsh
# miss.sh TAG DEMO...: cache misses a tick of img/tyr_TAG.fs, and its ticks
S=/tmp/scratch/tyr; T=$1; shift
for n in $*; do GSCACHE=$S/place/gs_$T$n.bin FGX_DISK_BASE=$S/img/tyr_$T.fs $S/../run.sh tyrhp$n > $S/place/run_$T$n.log 2>&1
python3 $HOME/Desktop/work/fgx/tools/fgxfs.py cat /tmp/fgx_test_tyrhp$n/fgxroot.fs /root/tyrian21/tyr_frames.txt > $S/place/fr_$T$n.txt 2>/dev/null || python3 $HOME/Desktop/work/fgx/tools/fgxfs.py cat /tmp/fgx_test_tyrhp$n/fgxroot.fs /root/tyr_frames.txt > $S/place/fr_$T$n.txt
python3 $HOME/Desktop/work/fgx/tools/fgxfs.py cat /tmp/fgx_test_tyrhp$n/fgxroot.fs /root/tyr_card.txt > $S/place/cd_$T$n.txt
python3 - $T $n <<'P'
import struct,sys
t,n=sys.argv[1:];S='/tmp/scratch/tyr/place/'
R=list(struct.iter_unpack('<14I',open(S+'gs_%s%s.bin'%(t,n),'rb').read()))
k=sum(l.startswith('1 ') for l in open(S+'fr_%s%s.txt'%(t,n)))-1
print('%s demo %s: %d ticks, %.2f ms, misses %.0f = %.2f ms'%(t,n,k,sum(r[1] for r in R)/16000/k,sum(r[3]+r[7] for r in R)/k,sum(r[3]+r[7] for r in R)/k*.00051))
P
done
