import sys,statistics as s
e=lambda r,f=10:r[1]/f/1000+(r[2]+r[3])*.00051+r[4]*.0008
for n in sys.argv[1:]:
    r=[tuple(map(int,l.split())) for l in open(n+'.log')];v=[e(x) for x in r]
    m=v[60:244];big=[x for x in m if x>30];w=v[334:352]
    # a change: the frame that makes it, and the next, that sends it
    print(n,'total %.1f s'%(sum(v)/1000),'| idle %.0f'%s.median(m),'| change',[round(m[i]+m[i+1]) for i in range(len(m)-1) if m[i]>60 and (i==0 or m[i-1]<30)],'| preview %.0f'%s.median(w),'| logo %.0f'%s.median(v[9:34]))
