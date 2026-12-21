# hardware time vs MAME per class of the instruction just before the sampled PC
import sys,glob,re,os,struct
from collections import Counter,defaultdict
sys.path.insert(0,'..'); import hwprof
D=os.path.expanduser('~/Desktop/work/tyrian-hw/profile-4/')
segs=hwprof.segments(D+'dyn.ld')
ins={}
for f in sorted(glob.glob(D+'dyn.ld/seg*_Output.txt')):
    s=os.path.basename(f).split('_')[0];L=[]
    for line in open(f,errors='replace'):
        c=line.split('|')
        if len(c)<8 or c[2].strip()!='Code':continue
        m=re.match(r'\s*[0-9A-F]{2}/([0-9A-F]{4}) : ([0-9A-F ]+)',c[6])
        if m:L.append((int(m[1],16),bytes.fromhex(m[2].replace(' ',''))))
    ins[s]=L
prev={s:{L[i][0]:L[i-1] for i in range(1,len(L)) if L[i-1][0]+len(L[i-1][1])==L[i][0]} for s,L in ins.items()}
UN={0x80,0x82,0x4c,0x5c,0x6c,0x7c,0xdc,0x60,0x6b,0x40,0x20,0x22,0xfc}
def cls(op):
    lo=op&0x1f;hi=op>>5
    if op in(0x90,0xb0,0xf0,0xd0,0x10,0x30,0x50,0x70):return 'branch'
    if op in UN:return 'jump/call'
    if op in(0x48,0xda,0x5a,0x08,0x8b,0x0b,0x4b,0xf4,0xd4,0x62):return 'push'
    if op in(0x68,0xfa,0x7a,0x28,0xab,0x2b):return 'pull'
    if op in(0x44,0x54):return 'mvn'
    st=hi==4 and lo in(1,3,5,7,0xd,0xf,0x11,0x12,0x13,0x15,0x17,0x19,0x1d,0x1f) or op in(0x84,0x86,0x94,0x96,0x64,0x74,0x8c,0x8e,0x9c,0x9e)
    rmw=op in(0x06,0x26,0x46,0x66,0xc6,0xe6,0x16,0x36,0x56,0x76,0xd6,0xf6,0x04,0x14,0x0e,0x2e,0x4e,0x6e,0xce,0xee,0x1e,0x3e,0x5e,0x7e,0xde,0xfe,0x0c,0x1c)
    if lo in(9,) or op in(0xa0,0xa2,0xc0,0xe0,0xc2,0xe2,0x89):return 'imm'
    if op in(0xa4,0xa6,0xb4,0xb6,0x24,0x34,0xc4,0xe4) or lo in(5,0x15,3) or op in(0x84,0x86,0x94,0x96,0x64,0x74) or op in(0x06,0x26,0x46,0x66,0xc6,0xe6,0x16,0x36,0x56,0x76,0xd6,0xf6,0x04,0x14):m='dp/stack'
    elif lo in(1,7,0x11,0x12,0x13,0x17,0xd,0xf,0x19,0x1d,0x1f) or op in(0x8c,0x8e,0x9c,0x9e,0xac,0xae,0xbc,0xbe,0xcc,0xec,0x2c,0x3c,0x0e,0x2e,0x4e,0x6e,0xce,0xee,0x1e,0x3e,0x5e,0x7e,0xde,0xfe,0x0c,0x1c):
        m='ptr/idx' if lo not in(0xd,0xf) and op not in(0x9c,0x8c,0x8e,0xac,0xae) else 'abs'
    else:return 'implied'
    return ('store ' if st else 'rmw ' if rmw else 'load ')+m
def go(p):
    b=open(p,'rb').read();n,lo,hi,_=struct.unpack_from('<4H',b)
    pc=struct.unpack_from('<%dH'%n,b,8);bk=[x&255 for x in struct.unpack_from('<%dH'%n,b,8+2*n)]
    g=defaultdict(list)
    for x,y in zip(bk,pc):g[x].append(y)
    out=Counter();tgt=defaultdict(Counter)
    for k,v in g.items():
        s=[s for s,(a,b_,c) in segs.items() if len(v)>=10 and sum(o in c for o in v)/len(v)>.97]
        if not s: out['not the game']+=len(v);continue
        s=s[0]
        for o in v:
            q=prev[s].get(o)
            c='entered by jump' if (not q or q[1][0] in UN) else cls(q[1][0])
            out[c]+=1;tgt[c][(s,o)]+=1
    ms=(lo|hi<<16)/60*1000/n/6633
    return {k:v*ms for k,v in out.items()},n
h1,_=go(D+'hw10_1a.bin');h2,_=go(D+'hw10_1b.bin');m,_=go(D+'m16_1.bin')
print('%-18s %6s %6s %6s %6s'%('previous insn','hw','mame16','ratio','extra vs 1.6x'))
for k in sorted(h1,key=lambda k:-h1[k]):
    h=(h1[k]+h2.get(k,0))/2;print('%-18s %6.2f %6.2f %6.2f %6.2f'%(k,h,m.get(k,0),h/m[k] if k in m else 0,h-1.6*m.get(k,0)))
print()
def bypc(p):
    b=open(p,'rb').read();n=struct.unpack_from('<H',b)[0]
    pc=struct.unpack_from('<%dH'%n,b,8);bk=[x&255 for x in struct.unpack_from('<%dH'%n,b,8+2*n)]
    g=defaultdict(list)
    for x,y in zip(bk,pc):g[x].append(y)
    c=Counter()
    for k,v in g.items():
        s=[s for s,(a,b_,cc) in segs.items() if len(v)>=10 and sum(o in cc for o in v)/len(v)>.97]
        for o in v:c[(s[0] if s else '%02X'%k,o)]+=1
    return c
A,B,M=bypc(D+'hw10_1a.bin')+bypc(D+'hw10_1b.bin'),None,bypc(D+'m16_1.bin')
f=283.3*1000/18003/2/6633;g=107.6*1000/6457/6633
def name(s,o):
    if s not in segs:return ''
    a,nm,_=segs[s];i=__import__('bisect').bisect_right(a,o)-1;return nm[i]
for (s,o),k in sorted(A.items(),key=lambda x:-(x[1]*f-1.6*M.get(x[0],0)*g))[:45]:
    q=prev.get(s,{}).get(o)
    print('%s:%04X %6.2f ms  mame %5.2f  %-30s after %s'%(s,o,k*f,M.get((s,o),0)*g,name(s,o),q and q[1].hex(' ')))
