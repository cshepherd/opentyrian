# OpenTyrian on FGX

OpenTyrian for [FGX](https://github.com/flux-gs/fgx), a 2.11BSD for the Apple
IIgs. The A2FPGA card draws the game and the Ensoniq plays it: music, sounds and
voices. It has been played on a real IIgs with a TransWarp GS. The desktop build
is OpenTyrian's own and still works.

## What it needs

- FGX's `main` of 2026-12-27 or later, and
  [#92](https://github.com/flux-gs/fgx/pull/92), the build target.
- An A2FPGA card (A2N20v2-GS) with FGX's gateware, that of
  [#90](https://github.com/flux-gs/fgx/pull/90) or newer. Lava, water, ice and the
  levels that are the other way up need the one of
  [#97](https://github.com/flux-gs/fgx/pull/97).
- For a bigger picture, gateware whose register `$0013` has bit 0 set: that shows the
  game 960x600 on the 1280x720 screen, and not 640x400. The game asks for it by
  itself, and without it is as large as it always was.
- 7 MB of memory, and an accelerator. An estimate from a 10 MHz machine's
  profile is 93 to 99% of the game's full speed at 16 MHz, by level.
- The files of Tyrian 2.1, which is freeware and is not here.

## Building it

The port is this repository's branch `fgx-port`; its default branch, `master`, is
OpenTyrian without it. In FGX's checkout:

    git clone -b fgx-port https://github.com/cshepherd/opentyrian vendor/opentyrian
    python3 tools/ninja/gen.py  # again, if FGX was built before: it adds the target
    ninja bin/tyrian.bin

or link a checkout from elsewhere there. FGX builds what is checked out in that
folder, whichever branch it is. That is the program, for the card. For a disk with the
game and its files on it, build FGX, and then here:

    . fgx/harness/env.sh        # see the names in it: where FGX and the data are
    fgx/harness/setup.sh        # once
    fgx/sound/make.sh $TYR_DATA $TYR_WORK/snd
    python3 fgx/gfx/mkcard.py $TYR_DATA $TYR_WORK/snd/card.dat
    fgx/harness/build_card.sh mine

That leaves the program in `$TYR_WORK/tyrian_mine.bin` and an FGX disk with the
game and its files in `$TYR_WORK/img/tyr_mine.fs`. Without a card the program runs
but shows nothing. The game can draw in software, slowly: take `-DTYR_NODRAW
-DTYR_CARD` out of its row in FGX's `tools/ninja/manifest.json`.

## Playing it

    cd /root/tyrian21; /root/tyrian         # or /root/tyrian -S 4

On a disk of `fgx/harness/mklogin.sh` the game is a button on FGX's login panel, and
`play tyrian` at a console login.

A game controller on the A2FPGA card's USB port, a PlayStation 5's, an Xbox's or most
others, needs nothing but to be plugged in; FGX's `docs/game-controllers.md` in `a2fpga/`
says what the card needs for that. `-S` is the slot of a SNES MAX with a pad. On either
the lower and the right button fire, the left and the upper change the rear gun's
pattern, the shoulder buttons are the sidekicks, Select (Create, View) is the menu and
Start (Options, Menu) a pause. A USB controller's triggers are its shoulder buttons too,
and its left stick is the cross. A second one is player 2's.

The keyboard plays with or without them: the arrows, Space to fire, Return for the rear
gun's pattern, Control and Option for the sidekicks, Escape and P. Setup changes any of
these. Only some rear guns have a second pattern, and a new game starts with no rear
gun; the front gun has one. In a level the keyboard is asked for its own codes, so any
number of keys can be held, but Control-Reset has to be pressed twice. That needs the
sound's interrupt, and an accelerator that does not slow down for the keyboard's
controller (MAME's does): else, with `-s`, or from a terminal, a key is what the console
makes of it, one at a time. `TYR_TTY=1` in the environment has it so anyway.

`-s` is no sound, and `-x` skips the Christmas question. The jukebox, under Setup,
has no stars here. It is as loud as the Control Panel says, and as Tyrian's own
Setup does within that.

With `TYR_TIMES=1` in its environment the game says at its end how many frames a
second play had, on average and in its slowest second, and leaves each one's time
in `/root/tyr_frames.txt`, in lines of the screen (63.7 us). Full speed is a little
under 35. Demos (`TYR_DEMO`) do not wait for the clock, so theirs can be more,
unless `TYR_REAL=1` says that they are to.

A machine that does not keep up in the busiest scenes makes up for time lost there in
the frames after, and leaves out up to one picture in three while the game is late. The
game itself is played whole, tick for tick, so what is left out changes nothing in it.
`-F N` is up to one in N, 2 to 9, and `-F 0` leaves nothing out.

## Loading from the card's own SD card

`card.dat` has the backgrounds and the sprites as the A2FPGA card keeps them. With
FGX started from an SD card in the card's own slot (`mmc(4)`), they go from there
into the card's memory without the IIgs, and a level loads in about a quarter of the
time. From any other disk, or without the file, the game reads its own files and
decodes them, as it always did.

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
The game's packets take FGX's short way (`SO_DIRECT`), without which the network
takes more of an accelerated IIgs than the game does.

## Lava, water and ice

The original changes every pixel of the playfield for these. Here the card's
blitter makes a second set of the background's cells in other colours, when a
level turns one on, and lava's wave is the card's table of rows: each shows its
part of the layers a few pixels further on. The levels that are the other way up
are the same table, read from the other end. In a tick that costs next to
nothing; the sprites of a flipped level are turned over one by one, half a
millisecond for a hundred. What is not here is the blur, a mean of this picture
and the last.

The card also lists the sprites that touch. The game does not use that: its own
rule is a box round each shot and enemy, asked before anything is drawn, and with
another the demos and the network game would no longer go as they do elsewhere.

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
- `gfx/`: makes `card.dat`, there too.
- `harness/`: how all of it was checked and measured, in MAME.
- `results/`, `PHASE0-AB.md`: the first measurements and the report on them, as
  they were then.
