import io,os,contextlib,struct
with contextlib.redirect_stdout(io.StringIO()): exec(open('cold.py').read())
b=open(D+'cache_1.bin','rb').read();R=list(struct.iter_unpack('<14I',b))
assert len(b)%56==0
bank={int(os.environ.get('TYR_BANK','70'),16)+i:s for i,s in enumerate(('seg0','seg2','seg3','seg4','seg5','seg6','seg7'))}
G=defaultdict(lambda:[0]*14)
for r in R:
    s=bank.get(r[0]>>16);k=name(s,r[0]&0xffff) if s else '%02X'%(r[0]>>16)
    q=G[k]
    for i in range(13):q[i]+=r[i+1]if i<13 else 0
    q[13]+=1
T=[sum(v[i] for v in G.values())/6633 for i in range(14)]
print('per tick: %.2f ms at 16 MHz, ops %d, code misses %s, data misses %s, writes %d, slow %d, data reads %d'%(T[0]/16000,T[1],[round(x) for x in T[2:6]],[round(x) for x in T[6:10]],T[10],T[11],T[12]))
hwf=defaultdict(float)
for (s,o),v in A.items():
    if s in segs:hwf[name(s,o)]+=v*f
fs=[k for k in G if hwf.get(k,0)>.1 and k!='_fgx_card_io_regs']
y=[hwf[k] for k in fs]
def lsq(X,y,w):
    n=len(X);M_=[[sum(w[i]*X[a][i]*X[b][i] for i in range(len(y))) for b in range(n)]+[sum(w[i]*X[a][i]*y[i] for i in range(len(y)))] for a in range(n)]
    for a in range(n):
        p=M_[a][a];M_[a]=[v/p for v in M_[a]]
        for b in range(n):
            if b!=a:
                q=M_[b][a];M_[b]=[u-q*v for u,v in zip(M_[b],M_[a])]
    return [r[-1] for r in M_]
def fit(X,lab):
    w=[1/max(v,.05) for v in y];c=lsq(X,y,w);e=[sum(a*b[i] for a,b in zip(c,X))-y[i] for i in range(len(y))]
    print('%-28s coef %s  rms %.3f weighted %.3f'%(lab,[round(v,2) for v in c],(sum(v*v for v in e)/len(y))**.5,(sum(u*v*v for u,v in zip(w,e))/len(y))**.5));return c
g_=lambda i:[G[k][i]/6633/1000 for k in fs]
add=lambda a,b:[u+v for u,v in zip(a,b)]
ms10=[v/10 for v in g_(0)]
print(len(fs),'functions, coefficients: x clock time at 10 MHz, then us per event')
fit([ms10],'clock only');fit([ms10,g_(10)],'clock,writes')
for i,n_ in enumerate(('32K/1','32K/4','8K/1','32K/1 no alloc')):
    m_=add(g_(2+i),g_(6+i))
    fit([ms10,m_],n_+' miss');fit([ms10,m_,g_(10)],n_+' miss,write');fit([ms10,g_(2+i),g_(6+i),g_(10)],n_+' code,data,write')
