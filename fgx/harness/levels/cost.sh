#!/bin/zsh
# cost.sh TAG OUT DEMO A-B: pictures A to B of one of mk.py's demos counted (../cache's GSFREE), to $TYR_WORK/lv/OUT.bin, for byfn.py; run.sh or multi.sh TAG first.  50-51 is the level's loading
S=${TYR_WORK:?source env.sh first}; A=$(python3 $TYR_HARNESS/menus/addr.py $1 trace_frame); python3 - $3 <<'P'
import json,os,sys
T=os.environ['TYR_FGX']+'/tools/mame_test/tests/';S=os.environ['TYR_WORK']+'/'
j=json.load(open(T+'tyrb2.json'));j['name']='tyrlvc';j['timeout_s']=600;j['stage_files'][0]['host']=S+'lv/rtcost.sh';j.pop('png_snaps',None)
json.dump(j,open(T+'tyrlvc.json','w'))
open(S+'lv/rtcost.sh','w').write('chmod 755 /root/tyrian\ncd /root/tyrian21\nTYR_DEMO=%s /root/tyrian -j -x > /root/out.txt 2>&1\nsync\n'%sys.argv[1])
P
GSCACHE=$S/lv/$2.bin GSFREE=$S/lv/$2.txt GSTICK=$A GSTICKS=$4 FGX_DISK_BASE=$S/img/tyr_lv$1.fs $TYR_HARNESS/run.sh tyrlvc > $S/lv/cost.log 2>&1; tail -1 $S/lv/cost.log
