# The Phase 0 measuring scripts

These were written in a session's scratch directory and are kept here as they
were run, so the absolute paths in them (`/private/tmp/.../scratchpad`, written
`S` or `P`) have to be changed before they run anywhere else.

- `run.sh`: a MAME test run with this Mac's settings; `A2CFG=5` is 12 MHz, the
  default 7 is 16 MHz.
- `fullbuild.sh`, `prep.sh`: the OS image from the fgx worktree, and a copy of
  it with Tyrian and its data (`OUT=`, `BIN=`).
- `check.sh TAG`: demos 1-5 against the desktop's state log, and their timing.
- `build_card.sh TAG [flags]`, `run_card.sh TAG`, `c5.sh TAG`, `prof_card.sh
  TAG`: the `TYR_CARD` build, demo 1 with pictures, demos 1-5 timed, a profile.
- `frames.py`, `align2.py`, `pcline.py`, `pcmap.py`, `count.py`: tick times,
  card against baseline tick by tick, samples by C line, by symbol, draw counts.
- `guest/`: the scripts the manifests stage on the FGX disk as `/root/rt.sh`.
- `manifests/`: go in fgx's `tools/mame_test/tests/`.
