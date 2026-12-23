#!/bin/zsh
# snd.sh TAG OUT SECONDS "COMMAND" [SNAPFRAMES...]: run COMMAND in /root/tyrian21 on img/tyr_TAG.fs, the sound to OUT.wav
S=${TYR_WORK:?source env.sh first}; T=$1; O=$2; N=$3; C=$4; shift 4
python3 - "$O" "$N" "$C" $* <<'P'
import json,os,sys
T=os.environ['TYR_FGX']+'/tools/mame_test/tests/';S=os.environ['TYR_WORK']+'/'
o,n,c=sys.argv[1:4]
j=json.load(open(T+'tyrb2.json'));j['name']='tyrsnd';j['timeout_s']=int(n);j['stage_files'][0]['host']=S+'cardrun/rtsnd.sh'
j['mame_slots']=j['mame_slots']+['-sl4','snesmax','-samplerate','49716','-wavwrite',S+'snd/%s.wav'%o];j['bram']={'0x24':1};j['png_snaps']={'p%05d'%int(k):int(k) for k in sys.argv[4:]}
if not j['png_snaps']: j.pop('png_snaps')
json.dump(j,open(T+'tyrsnd.json','w'))
open(S+'cardrun/rtsnd.sh','w').write('chmod 755 /root/tyrian\ncd /root/tyrian21\n%s 2> /root/out.txt\nsync\n'%c)
P
rm -rf /tmp/fgx_test_tyrsnd $S/snd/$O.wav; SNESPAD=${PAD:-/dev/null} FGX_DISK_BASE=$S/img/tyr_$T.fs $TYR_HARNESS/run.sh tyrsnd > $S/snd/$O.log 2>&1; tail -3 $S/snd/$O.log | cut -c1-200; sox $S/snd/$O.wav /tmp/snd2.wav remix 2 3 && mv /tmp/snd2.wav $S/snd/$O.wav; soxi $S/snd/$O.wav | grep -i "chan\|dura"
