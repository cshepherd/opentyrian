# OpenTyrian on FGX

OpenTyrian for [FGX](https://github.com/flux-gs/fgx), a 2.11BSD for the Apple
IIgs. The A2FPGA card draws the game and the Ensoniq plays it: music, sounds and
voices. It has been played on a real IIgs with a TransWarp GS. The desktop build
is OpenTyrian's own and still works.

## What it needs

- FGX with [#91](https://github.com/flux-gs/fgx/pull/91), its C compiler's fixes
  and the call the sound is played from, and
  [#92](https://github.com/flux-gs/fgx/pull/92), the build target.
- An A2FPGA card (A2N20v2-GS) with the gateware of
  [#90](https://github.com/flux-gs/fgx/pull/90).
- 7 MB of memory, and an accelerator. An estimate from a 10 MHz machine's
  profile is 90 to 97% of the game's full speed at 16 MHz, by level.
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

## What is where

- `port/`: what stands in for SDL, the card's drawing, the sound's player.
- `include/`: the headers fcc lacks, and SDL's as far as the game wants them.
- `sound/`: makes the Ensoniq's files from the game's, on the desktop.
- `harness/`: how all of it was checked and measured, in MAME.
- `results/`, `PHASE0-AB.md`: the first measurements and the report on them, as
  they were then.
