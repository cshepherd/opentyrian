# kprof.py BINFILE BANK: the kernel's time by routine
import struct,sys,re,bisect
from collections import defaultdict
f,bk=sys.argv[1],int(sys.argv[2],16); W='/Users/me/Desktop/work/fgx-tyrian/build/'
L=[]
for n in ('fgx_S01_KernelMain_Output.txt','fgx_S02_BlockDriver_Output.txt'):
    for l in open(W+n,errors='replace'):
        m=re.search(r'\| *02/([0-9A-F]{4}) ',l)
        if not m: continue
        t=l.rstrip('\n').split('|')[-1]
        if 'Equivalence' in l or not t.strip(): continue
        x=t.split(';')[0]
        if x and x[0]==' ' and len(x)>1 and x[1] not in ' ;@*]' : L.append((int(m[1],16),x.split()[0]))
L=sorted(set(L)); A=[a for a,_ in L]
Z=defaultdict(lambda:[0]*5)
for r in struct.iter_unpack('<14I',open(f,'rb').read()):
    if r[0]>>16==bk:
        k=bisect.bisect_right(A,r[0]&65535)-1; z=Z[L[k][1] if k>=0 else '?']
        for i,j in enumerate((1,3,7,12)): z[i]+=r[j]
        z[4]=max(z[4],r[2])
t=[sum(z[i] for z in Z.values()) for i in range(4)]; print('clocks, code misses, data misses, slow; most times',t)
for k in sorted(Z,key=lambda k:-Z[k][0]-5*Z[k][1])[:40]: print('%-28s'%k,*['%9d'%x for x in Z[k]])
