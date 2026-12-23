Is the sound right? In MAME, against the original's. Paths are this machine's
scratch, as in the rest of the harness; `align.c`, `onset.c` and `cmpwav.c` are
built beside the scripts with `cc -O2 -w X.c -o X -lm`.

- `snd.sh TAG OUT SECONDS "COMMAND" [FRAMES...]`: a command on FGX, what the DOC
  plays to `OUT.wav` (left and right), the card's pictures at those frames;
  `PAD=file` for a pad's presses.
- A build with `-DTYR_SNDTEST` (`b.sh TAG -DTYR_SNDTEST`) plays every sound, two
  seconds each, or the songs in `TYR_SONGS`, ten each. `onset WAV` gives the
  times. `sfxcheck.sh WAV FIRST STEP` compares the sounds with the game's own,
  resampled; `songcheck.sh WAV` compares the 41 songs with what `mkmus -w` says
  they are, and `cmpwav` any two files: dB apart over 36 bands to 13 kHz, and by
  band.
- `tickcost.py TAG DEMO` splits the player's cost in a `misss.sh` run by its
  parts; `kprof.py FILE.bin 7C` the kernel's by routine.

Expect 2 to 3.5 dB for a song against the AdLib, with no band but the highest
off by more than 2, and 0 to 3 dB below 3.5 kHz for a sound. Above that a sound
has the steps of its own rate, as it had on a Sound Blaster.

`../mxcheck.py FILE.c...` looks for labels in `__asm` that are reached with the
accumulator of another width than the assembler assumed. The player had two:
each ran off into the kernel, one only when a song ended.
