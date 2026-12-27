#!/bin/zsh
# multi.sh TAG DIGITS: demos of $TYR_WORK/lv/data one after another in one run: what is sent in the ticks, and how long they are
S=${TYR_WORK:?source env.sh first}; T=$1; F=$S/lv
OUT=$S/img/tyr_lv$T.fs BIN=$S/tyrian_$T.bin TYR_DATA=$F/data zsh $TYR_HARNESS/prep.sh | tail -1 | cut -c1-20
python3 - $2 <<'P'
import json,os,sys
T=os.environ['TYR_FGX']+'/tools/mame_test/tests/';S=os.environ['TYR_WORK']+'/'
j=json.load(open(T+'tyrb2.json'));j['name']='tyrmulti';j['timeout_s']=900;j['stage_files'][0]['host']=S+'lv/rtmulti.sh';j.pop('png_snaps',None)
json.dump(j,open(T+'tyrmulti.json','w'))
open(S+'lv/rtmulti.sh','w').write('chmod 755 /root/tyrian\ncd /root/tyrian21\nTYR_DEMO=%s /root/tyrian -s -j -x > /root/out.txt 2>&1\nsync\n'%sys.argv[1])
P
FGX_DISK_BASE=$S/img/tyr_lv$T.fs $TYR_HARNESS/run.sh tyrmulti > $F/multi.log 2>&1; tail -1 $F/multi.log
for f in out tyr_frames tyr_card; do python3 $TYR_FGX/tools/fgxfs.py cat /tmp/fgx_test_tyrmulti/fgxroot.fs /root/$f.txt > $F/m_$T.$f.txt; done; tail -2 $F/m_$T.out.txt; python3 $TYR_HARNESS/levels/multi.py $F/m_$T
