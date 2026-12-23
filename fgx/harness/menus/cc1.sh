#!/bin/zsh
# cc1.sh FILE.c: compile with fcc, link statically, run on FGX, print its output
S=/tmp/scratch/tyr; cd ~/Desktop/work/fgx-tyrian/toolchain; rm -rf /tmp/cc1; mkdir /tmp/cc1
./fcc --explicit-signed-char -I ../src/userland/include -I ../include --data-segment /tmp/cc1/a.data.s -o /tmp/cc1/a.s $1 2>&1 | head -5
python3 tests/fixture_link.py --mdir tests/M47 --scratch /tmp/cc1/l --code /tmp/cc1/a.s --data /tmp/cc1/a.data.s --out /tmp/cc1/a.bin 2>&1 | tail -3
python3 - <<'P'
import json,os
T=os.path.expanduser('~/Desktop/work/fgx/tools/mame_test/tests/');S='/tmp/scratch/tyr/'
j=json.load(open(T+'tyrb2.json'));j['name']='tyrcc1';j['timeout_s']=120;j.pop('png_snaps',None)
j['stage_files']=[{"host":S+"cardrun/rtcc1.sh","prodos_dir":"/FGX/ROOT","name":"rt.sh"},{"host":"/tmp/cc1/a.bin","prodos_dir":"/FGX/ROOT","name":"a.bin"}];json.dump(j,open(T+'tyrcc1.json','w'))
open(S+'cardrun/rtcc1.sh','w').write('chmod 755 /root/a.bin\n/root/a.bin > /root/o.txt 2>&1\necho rc $? >> /root/o.txt\nsync\n')
P
rm -rf /tmp/fgx_test_tyrcc1; FGX_DISK_BASE=$S/img/tyr_${IMG:-ky5}.fs $S/../run.sh tyrcc1 > /tmp/cc1/log 2>&1; python3 ~/Desktop/work/fgx/tools/fgxfs.py cat /tmp/fgx_test_tyrcc1/fgxroot.fs /root/o.txt
