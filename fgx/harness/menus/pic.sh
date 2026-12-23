#!/bin/zsh
# pic.sh TAG NAME "KEYS" N: picture N, desktop | fgx | difference -> NAME.N.png
cd ${TYR_WORK:?source env.sh first}/hw6/dk
(cd w; SDL_VIDEODRIVER=dummy HOME=$PWD TYR_KEYS="$3" TYR_PICS=../d TYR_PIC=$4 TYR_PICALL=../all $TYR_SRC/opentyrian-trace -s -j -x -t $TYR_DATA > /dev/null 2>&1)
$TYR_HARNESS/menus/fgx.sh $1 $2 "$3" $4 | head -1
python3 - $2 $4 <<'P'
import sys,subprocess
n,k=sys.argv[1],int(sys.argv[2]);R=768+64000;f=open('all','rb');f.seek(k*R);r=f.read(R);p=[r[i*3:i*3+3] for i in range(256)];a=r[768:];b=open('%s.fgx.%d.bin'%(n,k),'rb').read()
bad=[i for i in range(64000) if a[i]!=b[i]];xs=[i%320 for i in bad];ys=[i//320 for i in bad]
print('picture',k,'pixels that differ',len(bad),'box',(min(xs),min(ys),max(xs),max(ys)) if bad else '',[(i%320,i//320,a[i],b[i]) for i in bad[:8]])
o=b''.join(p[x] for x in a)+b''.join(p[x] for x in b)+b''.join(b'\xff\xff\xff' if x!=y else b'\0\0\0' for x,y in zip(a,b))
subprocess.run(['ffmpeg','-v','error','-y','-f','rawvideo','-pix_fmt','rgb24','-s','320x200','-i','-','-vf','scale=640:400:flags=neighbor,tile=3x1','-frames:v','1','-update','1','%s.%d.png'%(n,k)],input=o)
P
rm -f all d d.bin
