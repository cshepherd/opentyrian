# The measuring and checking scripts

They are for zsh and macOS, with MAME built from FGX's tree and the patches in
`cache/` and `menus/`. Where things are is in `env.sh`:

    . fgx/harness/env.sh        # and env.local.sh beside it for your own
    fgx/harness/setup.sh        # once: folders, C helpers, manifests in FGX

- `run.sh TEST...`: a run of FGX's MAME harness; `A2CFG=5` is 12 MHz, the
  default 7 is 16 MHz.
- `fullbuild.sh`, `prep.sh`: the OS image from the fgx worktree, and a copy of
  it with Tyrian and its data (`OUT=`, `BIN=`).
- `check.sh TAG`: demos 1-5 against the desktop's state log, and their timing.
- `build_card.sh TAG [flags]`, `run_card.sh TAG`, `c5.sh TAG`, `prof_card.sh
  TAG`: the build in FGX's manifest, with flags of your own if you like, on a
  disk; demo 1 with pictures, demos 1-5 timed, a profile.
- `frames.py`, `align2.py`, `pcline.py`, `pcmap.py`, `count.py`: tick times,
  card against baseline tick by tick, samples by C line, by symbol, draw counts.
- `guest/`: the scripts the manifests stage on the FGX disk as `/root/rt.sh`.
- `manifests/`: the tests; `setup.sh` puts them in FGX's `tools/mame_test/tests/`.
- `mkdisk.sh TAG OUT.fs`: a disk to give away, on FGX's release image, with
  `/root/show`, which flies the levels of `levels/mk.py`, and `/root/skip`, which
  flies one of them at a game's pace with pictures left out (`-F`) and without.
- `sdcard.py DISK.fs CARD.img [GAMES.fs]`: a whole SD card to start from, made of one;
  with a games disk that is the third partition, and the second is left empty.
- `mkgame.sh PROGRAM SOUNDS OUT COMMIT`: the game as a directory for FGX's games
  disk (its games(5)), with what is in `fgx/games`: the button's title, the script
  that starts it, and where the source and the game's files are from.
- `mklogin.sh OUT GAME...`: disks to give away that start at FGX's login panel,
  with a button for each game: one for a SmartPort disk or `reimage -b`, and a
  whole SD card.
- `release.sh TAG`: what a disk is checked for before anyone gets it.
- `net.py DIR`, `excess.py DIR`: a card run's ticks less what is uploaded ahead
  between them, with what was sent; the same against the no-draw build's ticks.
- `cmp5.sh TAG`: demos 1-5 on the card with a picture every few seconds and the
  state log, both against the desktop's. The desktop's come from the trace
  build with `TYR_FRAMES=demoN.bin TYR_STATE=stN.txt`. `cmp.c` finds the tick a
  picture is of and counts the pixels that differ, `cmp.py` runs it, `sum.py`
  adds up.
- `pcfn.py TAG`: a profile by function.
- `bankmap.py LD_DIR FILE`: which banks MAME's FGX gave the game's code. They
  move when a library changes size; the rest go by `TYR_BANK` in `env.sh`.
- `levels/`: levels the demos do not go to, alone or several in a run.
- `net/`: the network game, played against the desktop build over a wire of its
  own.
- `int16.py FILE.c...`: what a 16-bit `int` makes unsigned where a desktop's is
  signed.
