Where a TransWarp GS's cache misses are, from MAME.

`mame-gscache.patch` counts, per instruction, what would miss in four caches
while the game's profiler runs (`GSCACHE=out.bin`, with `TYR_PROF=1`; it takes
bank $7C to be the kernel's). It counts only: MAME's timing does not change.
Run the scripts from this directory; the data is in `tyrian-hw/profile-4`.

- `cfit.py`: fits the hardware profile. 32 KB, direct mapped, one byte a line:
  1.02 x the clock + 0.51 us a miss + 0.08 us a write, over 53 functions.
- `occ.py`: which code misses, and how the code of a tick fills the cache.
- `cls.py`, `cold.py`: by kind of instruction, and by how often code runs.
