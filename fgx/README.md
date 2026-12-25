# OpenTyrian on FGX

OpenTyrian for [FGX](https://github.com/flux-gs/fgx), a 2.11BSD for the Apple
IIgs. The A2FPGA card draws the game and the Ensoniq plays it: music, sounds and
voices. It has been played on a real IIgs with a TransWarp GS. The desktop build
is OpenTyrian's own and still works.

## What it needs

- FGX with [#92](https://github.com/flux-gs/fgx/pull/92), the build target. It
  holds the others the game needs:
  [#91](https://github.com/flux-gs/fgx/pull/91), the C compiler's fixes and the
  call the sound is played from, and
  [#94](https://github.com/flux-gs/fgx/pull/94), globals in the direct page.
- An A2FPGA card (A2N20v2-GS) with the gateware of
  [#90](https://github.com/flux-gs/fgx/pull/90).
- 7 MB of memory, and an accelerator. An estimate from a 10 MHz machine's
  profile is 95 to 99% of the game's full speed at 16 MHz, by level.
- The files of Tyrian 2.1, which is freeware and is not here.

## Building it

Link this checkout into FGX's as `vendor/opentyrian`, build FGX, and then here:

    . fgx/harness/env.sh        # see the names in it: where FGX and the data are
    fgx/harness/setup.sh        # once
    fgx/sound/make.sh $TYR_DATA $TYR_WORK/snd
    fgx/harness/build_card.sh mine

That leaves the program in `$TYR_WORK/tyrian_mine.bin` and an FGX disk with the
game and its files in `$TYR_WORK/img/tyr_mine.fs`. On FGX's side alone,
`ninja bin/tyrian.bin` builds the game without the card, drawing in software and
slowly.

## Playing it

    cd /root/tyrian21; /root/tyrian -S 4

`-S` is the slot of a SNES MAX with a pad; without it the keyboard plays. `-s`
is no sound, and `-x` skips the Christmas question. The jukebox, under Setup,
has no stars here.

## A network game

Two players, each on a machine of their own: two of these, or one and a desktop's
OpenTyrian built with SDL2_net. It is the two-player arcade game, flown together.
FGX needs an Uthernet II and an address (`ifconfig wz0` shows it). Two IIgses
with their cards in the same slot also need different Ethernet addresses:
`/etc/hwaddr.conf` on one of them. Both start it, each with the other's address
and a number of their own:

    /root/tyrian -S 4 --net 192.168.1.20 --net-player-number 1 --net-player-name ann

`--net HOST:PORT` and `--net-port` are for ports other than UDP 1333. Player 1
picks the episode. The machines go in step, a move sent and one received every
tick, so both run at the slower one's pace; a pause or the menu stops both.
FGX has a short way for the game's packets (`SO_DIRECT`), without which the
network takes more of an accelerated IIgs than the game does; the game asks for it
and does without if it is not there.

## The direct page and the stack

Three things here are not what C would do by itself.

- The game's busiest globals are in its direct page: the list is
  `src/userland/tyrian/dp.list` in FGX, chosen from a profile. A pointer there is
  read through without being copied first.
- The card's sprite table is in bank 0, in room `main()` has on its stack. The
  loops that draw point the stack pointer into it and push a sprite in four
  `PHA`s (`fgx_card.h`). An interrupt meanwhile pushes below the last sprite,
  where there is nothing yet.
- It is sent with the stack pointer walking up the table and the direct page on
  the card's I/O: `PLA / STA $BC`, two bytes in nine clocks, with interrupts off
  for 64 bytes at a time (`io_table`, `fgx_card.c`).

So nothing in those loops may call, or use `n,S`; FGX's `stack_check.py` sees to
it.

## What is where

- `port/`: what stands in for SDL and SDL_net, the card's drawing, the sound's
  player.
- `include/`: the headers fcc lacks, and SDL's as far as the game wants them.
- `sound/`: makes the Ensoniq's files from the game's, on the desktop.
- `harness/`: how all of it was checked and measured, in MAME.
- `results/`, `PHASE0-AB.md`: the first measurements and the report on them, as
  they were then.
