#!/bin/zsh
# peer.sh OUTDIR PLAYER HOST:PORT MYPORT [NAME=VALUE...]: the desktop end of a network game, without a window; its state log is OUTDIR/stN.txt
S=${TYR_WORK:?source env.sh first}/net; D=$1; N=$2; H=$3; L=$4; shift 4
mkdir -p $D/home$N
exec env HOME=$D/home$N XDG_CONFIG_HOME=$D/home$N SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy SDL_NO_SIGNAL_HANDLERS=1 TYR_PILOT=$N TYR_STATE=$D/st$N.txt "$@" \
  ${PEERBIN:-$S/opentyrian-net} --data $TYR_DATA --net $H --net-port $L --net-player-number $N --net-player-name mac$N > $D/out$N.txt 2>&1
