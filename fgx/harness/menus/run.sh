#!/bin/zsh
# run.sh NAME "KEYS": the desktop's pictures for a key script -> NAME.txt, and a sheet of them, NAME.png
cd /tmp/scratch/tyr/hw6/dk; B=~/Desktop/work/opentyrian/opentyrian-trace; W=$PWD/w; rm -rf $W; mkdir -p $W; cd $W
SDL_VIDEODRIVER=dummy HOME=$W XDG_CONFIG_HOME=$W TYR_KEYS="$2" TYR_PICS=../$1.txt $B -s -j -x -t ~/Downloads/tyrian21 > out.txt 2>&1; echo "rc $? pictures $(wc -l < ../$1.txt)"
cat > ../sheet.py <<'P'
import sys,subprocess
n=sys.argv[1];R=768+64000;b=open(n+'.bin.all','rb').read();N=len(b)//R;step=max(1,(N+47)//48);out=b'';k=0
for t in range(0,N,step):
    r=b[t*R:(t+1)*R];p=[r[i*3:i*3+3] for i in range(256)];out+=b''.join(p[x] for x in r[768:]);k+=1
c=8;subprocess.run(['ffmpeg','-v','error','-y','-f','rawvideo','-pix_fmt','rgb24','-s','320x200','-i','-','-vf','scale=240:150,tile=%dx%d'%(c,(k+c-1)//c),'-frames:v','1','-update','1',n+'.png'],input=out);print(N,'pictures, every',step)
P
SDL_VIDEODRIVER=dummy HOME=$W TYR_KEYS="$2" TYR_PICS=../x.txt TYR_PICALL=../$1.bin.all $B -s -j -x -t ~/Downloads/tyrian21 > /dev/null 2>&1; cd ..; python3 sheet.py $1; rm $1.bin.all
