#!/bin/sh
# make.sh TYRIAN21 OUT [mkmus's options]: doc.mus and doc.snd, for the game's
# directory on FGX, from the game's own music.mus and *.snd
set -e
H=$(cd "$(dirname "$0")" && pwd); D=$1; O=$2; shift 2
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
cc -O2 -w -I"$H/../../src" $(sdl2-config --cflags) "$H/mkmus.c" "$H/../../src/memreader.c" -o "$T/mkmus" -lm
cc -O2 -w "$H/mksnd.c" -o "$T/mksnd" -lm
"$T/mkmus" "$D/music.mus" "$O/doc.mus" "$@"
"$T/mksnd" "$D/tyrian.snd" "$D/voices.snd" "$D/voicesc.snd" "$O/doc.snd"
