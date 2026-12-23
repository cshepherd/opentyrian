#!/bin/zsh
# songcheck.sh WAV: the songs of a TYR_SONGS="0 1 .. 40" run against what mkmus -w says they are
cd ${TYR_WORK:?source env.sh first}/snd; sox $1 /tmp/tsl.wav remix 1
t=42.2; for i in $(seq 0 40); do n=$(printf %02d $i); sox out/s${n}_doc.wav -r 49716 /tmp/r.wav rate -h trim 0 9 2>/dev/null; sox /tmp/tsl.wav /tmp/w.wav trim $(($t-0.3)) 11 2>/dev/null; o=$(./align /tmp/r.wav /tmp/w.wav 0 2>/dev/null); set -- ${=o}; sox /tmp/w.wav /tmp/c.wav trim $1 9 gain 14.6 2>/dev/null; echo "$i $o $(./cmpwav /tmp/r.wav /tmp/c.wav | cut -c10-100)"; t=$(($t-0.3+$1+10.12)); done
