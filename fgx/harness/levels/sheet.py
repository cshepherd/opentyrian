"""sheet.py OUT.png TAG SNAP...: the card's picture and the desktop's of its tick, two pairs a row."""
import sys,re,subprocess,os
F=os.environ['TYR_WORK']+'/lv/';out,tag=sys.argv[1:3]
T={m[1]:(int(m[2]),int(m[3])) for m in re.finditer(r'(s\d+)_card.png demo (\d) tick (\d+)/',open(F+'r_%s/cmp.txt'%tag).read())}
args=[];fl=[];k=0
for s in sys.argv[3:]:
    d,t=T[s];R=768+64000;f=open(F+'pics/demo%d.bin'%d,'rb');f.seek(t*R);r=f.read(R);p=[r[i*3:i*3+3] for i in range(256)]
    raw=F+'t_%s.rgb'%s;open(raw,'wb').write(b''.join(p[x] for x in r[768:]))
    args+=['-i',F+'r_%s/%s_card.png'%(tag,s),'-f','rawvideo','-pix_fmt','rgb24','-s','320x200','-i',raw]
    fl+=['[%d]crop=640:400:320:160,scale=480:300[v%d]'%(k,k),'[%d]scale=480:300:flags=neighbor[v%d]'%(k+1,k+1)];k+=2
lay='|'.join('%d_%d'%((i%4)*480,(i//4)*300) for i in range(k))
fl.append(''.join('[v%d]'%i for i in range(k))+'xstack=inputs=%d:layout=%s:fill=black'%(k,lay))
subprocess.run(['ffmpeg','-v','error','-y']+args+['-filter_complex',';'.join(fl),'-frames:v','1','-update','1',out])
