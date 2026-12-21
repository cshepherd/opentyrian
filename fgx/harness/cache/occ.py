import io,contextlib
with contextlib.redirect_stdout(io.StringIO()): exec(open('cfit.py').read())
N=6633
ops={r[0]:r for r in R}
pcs=sorted(ops);ln={}
for a,b in zip(pcs,pcs[1:]):
    s=bank.get(a>>16);ln[a]=L[s].get(a&0xffff,2) if s else min(3,b-a)
for thr in(2,1,.9,.5,.1,.01):
    print('code bytes run on >= %.2f of ticks (executions/tick): game %d, other %d'%(thr,sum(ln.get(p,2) for p in pcs if ops[p][2]>=thr*N and p>>16 in bank),sum(ln.get(p,2) for p in pcs if ops[p][2]>=thr*N and p>>16 not in bank)))
print('code misses/tick by bank',sorted(((round(sum(r[3] for r in R if r[0]>>16==b)/N),bank.get(b,'%02X'%b)) for b in {p>>16 for p in pcs}),reverse=True)[:14])
print('data misses/tick by bank',sorted(((round(sum(r[7] for r in R if r[0]>>16==b)/N),bank.get(b,'%02X'%b)) for b in {p>>16 for p in pcs}),reverse=True)[:8])
# occupancy of 32K slots by code run on most ticks
occ=[0]*32768
for p in pcs:
    if ops[p][2]>=.5*N:
        for i in range(ln.get(p,2)):occ[(p+i)&0x7fff]+=1
print('slots with 0,1,2,3,4+ frequently run code bytes',[sum(o==k for o in occ) for k in range(4)],sum(o>3 for o in occ))
print('per 2K',[round(sum(occ[i:i+2048])/2048,2) for i in range(0,32768,2048)])
t=sorted(((v[2]+v[6],k,v) for k,v in G.items()),reverse=True)[:22]
for m_,k,v in t:print('%6.0f misses/tick = %.2f ms  %6.2f ms clock@16  %s'%(m_/N,m_/N*.00052,v[0]/16000/N,k))
tm=(T[2]+T[6]);print('all misses %.0f = %.2f ms'%(tm,tm*.00052))
