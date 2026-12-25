#!/bin/zsh
# build_desktop.sh OUT: the desktop trace build with the network game, on the FGX port's own SDL_net (fgx/port/fgx_net.c).  PLAY=1: the game itself, to play
set -e
S=${TYR_WORK:?source env.sh first}/net; O=$S/obj${PLAY:+play}; OUT=${1:-$S/opentyrian-net}
mkdir -p $O $S/include; cp $TYR_SRC/fgx/port/include/SDL_net.h $S/include/
cd $TYR_SRC
CF=(-std=gnu99 -O2 -g -w -DTARGET_UNIX -DWITH_NETWORK '-DTYRIAN_DIR="/nonexistent"' '-DOPENTYRIAN_VERSION="net"' -I$S/include -Isrc $(pkg-config sdl2 --cflags))
if [ -n "$PLAY" ]; then CF+=(-DNDEBUG); else CF+=(-UNDEBUG -DTYR_TRACE -include src/trace_clock.h); fi
for f in src/*.c fgx/port/fgx_net.c; do cc $CF -c -o $O/${f:t:r}.o $f & done; wait
cc -o $OUT $O/*.o $(pkg-config sdl2 --libs) -lm
echo built $OUT
