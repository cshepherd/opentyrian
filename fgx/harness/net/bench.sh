#!/bin/zsh
# bench.sh OUT N [SWITCH OPTIONS]: FGX's own image and netbench, the stack's datagrams and then SO_DIRECT's: N out, N empty receives, N echoes
S=${TYR_WORK:?source env.sh first}; O=$S/net/$1; N=$2; shift 2; JOB=${JOB:-0}; PORT=$((7640+JOB)); rm -rf $O; mkdir -p $O
cp $TYR_BUILD/disk/fgxroot.fs $O/b.fs; python3 $TYR_FGX/tools/fgxfs.py put $O/b.fs $TYR_BUILD/bin/netbench.bin /root/netbench > /dev/null
export JOB; python3 - $N $((1500+JOB)) <<'P'
import json,os,sys
T=os.environ['TYR_FGX']+'/tools/mame_test/tests/';S=os.environ['TYR_WORK']+'/';b=os.environ['JOB']
j=json.load(open(T+'tyrb2.json'));j['name']='tyrnb'+b;j['timeout_s']=int(os.environ.get('CAP','600'));j['stage_files'][0]['host']=S+'net/rtb%s.sh'%b;j['mame_slots']=['-sl1','uthernet2'];j.pop('png_snaps')
if os.environ.get('PCS'): j['pc_sample']=True
json.dump(j,open(T+'tyrnb%s.json'%b,'w'))
c=''.join('echo "== %s"\n/root/netbench %d %s 10.0.2.2 %s\n'%(n,m,sys.argv[1],sys.argv[2]) for m,n in ((0,'the stack'),(1,'SO_DIRECT')) if os.environ.get('ONLY',str(m))==str(m))
open(S+'net/rtb%s.sh'%b,'w').write('chmod 755 /root/netbench\n(%s) > /root/nb.txt 2>&1\nnetstat -i >> /root/nb.txt 2>&1\nnetstat -s >> /root/nb.txt 2>&1\nsync\n'%c)
P
python3 $TYR_HARNESS/net/netswitch.py $PORT --shift $((2000+500*JOB)) --echo $((1500+JOB)) --log $O/wire.txt $* > $O/switch.txt 2>&1 & sw=$!
FGX_NETSWITCH=$PORT MAME=${MAME_NET:?the MAME with mame-netwire} FGX_DISK_BASE=$O/b.fs $TYR_HARNESS/run.sh tyrnb$JOB > $O/run.log 2>&1; kill $sw; wait 2>/dev/null
X=/tmp/fgx_test_tyrnb$JOB; cp $X/pc_samples.json $X/extracted/root/nb.txt $O/ 2>/dev/null; rm $O/b.fs; grep "FRAME CAP" $O/run.log; cat $O/nb.txt | head -${LINES_:-40}; tail -1 $O/switch.txt
