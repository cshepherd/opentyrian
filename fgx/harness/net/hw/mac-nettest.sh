#!/bin/zsh
# mac-nettest.sh IIGS-ADDRESS: the Mac's end of `sh /root/nettest'.  Start it first; it waits for the IIgs, twice.
[ -z "$1" ] && { echo "usage: $0 IIGS-ADDRESS   (ifconfig wz0 on the IIgs says)"; exit 1; }
D=${0:A:h}; DATA=${TYRIAN_DATA:-$HOME/Downloads/tyrian21}
for g in "1 1500" "2 600"; do set -- $1 ${=g}
  echo "game $2: waiting for the IIgs at $1"
  env HOME=$D XDG_CONFIG_HOME=$D SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy SDL_NO_SIGNAL_HANDLERS=1 TYR_PILOT=2 TYR_STOP=$3 TYR_STATE=$D/mac_state$2.txt \
    $D/tyrian-test --data $DATA -x --net $1 --net-player-number 2 --net-player-name mac > $D/mac_out$2.txt 2>&1
  echo "game $2 is over"
done
