import struct,bisect,sys
from collections import defaultdict
sys.path.insert(0,'/Users/me/Desktop/work/opentyrian/fgx/harness');import hwprof
S='/tmp/scratch/tyr/';segs=hwprof.segments(S+'ld_'+sys.argv[2])
bank={0x70:'seg0',0x71:'seg2',0x72:'seg3',0x73:'seg4',0x74:'seg5',0x75:'seg6',0x76:'seg7'};A=defaultdict(lambda:[0]*5)
for r in struct.iter_unpack('<14I',open(sys.argv[1]+'.bin','rb').read()):
    b=r[0]>>16
    if b in bank:
        a,x,_=segs[bank[b]];k=x[bisect.bisect_right(a,r[0]&65535)-1]
    else:k='%02X'%b
    z=A[k];z[0]+=r[1]/10000;z[1]+=r[3]*.00051;z[2]+=r[7]*.00051;z[3]+=r[12]*.0008;z[4]+=r[11]/1000
print('ms at 10 MHz: clocks, code misses, data misses, slow; Kwrites');t=[sum(v[i] for v in A.values()) for i in range(5)];print('total',*[round(x) for x in t])
for k in sorted(A,key=lambda k:-sum(A[k][:4]))[:int(sys.argv[3])]:print('%-34s'%k,*['%8.0f'%x for x in A[k]])
