#!/bin/zsh
# cost.sh TAG OUT ADDR "KEYS": what each picture (each entry of ADDR) costs: OUT.log a line each, OUT.bin by address
S=${TYR_WORK:?source env.sh first}; cd $S/hw6; T=$1; O=$2; A=$3; K=$4
python3 - "$K" <<'P'
import json,os,sys
T=os.environ['TYR_FGX']+'/tools/mame_test/tests/';S=os.environ['TYR_WORK']+'/'
j=json.load(open(T+'tyrb2.json'));j['name']='tyrcost';j['timeout_s']=1500;j['stage_files'][0]['host']=S+'cardrun/rtcost.sh';j.pop('png_snaps',None)
json.dump(j,open(T+'tyrcost.json','w'))
open(S+'cardrun/rtcost.sh','w').write('chmod 755 /root/tyrian\ncd /root/tyrian21\nTYR_KEYS="%s" /root/tyrian -s -j -x > /root/out.txt 2>&1\nsync\n'%sys.argv[1])
P
rm -rf /tmp/fgx_test_tyrcost $O.log $O.bin; GSCACHE=$S/hw6/$O.bin GSFREE=$S/hw6/$O.log GSTICK=$A FGX_DISK_BASE=$S/img/tyr_$T.fs $TYR_HARNESS/run.sh tyrcost > cost.out 2>&1; tail -1 cost.out; ls -la $O.log $O.bin
