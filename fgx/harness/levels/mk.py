"""mk.py KEYS:EPISODE:LEVEL...: demos of other levels, and the desktop's pictures and state of them (README.md)."""
import os,sys,struct,subprocess
sys.path.insert(0,os.environ['TYR_SRC']+'/fgx');from levels import u16,u32
D=os.environ['TYR_DATA']+'/';W=os.environ['TYR_WORK']+'/lv/';O=W+'data/'
for d in(O,W+'pics'): os.makedirs(d,exist_ok=True)
for f in os.listdir(O): os.remove(O+f)
for f in os.listdir(D):
    if not f.startswith('demo.'): os.symlink(D+f,O+f)
for n,a in enumerate(sys.argv[1:],1):
    k,ep,lv=map(int,a.split(':'));b=bytearray(open(D+'demo.%d'%k,'rb').read());b[0]=ep;b[11]=lv
    open(O+'demo.%d'%n,'wb').write(b)
if os.environ.get('FLIP'):
    d=bytearray(open(D+'tyrian4.lvl','rb').read())
    for lv in map(int,os.environ['FLIP'].split()):
        o=u32(d,2+8*(lv-1))+8;o+=2+2*u16(d,o);e=u16(d,o);o+=2
        for i in range(e):           # in place of the event at 0 that sets the difficulty
            if struct.unpack_from('<HB',d,o+11*i)==(0,46): struct.pack_into('<HBhhbbbB',d,o+11*i,0,64,9,1,1,0,0,0);break
        else: sys.exit('no event to take in level %d'%lv)
    os.remove(O+'tyrian4.lvl');open(O+'tyrian4.lvl','wb').write(d)
for n in range(1,len(sys.argv)):
    subprocess.run([os.environ['TYR_SRC']+'/opentyrian-trace','-s','-j','-x','-t',O],cwd=O,stdout=open(W+'pics/out%d.txt'%n,'w'),stderr=subprocess.STDOUT,
        env=dict(os.environ,SDL_VIDEODRIVER='dummy',HOME=W,XDG_CONFIG_HOME=W,TYR_DEMO=str(n),TYR_FRAMES=W+'pics/demo%d.bin'%n,TYR_STATE=W+'pics/st%d.txt'%n))
    print(n,sys.argv[n],os.path.getsize(W+'pics/demo%d.bin'%n)//64768,'ticks')
