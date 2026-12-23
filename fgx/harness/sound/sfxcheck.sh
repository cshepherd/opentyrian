#!/bin/zsh
# sfxcheck.sh WAV FIRST STEP: each sound of a TYR_SNDTEST run against the original's; dB, and its worst bands under 3.5 kHz
cd ${TYR_WORK:?source env.sh first}/snd; sox $1 /tmp/tsl.wav remix 1
for i in $(seq 0 37); do sox ref.wav /tmp/q.wav trim $((2*i)) 1.95; best=99; for d in -0.01 0 0.01; do b=$(python3 -c "print($2+$3*$i+$d)"); sox /tmp/tsl.wav /tmp/c.wav trim $b 1.95 gain 14 2>/dev/null; r=$(./cmpwav /tmp/q.wav /tmp/c.wav); m=$(echo $r | cut -d' ' -f4); if [[ $m -lt $best ]]; then best=$m; R=$r; fi; done; echo "$((i+1)) $(echo $R | cut -c12-105)"; done
