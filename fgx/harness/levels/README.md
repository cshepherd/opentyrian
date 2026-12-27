Levels that the game's five demos do not go to. `../env.sh` first, as for the
rest of the harness.

A demo's file begins with its episode, the level's name and the level's number
in the episode's file, so a copy with other numbers flies any level with the
keys of the one it was made from, on the desktop and here alike.

- `mk.py KEYS:EPISODE:LEVEL...`: up to five demos in `$TYR_WORK/lv/data`, with
  links to the rest of the game's files, and the desktop's pictures and state of
  each. `FLIP="12 13"`: those levels of episode 4 the other way up from the start.
- `run.sh TAG`: the same on the card, compared: state, and pictures with
  `../cmp.py`. `sheet.py OUT.png TAG SNAP...` sets the card's beside the
  desktop's.
- `multi.sh TAG DIGITS`: those demos one after another in one run, for what a
  sitting of several levels does to the card's memory, and how long ticks are.
- `cost.sh TAG OUT DEMO TICKS` and `byfn.py LD OUT.bin TICKS [MHZ]`: a stretch of
  one, by function, as on a TransWarp GS.
- `vol.sh TAG N`: the Control Panel's volume at N; what the sound control gets.
  MAME plays at full volume whatever it is, so `mame-sndglu.patch` writes it down.

The levels with something of their own:

| Episode, level | |
|---|---|
| 1, 16 and 17; 4, 3, 5 to 9, 12, 14 to 16 | lava, water, ice |
| 1, 15 and 16; 4, 4, 15 and 20 | the headlight, some only when it is hard |
| 4, 12 and 13 | the other way up, in part |
| 4, 5, 7, 11 and 20 | a countdown |

What differs on lava, water and ice is the blur, a third to a half of the
playfield's pixels by a shade or two. The headlight, a countdown and a flipped
level without lava are exact but for the light's edge.
