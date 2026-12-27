"""byfn.py LD OUT.bin TICKS [MHZ]: ms a tick by function, a miss at 0.51 us and an access to the slow side at 2.2; N=26 lines."""
import os,struct,sys
from collections import defaultdict
sys.path.insert(0,os.environ['TYR_HARNESS']);import hwprof,bisect
S=os.environ['TYR_WORK']+'/'
ld,gs,ticks,mhz=sys.argv[1],sys.argv[2],int(sys.argv[3]),float(sys.argv[4]) if len(sys.argv)>4 else 16
segs=hwprof.segments(S+ld);R=list(struct.iter_unpack('<14I',open(gs,'rb').read()));bb=defaultdict(list)
for r in R:bb[r[0]>>16].append(r)
def ms(r):return r[1]/(mhz*1000)+(r[3]+r[7])*.00051+r[12]*.0022
A=defaultdict(float)
for b,v in bb.items():
    t=[s for s,(k,n,code) in segs.items() if len(v)>20 and sum((r[0]&0xffff) in code for r in v)/len(v)>.97]
    for r in v:
        if t:
            k,names,_=segs[t[0]];i=bisect.bisect_right(k,r[0]&0xffff)-1;A[names[i] if i>=0 else t[0]]+=ms(r)
        else:A['bank %02X'%b]+=ms(r)
T=sum(A.values());print('%.2f ms a tick'%(T/ticks))
for k in sorted(A,key=lambda k:-A[k])[:int(os.environ.get('N','26'))]:print('%-36s %6.2f ms %5.1f%%'%(k,A[k]/ticks,100*A[k]/T))
