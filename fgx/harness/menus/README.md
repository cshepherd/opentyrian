The menus, the shop and the moving pictures: are they the desktop's, and what do
they cost? Paths are this machine's scratch, as in the rest of the harness.

**Pictures.** `TYR_KEYS=script` plays keys (`U D L R`, `E`nter, `X` for Esc,
letters) on a clock that counts, and `TYR_PICS=file` lists a sum of every
picture shown, on FGX and in the desktop's trace build alike.

- `run.sh NAME "KEYS"`: the desktop's list, and a sheet of the pictures.
- `fgx.sh TAG NAME "KEYS" [PIC]`: the same on FGX, and where the two differ.
- `pic.sh TAG NAME "KEYS" N`: picture N of both, and the pixels that differ.
- `final.sh TAG [NAMES]`: the scripts of `keys.txt` and `keys2.txt`. `m5` goes on
  into a level, where the desktop pauses for want of the focus: its first 76.
- A build with `-DTYR_PAGECHECK` also compares each picture in full with what
  the card has, and says `PAGE:` of what `fgx_page.c` missed. It is slow.

**Cost.** `cost.sh TAG OUT ADDR "KEYS"` counts clocks, cache misses, and accesses
to the slow side between one entry of ADDR and the next (`GSFREE`, `GSTICK`; the
address of `fgx_card_showvga` is `addr.py TAG fgx_card_showvga`'s): a line a
picture in OUT.log, and by instruction in OUT.bin, of `GSTICKS` alone if given.
`fn.py OUT TAG N` adds that up by function, `sum.py OUT...` by what is on the
screen, both as ms on a TransWarp at 10 MHz. The patch is
`../cache/mame-gscache.patch`. The clocks and the misses are fitted to the real
machine; writes are not counted in, so whole-screen copies are dearer there.

**The pad.** `play.sh TAG OUT "PAD" FRAMES...` plays the game itself in real time
with a SNES MAX in slot 4 and takes the card's pictures. `mame-snespad.patch`
reads `SNESPAD=file`, a line a press: seconds, the 16 buttons in hex (B Y Select
Start Up Down Left Right A X L R), seconds held. The slot has to be "Your Card",
which `play.sh` sets in the battery RAM.

`cc1.sh FILE.c` compiles one C file with fcc and runs it on FGX.
