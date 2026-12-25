#!/bin/zsh
# run.sh TAG OUT TICKS [NAME=VALUE...]: a network game of img/tyr_TAG.fs in MAME (player 1, or ME=2) with the desktop build (the other), both flown at random
# for TICKS ticks, and their state logs compared.  SW="--delay 20 --loss 2": the wire.  SNAPS="3000 3600": the card's pictures at those frames
# SEED=n: other flying.  JOB=1 to 9: beside others.
# GUEST="TYR_PROF=1": for the IIgs's side alone; PEER= the desktop's.  NOSTATE=1: no log there, which takes most of a tick, for timing.  PCS=1: MAME's own samples, for kprof.py
S=${TYR_WORK:?source env.sh first}; T=$1; O=$S/net/$2; N=$3; shift 3
JOB=${JOB:-0}; PORT=$((7600+JOB)); HOST=$((1400+JOB)); IIGS=$((2333+10*JOB)); ME=${ME:-1}; YOU=$((3-ME)); J=tyrnet$JOB; export JOB ME HOST; rm -rf $O; mkdir -p $O
python3 - $N "$GUEST $*" ${=SNAPS} <<'P'
import json,os,sys
T=os.environ['TYR_FGX']+'/tools/mame_test/tests/';S=os.environ['TYR_WORK']+'/'
n,env=int(sys.argv[1]),sys.argv[2]
j=json.load(open(T+'tyrb2.json'));me=os.environ['ME'];job=os.environ['JOB'];j['name']='tyrnet'+job;j['timeout_s']=300+n//(20 if os.environ.get('NOSTATE') else 6);j['stage_files'][0]['host']=S+'net/rt%s.sh'%job
j['mame_slots']=j['mame_slots']+['-sl1','uthernet2'];j['png_snaps']={'p%05d'%int(k):int(k) for k in sys.argv[3:]}
if not j['png_snaps']: j.pop('png_snaps')
if os.environ.get('PCS'): j['pc_sample']=True
json.dump(j,open(T+'tyrnet%s.json'%job,'w'))
open(S+'net/rt%s.sh'%job,'w').write('''chmod 755 /root/tyrian
cd /root/tyrian21
ifconfig wz0 > /root/if.txt 2>&1
TYR_PILOT=%s TYR_STOP=%d %s %s /root/tyrian -j -x --net 10.0.2.2:%s --net-player-number %s --net-player-name iigs > /root/out1.txt 2>&1
echo "rc $?" >> /root/out1.txt
netstat -s >> /root/if.txt 2>&1
sync
''' % (os.environ.get('SEED','')+me,n,'' if os.environ.get('NOSTATE') else 'TYR_STATE=/root/st%s.txt'%me,env,os.environ['HOST'],me))
P
python3 $TYR_HARNESS/net/netswitch.py $PORT --shift $((IIGS-1333)) --log $O/wire.txt ${=SW} > $O/switch.txt 2>&1 & sw=$!
zsh $TYR_HARNESS/net/peer.sh $O $YOU 127.0.0.1:$IIGS $HOST TYR_PILOT=$SEED$YOU TYR_STOP=$N $* ${=PEER} & pe=$!
rm -rf /tmp/fgx_test_$J
FGX_NETSWITCH=$PORT MAME=${MAME_NET:?the MAME with mame-netwire} FGX_DISK_BASE=$S/img/tyr_$T.fs $TYR_HARNESS/run.sh $J > $O/run.log 2>&1
kill $sw; kill $pe 2>/dev/null; wait 2>/dev/null
X=/tmp/fgx_test_$J; for f in st$ME out1 if tyr_frames tyr_card; do cp $X/extracted/root/$f.txt $O/ 2>/dev/null; done; cp $X/extracted/root/tyr_prof.bin $X/pc_samples.json $O/ 2>/dev/null; cp $X/p*_card.png(N) $O/ 2>/dev/null
grep "FRAME CAP" $O/run.log; tail -2 $O/run.log | cut -c1-200; tail -1 $O/switch.txt; tail -2 $O/out1.txt
python3 $TYR_HARNESS/net/cost.py $O
[ -n "$NOSTATE" ] || python3 $TYR_HARNESS/net/same.py $O/st1.txt $O/st2.txt
