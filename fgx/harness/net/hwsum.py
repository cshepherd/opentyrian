"""hwsum.py GSCACHE_FILE LD_DIR TICKS: what a tick of a network game is made of, on a TransWarp GS at 16 and at 10 MHz: clocks, and 0.51 us a cache miss."""
import bisect,os,struct,sys
from collections import defaultdict
sys.path.insert(0,os.environ['TYR_HARNESS']);import hwprof
segs=hwprof.segments(sys.argv[2]); N=int(sys.argv[3]); R=list(struct.iter_unpack('<14I',open(sys.argv[1],'rb').read()))
def match(R,segs):
    B=defaultdict(set)
    for r in R: B[r[0]>>16].add(r[0]&65535)
    out={}
    for b,o in B.items():
        q,s=max((sum(x in c for x in o)/len(o),s) for s,(_,_,c) in segs.items())
        if q>.95 and len(o)>20: out[b]=s
    return out
def codes(f):
    import re; c=set()
    for l in open(f,errors='replace'):
        w=l.split('|')
        if len(w)>7 and w[2].strip()=='Code':
            m=re.match(r'\s*[0-9A-F]{2}/([0-9A-F]{4})',w[6]); m and c.add(int(m.group(1),16))
    return c
game=match(R,segs)
net=match(R,{k:(0,0,codes(os.environ['TYR_BUILD']+'/build/bsdnet/bsdnet%s/_Output.txt'%k)) for k in '0123'})
idle={'fgx_ms','_fgx_trace_vline','SDL_Delay','fgx_tick_lines','fgx_frames','SDL_GetTicks','trace_virtual','fgx_tick_on','delayUntilElapsed'}
S=defaultdict(lambda:[0,0])
for r in R:
    b=r[0]>>16
    if b in game:
        a,x,_=segs[game[b]];k=x[bisect.bisect_right(a,r[0]&65535)-1]
        g='waiting' if k in idle else 'network.c, fgx_net.c' if 'network' in k or 'SDLNet' in k or 'packet' in k else 'the game'
    elif b in net: g='the network stack'
    else: g='kernel, libc, floats'
    S[g][0]+=r[1]/N; S[g][1]+=(r[3]+r[7])/N
T=[0,0]
for g,(c,m) in sorted(S.items()):
    a,b=c/16000+m*.00051,c/10000+m*.00051
    if g!='waiting': T[0]+=a;T[1]+=b
    print('%-22s %6d misses   16 MHz %5.1f ms   10 MHz %5.1f ms'%(g,m,a,b))
print('%-22s %6s          16 MHz %5.1f ms   10 MHz %5.1f ms   (28.7 is full speed)'%('at work','',*T))
