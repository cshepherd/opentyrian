"""pcfn.py TAG [N]: samples by function of a prof_card.sh run."""
import sys,re,collections,subprocess,os
S=os.environ['TYR_WORK']
t=sys.argv[1]; N=int(sys.argv[2]) if len(sys.argv)>2 else 40
o=subprocess.run(['python3',os.environ['TYR_HARNESS']+'/pcline.py',S+'/cardrun/pc_%s.json'%t],env=dict(os.environ,LD_DIR=S+'/ld_'+t,TOP='100000'),capture_output=True,text=True).stdout
c=collections.Counter()
for l in o.splitlines():
    m=re.match(r'\s*(\d+)\s+[\d.]+%\s+(.*)',l)
    if not m: print(l[:200]); continue
    g=re.search(r' in (\S+)',m.group(2)); c[g.group(1) if g else m.group(2).strip('()')]+=int(m.group(1))
tot=sum(c.values()); print(tot)
for k,n in c.most_common(N): print('%6d %5.1f%%  %s'%(n,100*n/tot,k))
