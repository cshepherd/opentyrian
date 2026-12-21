import sys,io,contextlib,math
with contextlib.redirect_stdout(io.StringIO()): exec(open('cls.py').read())
L={s:{L0[0]:len(L0[1]) for L0 in v} for s,v in ins.items()}
fn=defaultdict(lambda:[0,0,set()])
for (s,o),k in A.items():
    if s in segs: r=fn[name(s,o)]; r[0]+=k*f; r[2].add((s,o))
for (s,o),k in M.items():
    if s in segs: r=fn[name(s,o)]; r[1]+=k*g; r[2].add((s,o))
# hw per PC density: ms per distinct code byte sampled -> "how often each byte runs"
rows=[]
for n_,(h,m_,pcs) in fn.items():
    if h+m_<0.15 or n_=='_fgx_card_io_regs' or m_<=0: continue
    by=sum(L[s].get(o,2) for s,o in pcs)
    rows.append((m_*1000/by,h/m_,h,m_,by,n_))
rows.sort()
print('us/tick per code byte (MAME): cold -> hot')
for r in rows: print('%7.2f ratio %5.2f hw %5.2f mame %5.2f bytes %5d %s'%r)
q=len(rows)
def grp(lo,hi):
    x=[r for r in rows if lo<=r[0]<hi];print('density %.1f-%.1f: %d functions hw %.2f mame %.2f ratio %.2f'%(lo,hi,len(x),sum(r[2] for r in x),sum(r[3] for r in x),sum(r[2] for r in x)/sum(r[3] for r in x)))
for a,b in((0,.3),(.3,.5),(.5,1),(1,2),(2,99)):
    try:grp(a,b)
    except ZeroDivisionError:pass
allpc=set(k for k in list(A)+list(M) if k[0] in segs)
print('distinct code bytes sampled, lower bound',sum(L[s].get(o,2) for s,o in allpc))
# direct mapped, chance of conflicts
for size in(8192,32768):
    occ=defaultdict(set)
    for s,o in allpc: occ[o%size].add(s+str(o//size))
    print(size,'offsets shared by >1 code place %.2f'%(sum(len(v)>1 for v in occ.values())/len(occ)))
