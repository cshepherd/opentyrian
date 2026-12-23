"""cmp.py DIR FRAMESDIR [demos]: match DIR/*_card.png with the desktop's ticks."""
import sys,zlib,struct,glob,subprocess,os,re
S=os.environ['TYR_WORK']
def raw(p):
    b=open(p,'rb').read(); i=8; d=b''
    while i<len(b):
        n,t=struct.unpack('>I4s',b[i:i+8])
        if t==b'IHDR': w,h,bd,ct=struct.unpack('>IIBB',b[i+8:i+18])
        if t==b'IDAT': d+=b[i+8:i+8+n]
        i+=12+n
    d=zlib.decompress(d); c={2:3,6:4}[ct]; st=w*c; prev=bytearray(st); out=bytearray(); k=0
    assert (w,h)==(1280,720),(w,h)
    for y in range(h):
        f=d[k]; r=bytearray(d[k+1:k+1+st]); k+=1+st
        if f==1:
            for x in range(c,st): r[x]=(r[x]+r[x-c])&255
        elif f==2: r=bytearray((a+b)&255 for a,b in zip(r,prev))
        elif f==3:
            for x in range(st): r[x]=(r[x]+(((r[x-c] if x>=c else 0)+prev[x])>>1))&255
        elif f==4:
            for x in range(st):
                a=r[x-c] if x>=c else 0; b_=prev[x]; q=prev[x-c] if x>=c else 0; pp=a+b_-q
                pa,pb,pc=abs(pp-a),abs(pp-b_),abs(pp-q); r[x]=(r[x]+(a if pa<=pb and pa<=pc else b_ if pb<=pc else q))&255
        prev=r
        if c==4: 
            o=bytearray(w*3); o[0::3]=r[0::4]; o[1::3]=r[1::4]; o[2::3]=r[2::4]; out+=o
        else: out+=r
    return out
D,F=sys.argv[1:3]
for p in sorted(glob.glob(D+'/s*_card.png'),key=lambda p:int(re.search(r's(\d+)_',p).group(1))):
    q=p[:-4]+'.rgb'; open(q,'wb').write(raw(p)); res=[]
    for d in (sys.argv[3] if len(sys.argv)>3 else '12345'):
        o=subprocess.run([S+'/cmp',F+'/demo%s.bin'%d,q,p[:-4]+'_d%s.ppm'%d],capture_output=True,text=True).stdout.strip()
        m=re.match(r'tick (\d+)/\d+ playfield (\d+) hud (\d+)',o)
        if m: res.append((int(m.group(2))+int(m.group(3)),d,o))
    os.remove(q)
    if res:
        res.sort(); print(os.path.basename(p),'demo',res[0][1],res[0][2],flush=True)
        for r in res: 
            if r[1]!=res[0][1]: os.remove(p[:-4]+'_d%s.ppm'%r[1])
