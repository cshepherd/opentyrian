# The keyboard and USB controllers in MAME

FGX's manifests press the emulated keyboard's own keys with `adb_keys`: `[frame,
"Left Arrow:150+Space:120"]` holds both, for so many frames.

- `fast.lua`: MAME's ZipGS goes slow for 30 ms after each command to the keyboard's
  controller, and the game then takes the console's keys. This has it take no notice, as a
  TransWarp may, so that the game asks for the keyboard's own codes:
  `FGX_MAME_EXTRA_ARGS="-autoboot_script fast.lua -autoboot_delay 30"`. Not before the
  ROM has started: that needs it slow (`Fatal system error 0911`).
- `joy.lua`: the same, and a game controller on the card's USB port that does what the
  file `JOY` says. It writes where FGX's `mouse.mod` keeps what the card has sent, which it
  finds by `VTMOUSE`, `VT_MOUSE` of FGX's `include/modules.s`, 13 for now.
