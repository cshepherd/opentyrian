#!/bin/zsh
# two.sh TAG OUT TICKS [NAME=VALUE...]: two IIgses in MAME play each other, player 1 with the Uthernet II in slot 1 and player 2 in slot 2 (its address goes by the slot)
S=${TYR_WORK:?source env.sh first}; T=$1; O=$S/net/$2; N=$3; shift 3; PORT=${PORT:-7620}; rm -rf $O; mkdir -p $O
python3 - $N "$*" <<'P'
import json,os,sys
T=os.environ['TYR_FGX']+'/tools/mame_test/tests/';S=os.environ['TYR_WORK']+'/'
n,env=int(sys.argv[1]),sys.argv[2]
for me in 1,2:
    j=json.load(open(T+'tyrb2.json'));j['name']='tyrtwo%d'%me;j['timeout_s']=240+n//20;j['stage_files'][0]['host']=S+'net/two%d.sh'%me
    j['mame_slots']=j['mame_slots']+['-sl%d'%me,'uthernet2'];j.pop('png_snaps')
    json.dump(j,open(T+'tyrtwo%d.json'%me,'w'))
    open(S+'net/two%d.sh'%me,'w').write('''chmod 755 /root/tyrian
cd /root/tyrian21
TYR_PILOT=%d TYR_STOP=%d %s %s /root/tyrian -j -x --net 10.0.2.%d --net-player-number %d --net-player-name iigs%d > /root/out%d.txt 2>&1
echo "rc $?" >> /root/out%d.txt
sync
'''%(me,n,'' if os.environ.get('NOSTATE') else 'TYR_STATE=/root/st%d.txt'%me,env,13-me,me,me,me,me))
P
python3 $TYR_HARNESS/net/netswitch.py $PORT > $O/switch.txt 2>&1 & sw=$!
run() { rm -rf /tmp/fgx_test_tyrtwo$1
FGX_NETSWITCH=$PORT MAME=${MAME_NET:?the MAME with mame-netwire} FGX_DISK_BASE=$S/img/tyr_$T.fs $TYR_HARNESS/run.sh tyrtwo$1 > $O/run$1.log 2>&1 }
run 1 & p1=$!; run 2 & p2=$!; wait $p1 $p2; kill $sw
for me in 1 2; do X=/tmp/fgx_test_tyrtwo$me/extracted/root; mkdir -p $O/$me; cp $X/st$me.txt $X/out$me.txt $O/ 2>/dev/null; cp $X/tyr_frames.txt $X/tyr_card.txt $O/$me/; tail -1 $O/out$me.txt; python3 $TYR_HARNESS/net/cost.py $O/$me; done
[ -n "$NOSTATE" ] || python3 $TYR_HARNESS/net/same.py $O/st1.txt $O/st2.txt
