#!/bin/zsh
# play.sh TAG OUT "SNESPAD lines" SNAPFRAMES... : the game itself on img/tyr_TAG.fs with a scripted pad, card pictures at those frames
S=${TYR_WORK:?source env.sh first}; T=$1; O=$2; print -r -- "$3" > $S/hw6/pad.txt; shift 3
python3 - $* <<'P'
import json,os,sys
T=os.environ['TYR_FGX']+'/tools/mame_test/tests/';S=os.environ['TYR_WORK']+'/'
j=json.load(open(T+'tyrb2.json'));j['name']='tyrplay';j['timeout_s']=int(int(sys.argv[-1])/60)+20;j['stage_files'][0]['host']=S+'cardrun/rtplay.sh'
j['mame_slots']=j['mame_slots']+['-sl4','snesmax'];j['bram']={'0x%02X'%(0x20+4):1} if not os.environ.get('NOSLOT') else j.pop('bram',{});j['png_snaps']={'p%05d'%int(k):int(k) for k in sys.argv[1:]}
json.dump(j,open(T+'tyrplay.json','w'))
open(S+'cardrun/rtplay.sh','w').write('chmod 755 /root/tyrian\ncd /root/tyrian21\n/root/tyrian -x -S 4 2> /root/out.txt\n')
P
rm -rf /tmp/fgx_test_tyrplay; SNESPAD=$S/hw6/pad.txt FGX_DISK_BASE=$S/img/tyr_$T.fs $TYR_HARNESS/run.sh tyrplay > $S/hw6/play.log 2>&1; tail -2 $S/hw6/play.log | cut -c1-160
rm -rf $S/hw6/$O; mkdir -p $S/hw6/$O; cp /tmp/fgx_test_tyrplay/p*_card.png $S/hw6/$O/
n=$(ls $S/hw6/$O | wc -l); c=4; r=$(( (n + c - 1) / c )); ffmpeg -v error -y -pattern_type glob -i "$S/hw6/$O/p*_card.png" -vf "crop=640:400:320:160,scale=480:-1,tile=${c}x${r}" -frames:v 1 -update 1 $S/hw6/$O.png; ls $S/hw6/$O | tr '\n' ' '
