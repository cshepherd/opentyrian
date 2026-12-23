#!/bin/zsh
# miss.sh TAG DEMO...: cache misses a tick of img/tyr_TAG.fs, and its ticks
S=${TYR_WORK:?source env.sh first}; T=$1; shift
for n in $*; do GSCACHE=$S/place/gss_$T$n.bin FGX_DISK_BASE=$S/img/tyr_$T.fs $TYR_HARNESS/run.sh tyrhs$n > $S/place/runs_$T$n.log 2>&1
python3 $TYR_FGX/tools/fgxfs.py cat /tmp/fgx_test_tyrhs$n/fgxroot.fs /root/tyrian21/tyr_frames.txt > $S/place/frs_$T$n.txt 2>/dev/null || python3 $TYR_FGX/tools/fgxfs.py cat /tmp/fgx_test_tyrhs$n/fgxroot.fs /root/tyr_frames.txt > $S/place/frs_$T$n.txt
python3 $TYR_FGX/tools/fgxfs.py cat /tmp/fgx_test_tyrhs$n/fgxroot.fs /root/tyr_card.txt > $S/place/cds_$T$n.txt
python3 - $T $n <<'P'
import os,struct,sys
t,n=sys.argv[1:];S=os.environ['TYR_WORK']+'/place/'
R=list(struct.iter_unpack('<14I',open(S+'gss_%s%s.bin'%(t,n),'rb').read()))
k=sum(l.startswith('1 ') for l in open(S+'frs_%s%s.txt'%(t,n)))-1
print('%s demo %s: %d ticks, %.2f ms, misses %.0f = %.2f ms'%(t,n,k,sum(r[1] for r in R)/16000/k,sum(r[3]+r[7] for r in R)/k,sum(r[3]+r[7] for r in R)/k*.00051))
P
done
