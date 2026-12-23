"""excess.py CARD_DIR: tick time over the no-draw build's same tick, against descriptors and sending."""
import os,sys
S=os.environ['TYR_WORK']
def ticks(f):
    t=[];acc=0;op=0
    for l in open(f):
        a,b=map(int,l.split())
        if op: acc+=b
        if a:
            if op: t.append(acc)
            op=1;acc=0
    return t
def solve(A,y):
    n=len(A[0]); M=[[sum(r[i]*r[j] for r in A) for j in range(n)]+[sum(r[i]*v for r,v in zip(A,y))] for i in range(n)]
    for i in range(n):
        p=M[i][i]; M[i]=[x/p for x in M[i]]
        for k in range(n):
            if k!=i: f=M[k][i]; M[k]=[a-f*b for a,b in zip(M[k],M[i])]
    return [r[-1] for r in M]
D=sys.argv[1]
for d in '12345':
    a=ticks(D+'/fr%s.txt'%d); b=ticks(S+'/t5/sh16/fr%s.txt'%d); cd=[tuple(map(int,l.split())) for l in open(D+'/cd%s.txt'%d)]
    n=min(len(a),len(b),len(cd)-1); rows=[]
    for i in range(20,n): rows.append((cd[i+1][2],(cd[i+1][4])*.0637,(a[i]-cd[i+1][5]-b[i])*.0637,b[i]*.0637,cd[i+1][1]))
    x=sorted(r[2] for r in rows); m=len(x)
    k=solve([(1,r[0]) for r in rows],[r[2]-r[1] for r in rows])
    over=[r for r in rows if r[2]+r[3]>28.75]
    print("demo %s len %d/%d: excess med %.1f p99 %.1f ms; less sending = %.2f ms + %.1f us/descriptor; over gate %d, of them baseline alone over %d, mean desc %.0f send %.1f excess %.1f"%(d,len(a),len(b),x[m//2],x[int(.99*m)],k[0],k[1]*1000,len(over),sum(r[3]>28.75 for r in over),sum(r[0] for r in over)/max(1,len(over)),sum(r[1] for r in over)/max(1,len(over)),sum(r[2] for r in over)/max(1,len(over))))
    if len(sys.argv)>2 and d in sys.argv[2]:
        for r,i in sorted(((rows[j],j+20) for j in range(len(rows))),key=lambda z:-z[0][2])[:25:1]: print("   tick %d desc %d send %.1f excess %.1f base %.1f bytes %d up %d"%(i,r[0],r[1],r[2],r[3],r[4],cd[i+1][3]))
        print("   run", [ (round(rows[j][2],1),rows[j][0],round(rows[j][3],1)) for j in range(800,840)])
