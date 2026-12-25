"""cost.py DIR: a network game's ticks from DIR/tyr_frames.txt and tyr_card.txt, ms: whole, at work, sending, receiving and waiting for the move."""
import sys
D=sys.argv[1]; L=.0637
c=[tuple(map(int,l.split())) for l in open(D+'/tyr_card.txt')]
t=[];a=0
for l in open(D+'/tyr_frames.txt'):
    f,n=map(int,l.split()); a+=n
    if f: t.append(a); a=0
r=[(t[i]*L,(t[i]-c[i][7])*L,c[i][8]*L,c[i][9]*L) for i in range(5,min(len(t),len(c)))]
for k,n in enumerate(('tick','work','send','receive')):
    v=sorted(x[k] for x in r); q=lambda p:v[min(len(v)-1,int(p*len(v)))]
    print('%-8s mean %5.1f  median %5.1f  p95 %5.1f  p99 %5.1f  max %5.1f'%(n,sum(v)/len(v),q(.5),q(.95),q(.99),v[-1]))
