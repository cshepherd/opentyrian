import sys
p=sys.argv[1];cd=[list(map(int,l.split())) for l in open(p+'.tyr_card.txt')]
t=[];acc=0;op=0
for l in open(p+'.tyr_frames.txt'):
    a,b=map(int,l.split())
    if op: acc+=b
    if a:
        if op:t.append(acc)
        op=1;acc=0
# a level starts where a tick is over 20000 lines or the ingame markers have others between
L=[0]+[i+1 for i,x in enumerate(t) if x>12000];L.append(len(t))
for a,b in zip(L,L[1:]):
    s=t[a+1:b];c=cd[a+1:b]
    if len(s)<5: continue
    q=sorted((x-(cd[i+1][5] if i+1<len(cd) else 0))*.0637 for i,x in enumerate(t[a+1:b],a+1))
    print('level from tick %d, %d ticks: load %.1f s, ahead %d tiles in %.2f s; in play: %d tiles sent in %d ticks, %.0f ms in all, worst tick %.0f ms, p99 %.1f, over 28.75 ms: %d'%(a,len(s),(t[a-1] if a else 0)*63.7e-6,cd[a][6],cd[a][5]*63.7e-6,sum(x[3] for x in c),sum(x[3]>0 for x in c),sum(x[4] for x in c if x[3])*.0637,q[-1],q[int(.99*len(q))],sum(x>28.75 for x in q)))
