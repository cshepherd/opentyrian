Where a TransWarp GS's cache misses are, from MAME.

`mame-gscache.patch` counts, per instruction, what would miss in four caches
while the game's profiler runs (`GSCACHE=out.bin`, with `TYR_PROF=1`; it takes
bank $7C to be the kernel's). It counts only: MAME's timing does not change.
Run the scripts from this directory; the data is in `tyrian-hw/profile-4`.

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
3. `miss.sh TAG DEMO...` measures a build (paths are this machine's scratch).

Record again from the new build before the last search: the compiler's helpers
sit after the functions and move with them.
