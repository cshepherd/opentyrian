import os,struct,bisect,sys
from collections import defaultdict
sys.path.insert(0,os.environ['TYR_HARNESS']);import hwprof
S=os.environ['TYR_WORK']+'/'
bank={int(os.environ.get('TYR_BANK','70'),16)+i:s for i,s in enumerate(('seg0','seg2','seg3','seg4','seg5','seg6','seg7'))}
def prof(T):
    segs=hwprof.segments(S+'ld_'+T);A=defaultdict(lambda:[0,0])
    for d,N in((1,6633),(2,4988),(3,2192),(4,1732),(5,2981)):
        for r in struct.iter_unpack('<14I',open(S+'place/gs_%s%d.bin'%(T,d),'rb').read()):
            b=r[0]>>16
            if b in bank:
                a,x,_=segs[bank[b]];k=x[bisect.bisect_right(a,r[0]&65535)-1]
            else:k='%02X'%b
            A[k][0]+=(1.02*r[1]/16000+.08*r[11]/1000)/N/5;A[k][1]+=.51*(r[3]+r[7])/1000/N/5
    return A
a,b=prof(sys.argv[1]),prof(sys.argv[2])
print('mean of five demos, ms a tick: total %.2f+%.2f -> %.2f+%.2f'%tuple(sum(v[i] for v in p.values()) for p in(a,b) for i in(0,1)))
K=set(a)|set(b);d=lambda k,i:b[k][i]-a[k][i]
for i,t in((0,'instructions'),(1,'misses')):
    print(t)
    for k in sorted(K,key=lambda k:-abs(d(k,i)))[:16]:print('  %-34s %6.3f -> %6.3f  %+.3f'%(k,a[k][i],b[k][i],d(k,i)))
