#!/bin/zsh
# fgx.sh TAG NAME "KEYS" [PIC]: the same on img/tyr_TAG.fs, and where its pictures differ from the desktop's NAME.txt
S=/tmp/scratch/tyr; cd $S/hw6/dk; T=$1; N=$2; K=$3
python3 - "$K" $4 <<'P'
import json,os,sys
T=os.path.expanduser('~/Desktop/work/fgx/tools/mame_test/tests/');S='/tmp/scratch/tyr/'
j=json.load(open(T+'tyrb2.json'));j['name']='tyrkeys';j['timeout_s']=3600;j['stage_files'][0]['host']=S+'cardrun/rtkeys.sh';j.pop('png_snaps',None)
json.dump(j,open(T+'tyrkeys.json','w'))
open(S+'cardrun/rtkeys.sh','w').write('chmod 755 /root/tyrian\ncd /root/tyrian21\nTYR_KEYS="%s" TYR_PICS=/root/pics.txt %s /root/tyrian -s -j -x > /root/out.txt 2>&1\nsync\n'%(sys.argv[1],'TYR_PIC='+sys.argv[2] if len(sys.argv)>2 else ''))
P
rm -rf /tmp/fgx_test_tyrkeys; FGX_DISK_BASE=$S/img/tyr_$T.fs $S/../run.sh tyrkeys > fgx.log 2>&1; tail -1 fgx.log
python3 ~/Desktop/work/fgx/tools/fgxfs.py cat /tmp/fgx_test_tyrkeys/fgxroot.fs /root/pics.txt > $N.fgx.txt
[ -n "$4" ] && python3 ~/Desktop/work/fgx/tools/fgxfs.py cat /tmp/fgx_test_tyrkeys/fgxroot.fs /root/pics.txt.bin > $N.fgx.$4.bin
python3 - $N <<'P'
import sys
a=[l.split()[1] for l in open(sys.argv[1]+'.txt') if l[0]!='k'];b=[l.split()[1] for l in open(sys.argv[1]+'.fgx.txt') if l[0]!='k']
bad=[i for i,(x,y) in enumerate(zip(a,b)) if x!=y];print(sys.argv[1],'desktop',len(a),'fgx',len(b),'differ',len(bad),'first',bad[:12]);ss=set(b);print('desktop pictures FGX never shows:',[i for i,x in enumerate(a) if x not in ss][:40])
P
