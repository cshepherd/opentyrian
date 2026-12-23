# Tyrian's sound on the IIgs's Ensoniq

`make.sh TYRIAN21 OUT` makes the two files that the FGX build reads from the
game's directory, `doc.mus` and `doc.snd`, from the game's own. Without them the
game is silent. The player is `../port/fgx_loudness.c`.

**The music.** Tyrian's songs are for an AdLib: nine voices, each one sine
modulated by another. While the modulator's level stands still that is a
periodic wave, and nearly all of what the songs play is (all but 0 to 13 % of
it, by loudness). So `mkmus.c` plays each song on OpenTyrian's own AdLib, notes
60 times a second what each voice is, and keeps:

- up to 39 waves of 256 bytes, the ones that together are closest to what the
  song needs; a noise is 1 KB;
- each note's volumes and waves, frame by frame, a list shared by all notes that
  go the same way (most do), and its pitches, which may go round (arpeggios,
  vibrato);
- a track for each voice, with repeated stretches written once.

A song comes to 3 to 60 KB with its waves. The time of its rows is changed by up
to 4 % so that they fall evenly on the 60 Hz tick: 8 updates at 69.5 Hz are 7
frames. `make.sh TYRIAN21 OUT -w DIR` also writes what each song is on the
AdLib and on the DOC, to compare by ear. Measured: 2.5 dB apart on average over
36 bands, and no louder or softer; what is above 8 kHz is the DOC's steps.

**The sounds.** `mksnd.c` turns them into samples the DOC can play, at the best
rate that lets each fit a slot of 2, 4 or 8 KB, or at 8,300 Hz.

**The DOC.** 31 oscillators, so 27.1 kHz. 0-17: nine voices, a left and a right
each; 18-29: six sounds, likewise; 30 silent (the last one is heard three
times). Its memory: page 0 the system's bell, 1-39 the song's waves, 40-63 a
ring of four pages for each sound voice, 64-255 slots for whole sounds. A sound
in a slot costs nothing to play again. One that is in none gets one that nobody
has used for five seconds, or goes round the voice's ring; either way it is sent
while it plays, a page ahead.

**The tick.** `SYS_SOUND_TICK` has FGX's 60 Hz heartbeat call the player, so
there is no interrupt for the sound alone. The player's frame counter is also
the game's clock, which spares it two system calls a tick.

Checks are in `../harness/sound`.
