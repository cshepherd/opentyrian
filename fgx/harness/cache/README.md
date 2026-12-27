Where a TransWarp GS's cache misses are, from MAME.

`mame-gscache.patch` counts, per instruction, what would miss in four caches
while the game's profiler runs (`GSCACHE=out.bin`, with `TYR_PROF=1`; it takes
bank $7C to be the kernel's). It counts only: MAME's timing does not change.
`GSPH=start,end` (hex addresses) counts only from the one address being run to
the other, and says how often: the cost of one phase of a tick.
Run the Python from this directory; the data is in `$TYR_PROFILE`.

- `cfit.py`: fits the hardware profile. 32 KB, direct mapped, one byte a line:
  1.02 x the clock + 0.51 us a miss + 0.08 us a write, over 53 functions.
- `occ.py`: which code misses, and how the code of a tick fills the cache.
- `cls.py`, `cold.py`: by kind of instruction, and by how often code runs.

Placement, for fgx-tyrian's `src/userland/tyrian/link.order`:

1. `GSTRACE=tr.bin GSTRACE_EVERY=n GSTRACE_N=n` (with `GSCACHE`) records
   windows of every memory access of a demo. `model.py` rewrites them as unit +
   offset, given the build's `dyn.ld` and `dyn.ld.split`.
2. `place MODEL SECONDS SEED OUT [ORDER]` anneals the functions' positions;
   its objective is every sixth window, its last line all of them.
3. `miss.sh TAG DEMO...` measures a build
   without sound; `misss.sh` with it, from manifests `tyrhs1` to `5`, which are
   `tyrhp1` to `5` without the game's `-s`.

Record again from the new build before the last search: the compiler's helpers
sit after the functions and move with them.

`relayout.sh TAG OUT` does all of that for a build. `mame-a2spr.patch` (on the
overlay's a2fpga.cpp) writes a hash of each tick's sprites with `A2SPR=file`:
places, modes and pixels, not tile numbers. `spr.sh REF TAG DEMO...` compares
two builds with it, tick by tick.

`GSTICK=address GSTICKS=a-b,c-d` makes `GSCACHE` count only in those ticks:
`address` is the entry of something called once a tick (`trace_frame`, bank $70
on, from the listing), and the ticks are counted from the profiler's start.
Demo 2's slow stretches are 3797-3878 and 4770-4850.

`GSFREE=out.log` counts from the first `GSTICK` on, profiler or none, with a
line for each (`../menus`). `relayout.sh` records a visit to the shop with it, for
five windows beside the demos' thirteen each. `cmp2.py TAG TAG` says which
functions a build's clocks and misses came or went with.

`GSLAST=address` writes the last 60,000 instructions before that one is first
run to `/tmp/gslast.txt`, with the registers. The kernel's trap is slot 7 of the
far bank, `7d0022` on an 8 MB machine: it finds a wild jump in a minute.
