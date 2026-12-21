import sys,collections
def pct(v,p): v=sorted(v); return v[min(len(v)-1,int(len(v)*p))]
for d in range(1,6):
    spr=[];px=[];bg=[];kinds=collections.Counter();surfs=collections.Counter()
    cs=0;cp=0;cb=0;fr=0
    for l in open(sys.argv[1]+'/t%d.txt'%d):
        if l[0]=='S':
            p=l.split(); cs+=1; cp+=int(p[7])*int(p[8]); kinds[p[1]]+=1; surfs[p[2]]+=1
        elif l.startswith('E BG'):
            cb+=1
        elif l[0]=='F':
            p=l.split()
            if p[2]=='1': spr.append(cs);px.append(cp);bg.append(cb)
            cs=cp=cb=0
    n=len(spr)
    print("demo %d: %d in-game frames"%(d,n))
    print("   sprite draws/frame  median %d  p95 %d  p99 %d  max %d"%(pct(spr,.5),pct(spr,.95),pct(spr,.99),max(spr)))
    print("   sprite pixels/frame median %d  p99 %d"%(pct(px,.5),pct(px,.99)))
    print("   background layers/frame median %d  max %d"%(pct(bg,.5),max(bg)))
    print("   kinds",kinds.most_common(8),"surfaces",dict(surfs))
