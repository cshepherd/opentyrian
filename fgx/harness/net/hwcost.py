"""hwcost.py GSCACHE_FILE LD_DIR TICKS [TOP]: clocks and cache misses a tick, as ms at 16 MHz and on a TransWarp GS at 10 MHz (../menus/fn.py's sums), by function and for what is not the game's."""
import bisect,os,struct,sys
from collections import defaultdict
sys.path.insert(0,os.environ['TYR_HARNESS']);import hwprof
segs=hwprof.segments(sys.argv[2]); N=int(sys.argv[3]); R=list(struct.iter_unpack('<14I',open(sys.argv[1],'rb').read()))
B=defaultdict(set)
for r in R: B[r[0]>>16].add(r[0]&65535)
bank={}
for b,o in B.items():
    q,s=max((sum(x in code for x in o)/len(o),s) for s,(_,_,code) in segs.items())
    if q>.95 and len(o)>20: bank[b]=s
A=defaultdict(lambda:[0]*3)
for r in R:
    b=r[0]>>16
    if b in bank:
        a,x,_=segs[bank[b]];k=x[bisect.bisect_right(a,r[0]&65535)-1]
    else: k='bank %02X'%b
    z=A[k];z[0]+=r[1]/16000/N;z[1]+=(r[1]/10000+(r[3]+r[7])*.00051)/N;z[2]+=(r[3]+r[7])/N
def row(k,v): print('%-34s %7.2f ms   %7.2f ms at 10 MHz   %6d misses'%(k,*v))
T=[sum(v[i] for v in A.values()) for i in range(3)];row('all',T)
row('not the game',[sum(v[i] for k,v in A.items() if k.startswith('bank')) for i in range(3)])
for k in sorted(A,key=lambda k:-A[k][1])[:int(sys.argv[4]) if len(sys.argv)>4 else 30]: row(k,A[k])
