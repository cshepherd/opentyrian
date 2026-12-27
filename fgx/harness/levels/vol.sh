#!/bin/zsh
# vol.sh TAG N: the Control Panel's volume set to N, demo 4 with sound: what the sound control is given
S=${TYR_WORK:?source env.sh first}; python3 - $2 <<'P'
import json,os,sys
T=os.environ['TYR_FGX']+'/tools/mame_test/tests/';S=os.environ['TYR_WORK']+'/'
j=json.load(open(T+'tyrb2.json'));j['name']='tyrvol';j['timeout_s']=400;j['stage_files'][0]['host']=S+'lv/rtvol.sh';j.pop('png_snaps',None);j['bram']={'0x1E':int(sys.argv[1])}
json.dump(j,open(T+'tyrvol.json','w'))
open(S+'lv/rtvol.sh','w').write('chmod 755 /root/tyrian\ncd /root/tyrian21\nTYR_DEMO=4 /root/tyrian -j -x > /root/out.txt 2>&1\nsync\n')
P
SNDGLU=$S/lv/vol_$1_$2.txt FGX_DISK_BASE=$S/img/tyr_$1.fs $TYR_HARNESS/run.sh tyrvol > $S/lv/vol.log 2>&1; tail -1 $S/lv/vol.log; echo "== $1, Control Panel at $2: $(wc -l < $S/lv/vol_$1_$2.txt) changes"; head -4 $S/lv/vol_$1_$2.txt; echo ...; tail -3 $S/lv/vol_$1_$2.txt
