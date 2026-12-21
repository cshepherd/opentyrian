/* FGX: the game's sprites as the A2FPGA card's sprites (Phase 0 C).
 *
 * Built with -DTYR_CARD.  The blitters of sprite.c come here instead of
 * drawing: each draw is one entry of the card's sprite table (descriptor),
 * its picture a pattern of 16x16 tiles uploaded the first time it is drawn
 * and kept, by sheet and index, until its sheet is loaded again.  The
 * modes of descriptor byte 7 do what the blitters' darken (shadow), blend
 * (average) and filter (recolour) do to what is under them.  Once a tick,
 * at the game loop's frame marker, the table goes to the card, last drawn
 * first (the card's lower numbers are in front), and is committed.
 *
 * The playfield, surface x 24-287 and y 0-183, is shown 1:1 in the middle of
 * the 640x360 picture.  Not yet here: the background layers, superpixels,
 * fonts and the HUD, and a clip to the playfield.
 *
 * What it sends is counted a tick at a time (fgx_card_tick) for
 * /root/tyr_card.txt: register-file bytes (descriptors, palette), tile
 * bytes, descriptors, and tiles uploaded. */
#ifdef TYR_CARD

#include "opentyr.h"
#include "sprite.h"
#include "palette.h"
#include "video.h"
#include "fgx_card.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

long fgx_lclock(void);
extern unsigned long fgx_card_lines;   /* fgx_trace.c */

#define FIELD_X 164              /* (640 - 264) / 2, less the surface's 24 */
#define FIELD_Y 88               /* (360 - 184) / 2 */
#define MAXDESC 256
#define TILES 2048

/* The card's registers (a2fpga/boards/a2n20v2-GS/docs/GS_EXTENSIONS.md), as
 * src/userland/card/card.c does them, but from buffers off the data bank,
 * which has no room for that library's 4 KB one. */
#define CR_PALETTE 0x0200
#define CR_TARGET  0x0130
#define CR_SCROLLS 0x0140
#define CR_SPRITES 0x0149
#define CR_TABLE   0x3000
#define CT_TILES   1

extern char *__asm_p0;
extern int __asm_w0, __asm_w1;

static int io_rd(int port)
{
	__asm_w0 = port;
	__asm_w1 = 0;
	__asm("LDX __asm_w0", "SEP #$20", "LDAL $E0C0B0,X", "STA __asm_w1", "REP #$20");
	return __asm_w1;
}

static void io_wr(int port, int v)
{
	__asm_w0 = port;
	__asm_w1 = v;
	__asm("LDX __asm_w0", "SEP #$20", "LDA __asm_w1", "STAL $E0C0B0,X", "REP #$20");
}

/* n bytes from p to the register file from index, 32 at a time with
 * interrupts off (the console's driver uses the index too). */
static void io_regs(int index, const Uint8 *p, unsigned n)
{
	if (n == 0)
		return;
	__asm_p0 = (char *)p;
	__asm_w0 = index;
	__asm_w1 = n;
	__asm("LDA __asm_p0", "STA _fcc_fpr0", "LDA __asm_p0+2", "STA _fcc_fpr0+2",
	    "LDY #0",
	    "@fc_o", "PHP", "SEI", "SEP #$20",
	    "LDA __asm_w0", "STAL $E0C0B7", "LDA __asm_w0+1", "STAL $E0C0BC",
	    "LDX #32",
	    "@fc_r", "LDA [_fcc_fpr0],Y", "STAL $E0C0BD", "INY",
	    "CPY __asm_w1", "BCS @fc_d", "DEX", "BNE @fc_r",
	    "PLP", "MX %00",
	    "LDA __asm_w0", "CLC", "ADC #32", "STA __asm_w0", "BRA @fc_o",
	    "@fc_d", "PLP", "MX %00");
}

static Uint8 one[2];

static void io_reg(int index, int v)
{
	one[0] = v;
	io_regs(index, one, 1);
}

static int io_get(int index)
{
	__asm_w0 = index;
	__asm_w1 = 0;
	__asm("PHP", "SEI", "SEP #$20",
	    "LDA __asm_w0", "STAL $E0C0B7", "LDA __asm_w0+1", "STAL $E0C0BC",
	    "LDAL $E0C0BD", "STA __asm_w1", "PLP", "MX %00");
	return __asm_w1;
}

/* n bytes from p to the stream's target at `at'. */
static void io_stream(long at, const Uint8 *p, unsigned n)
{
	io_wr(3, (int)at & 0xFF);
	io_wr(4, (int)(at >> 8) & 0xFF);
	io_wr(6, (int)(at >> 16) & 0x0F);
	__asm_p0 = (char *)p;
	__asm_w1 = n;
	__asm("LDA __asm_p0", "STA _fcc_fpr0", "LDA __asm_p0+2", "STA _fcc_fpr0+2",
	    "SEP #$20", "LDY #0",
	    "@fc_s", "LDA [_fcc_fpr0],Y", "STAL $E0C0B2", "INY",
	    "CPY __asm_w1", "BCC @fc_s", "REP #$20");
}

static int card_present(void)
{
	int n, v;

	for (n = 0; n < 16; n++)
		if (((v = io_rd(0)) & 0x88) != 0x88 && v != 0x48)
			return 0;
	return io_get(0) == 'A' && io_get(1) == '2' && io_get(2) == 'F' && io_get(3) == 'G';
}

/* Shared with fgx_card.h's FGX_CARD_S2, the draw that needs no call. */
bool fgx_card_on;
const Uint8 *fgxc_data;            /* the sheet drawn from last */
Uint16 *fgxc_tiles;                /* its tile numbers, by index * 2 + 2x2 */
unsigned fgxc_slots;
unsigned fgxc_n;                   /* entries this tick */
char *fgxc_p;                      /* the last entry written (they go down) */
int fc_x, fc_y, fc_t, fc_m;
#define on fgx_card_on
#define ndesc fgxc_n
#define tblp fgxc_p
#define last_data fgxc_data
#define cur_tiles fgxc_tiles
#define cur_slots fgxc_slots
static Uint8 *card_buf;           /* 4 KB, and the table: off the data bank */
/* The table as it is sent: entry k (k = 0 in front) at tbl + 8 * (MAXDESC -
 * n + k), so the tick's n draws, the last at the front, go one after another
 * from the end of the first half backwards; the second half stays zero, and
 * sent after them hides what was shown before. */
static Uint8 *tbl;
static unsigned shown;
static unsigned next_tile = 1;    /* 0 is the card's empty tile */
static bool pal_dirty;

/* The patterns already on the card: per sheet (by its data), a tile number
 * for each index, plain and 2x2. */
#define NSHEET 16
static struct sheet { const Uint8 *data; Uint16 *tile; unsigned count; } *sheet;
static int last_entry;             /* fgxc_data's entry */
static Uint16 *shape_tile[SPRITE_TABLES_MAX];

/* Per tick, for the log. */
unsigned long fgx_card_regbytes, fgx_card_tilebytes;
unsigned fgx_card_ndesc, fgx_card_uploads;

static void forget_all(void)
{
	unsigned i;

	for (i = 0; i < NSHEET; i++)
		if (sheet[i].tile)
			memset(sheet[i].tile, 0, sheet[i].count * 2 * sizeof(Uint16));
	for (i = 0; i < SPRITE_TABLES_MAX; i++)
		if (shape_tile[i])
			memset(shape_tile[i], 0, SPRITES_PER_TABLE_MAX * sizeof(Uint16));
	next_tile = 1;
}

/* n consecutive tiles, or 0 when the card is full (then everything is
 * forgotten and loaded again as it is drawn). */
static unsigned alloc_tiles(unsigned n)
{
	unsigned t;

	if (next_tile + n > TILES)
	{
		forget_all();
		return 0;
	}
	t = next_tile;
	next_tile += n;
	return t;
}

static bool in_prefetch;
static unsigned up_kind[4];        /* in-tick: 2x2 patterns, plain, shapes, shape tiles */
unsigned fgx_card_pftiles;         /* tiles uploaded ahead of need this tick */

static void upload(unsigned tile, unsigned n)
{
	long t0 = fgx_lclock();

	io_reg(CR_TARGET, CT_TILES);
	io_stream((long)tile << 8, card_buf, n << 8);
	if (in_prefetch)
	{
		fgx_card_pftiles += n;
		return;
	}
	fgx_card_tilebytes += (unsigned long)n << 8;
	fgx_card_regbytes += 3;
	fgx_card_uploads += n;
	fgx_card_lines += fgx_lclock() - t0;
}

/* Sheets loaded but not yet looked at: their data is read after the hook. */
static const Uint8 *pend[NSHEET];
#ifdef FGXC_VERIFY
static unsigned fgxc_checked, fgxc_bad;
#endif
static int hint_e = -1;             /* after a miss: what to fetch first */
static unsigned hint_i, hint_n;
static unsigned pf_sheet, pf_index = 1;   /* the next pattern to prefetch */

void fgx_card_sheet_loaded(const Uint8 *data)
{
	unsigned i;

	if (sheet == NULL)
		return;
	last_data = NULL;
	for (i = 0; i < NSHEET; i++)
	{
		if (sheet[i].data == data)
		{
			free(sheet[i].tile);
			sheet[i].tile = NULL;
			sheet[i].data = NULL;
		}
		if (pend[i] == data)
			pend[i] = NULL;
	}
	/* loaded (the free hook passes the same pointer, about to go) */
	for (i = 0; i < NSHEET; i++)
		if (pend[i] == NULL)
		{
			pend[i] = data;
			break;
		}
	pf_sheet = 0;
	pf_index = 1;
}

void fgx_card_sheet_freed(const Uint8 *data)
{
	unsigned i;

	fgx_card_sheet_loaded(data);
	for (i = 0; i < NSHEET; i++)
		if (pend[i] == data)
			pend[i] = NULL;
}

void fgx_card_shapes_loaded(unsigned table)
{
	if (table < SPRITE_TABLES_MAX && shape_tile[table])
		memset(shape_tile[table], 0, SPRITES_PER_TABLE_MAX * sizeof(Uint16));
}

/* The sheet's entry, made the first time it is drawn from; -1 if none. */
static int sheet_entry(Sprite2_array s)
{
	unsigned i, free_i = NSHEET;

	if (s.data == last_data)
		return last_entry;
	for (i = 0; i < NSHEET; i++)
	{
		if (sheet[i].data == s.data)
		{
			last_data = s.data;
			last_entry = i;
			return i;
		}
		if (sheet[i].data == NULL && free_i == NSHEET)
			free_i = i;
	}
	if (free_i == NSHEET || s.data == NULL)
		return -1;
	sheet[free_i].count = ((const Uint16 *)s.data)[0] / 2 + 1;   /* the offsets come first */
	sheet[free_i].tile = calloc(sheet[free_i].count * 2, sizeof(Uint16));
	if (sheet[free_i].tile == NULL)
		return -1;
	sheet[free_i].data = s.data;
	last_data = s.data;
	last_entry = free_i;
	return free_i;
}

/* Sprite2 `index' of `data' into card_buf as one 16x16 tile, which must be
 * clear: the same as decode2(s, index, 16, 0, 0), in a fifth of the time.
 * The source is read through the data bank (LDA: abs,X), the tile written
 * through _fcc_fpr1 (STA [dp],Y), Y being the tile offset. */
static void decode1(const Uint8 *data, unsigned index)
{
	const Uint8 *p = data + ((const Uint16 *)data)[index - 1];

	__asm_p0 = (char *)card_buf;
	__asm_w0 = (unsigned)(unsigned long)p;
	__asm_w1 = (unsigned)((unsigned long)p >> 16);
	__asm("LDA __asm_p0", "STA _fcc_fpr1", "LDA __asm_p0+2", "STA _fcc_fpr1+2",
	    "LDX __asm_w0", "LDY #0", "PHB",
	    "SEP #$20", "MX %10", "LDA __asm_w1", "PHA", "PLB", "REP #$20", "MX %00",
	    "@d1_next", "LDA: $0000,X", "INX", "AND #$00FF", "CMP #$000F", "BEQ @d1_done",
	    "STA _fcc_tmp_b", "AND #$000F", "STA _fcc_long_b_lo",
	    "TYA", "CLC", "ADC _fcc_long_b_lo", "TAY", "CPY #240", "BCS @d1_done",
	    "LDA _fcc_tmp_b", "LSR", "LSR", "LSR", "LSR", "BEQ @d1_row",
	    "SEP #$20", "MX %10", "STA _fcc_long_b_lo",
	    "@d1_px", "LDA: $0000,X", "INX", "STA [_fcc_fpr1],Y", "INY", "DEC _fcc_long_b_lo", "BNE @d1_px",
	    "REP #$20", "MX %00", "BRA @d1_next",
	    "@d1_row", "TYA", "CLC", "ADC #4", "TAY", "BRA @d1_next",
	    "@d1_done", "PLB");
}

/* A 12x14 sprite2 into card_buf as tile rows 32 wide at (ox, oy). */
static void decode2(Sprite2_array s, unsigned index, unsigned pitch, int ox, int oy)
{
	const Uint8 *data = s.data + ((const Uint16 *)s.data)[index - 1];
	int x = 0, y = 0;

	for (; *data != 0x0f; ++data)
	{
		unsigned count = (*data & 0xf0) >> 4;

		x += *data & 0x0f;
		if (count == 0)
		{
			x -= 12;
			y++;
			continue;
		}
		while (count--)
		{
			++data;
			if (x >= 0 && x < 12 && y < 14)
				card_buf[(unsigned)(oy + y) * pitch + ox + x] = *data;
			x++;
		}
	}
}

/* card_buf as rows `pitch' wide -> tiles in the card's order (row by row of
 * tiles), at card_buf + 2048 then back. */
static void to_tiles(unsigned w, unsigned h)
{
	unsigned tx, ty, r;
	Uint8 *out = card_buf + 2048;

	for (ty = 0; ty < h; ty++)
		for (tx = 0; tx < w; tx++)
			for (r = 0; r < 16; r++)
			{
				memcpy(out, card_buf + (ty * 16 + r) * (w * 16) + tx * 16, 16);
				out += 16;
			}
	memcpy(card_buf, card_buf + 2048, w * h * 256);
}

/* The next entry down (tblp, the last one written), as four words: x, y,
 * tile | show, size | mode << 8.  tbl lies in one bank (fgx_card_init). */

static void add(int x, int y, unsigned tile, unsigned w, unsigned h, unsigned mode)
{
	if (ndesc >= MAXDESC)
		return;
	ndesc++;
	fc_x = x;
	fc_y = y;
	fc_t = (tile & 0x7FF) | 0x8000;
	fc_m = ((w - 1) | ((h - 1) << 2)) | (mode << 8);
	FGX_CARD_PUT();
}


void fgx_card_sprite2(SDL_Surface *surface, int x, int y, const Uint8 *data, unsigned index, unsigned mode, bool twobytwo)
{
	Sprite2_array s;
	unsigned slot, t;

	if (!on || surface != game_screen || index == 0)
		return;
	s.data = (Uint8 *)data;
	s.size = 0;
	if (data != last_data)
	{
		int e = sheet_entry(s);

		if (e < 0)
			return;
		cur_tiles = sheet[e].tile;
		cur_slots = sheet[e].count * 2;
	}
	slot = index * 2 + twobytwo;
	if (slot >= cur_slots)
		return;
	t = cur_tiles[slot];
	if (t == 0)
	{
		t = alloc_tiles(twobytwo ? 4 : 1);
		if (t == 0)
			return;
		if (twobytwo)
		{
			memset(card_buf, 0, 1024);
			decode2(s, index, 32, 0, 0);
			decode2(s, index + 1, 32, 12, 0);
			decode2(s, index + 19, 32, 0, 14);
			decode2(s, index + 20, 32, 12, 14);
			to_tiles(2, 2);
			upload(t, 4);
			if (!in_prefetch) up_kind[0]++;
		}
		else
		{
			memset(card_buf, 0, 256);
			decode1(data, index);
			upload(t, 1);
			if (!in_prefetch) up_kind[1]++;
			hint_e = last_entry;          /* animations go on: their next */
			hint_i = index + 1;
			hint_n = 16;
		}
		cur_tiles[slot] = t;
	}
	add(x, y, t, twobytwo ? 2 : 1, twobytwo ? 2 : 1, mode);
}

/* Between ticks: the patterns of the sheets loaded, uploaded before they are
 * drawn, for as long as the tick's time allows.  The time from the end of
 * the last prefetch (about where the last tick began) is the tick's so far;
 * an upload is started only if one more (~2.7 ms) still ends within
 * PF_BUDGET.  FGX's SDL_Delay waits on a virtual clock, so the game's own
 * wait is not where this can go: it runs at the end of fgx_card_frame(), and
 * its lines are logged apart (fgx_card_pflines) to be taken off the tick. */
#define PF_BUDGET  420             /* lines: 26.8 ms of the 28.57 ms tick */
#define PF_ONE     50              /* lines one upload may take */
#define PF_RESERVE 512             /* tiles kept for what is drawn first */
static long tick_t0;
unsigned fgx_card_pflines;

static void prefetch(void)
{
	long now = fgx_lclock(), start = now;
	unsigned i;
	Sprite2_array s;

	for (i = 0; i < NSHEET; i++)
		if (pend[i] != NULL)
		{
			s.data = (Uint8 *)pend[i];
			s.size = 0;
			pend[i] = NULL;
			sheet_entry(s);
		}
	last_data = NULL;          /* sheet_entry moved it; the fast path rereads */
	in_prefetch = true;
	while (tick_t0 != 0 && now - tick_t0 < PF_BUDGET - PF_ONE && next_tile + PF_RESERVE < TILES)
	{
		struct sheet *sh;
		unsigned t;

		if (hint_n > 0 && hint_e >= 0 && sheet[hint_e].data != NULL && hint_i < sheet[hint_e].count)
		{
			sh = &sheet[hint_e];
			hint_n--;
			if (sh->tile[hint_i * 2] == 0)
			{
				t = alloc_tiles(1);
				if (t == 0)
					break;
				memset(card_buf, 0, 256);
				decode1(sh->data, hint_i);
				upload(t, 1);
				sh->tile[hint_i * 2] = t;
				now = fgx_lclock();
			}
			hint_i++;
			continue;
		}
		hint_n = 0;
		if (pf_sheet >= NSHEET)
			break;
		sh = &sheet[pf_sheet];
		if (sh->data == NULL || pf_index >= sh->count)
		{
			pf_sheet++;
			pf_index = 1;
			continue;
		}
		if (sh->tile[pf_index * 2] == 0)
		{
			s.data = (Uint8 *)sh->data;
			s.size = 0;
			t = alloc_tiles(1);
			if (t == 0)
				break;
			memset(card_buf, 0, 256);
			decode1(sh->data, pf_index);
#ifdef FGXC_VERIFY
			memcpy(card_buf + 1024, card_buf, 256);
			memset(card_buf, 0, 256);
			s.data = (Uint8 *)sh->data;
			decode2(s, pf_index, 16, 0, 0);
			fgxc_checked++;
			if (memcmp(card_buf, card_buf + 1024, 256) != 0 && fgxc_bad++ < 5)
				fprintf(stderr, "d1 bad %u %u\n", pf_sheet, pf_index);
#endif
			upload(t, 1);
			sh->tile[pf_index * 2] = t;
			now = fgx_lclock();
		}
		pf_index++;
	}
	in_prefetch = false;
	fgx_card_pflines += now - start;
	tick_t0 = now;
}

/* A shape (sprite_table) up to 64x64. */
void fgx_card_shape(SDL_Surface *surface, int x, int y, unsigned table, unsigned index, unsigned mode)
{
	const Sprite *sp;
	unsigned w, h, t;

	if (!on || surface != game_screen || table >= SPRITE_TABLES_MAX ||
	    index >= sprite_table[table].count || !sprite_exists(table, index))
		return;
	sp = sprite(table, index);
	w = (sp->width + 15) / 16;
	h = (sp->height + 15) / 16;
	if (w == 0 || h == 0 || w > 4 || h > 4)
		return;
	if (shape_tile[table] == NULL)
	{
		shape_tile[table] = calloc(SPRITES_PER_TABLE_MAX, sizeof(Uint16));
		if (shape_tile[table] == NULL)
			return;
	}
	t = shape_tile[table][index];
	if (t == 0)
	{
		const Uint8 *data = sp->data, *end = sp->data + sp->size;
		unsigned px = 0, py = 0, pitch = w * 16;

		t = alloc_tiles(w * h);
		if (t == 0)
			return;
		memset(card_buf, 0, w * h * 256);
		for (; data < end; ++data)
		{
			switch (*data)
			{
			case 255: data++; px += *data; break;
			case 254: px = sp->width; break;
			case 253: px++; break;
			default:
				if (px < 64 && py < 64)
					card_buf[py * pitch + px] = *data;
				px++;
				break;
			}
			if (px >= sp->width)
			{
				px = 0;
				py++;
			}
		}
		to_tiles(w, h);
		upload(t, w * h);
		up_kind[2]++;
		up_kind[3] += w * h;
		shape_tile[table][index] = t;
	}
	add(x, y, t, w, h, mode);
}

void fgx_card_palette_changed(void)
{
	pal_dirty = true;
}

static void send_palette(void)
{
	unsigned i;

	/* rgb_palette: 0x00RRGGBB (fgx_sdl.c's SDL_MapRGB), set with the palette */
	for (i = 0; i < 256; i++)
	{
		Uint32 c = rgb_palette[i];
		card_buf[i * 2] = (Uint8)(((c >> 8) & 0xF0) | ((c >> 4) & 0x0F));
		card_buf[i * 2 + 1] = (Uint8)((c >> 20) & 0x0F);
	}
	io_regs(CR_PALETTE, card_buf, 512);
	fgx_card_regbytes += 512 + 2 * 16;
	pal_dirty = false;
}

/* The card's 640x360 picture, sprites only, taken from the console as
 * card_mode() does; given back as the console's text mode. */
void fgx_card_init(void)
{
	if (!card_present())
	{
		fprintf(stderr, "tyrian: no A2FPGA card; drawing nothing\n");
		return;
	}
	card_buf = malloc(4096);
	tbl = calloc(MAXDESC * 2, 8);
	if (tbl != NULL && ((unsigned long)tbl >> 16) != ((unsigned long)(tbl + MAXDESC * 16 - 1) >> 16))
	{
		fprintf(stderr, "tyrian: the card's table crosses a bank\n");
		return;
	}
	tblp = (char *)tbl + MAXDESC * 8;
	sheet = calloc(NSHEET, sizeof *sheet);
	if (card_buf == NULL || tbl == NULL || sheet == NULL)
	{
		fprintf(stderr, "tyrian: no memory for the card\n");
		return;
	}
	io_wr(0, 0x88);
	io_reg(0x010A, 8);
	io_reg(CR_SCROLLS + 8, 8);       /* sprites only: no bitmap, no layers */
	pal_dirty = true;
	on = true;
}

void fgx_card_close(void)
{
	if (!on)
		return;
	on = false;
	io_reg(0x010A, 8);
	io_wr(0, 0x8F);
#ifndef FGXC_VERIFY
	fprintf(stderr, "card: in-tick %u 2x2 %u plain %u shapes %u tiles\n", up_kind[0], up_kind[1], up_kind[2], up_kind[3]);
#else
	fprintf(stderr, "d1 %u %u\n", fgxc_checked, fgxc_bad);
#endif
}

/* The tick's table to the card, last drawn first, and the rest hidden. */
void fgx_card_frame(void)
{
	unsigned i, n;
	long t0;

	if (!on)
		return;
	t0 = fgx_lclock();
	if (pal_dirty)
		send_palette();
	n = ndesc;
	i = n > shown ? n : shown;
	io_regs(CR_TABLE, tbl + (unsigned)(MAXDESC - n) * 8, i * 8);
	tblp = (char *)tbl + MAXDESC * 8;
	io_reg(CR_SPRITES, 0);
	fgx_card_regbytes += i * 8 + 2 * ((i * 8 + 31) / 32) + 3;
	fgx_card_ndesc = n;
	shown = n;
	ndesc = 0;
	fgx_card_lines += fgx_lclock() - t0;
	prefetch();
}

/* Tyrian's blitters, as card sprites (sprite.c's own are renamed away).
 *
 * A sprite2 draw is the one done ~100 times a tick, so its common case is
 * hand-written: when the sheet is the last one drawn from and the pattern is
 * on the card, the entry goes below fgxc_p straight from the arguments on
 * the stack (surface 6, x 10, y 12, data 18, index 22, filter 24, past the
 * frame); anything else goes to fgx_card_sprite2() with the same arguments.
 * The trailing arguments are the code that leaves descriptor bytes 6-7
 * (size | mode << 8) in A; each push in the slow path moves the arguments
 * 2 further from S, hence the repeated offsets. */
#define FGXC_AT(n, fn) #n "+" #fn "_FRAMESIZE,S"
#define FGXC_S2(fn, two, ...) __asm( \
	"LDA fgx_card_on", "AND #$00FF", "BNE *+5", "BRL @" #fn "_slow", \
	"LDA " FGXC_AT(6, fn), "CMP game_screen", "BEQ *+5", "BRL @" #fn "_slow", \
	"LDA " FGXC_AT(8, fn), "EOR game_screen+2", "AND #$00FF", "BEQ *+5", "BRL @" #fn "_slow", \
	"LDA " FGXC_AT(18, fn), "CMP fgxc_data", "BEQ *+5", "BRL @" #fn "_slow", \
	"LDA " FGXC_AT(20, fn), "EOR fgxc_data+2", "AND #$00FF", "BEQ *+5", "BRL @" #fn "_slow", \
	"LDA " FGXC_AT(22, fn), "BNE *+5", "BRL @" #fn "_slow", \
	"ASL", "ORA #" #two, "CMP fgxc_slots", "BCC *+5", "BRL @" #fn "_slow", \
	"ASL", "TAY", \
	"LDA fgxc_tiles", "STA _fcc_fpr0", "LDA fgxc_tiles+2", "STA _fcc_fpr0+2", \
	"LDA [_fcc_fpr0],Y", "BNE *+5", "BRL @" #fn "_slow", "ORA #$8000", "STA fc_t", \
	"LDA fgxc_n", "CMP #256", "BCC *+5", "BRL @" #fn "_slow", "INC fgxc_n", \
	"LDA fgxc_p", "SEC", "SBC #8", "STA fgxc_p", "STA _fcc_fpr0", \
	"LDA fgxc_p+2", "STA _fcc_fpr0+2", \
	"LDA " FGXC_AT(10, fn), "CLC", "ADC #164", "STA [_fcc_fpr0]", \
	"LDA " FGXC_AT(12, fn), "CLC", "ADC #88", "LDY #2", "STA [_fcc_fpr0],Y", \
	"LDA fc_t", "LDY #4", "STA [_fcc_fpr0],Y", \
	__VA_ARGS__, "LDY #6", "STA [_fcc_fpr0],Y", \
	"BRL @" #fn "_done", \
	"@" #fn "_slow", \
	__VA_ARGS__, "XBA", "AND #$00FF", "TAX", \
	"PEA " #two, "TXA", "PHA", \
	"LDA " FGXC_AT(26, fn), "PHA", \
	"LDA " FGXC_AT(26, fn), "PHA", \
	"LDA " FGXC_AT(26, fn), "PHA", \
	"LDA " FGXC_AT(22, fn), "PHA", \
	"LDA " FGXC_AT(22, fn), "PHA", \
	"LDA " FGXC_AT(22, fn), "PHA", \
	"LDA " FGXC_AT(22, fn), "PHA", \
	"FGX2_FARCALL fgx_card_sprite2", \
	"TSC", "CLC", "ADC #18", "TCS", \
	"@" #fn "_done")

/* bytes 6-7: size 0 (12x14 in one tile) or 5 (2x2 tiles), and the mode */
#define FGXC_K(k) "LDA #" k

void blit_sprite(SDL_Surface *surface, int x, int y, unsigned int table, unsigned int index)
{
	fgx_card_shape(surface, x, y, table, index, FGX_COVER);
}

void blit_sprite_blend(SDL_Surface *surface, int x, int y, unsigned int table, unsigned int index)
{
	fgx_card_shape(surface, x, y, table, index, FGX_AVERAGE);
}

void blit_sprite2(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index)
{
	FGXC_S2(blit_sprite2, 0, FGXC_K("$0000"));
}

void blit_sprite2_clip(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index)
{
	FGXC_S2(blit_sprite2_clip, 0, FGXC_K("$0000"));
}

void blit_sprite2_blend(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index)
{
	FGXC_S2(blit_sprite2_blend, 0, FGXC_K("$0200"));
}

void blit_sprite2_darken(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index)
{
	FGXC_S2(blit_sprite2_darken, 0, FGXC_K("$0100"));
}

void blit_sprite2_filter(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index, Uint8 filter)
{
	FGXC_S2(blit_sprite2_filter, 0, "LDA " FGXC_AT(24, blit_sprite2_filter), "AND #$00F0", "ORA #$0003", "XBA", "ORA #0");
}

void blit_sprite2_filter_clip(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index, Uint8 filter)
{
	FGXC_S2(blit_sprite2_filter_clip, 0, "LDA " FGXC_AT(24, blit_sprite2_filter_clip), "AND #$00F0", "ORA #$0003", "XBA", "ORA #0");
}

void blit_sprite2x2(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index)
{
	FGXC_S2(blit_sprite2x2, 1, FGXC_K("$0005"));
}

void blit_sprite2x2_clip(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index)
{
	FGXC_S2(blit_sprite2x2_clip, 1, FGXC_K("$0005"));
}

void blit_sprite2x2_blend(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index)
{
	FGXC_S2(blit_sprite2x2_blend, 1, FGXC_K("$0205"));
}

void blit_sprite2x2_darken(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index)
{
	FGXC_S2(blit_sprite2x2_darken, 1, FGXC_K("$0105"));
}

void blit_sprite2x2_filter(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index, Uint8 filter)
{
	FGXC_S2(blit_sprite2x2_filter, 1, "LDA " FGXC_AT(24, blit_sprite2x2_filter), "AND #$00F0", "ORA #$0003", "XBA", "ORA #5");
}

void blit_sprite2x2_filter_clip(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index, Uint8 filter)
{
	FGXC_S2(blit_sprite2x2_filter_clip, 1, "LDA " FGXC_AT(24, blit_sprite2x2_filter_clip), "AND #$00F0", "ORA #$0003", "XBA", "ORA #5");
}

#endif
