"""net.py DIR [d...]: ticks less the prefetch's lines, card log medians, uploads in the tick."""
import sys,os
D=sys.argv[1]
for d in sys.argv[2:] or '12345':
    f=D+'/fr%s.txt'%d
    if not os.path.exists(f): continue
    cd=[tuple(map(int,l.split())) for l in open(D+'/cd%s.txt'%d)]
    t=[];acc=0;op=0
    for l in open(f):
        a,b=map(int,l.split())
        if op: acc+=b
        if a:
            if op: t.append(acc)
            op=1;acc=0
    v=sorted((x-cd[i+1][5])*.0637 for i,x in enumerate(t) if i+1<len(cd) and i>0); n=len(v)
    q=lambda p:v[min(n-1,int(p*n))]
    s=sorted(c[4]*.0637 for c in cd); k=sorted(c[2] for c in cd); b=sorted(c[0]+c[1] for c in cd)
    print("demo %s: med %.1f p95 %.1f p99 %.1f ms, over 28.75: %.2f%% | desc med %d p99 %d max %d | send ms med %.1f p99 %.1f | bytes med %d p99 %d | up %d"%(d,q(.5),q(.95),q(.99),100*sum(x>28.75 for x in v)/n,k[n//2],k[int(.99*n)],k[-1],s[n//2],s[int(.99*n)],b[n//2],b[int(.99*n)],sum(c[3] for c in cd)))
