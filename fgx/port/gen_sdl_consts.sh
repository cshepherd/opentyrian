#!/bin/sh
# Print SDL 2's values for every SDLK_/KMOD_/AUDIO_/SDL_UPPER constant
# OpenTyrian's sources name, from the host's SDL 2 headers.  Their output is
# pasted into include/SDL.h (values over 16 bits take an L there).
# usage: gen_sdl_consts.sh  (from the opentyrian checkout)
set -e
t=$(mktemp -d)
skip='SDL_BUTTON SDL_VERSION_ATLEAST SDL_MUSTLOCK SDL_PRINTF_FORMAT_STRING SDL_PRINTF_VARARG_FUNC SDL_POLL_INTERVAL SDL_HINT_MOUSE_RELATIVE_SYSTEM_SCALE'
{ echo '#include <SDL.h>'; echo '#include <stdio.h>'; echo 'int main(void){'
  grep -ohE '\b(SDLK|KMOD|AUDIO)_[A-Za-z0-9_]+|\bSDL_[A-Z0-9_]+\b' src/*.c src/*.h | sort -u |
  while read n; do case " $skip " in *" $n "*) ;; *) echo "printf(\"#define $n %lld\\n\",(long long)($n));";; esac; done
  echo 'return 0;}'; } > $t/d.c
cc $(pkg-config sdl2 --cflags) $t/d.c -o $t/d && $t/d
rm -rf $t
