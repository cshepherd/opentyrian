"""kprof.py PC_SAMPLES.json LD_DIR [TOP]: MAME's samples by function, the system's and the network stack's too.

A bank is known by its samples: nearly every one is the start of an instruction in its listing."""
import bisect,glob,json,os,re,sys
from collections import Counter,defaultdict
B=os.environ['TYR_BUILD']+'/build/'
files=glob.glob(sys.argv[2]+'/seg*_Output.txt')+glob.glob(B+'bsdnet/*/_Output.txt')+glob.glob(B+'*_Output.txt')
def load(f):
    lab,code={},set()
    for l in open(f,errors='replace'):
        c=l.split('|')
        if len(c)<8: continue
        m=re.match(r'\s*[0-9A-F]{2}/([0-9A-F]{4})',c[6])
        if not m: continue
        a=int(m.group(1),16)
        if c[2].strip()=='Code': code.add(a)
        w=c[7][:1]!=' ' or c[7][1:2]!=' '
        t=c[7].split()
        if w and t and re.match(r'[A-Za-z_]',t[0]) and c[2].strip() in('Code','Global','Label') and not t[0].isupper(): lab[a]=t[0]
        elif re.search(r'\sENT\b',c[7]) and t: lab[a]=t[0]
    k=sorted(lab); return k,[lab[x] for x in k],code
L={}
for f in files:
    n=os.path.relpath(f,B) if f.startswith(B) else os.path.basename(f)
    L[n]=load(f)
d=json.load(open(sys.argv[1])); banks=defaultdict(Counter)
for k,n in d['samples'].items():
    b,o=k.split(':'); banks[int(b,16)][int(o,16)]+=n
fn=Counter(); by=Counter()
for b,c in banks.items():
    tot=sum(c.values()); best=max((sum(o in L[n][2] for o in c)/len(c),n) for n in L)
    if best[0]<.9: by['? bank %02X'%b]+=tot; fn['? bank %02X'%b]+=tot; continue
    by[best[1]]+=tot; ks,names,_=L[best[1]]
    for o,n in c.items():
        i=bisect.bisect_right(ks,o)-1; fn[(best[1].replace('_Output.txt','').strip('/')+' '+(names[i] if i>=0 else '?'))]+=n
T=d['total']; print(T,'samples')
for k,n in by.most_common(16): print('%6.2f%%  %s'%(100*n/T,k))
print('---')
for k,n in fn.most_common(int(sys.argv[3]) if len(sys.argv)>3 else 45): print('%6.2f%%  %s'%(100*n/T,k))
