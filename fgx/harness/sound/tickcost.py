# tickcost.py TAG DEMO: what the sound's interrupt did in a gss_ run, by part
import os,struct,sys,re
sys.path.insert(0,os.environ['TYR_HARNESS']);import hwprof
S=os.environ['TYR_WORK']+'/'
tag,n=sys.argv[1:3]; ld=S+'ld_'+(sys.argv[3] if len(sys.argv)>3 else tag)
import glob,subprocess
lab={}
for f in glob.glob(ld+'/seg*_Output.txt'):
    on=0
    for l in open(f,errors='replace'):
        if 'fgx_loudness.0.s' not in l: continue
        p=l.split('|')
        if len(p)<7: continue
        m=re.search(r'\| *([0-9A-F]{2})/([0-9A-F]{4}) ',l); t=p[-1].strip()
        if not m: continue
        if t.startswith('@') : lab.setdefault(t.split()[0],(re.search(r'seg(\d)',f.split('/')[-1])[1],int(m[2],16)))
bk={s:int(os.environ.get('TYR_BANK','70'),16)+i for i,s in enumerate('0234567')}
lo=lab['@tick'];hi=lab['@in']; b=bk[lo[0]]
R=[r for r in struct.iter_unpack('<14I',open(S+'place/gss_%s%s.bin'%(tag,n),'rb').read()) if r[0]>>16==b and lo[1]<=r[0]&65535<hi[1]]
at={r[0]&65535:r for r in R}
print('fields at tick',at[lo[1]])
L=sorted((v[1],k) for k,v in lab.items() if v[0]==lo[0] and lo[1]<=v[1]<hi[1])
tot=[0]*4
for i,(a,k) in enumerate(L):
    e=L[i+1][0] if i+1<len(L) else hi[1]
    rs=[r for r in R if a<=r[0]&65535<e]
    if rs: c=[sum(r[j] for r in rs) for j in (1,3,7,12)]; tot=[x+y for x,y in zip(tot,c)]; print('%-6s times %8d clocks %9d missc %7d missd %7d slow %7d'%(k,at.get(a,[0]*14)[2],*c))
print(tot)
