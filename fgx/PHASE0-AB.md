# OpenTyrian on fgx: Phase 0, experiments A, B and C (Mac only)

Date 2026-12-20. Brief: "OpenTyrian on fgx and the cCc A2N20v2-GS".

**Status: provisional, on an emulator only.** The latest results are in ["Experiment C"](#addendum-2026-12-21-experiment-c-the-whole-picture-on-the-card) below; the list and summary here are the first report's, of 2026-12-20.
- Experiment A (desktop reference and demand capture) is complete.
- Experiment B (can FCC and fgx host the game) has its compile matrix, memory budget and code-size estimate. The CPU time per logical tick is **not measured**: the three core modules do not compile yet.
- Experiment C (replaying the graphics workload on the card) has not started. Its input, the anonymised replay trace, is ready.
- No IIgs or card was used.

## Summary

| Question | Answer so far |
|---|---|
| Game cadence | **34.8 Hz** at Normal speed: a PIT period of 0x4300 (14.375 ms) × 2 per frame, so a **28.75 ms deadline**, not 16.67 ms. Game logic advances once per presented frame. |
| Does the scene fit the card at 1×? | Mostly. **0–2.8% of frames exceed 64 sprite strips on a line**, and 7 frames in one demo exceed 256 descriptors. |
| Does it fit at 2×? | **No.** 2–30% of frames exceed the strip limit, and pattern tiles per frame quadruple. |
| Sprite pattern traffic | Negligible once loaded. Each frame touches 56–106 tiles at p99. New tiles per frame are 0 at median, 4–8 at p99 and 64 at worst, even with only a 400-tile sprite cache. Tyrian's art is fixed sheets, so animation is a change of tile number, not an upload. |
| Background tiles | A whole level needs 143–4,405 distinct 16×16 tiles across its layers (13 of 62 levels exceed 2,048), so the backgrounds must **stream through a cache**. Any screen-high window needs at most 621 tiles. The steady upload on the busiest demo level is ~180 B per frame, with a worst row of 18 tiles (4.6 KB) that can be pre-loaded over 5–16 frames. |
| Depth | **The real graphics problem.** 18 of 62 levels use all three Tyrian background layers, and 2 more use layers 1 and 3. Tyrian draws sprites between each pair of layers, and in DELIANI layer 3 goes over the player in every frame. The card has two maps and a single "behind" bit. |
| Effects that read the screen | Shadows, blended sprites and superpixel particles: 11–38 per frame at median, up to 233. The card cannot read the screen back, so each needs a substitute. No gameplay decision reads pixels. |
| Code size with FCC | **~600 KB for the game core** (20,000 lines at 30.5 bytes per line, measured on 26 modules), plus ~250 KB for menus, shop and minigames. One FGX program can hold **448 KB of code**. Code is the binding constraint. |
| Data | Desktop globals total ~634 KB. On the 65816, `megaData2` and `megaData3` (~82–83 KB each) and probably `enemyDat` (66 KB) are each bigger than a bank. **FCC silently miscomputes indexing past 64 KB** (B-11 below), so these must be split. |
| FCC dialect | **32 of 52 files compile** after one fix to FCC (scratch copy, not committed) and 64 changed source lines. The game core (`tyrian2.c`, `mainint.c`, `varz.c`) still stops on a run of FCC gaps, one at a time. |

**Provisional reading.**
- The graphics side looks feasible at 1×, with a different depth arrangement for three-layer levels, and the 28.75 ms deadline helps.
- The open risks are in experiment B: the code needs a menus/gameplay split or a denser compiler, the data must be split into bank-sized pieces, and CPU time per tick is still unknown.
- None of these rules the game out yet. The next experiment should get a headless simulation tick to link.

## What was run

| Item | Value |
|---|---|
| OpenTyrian | `opentyrian/opentyrian` `26e40a2012903812f16aae5dd6af2be50b96b5cb` (2026-11-01), GPL-2.0. Clone at `~/Desktop/work/opentyrian`, branch `fgx-phase0`. |
| Data | Tyrian 2.1 freeware, `~/Downloads/tyrian21` (unchanged, kept outside the source tree). |
| Desktop build | `make` with Apple clang and Homebrew SDL2 2.32.10. SDL2_net is absent, so there is no networking. Upstream still builds unchanged. |
| fgx toolchain | `~/Desktop/work/fgx` `cec3a5b69ed0` (`feat/a2fpga`). `toolchain/fcc` was used as built. A scratch copy with one patch is in the scratchpad (B-1 below). |
| Card facts | From `a2fpga/boards/a2n20v2-GS/docs/GS_EXTENSIONS.md`, same commit. |

### Instrumentation

The `fgx/` directory holds the instrumentation. **Upstream `make` is unaffected**: every hook is `TRACE(...)`, which compiles to nothing without `-DTYR_TRACE`.

- `src/trace.c` and `src/trace.h` log every draw call with its sheet, frame, position, size and recolouring; every background layer's map position; screen filters; palette writes; sound effects; and a marker per presented frame.
- `src/trace_clock.h` replaces `SDL_GetTicks` and `SDL_Delay` with a deterministic virtual clock. A demo then runs in about 2 seconds, and **two runs give byte-identical traces**.
- `TYR_DEMO=n` plays the shipped `demo.n` from the title screen and exits at its end. `TYR_LEVELDIR` dumps each loaded level's maps and tiles.
- `fgx/build_trace.sh` builds `opentyrian-trace`.
- `fgx/analyze.py` produces the per-frame demand, summaries and anonymised replay trace.
- `fgx/levels.py` analyses every level's background tiles directly from `tyrianN.lvl` and `shapesX.dat`.
- `fgx/fcc_matrix.sh` and the stub headers in `fgx/include/` (SDL types, `stdbool`, `math`) run the compile matrix.

## A. Desktop reference and demand

### Timing and view

- **Cadence.** `JE_setNewGameSpeed` in `config.c` sets Normal to a PIT period of 0x4300, which is 14.375 ms. `frameCountMax = 2` makes it **28.75 ms per frame, or 34.78 Hz**. The other speeds:
  - Pentium Hyper: 0x3000 × 2 = 20.6 ms;
  - Slow: 0x53C0 × 2 = 35.9 ms;
  - Slower: 0x4300 × 3 = 43.1 ms;
  - Slug: 0x5300 × 4 = 70.9 ms.

  Logic and presentation advance together. Presenting 34.8 Hz frames on a 60 Hz display alternates 1 and 2 VBLs, which will show as judder; deliberate frame repeats from rate conversion should be counted separately, as the brief says.
- **Surface.** The game draws on a 320×200 8-bit surface. The playfield is **264×184 at x=24** of the game surface and is copied to 0,0 (`showNormal`). The HUD occupies x 264–319 and the bottom 16 rows.
- **Text.** Score and messages are drawn onto the playfield with shadowed fonts: 14 characters and 26 shadow glyphs per frame. The card's text layer should take these, not sprites.

### Demand per gameplay frame

Recorded from the five shipped demos: 18,531 gameplay frames, about 8.9 minutes of game time. Each cell is median / p95 / p99 / max, at 1×. A card sprite is the object's size rounded up to 16×16 tiles: 12×14 becomes 1×1 and 24×28 becomes 2×2. No traced object exceeds 4×4 tiles, so each object is one descriptor.

| Demo (level) | Frames | Descriptors | Worst-line strips | Pattern tiles in use | New pattern tiles | Changed descriptors | Screen-reading draws | Sound effects |
|---|---:|---|---|---|---|---|---|---|
| 1 TYRIAN | 6,634 | 52/106/145/208 | 16/36/46/82 | 39/70/84/106 | 0/0/4/28 | 51/104/137/208 | 23/60/91/131 | 1/3/4/5 |
| 2 SAVARA | 4,989 | 76/187/223/342 | 24/57/73/160 | 36/86/106/124 | 0/0/8/60 | 73/177/216/340 | 38/126/164/233 | 1/3/4/6 |
| 3 SOH JIN | 2,193 | 96/133/145/155 | 25/38/58/75 | 50/73/79/93 | 0/0/4/12 | 94/126/144/155 | 27/51/105/125 | 1/3/4/6 |
| 4 MINES (starfield) | 1,733 | 67/136/170/208 | 16/41/49/76 | 33/52/60/74 | 0/2/5/9 | 66/132/167/201 | 11/70/97/123 | 0/3/4/5 |
| 5 DELIANI | 2,982 | 42/99/113/149 | 13/33/45/63 | 25/50/56/66 | 0/1/6/18 | 41/99/113/149 | 11/46/60/85 | 0/3/4/6 |

**Hard limits**, which cannot be amortised:

| Demo | Frames over 64 strips at 1× | At 2× | Frames over 256 descriptors |
|---|---:|---:|---:|
| 1 | 8 | 530 | 0 |
| 2 | 141 | 1,494 | 7 |
| 3 | 10 | 263 | 0 |
| 4 | 1 | 33 | 0 |
| 5 | 0 | 156 | 0 |

At 1×, overflow is rare enough to handle with priority ordering. The card drops the highest-numbered sprites first, so player and bullets should get low numbers and debris high ones. **2× is ruled out** without a larger strip budget.

**Costs that can be amortised:**
- **Sprite patterns.** 314–1,286 distinct per level, 335–1,307 tiles. These can be loaded at level start. Uploads per frame after warm-up are the "new pattern tiles" column. Cutting the sprite cache from 1,400 to 400 tiles barely changes them (demo 2 p99 goes from 8 to 9, maximum from 60 to 64).
- **Descriptors.** Nearly every descriptor changes every frame, because objects move and the backgrounds scroll. At 8 bytes each, demo 2's p99 is about 1.7 KB of descriptor writes per frame. On the Sonic study's TransWarp GS estimate of 2.6–3.5 µs per byte, that is about 4.6–6 ms of a 28.75 ms frame. *This is an estimate from the earlier study, not a measurement.*
- **Palette.** No writes during gameplay; only fades at level transitions. Hue filters never fired in the demos, and the value filter fired 14 times per demo, at level start.
- **Sound.** About 1 effect per frame, 6 at most, using 10–23 distinct samples per level. Music is one song per level. Sound effects reach the mixer through the `soundQueue`, not `JE_playSampleNum`.

### Background layers (`results/levels.csv`, all 62 levels in episodes 1–4)

| Layers present | Levels |
|---|---:|
| 1 only | 21 |
| 1 + 2 | 15 |
| **1 + 2 + 3** | **18** |
| 1 + 3 | 2 |
| 2 only | 1 |
| none (starfield or special) | 5 |

- Cut on the card's fixed 16×16 grid, with flipped copies deduplicated, each layer needs 21–2,692 distinct tiles per level, and up to **4,405 in total** (episode 1 level 11). **13 levels exceed 2,048.**
- Any screen-high window, all layers together, needs at most **621 tiles**, so a streaming tile cache works.
- Scroll speeds in the demos: layer 1 at 1–3 pixels per frame, layer 2 at 2 (up to 6), layer 3 at 3 (up to 9).
- New tiles per 16-pixel row average 0.1–2.9 per layer and peak at 19. At those speeds the busiest demo level (TYRIAN, three layers) needs ~180 B per frame on average.
- A card map is 64×64 tiles (1,024 pixels), so each layer's map is a vertical ring that is rewritten as the level scrolls.

### Depth

The traced draw order per frame is:

`BG1, ground enemies (groups 50, 100), BG2, enemies 25, BG3, sky enemies 75, player shots, player, enemy shots, [BG3 again on top], HUD`

Sprites drawn per frame in each group: ground enemies 5–75, mid-layer 0–7, sky and shots 20–70.

The card paints in this order: **bitmap, layer B, sprites marked "behind", layer A, other sprites.** That gives two maps and one dividing line for sprites.

- **One- and two-layer levels (36 of 62)** map exactly: B is BG1, "behind" sprites are ground enemies, A is BG2, and the other sprites are everything else.
- **Three-layer levels (20)** need one of these:
  1. **BG1 in the bitmap, scrolled by the blitter.** Copy the visible area one step and stream in the new edge. That's about 264 bytes a line, and the copy runs on the card. B is BG2, "behind" sprites are ground and mid enemies, A is BG3, the other sprites are on top. The cost is that ground enemies draw over BG2 instead of under it. *Blitter copy speed is a hardware-only measurement (experiment C).*
  2. **BG3 as sprites.** Its non-empty cells become 4×4-tile sprites. This adds up to ~17 strips per line on top of 45–73 at p99, so it would break the strip limit more often.
  3. **Gateware: a third tile layer.** This is the smallest hardware change that removes the problem.
- In DELIANI (demo 5), BG3 is drawn over the player and shots in every frame. Option 1 puts it under the front sprites. Whether that is acceptable needs a visual check.

### Effects that need substitutes

| Effect | Desktop behaviour | Card substitute | Cost |
|---|---|---|---|
| Ship shadows | `blit_sprite_dark`: darkens what is underneath | dithered or solid shadow pattern | 1 extra pattern per shape |
| Blended explosions and shots | `*_blend`: averages with what is underneath | an opaque or dithered variant | 1 extra pattern per shape |
| Superpixels | up to 101 particles, each a 3×3 read-modify-write | one tiny sprite each | 1 descriptor and 1 strip per line each |
| Hit flashes | `blit_sprite_hv` / `_filter`: recolours as drawn | a pre-recoloured copy of the pattern | 0–56 per frame |
| Screen filters | value and hue filters | palette rewrite (each is a function of colour index) | 256 entries; level transitions only |
| Lava, water, blur, headlight, flip | whole-screen pixel effects | drop or approximate | none fired in the five demos |

The last row was never exercised by the demos. Its frequency across the whole game is unknown.

### Anonymised trace (`results/demoN_replay.txt.gz`)

- One line per gameplay frame, in the format `F frame L<layers> P<palette entries> S<sound effects>`.
- Then one `pattern,x,y,tiles_w,tiles_h` entry per card sprite. Pattern numbers are assigned in order of first use, and no pixels or game data are included.
- This is the input for experiment C's replay with generated art.

## B. Can FCC and fgx host it

### Source inventory

- 52 `.c` files, 46,600 lines.
- clang `-std=c89 -pedantic`, run on real SDL headers with `inline` neutralised, reports these C99-only constructs (`results/c99_constructs_clang.txt`):

  | Construct | Unique sites |
  |---|---:|
  | declaration in `for (...)` | 398 |
  | `bool` | 330 |
  | declaration after a statement | 324 |
  | `//` comment | 65 |
  | non-constant aggregate initializer | 24 |
  | trailing comma in an enum | 16 |
  | compound literal | 9 |
  | designated initializer | 5 |
  | variadic macro | 4 |

- The SDL-specific files would be replaced by a thin fgx platform layer, about 505 KB of compiled code at FCC density: video, scalers, keyboard, joystick, mouse, audio, OPL emulator, networking, logging and argument parsing.

### FCC dialect findings

Probes are in `results/fcc_probes/`.

FCC accepts more C99 than `docs/fcc-known-issues.md` says: mixed declarations, `for` declarations with built-in types, `//` comments, trailing enum commas, variadic macros, `static inline`, `long long` and `float`.

The gaps found:

| # | Gap | Effect on OpenTyrian |
|---|---|---|
| B-1 | A `for` declaration accepts only `int`, `char` or `long`: no typedef names, `unsigned`, `short` or pointers. **The message is misleading:** `for (size_t i ...)` reports "`size_t` undeclared". | Most of the 398 `for` declarations; blocked most files. **A fix exists:** `results/fcc_fordecl_typedef.patch` routes the `for` initializer through `build_decl`. It is tested on the probes, including redeclaration in consecutive loops. Its code generation is not yet checked. |
| B-2 | Array typedefs: a pointer to or array of one (`Palette`), multi-dimensional ones (`JE_MapType`), multi-dimensional arrays of struct | blocked 17 files and the core |
| B-3 | A multi-dimensional array parameter with a sized first dimension (`int diff[256][3]`); `[][3]` works | palette code |
| B-4 | Pointer-to-array parameter, `SDL_Color (*p)[256]` | one function |
| B-5 | `sizeof` of a parenthesised expression followed by more operators: `sizeof *(e)`, `sizeof((e)[0])` | the `COUNTOF` macro at 46 member sites. Changed to `sizeof(x[0])`. |
| B-6 | `sizeof` of a member through a null-pointer cast in an array-size constant expression | one compile-time assert |
| B-7 | Assignment as a ternary's middle operand, `c ? a = b : d` | one site |
| B-8 | `enum` or `typedef enum` declared inside a function | about 15 sites |
| B-9 | Compound literals; designated initializers | 9 and 5 sites |
| B-10 | Local aggregate initializers: nested, local arrays of structs, more than 64 elements | several tables |
| B-11 | **Silent miscompile:** `p[i]` with a `long` index uses only the low 16 bits of `i` and does not carry into the bank (generated code checked) | any object over 64 KB or crossing a bank boundary |
| B-12 | `++(*p.f)`; `&a[i].b.c[i].d` deep address chains; 3-D partial array decay | the core modules' current first errors |
| B-13 | libc headers: `intptr_t`, `uintptr_t` and `int_fast*_t` missing from `stdint.h`; no `stdbool.h` or `math.h` | stubbed |

### Compile matrix

Files are `results/fcc_matrix_pristine.txt` and `results/fcc_matrix_lowered.txt`. The lowering edits are in `results/fcc_lowering.diff`.

| State | Files compiling |
|---|---:|
| Pristine upstream, stock FCC | 6 of 52 |
| Pristine upstream, FCC with B-1 fixed, stub headers | 16 of 52 |
| Plus 64 lowered source lines (B-2 to B-5, B-7, B-9) | **32 of 52** |

The 32 that compile include `shots`, `player`, `sprite`, `backgrnd`, `config`, `episodes`, `file`, `font`, `fonthand`, `lvllib` and `palette`. The core gameplay modules `tyrian2`, `mainint` and `varz` still stop on B-10 and B-12.

**Recommended route.** Fix B-1, B-5, B-7, B-8 and B-11 in FCC, following the toolchain-first rule in `docs/developing-userland.md`. Lower B-2 to B-4, B-9 and B-10 in a thin fork of the source; those changes are small and mechanical. An automatic C99-to-C89 rewrite should not be needed.

### Memory

- **Code.**
  - Measured density is **30.5 bytes of 65816 code per line of C** across 26 compiled modules. This includes `static inline` helpers that every file duplicates, so it slightly overstates.
  - Extrapolated: the game core is ~601 KB (`tyrian2.c` ~153 KB, `mainint.c` ~144 KB), and menus, shop and minigames are ~253 KB.
  - FGX2/FGX3 binaries have at most 8 segments (`FGX2_MAX_SEGS` in `include/loader.s`, `MAX_SEGS` in `fgx_ld.py`). One is data, so a program holds **at most 7 × 64 KB = 448 KB** of code.
  - **The core alone exceeds this.** Options: split gameplay and menus into separate programs (the brief's suggestion), or reduce code density.
- **Largest functions.** `JE_main` is ~51 KB, `JE_itemScreen` ~43 KB and `JE_eventSystem` ~25 KB. Each fits a bank, but `JE_main` leaves little room beside it.
- **Data.**
  - Desktop writable globals total ~634 KB: `megaData3` 117 KB, `megaData2` 113 KB, `megaData1` 80 KB, `enemyDat` 66 KB, `weapons` 61 KB, `eventRec` 29 KB, `palettes` 23 KB, `sprite_table` 19 KB.
  - With 4-byte pointers, `megaData1` is ~63.7 KB and `megaData2`/`3` are ~82–83 KB.
  - Everything large must leave the 64 KB data segment through `malloc` of `$F000` bytes or more, which gets bank-aligned memory from `SYS_MALLOC32`. Because of B-11, no object may exceed or cross a bank.
  - The backgrounds' 24×28 tile pixels (~145 KB) need not stay in host RAM once they live on the card, except as the source for streaming new tiles. Storing maps as tile bytes instead of pointers shrinks the three maps to ~22 KB.
- **Peak heap and stack.** Not measured: this needs a link.

### CPU per tick

**Measured 2026-12-21: see the addendum "B.3 measured" below.** The text that follows is the original state.

**Not measured (as of 2026-12-20).** The simulation lives in `tyrian2.c`, `mainint.c` and `varz.c`, which do not compile yet, so no headless tick can link.

The brief says not to estimate this engine from Genesis Recomp's bytes per guest instruction, and I haven't.

The next step is to finish B-12 or lower those sites, link a headless build that plays `demo.1` without rendering, and time the tick in MAME at 16 MHz with the existing gxbench timer. Then compare state and event counts with the desktop trace at the same ticks.

## Addendum, 2026-12-20: the constraints are owned work, and the first FCC fixes

The card's gateware and firmware, the fgx kernel and loader, and FCC all belong to this project. So three things this report treated as limits are now work items:

- **2× scaling** can move into the card. A 3× or 4× scan-out (320×180 or about 426×240 logical) lets the engine draw at native resolution. The 1× demand figures above then apply, and the slower pixel clock leaves more clocks per line, which may allow 128 strips. That is an estimate until synthesis.
- **The 8-segment cap** (`FGX2_MAX_SEGS`, `include/loader.s`; `MAX_SEGS`, `fgx_ld.py`) can be raised in the loader and linker.
- **FCC gaps** get fixed in FCC, each with a fixture.

### FCC work (worktree `~/Desktop/work/fgx-tyrian`, branch `tyrian/fcc`, uncommitted)

| Gap | Fix | Fixture (M47/) |
|---|---|---|
| B-1 for-init with a typedef name, `unsigned`, `short`, a pointer, a struct pointer | General declaration as the init clause, scoped to the loop | `for_decl_typedef` |
| **New: silent miscompile.** `++*pp->lives` stored `*pp + 1` over the struct | The bare-`*IDENT` shortcut no longer takes a name followed by a postfix operator | `incdec_deref_chain` |
| B-12a `++(*player[i].lives)`, `(*pp->lives)++` | Statement- and expression-level arms route chained operands to the computed-pointer path | `incdec_deref_chain` |
| B-12b `&player[p].items.weapon[p].power` | Uniform lvalue walker for a struct-array run with a later subscript | `addr_deep_chain` |
| B-10 local aggregate initializers (2-D, struct arrays, >64 elements) | Hidden static image, copied into the automatic object on each execution | `local_aggr_init` |
| B-8 block-scope `enum` / `typedef` | Accepted | `misc_c99_decls` |
| B-7 assignment as the conditional's middle operand | The middle operand is a full expression | `misc_c99_decls` |
| B-3 `int d[256][3]` parameter | A sized outer dimension is accepted | `misc_c99_decls` |

Verification:
- FCC suite: **827/827**. The 822 existing goldens are byte-identical, plus the 5 new fixtures.
- All 5 new binaries exit 42 when run on FGX in MAME, alongside a control fixture.
- Each fixture also returns 42 when built with clang on the host.

### Compile matrix after the fixes

| Tree | Before | After |
|---|---|---|
| Pristine upstream | 16/52 (B-1 + stubs) | **19/52** |
| Lowered | 32/52 | **36/52** |

The core (`tyrian2.c`, `mainint.c`, `varz.c`) now compiles in the lowered tree. In the pristine tree all three stop only on B-2, array typedefs (`typedef SDL_Color Palette[256]`, `varz.h:122`), which is the next FCC fix.

The lowered tree grew from 64 to 164 changed lines (`results/fcc_lowering.diff`). Two of the new changes are real port changes, not FCC gaps:
- `JE_loadMap` declares a **64,000-byte automatic `pic_buffer`**, plus about 11 KB of other buffers. That frame cannot live on the 65816's bank-0 stack, and the 64,000 bytes cannot be static either, because that would fill the whole data bank. The port allocates the buffer with `malloc`, which gives a request this size its own bank, and makes the rest `static`.
- One compound literal (B-9, 9 sites in the tree, 1 in the core) is lowered to a named local.

### What changes in the verdict

Nothing has been timed yet, so the verdict does not change: CPU per tick is still the deciding unknown. What did change is that the core now compiles, so linking a headless build and timing it in MAME is the next step, not a blocked one.

Packing is per function (`fcc --sections`, `fgx_pack.py`), so a TU larger than a bank is fine. The hard limit is about 64 KB for a single function, and `JE_main` is estimated at about 51 KB.

**B-11** (a `long` index does not carry into the bank) is the documented ABI rule: "crossing a bank boundary by arithmetic is undefined" (`docs/userland-abi.md`). `megaData2` and `megaData3` are each about 82 KB on the 65816, so they must either be split per bank in the port or reached through a huge-pointer mode added to FCC. That is a design decision, not a bug fix.

## Addendum, 2026-12-21: B.3 measured

The whole game links and runs demo 1 to the end on FGX in MAME at 16 MHz (ZipGS, `FGX_MAME_A2CFG=7`), with `-s -j -x` and `TYR_DEMO=1`, the same as the desktop trace.

### State equivalence with the desktop

`TYR_STATE=path` logs one line per in-game tick in both builds (`src/trace.c`, `fgx/port/fgx_trace.c`). Each line holds:
- player x, y, armour, shield and cash;
- live shot and enemy counts and position sums;
- power, `shotRepeat`, `shotMultiPos` and the fire button;
- for the first 400 ticks, each enemy's position, `mapoffset`, animation fields and armour.

After the fixes below, **the FGX and desktop logs are byte-identical for all 6,634 ticks of demo 1** (8,731 lines), and both end at the same tick. Demos 2 to 5 have not been compared yet.

The comparison found three port bugs, none in FCC's code generation (an FCC fixture of the hit test returns the right answer on FGX):

| Bug | Effect | Fix |
|---|---|---|
| FCC has no `_Bool`. The port's `stdbool.h` is `typedef unsigned char bool`, so `(bool)(keys & 16)` stores 16 | Fire button held 16; harmless here, but wrong C | `demo.c:142-145` use `!= 0` |
| **16-bit `int` promotion.** `JE_word` is `unsigned short`; with a 16-bit `int`, `int16 + uint16` is `unsigned int`. `tyrian2.c:137` `ex + tempMapXOfs > -29` was always false | Enemy animation never advanced, so every enemy kept its larger idle hitbox. Demo 1 diverged at tick 127 | `(int)` casts at `tyrian2.c:137` and `game_menu.c:830`, `1017` |
| Explicit `signed char` was unsigned in FCC (fixed earlier this session with `--explicit-signed-char`) | `levelBrightness` −99 read as 157 | FCC option plus the `_fcc_sx8` helper |

All three fixes are no-ops on the desktop: its state log is byte-identical before and after.

**Finding the rest of the 16-bit class.** Compile the game on the host with clang, FCC's own headers and `-Dshort=int`, then diff `-Wsign-compare` against a desktop compile:

```
clang -fsyntax-only -fno-builtin -nostdinc -isystem $FGX/toolchain/include -Dshort=int \
  -Wno-everything -Wsign-compare -Wtautological-unsigned-zero-compare \
  -D__FGX__=1 -DTARGET_UNIX -include fgx_port.h -I fgx/port -I fgx/port/include -I src src/X.c
```

That reproduces FGX's promotions exactly. It finds 28 comparisons that change meaning only under a 16-bit `int`, plus 1 always-false test; most compare values that are never negative. Division, shift and widening cases need `-Wsign-conversion`, which is too noisy (445 sites) to review by hand. The state comparison remains the final check.

### CPU per tick (demo 1, 16 MHz, headless)

The headless build is `-DTYR_NODRAW`. It adds early returns to the 31 pixel functions in `sprite.c` and `backgrnd.c`: the sprite blits, background rows, filters, and `showNormal`/`showFlipped`/`showHeadlight`. Everything else still runs, including HUD text, gauges, palette fades and explosion setup.

| Build | Median | p95 | p99 | Max | Ticks/s | Over 28.75 / 16.67 / 13.33 ms |
|---|---|---|---|---|---|---|
| Full software render | 780 ms | 1,698 | 1,794 | 1,826 | 1.2 | 100 / 100 / 100% |
| Headless, present copy kept | 63.2 ms | 76.8 | 87.5 | 7,683 | 15.5 | 100 / 100 / 100% |
| **Headless (B.3)** | **23.0 ms** | **36.4** | **47.5** | 2,086 | **41.8** | **22.9 / 76.6 / 89.8%** |

- The full-render run hit the 50-minute harness cap at 3,722 frames.
- Each max is a level-load tick.
- The present copy alone (`showNormal`: 184 × `memcpy` of 264 bytes per tick) cost about 40 ms, more than the rest of the tick put together.

**Gate (decided 2026-12-21): p99 active ≤ 28.75 ms, the game's own 34.8 Hz cadence**, replacing the plan's 13.33 ms. Currently p99 is 47.5 ms, so it **misses by about 1.65×**; the median fits, and 23% of ticks miss. Against the old 13.33 ms rule it would be about 3.6×.

FCC will not get a real `_Bool` (also decided 2026-12-21). `bool` stays `unsigned char`, and conversions are fixed in the game source.

Profile of the headless build (PC sampling, 197,010 samples, whole demo):

| Share | What |
|---|---|
| 29.8% | `JE_main` (the main loop body, about 51 KB of code) |
| 7.7% + 3.8% | `JE_drawEnemy` + `blit_enemy` (enemy movement, animation, and per-sprite index work before the stubbed blit) |
| 3.7% | `player_shot_move_and_draw` |
| 8.2% | libc banks $4C/$4D |
| about 6% | FCC runtime (`_fcc_tmp_w` 3.8%, `_fcc_mul16` 1.4%, `_fcc_udiv16`, `_fcc_ltof_mag`) |
| about 9% | still drawing: HUD text (`JE_outText`, `JE_dString`, font), `step_fade_palette`, `JE_drawSP`, fills |
| 2.5% + 2.3% | bank 0 and the kernel |

So:
- About 9% is HUD and palette work the card would also take over. That is roughly 2 ms off the median, not enough to close the gap.
- The rest is game logic as FCC compiles it.
- B.4, optimizing the simulation, is now the deciding work. The obvious targets are FCC code density in `JE_main` and the per-enemy loops, and the `_fcc_tmp_w` spills.

### Measurement notes

- `fgxfs put` onto an existing path adds a second directory entry, and lookup finds the old file. Build every variant disk fresh.
- `scratchpad/run.sh` forces `FGX_MAME_A2CFG=7`, so every run in this addendum is at 16 MHz.

## Addendum, 2026-12-21: experiment C, the whole picture on the card

**The game's demos play on the card with the right picture and the right game, and mostly in time at 16 MHz.** 86 to 98% of ticks are inside 28.75 ms; the median is 16 to 24 ms. p99 is 32 to 48 ms, so the gate (p99 at most 28.75 ms) is **not met**. The misses are in the heaviest moments, where slowing down has been accepted. All of it is in MAME: no real card or IIgs, no sound, no player input.

### CPU per tick

`-DTYR_CARD -DTYR_NODRAW -fno-safepoints`, all five demos. A tick is all its work, sending included, but not patterns uploaded ahead between ticks.

| Demo | 16 MHz median | p95 | p99 | Over 28.75 ms | 12 MHz median | p99 | Over |
|---|---:|---:|---:|---:|---:|---:|---:|
| 1 | 15.8 | 24.1 | 32.0 | 1.9% | 21.3 | 43.3 | 10% |
| 2 | 19.0 | 36.2 | 48.0 | 14.1% | 25.5 | 65.0 | 37% |
| 3 | 23.9 | 32.4 | 39.6 | 13.5% | 32.1 | 54.5 | 73% |
| 4 | 21.0 | 33.2 | 40.8 | 10.7% | 28.2 | 55.4 | 46% |
| 5 | 17.8 | 28.6 | 37.5 | 4.7% | 23.8 | 49.7 | 23% |

At 12 MHz demo 3 is slow most of the time: 16 MHz is the least this build is good for.

Where a tick goes, at 16 MHz:

| | Median | p99 |
|---|---:|---:|
| The game, nothing drawn | 10-15 ms | 22-36 ms |
| The picture, all of it | 5.0-8.9 ms | 13.6-16.5 ms |
| of which sending to the card | 1.5-3.1 ms | 3.9-6.8 ms |
| Bytes sent | 630-1,550 | 1,300-2,260 |
| Sprite entries | 68-176 | 141-256 |

The demos also draw "INSERT COIN" every tick, 20 sprites that a real game does not have.

**Correction.** The sprites-only figures given earlier the same day (p99 26-42 ms) are too low: the build left out every enemy, because the port's no-draw switch was still on in `blit_enemy`. Demo 1 drew 38 sprites a tick where the desktop draws 57. The figures above have everything.

### The picture against the desktop's

`cmp5.sh` takes the card's 1280x720 output every few seconds, and finds the desktop tick with the nearest 320x200 picture. The desktop's colours are cut to 4 bits a gun, as the card has them.

- **State: identical in all five demos**, every tick, as the state log has it.
- **198 of 211 pictures have a playfield equal to the desktop's in every pixel.** Nothing shows outside the 320x200.
- The other 13 differ in 1 to 262 pixels of 48,576, for reasons below. 183 match with the HUD too; the HUD's differences are nearly all the generator gauge, a tick ahead, as it is written at once and the sprites wait for the blank.

Error log:

| What | Where | Why |
|---|---|---|
| Sprites missing | Demo 2's boss; a few pixels in demo 4 | Over 256 entries (1,757 sprites left out in demo 2's 4,988 ticks, 154 in demo 4's), or over 64 strips on a line (141 of demo 2's frames, from the trace) |
| A sprite's first column missing | x 263, one picture | Dropped when only that column is inside the playfield |
| Not done | None of it is in the demos | The screen filters for lava, water, ice and blur; the flipped screen; the headlight; layer 2 over layer 3 (`background2over` 2); the HUD in a colour filter |

Comparing pictures found four faults that the state log could not: a palette and a HUD ruined by an assembly pointer; no stars, for the same reason; the last program's sprites left on the screen; and **the player's ship leaning the wrong way**. That one was the game's: `x - *mouseX` is unsigned where `int` is 16 bits, so a negative difference divided by 6 leaned the ship hard right. The other divisions and shifts that the compiler warns of were read and are sound.

### What the card needed

Without these the picture could not be made; all are in the gateware (fgx branch `tyrian/card`), with MAME's card and the test benches alike:

1. **Sprites that shadow, average and recolour.** The card has to do these, since the CPU cannot read its picture.
2. **Three layers of 24x28 cells, a window, and sprites between any two.** Every one of the demos draws all three layers. A whole level is on the card (at most 213 different cells), so a scroll is 12 bytes a tick and nothing is streamed.
3. **4,096 sprite tiles.** With 2,048 patterns had to be replaced in play and those ticks were p99. All of a level's sheets now go up at its start; 54 to 190 tiles a demo are still made in play, for shapes and glyphs first seen.

The bitstream builds with no timing violations (82 MHz where 54 is needed), 63% of the logic and 28 of 46 block RAMs.

The smallest change that would remove what is left of the picture's faults is **more sprites: 512 entries, and 96 or 128 strips on a line**. With three layers and 64 strips the longest line took 1,727 of 2,400 clocks, so about 96 may fit; that is not tried. It would do nothing for time, most of which is now the game's own code.

### Verdict

**Go on to an integrated slice, provisionally.** At 16 MHz the game runs, looks right and keeps time outside its heaviest moments. What the plan's table asks for and has not been measured:

- a real card and IIgs: above all what a write to the card costs, which MAME takes from the bus's rules;
- sound (the plan is trackerized music on the Ensoniq and effects as one-shots): its cost comes on top of every figure here;
- a player's input, two players, and levels outside the five demos;
- anything else running on fgx at the same time.

The largest remaining uncertainty is the first: the bitstream has never been on a card.

## Most important remaining uncertainty (as of B.3)

~~CPU time per simulation tick on FCC code~~ is now measured (median 23.0 ms, p99 47.5 ms at 16 MHz; see the 2026-12-21 addendum). The open question is whether B.4 optimization can bring p99 from 47.5 ms to 13.33 ms, about 3.6×, or whether the target should be the game's own 28.75 ms cadence, where 23% of ticks still miss. The original text follows:

**CPU time per simulation tick on FCC code**, followed by whether the core fits once split from the menus. The graphics demand is now known in detail and fits at 1×, apart from depth. Whether the 65816 can run Tyrian's logic plus about 1.7 KB of descriptor writes inside 28.75 ms has not been measured.

## Reproduce

```sh
cd ~/Desktop/work/opentyrian
make                                     # upstream desktop build
fgx/build_trace.sh                       # opentyrian-trace
for d in 1 2 3 4 5; do
  HOME=$TMP XDG_CONFIG_HOME=$TMP SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
  TYR_TRACE=$TMP/demo$d.txt TYR_DEMO=$d TYR_LEVELDIR=$TMP/levels \
    ./opentyrian-trace -t ~/Downloads/tyrian21 -s -j -x
  python3 -I fgx/analyze.py $TMP/demo$d.txt --frames f.csv --summary s.txt --replay r.txt
  python3 -I fgx/analyze.py $TMP/demo$d.txt --scale 2 --summary s2.txt
done
python3 -I fgx/levels.py ~/Downloads/tyrian21 --csv levels.csv
# compile matrix: an FCC with the B-1 patch applied, against a git-archive'd tree
git archive HEAD src | tar -x -C $TMP/pristine
fgx/fcc_matrix.sh /path/to/fcc $TMP/pristine $TMP/out
```

- `-x` is required in December: OpenTyrian otherwise waits at the Christmas-mode prompt, and a demo never starts.
- The trace build's virtual clock makes runs deterministic. Use the upstream `opentyrian` build for real-time observation and captures.
