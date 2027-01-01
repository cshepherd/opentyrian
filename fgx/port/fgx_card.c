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
 * The game's 320x200 screen is shown 1:1 in the middle of the 640x360
 * picture.  The playfield, surface x 24-287 and y 0-183, is the card's window
 * at the screen's top left.  The backgrounds are its three cell layers: a
 * level's tiles and whole maps are sent when it is loaded, and a tick sends
 * only where the window starts.  A sprite goes behind the layers drawn after
 * it: which are to come is taken from the last tick, and put right when one
 * comes unexpected.  Text, particles and stars are sprites.  The HUD is drawn
 * by sprite.c in VGAScreenSeg, and what changed of it is copied to the card's
 * bitmap at the end of the tick.  A screen filter is a palette.
 *
 * The smoothies: lava, water and ice are other colours for the background's
 * cells, made by the card's blitter, and lava's wave and the flipped screen
 * are its rows' effects (fx_apply); the headlight is shadows over everything.
 * Not here: the blur of all of them, a mean of this picture and the last.
 *
 * What it sends is counted a tick at a time (fgx_card_tick) for
 * /root/tyr_card.txt: register-file bytes (descriptors, palette), tile
 * bytes, descriptors, and tiles uploaded. */
#ifdef TYR_CARD

#include "opentyr.h"
#include "sprite.h"
#include "palette.h"
#include "video.h"
#include "backgrnd.h"
#include "config.h"
#include "file.h"
#include "fonthand.h"
#include "network.h"
#include "player.h"
#include "varz.h"
#include "fgx_card.h"
#include "fgx_page.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#undef memcpy                      /* short ones only here: libc's, a call less */

int screen_ctl(int op);            /* libfgx */
long fgx_lclock(void);
/* Lines since line `from' of the screen, for work shorter than a frame: the
 * counter alone, where fgx_lclock asks the kernel for the frame. */
int fgx_line(void);
static unsigned lines_since(int from)
{
	int d = fgx_line() - from;

	return d < 0 ? d + 262 : d;
}
extern unsigned long fgx_card_lines;   /* fgx_trace.c */

/* sprite.c's own, under the names it gives them for this build */
void fgx_sw_blit_sprite2(SDL_Surface *, int, int, Sprite2_array, unsigned);
void fgx_sw_blit_sprite2x2(SDL_Surface *, int, int, Sprite2_array, unsigned);

#define SCREEN_X 160             /* (640 - 320) / 2 */
#define SCREEN_Y 80              /* (360 - 200) / 2 */
#define FIELD_X 136              /* SCREEN_X, less the surface's 24 */
#define FIELD_Y SCREEN_Y         /* both are in the assembly as numbers */
#define MAXDESC 256
/* What a tick draws last has its entries kept free, or a crowded one has none
 * left for it: the headlight's shadows, 42 at most, and the score and what else
 * comes after the particles, as many as the last tick's were.  The explosions
 * and particles do without instead. */
#define LIGHT_ROOM 42
#define STAR_TILES 0x6F0         /* by brightness */
#define DOT_TILES  0x700         /* particles, by hue and brightness */
#define TILES STAR_TILES         /* the rest, given out as they are needed */
#define TILES2 4096              /* and 2048 on, first for the 12x14 patterns */
/* A kept tile number: bits 10:0, and bit 11 in bit 15, where the table's
 * tile word has its show bit; it goes in the size word's bit 4. */
#define KEEP(t) (((t) & 0x7FF) | (((t) & 0x800) << 4))
#define BLACK 0xE0               /* 0 is see-through on the card; this is black too */

/* The card's registers (a2fpga/boards/a2n20v2-GS/docs/GS_EXTENSIONS.md), as
 * src/userland/card/card.c does them, but from buffers off the data bank,
 * which has no room for that library's 4 KB one. */
#define CR_PALETTE 0x0200
#define CR_TARGET  0x0130
#define CR_SCROLLS 0x0140
#define CR_SPRITES 0x0149
#define CR_TABLE   0x3000
#define CR_PLACES  0x0150
#define CR_CELLS   0x0164
#define CR_FEATURES3 0x0012
#define CR_FEATURES4 0x0013       /* bit 0: the middle three times as large */
#define CR_PAGE_AT 0x017E         /* bit 3 is that */
#define CR_READS   0x0131         /* where the movable page is, read and written */
#define CR_WRITES  0x0132
#define CR_ROWS_AT 0x0168
#define CR_COLOURS 0x0600         /* the blitter's table */
#define CR_ROWS    0x8000
#define CT_PAGE    0
#define CT_TILES   1
#define CT_MAPS    4
#define CT_CELLS   5
#define CT_TILES2  6

extern char *fgxd_p0;
extern int fgxd_w0, fgxd_w1, fgxd_w2;

static int io_rd(int port)
{
	fgxd_w0 = port;
	fgxd_w1 = 0;
	__asm("LDX fgxd_w0", "SEP #$20", "LDAL $E0C0B0,X", "STA fgxd_w1", "REP #$20");
	return fgxd_w1;
}

static void io_wr(int port, int v)
{
	fgxd_w0 = port;
	fgxd_w1 = v;
	__asm("LDX fgxd_w0", "SEP #$20", "LDA fgxd_w1", "STAL $E0C0B0,X", "REP #$20");
}

/* The card has the wide port (feature bit 15, GS_EXTENSIONS.md): index bit 14
 * makes $C0BC data too until $C0B7 is written, so a 16-bit store there sends
 * two bytes.  On a TransWarp a store waits about 2 us for the IIgs's bus,
 * whatever it carries, and that is most of what sending costs. */
bool fgxc_wide;                    /* not static: the assembly names it */

/* n bytes from p to the register file from index, up to 64 at a time with
 * interrupts off (the console's driver uses the index too).  Eight at a time
 * from the data bank, then what is left: the table, a thousand bytes a tick,
 * is most of what goes, and has a loop of its own.  _fcc_fpr0: p; 1: the index, eights; 2: the rest. */
static void io_regs(int index, const Uint8 *p, unsigned n)
{
	if (n == 0)
		return;
	fgxd_p0 = (char *)p;
	fgxd_w0 = index;
	fgxd_w1 = n;
	__asm("LDA fgxd_p0", "STA _fcc_fpr0", "LDA fgxd_p0+2", "STA _fcc_fpr0+2",
	    "LDA fgxd_w0", "STA _fcc_fpr1",
	    "LDA fgxd_w1", "AND #7", "STA _fcc_fpr2",
	    "LDX _fcc_fpr0",
	    "LDA fgxd_w1", "LSR", "LSR", "LSR", "STA _fcc_fpr1+2", "BNE *+5", "BRL @fc_e",
	    "LDA fgxc_wide", "AND #$00FF", "STA _fcc_fpr2+2",
	    "PHB", "SEP #$20", "MX %10", "LDA _fcc_fpr0+2", "PHA", "PLB", "REP #$20", "MX %00",
	    "LDA _fcc_fpr2+2", "BNE *+5", "BRL @fc_o",
	    /* the wide port: 64 bytes at a time with D the card's page of I/O */
	    "@fx_o", "LDA _fcc_fpr1+2", "SEC", "SBC #8", "BCC @fw_o", "STA _fcc_fpr1+2",
	    "PHP", "SEI", "SEP #$20", "MX %10",
	    "LDA _fcc_fpr1", "STAL $E0C0B7", "LDA _fcc_fpr1+1", "ORA #$40", "STAL $E0C0BC",
	    "REP #$20", "MX %00",
	    "PHD", "LDA #$C000", "TCD", "LDY #4",
	    "@fx_r",
	    "LDA |$0000,X", "STA $BC", "LDA |$0002,X", "STA $BC", "LDA |$0004,X", "STA $BC", "LDA |$0006,X", "STA $BC",
	    "LDA |$0008,X", "STA $BC", "LDA |$000A,X", "STA $BC", "LDA |$000C,X", "STA $BC", "LDA |$000E,X", "STA $BC",
	    "TXA", "CLC", "ADC #16", "TAX", "DEY", "BNE @fx_r",
	    "PLD", "SEP #$20", "MX %10", "STAL $E0C0B7",
	    "PLP", "MX %00",
	    "LDA _fcc_fpr1", "CLC", "ADC #64", "STA _fcc_fpr1", "BRL @fx_o",
	    "@fw_o", "LDA _fcc_fpr1+2", "BNE *+5", "BRL @fc_b", "PHP", "SEI", "SEP #$20", "MX %10",
	    "LDA _fcc_fpr1", "STAL $E0C0B7", "LDA _fcc_fpr1+1", "ORA #$40", "STAL $E0C0BC",
	    "REP #$20", "MX %00",
	    "LDY #8",
	    "@fw_r",
	    "LDA |$0000,X", "STAL $E0C0BC", "LDA |$0002,X", "STAL $E0C0BC",
	    "LDA |$0004,X", "STAL $E0C0BC", "LDA |$0006,X", "STAL $E0C0BC",
	    "TXA", "CLC", "ADC #8", "TAX",
	    "DEC _fcc_fpr1+2", "BEQ @fw_p", "DEY", "BNE @fw_r",
	    "@fw_p", "SEP #$20", "MX %10", "STAL $E0C0B7",   /* and it is shut */
	    "PLP", "MX %00",
	    "LDA _fcc_fpr1", "CLC", "ADC #64", "STA _fcc_fpr1",
	    "BRL @fw_o",
	    "@fc_o", "PHP", "SEI", "SEP #$20", "MX %10",
	    "LDA _fcc_fpr1", "STAL $E0C0B7", "LDA _fcc_fpr1+1", "STAL $E0C0BC",
	    "LDY #8",
	    "@fc_r",
	    "LDA |$0000,X", "STAL $E0C0BD", "LDA |$0001,X", "STAL $E0C0BD",
	    "LDA |$0002,X", "STAL $E0C0BD", "LDA |$0003,X", "STAL $E0C0BD",
	    "LDA |$0004,X", "STAL $E0C0BD", "LDA |$0005,X", "STAL $E0C0BD",
	    "LDA |$0006,X", "STAL $E0C0BD", "LDA |$0007,X", "STAL $E0C0BD",
	    "INX", "INX", "INX", "INX", "INX", "INX", "INX", "INX",
	    "DEC _fcc_fpr1+2", "BEQ @fc_p", "DEY", "BNE @fc_r",
	    "@fc_p", "PLP", "MX %00",
	    "LDA _fcc_fpr1", "CLC", "ADC #64", "STA _fcc_fpr1",
	    "LDA _fcc_fpr1+2", "AND #$00FF", "BNE @fc_o",
	    "@fc_b", "PLB",
	    "@fc_e", "LDY _fcc_fpr2", "BEQ @fc_x",
	    /* the index of the rest: from the start, less what is left */
	    "LDA fgxd_w0", "CLC", "ADC fgxd_w1", "SEC", "SBC _fcc_fpr2", "STA _fcc_fpr1",
	    "STX _fcc_fpr0", "LDY #0",
	    "PHP", "SEI", "SEP #$20", "MX %10",
	    "LDA _fcc_fpr1", "STAL $E0C0B7", "LDA _fcc_fpr1+1", "STAL $E0C0BC",
	    "@fc_t", "LDA [_fcc_fpr0],Y", "STAL $E0C0BD", "INY", "CPY _fcc_fpr2", "BCC @fc_t",
	    "PLP", "MX %00",
	    "@fc_x");
}

static Uint8 one[2];

static void io_reg(int index, int v)
{
	one[0] = v;
	io_regs(index, one, 1);
}

static int io_get(int index)
{
	fgxd_w0 = index;
	fgxd_w1 = 0;
	__asm("PHP", "SEI", "SEP #$20",
	    "LDA fgxd_w0", "STAL $E0C0B7", "LDA fgxd_w0+1", "STAL $E0C0BC",
	    "LDAL $E0C0BD", "STA fgxd_w1", "PLP", "MX %00");
	return fgxd_w1;
}

/* n bytes from p to the stream's target at `at'. */
static void io_stream(long at, const Uint8 *p, unsigned n)
{
	io_wr(3, (int)at & 0xFF);
	io_wr(4, (int)(at >> 8) & 0xFF);
	io_wr(6, (int)(at >> 16) & 0x0F);
	fgxd_p0 = (char *)p;
	fgxd_w1 = n;
	__asm("LDA fgxd_p0", "STA _fcc_fpr0", "LDA fgxd_p0+2", "STA _fcc_fpr0+2",
	    "SEP #$20", "LDY #0",
	    "@fc_s", "LDA [_fcc_fpr0],Y", "STAL $E0C0B2", "INY",
	    "CPY fgxd_w1", "BCC @fc_s", "REP #$20");
}

/* n of the table's entries from p to the card's, and zeros after them for
 * `hide' more.  The stack pointer walks up the table and the direct page is the
 * card's I/O, so two bytes are PLA / STA $BC, 9 clocks, for the 12 of io_regs.
 * With interrupts off, 64 bytes at a time as there: what one pushed here
 * would land on entries fgx_card_again() may want.  The wide port only. */
static void io_table(const Uint8 *p, unsigned n, unsigned hide)
{
	fgxd_p0 = (char *)p - 1;
	fgxd_w0 = CR_TABLE;
	fgxd_w1 = n;
	fgxd_w2 = hide;
	/* _fcc_fpr0: this turn's entries.  Two to a loop, and an odd one enters
	 * it half way; the carry says which, and nothing up to there changes it. */
	__asm("@tb_o", "LDA fgxd_w1", "BNE *+5", "BRL @tb_z",
	    "CMP #8", "BCC *+5", "LDA #8", "STA _fcc_fpr0",
	    "LDA fgxd_w1", "SEC", "SBC _fcc_fpr0", "STA fgxd_w1",
	    "PHP", "SEI", "SEP #$20", "MX %10",
	    "LDA fgxd_w0", "STAL $E0C0B7", "LDA fgxd_w0+1", "ORA #$40", "STAL $E0C0BC",
	    "REP #$20", "MX %00",
	    "LDA fgxd_w0", "CLC", "ADC #64", "STA fgxd_w0",
	    "LDA _fcc_fpr0", "INC", "LSR", "TAY",
	    "PHD", "TSX", "LDA fgxd_p0", "TCS ; fccstk away", "LDA #$C000", "TCD",
	    "BCC @tb_h",
	    "@tb_l", "PLA", "STA $BC", "PLA", "STA $BC", "PLA", "STA $BC", "PLA", "STA $BC",
	    "@tb_h", "PLA", "STA $BC", "PLA", "STA $BC", "PLA", "STA $BC", "PLA", "STA $BC",
	    "DEY", "BNE @tb_l",
	    "TSC", "TXS ; fccstk back", "PLD", "STA fgxd_p0",
	    "SEP #$20", "MX %10", "STAL $E0C0B7",    /* the wide port is shut */
	    "PLP", "MX %00", "BRL @tb_o",
	    /* the index goes on from where the last turn, a short one, ended */
	    "@tb_z", "LDA fgxd_w2", "BNE *+5", "BRL @tb_x",
	    "LDA fgxc_n", "ASL", "ASL", "ASL", "CLC", "ADC #$3000", "STA fgxd_w0",
	    "@tb_n", "LDA fgxd_w2", "CMP #8", "BCC *+5", "LDA #8", "TAY",
	    "STA _fcc_fpr0", "LDA fgxd_w2", "SEC", "SBC _fcc_fpr0", "STA fgxd_w2",
	    "PHP", "SEI", "SEP #$20", "MX %10",
	    "LDA fgxd_w0", "STAL $E0C0B7", "LDA fgxd_w0+1", "ORA #$40", "STAL $E0C0BC",
	    "REP #$20", "MX %00",
	    "PHD", "LDA #$C000", "TCD",
	    "@tb_y", "STZ $BC", "STZ $BC", "STZ $BC", "STZ $BC", "DEY", "BNE @tb_y",
	    "PLD", "SEP #$20", "MX %10", "STAL $E0C0B7",
	    "PLP", "MX %00",
	    "LDA fgxd_w0", "CLC", "ADC #64", "STA fgxd_w0",
	    "LDA fgxd_w2", "BEQ @tb_x", "BRL @tb_n",
	    "@tb_x");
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
bool fgxc_level;                   /* on, and what goes to game_screen is a level's */
const Uint8 *fgxc_data;            /* the sheet drawn from last */
Uint16 *fgxc_tiles;                /* its tile numbers, by index * 2 + 2x2 */
unsigned fgxc_slots;
unsigned fgxc_n;                   /* entries this tick */
unsigned fgxc_max = MAXDESC;       /* and as many as there may be by now */
char *fgxc_p;                      /* the last entry written (they go down) */
int fc_x, fc_y, fc_t, fc_m;
/* More pointers for assembly.  All of a routine's are loaded in one __asm:
 * the C between two uses _fcc_fpr0 for itself. */
char *fc_pa, *fc_pb;
#define on fgx_card_on
#define ndesc fgxc_n
#define tblp fgxc_p
#define last_data fgxc_data
#define cur_tiles fgxc_tiles
#define cur_slots fgxc_slots
static Uint8 *card_buf;           /* 4 KB, and the table: off the data bank */
/* The table as it is sent: entry k (k = 0 in front) at tbl + 8 * (MAXDESC -
 * n + k), so the tick's n draws, the last at the front, go one after another
 * from the end backwards.  In bank 0 (fgx_card.h). */
static Uint8 *tbl;
char *fgx_card_room;
static int *star;                  /* fgx_card_stars */
static unsigned shown;
static unsigned next_tile = 1;    /* 0 is the card's empty tile */
static unsigned next_tile2 = 2049; /* 2048 is empty too */
static bool pal_dirty;

/* The patterns already on the card: per sheet (by its data), a tile number
 * for each index, plain and 2x2. */
#define NSHEET 16
static struct sheet
{
	const Uint8 *data;
	Uint16 *tile;
	unsigned count;
	unsigned block, left, next;      /* in card.dat: what is not on the card yet, */
} *sheet;                          /* so many patterns, and the next one's index */
static int last_entry;             /* fgxc_data's entry */
Uint16 fgxc_sheet_lo[NSHEET + 1];  /* the low words of sheet[].data, and what is looked for */
#define NKEY 512                   /* glyph tiles, by what was drawn */
#define NMEMO 64
#define NRECT 8
#define NTEXT 4
#define TEXT_LEN 24
#define TEXT_DESC 48
struct text { int x, y; unsigned how, n; char s[TEXT_LEN]; Uint8 desc[TEXT_DESC * 8]; };
/* What need not be in the data bank, which is full. */
static struct state
{
	const Uint8 *pending[NSHEET];     /* loaded but not yet looked at */
	Uint16 *shapes[SPRITE_TABLES_MAX];
	Uint16 key1[NKEY], key2[NKEY], key_tile[NKEY];
	struct memo { Uint16 k1, k2, tile, size; } memo[NMEMO];   /* shape()'s last finds */
	unsigned off[3];                 /* each layer's map row, as an offset */
	int row[3];                      /*   and as a number */
	Uint8 places[13];                /* $0158-$0164 */
	Uint8 layers, layers_sent;
	Uint8 seen, expect;              /* layers drawn this tick, last tick */
	bool playing, hud_all, fresh, pal_new, in_gauge, any_pending;
	bool page_full;                  /* the page is a whole picture */
	bool cells_there;                /* the level's cells came from card.dat */
	bool fx_can;                     /* the card has what fx_apply() needs */
	struct fx { Uint8 kind, hue, layers, flip; } fx, fx_want;   /* on the card, and this tick's */
	Uint16 dark, dark_edge;          /* the headlight's tiles */
	Uint16 pal[256];                 /* 0RGB */
	Uint8 value[16];
	struct text text[NTEXT], *rec;   /* the last strings drawn; the one being */
	unsigned rec_n, text_next;
	int hue, brightness;             /* the screen filter; -99 none */
	unsigned nrect;
	struct { int x, y, w, h; } rect[NRECT];
	unsigned dropped, order, column, full, forgot;   /* the error log */
	Uint8 *sent;                     /* 320x200: the HUD on the card */
	struct { unsigned long n; char s[12]; } cash[2];
} *st;
#define pend st->pending
#define shape_tile st->shapes
int fgxc_show;                     /* the tile word's show and depth bits */
#define SHOW     0x8000
#define BEHIND_B 0x1800
#define BEHIND_A 0x1000
#define BEHIND_C 0x0800

/* Per tick, for the log. */
unsigned long fgx_card_regbytes, fgx_card_tilebytes;
unsigned fgx_card_ndesc, fgx_card_uploads;

static void forget_text(void)
{
	unsigned i;
	struct text *t = st->text;

	for (i = 0; i < NTEXT; i++, t++)
		t->n = 0;
	st->rec = NULL;
}

/* ---- card.dat ----
 *
 * The backgrounds' cells and the sheets' patterns as the card has them
 * (fgx/gfx/mkcard.py has the format).  If the file is on the SD card in the card's
 * own slot, they go from there to where they belong without the IIgs (FIOCARD,
 * mmc(4)), a megabyte in half a second.  If not, or without the file, the game's
 * own files are read and decoded. */
static int gfx = -1;                 /* its descriptor, open all along */
static Uint16 *gfx_head;             /* and its first block */

static void gfx_open(void)
{
	File file = dataFileOpen("card.dat", "rb");

	if (file.error)
		return;
	gfx = fileno(file.f);
	gfx_head = malloc(1024);
	if (gfx_head == NULL || read(gfx, gfx_head, 1024) != 1024 || memcmp(gfx_head, "TyG1", 4) != 0)
		gfx = -1;
}

/* n blocks of it to the stream's target at `at'.  False: it does not go. */
static bool direct(long at, unsigned block, unsigned n)
{
	struct fiocard fc;

	fc.fc_off = (long)block << 10;
	fc.fc_len = (long)n << 10;
	io_wr(3, (int)at & 0xFF);
	io_wr(4, (int)(at >> 8) & 0xFF);
	io_wr(6, (int)(at >> 16) & 0x0F);
	if (ioctl(gfx, FIOCARD, (char *)&fc) >= 0)
		return true;
	gfx = -1;                            /* another disk; or an error: no more of it */
	return false;
}

/* Where the sheet's patterns are, if they are: by three of its offsets. */
static void sheet_file(struct sheet *sh)
{
	const Uint16 *const d = (const Uint16 *)sh->data, *e;
	const unsigned n = sh->count - 1;
	unsigned i;

	sh->left = 0;
	sh->next = 1;
	if (gfx < 0)
		return;
	e = gfx_head + 4 + gfx_head[2] * 3;
	for (i = gfx_head[3]; i != 0; i--, e += 5)
		if (e[4] == d[n - 1] && e[3] == d[n / 2] && e[2] == d[n / 4])
		{
			sh->block = e[0];
			sh->left = e[1];
			return;
		}
}

static void forget_all(void)
{
	unsigned i;

	for (i = 0; i < NSHEET; i++)
		if (sheet[i].tile)
		{
			memset(sheet[i].tile, 0, sheet[i].count * 2 * sizeof(Uint16));
			sheet_file(&sheet[i]);
		}
	for (i = 0; i < SPRITE_TABLES_MAX; i++)
		if (shape_tile[i])
			memset(shape_tile[i], 0, SPRITES_PER_TABLE_MAX * sizeof(Uint16));
	memset(st->key1, 0, sizeof(st->key1));
	memset(st->memo, 0, sizeof(st->memo));
	forget_text();
	st->dark = st->dark_edge = 0;
	next_tile = 1;
	next_tile2 = 2049;
	st->forgot++;
}

/* n consecutive tiles, or 0 when the card is full (then everything is
 * forgotten and loaded again as it is drawn). */
static unsigned alloc_tiles(unsigned n)
{
	unsigned t;

	if (n == 1 && next_tile2 < TILES2)
		return next_tile2++;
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
unsigned fgx_card_pftiles;         /* tiles uploaded ahead of need this tick */

static void upload(unsigned tile, unsigned n)
{
	int t0 = fgx_line();

	io_reg(CR_TARGET, tile & 0x800 ? CT_TILES2 : CT_TILES);
	io_stream((long)(tile & 0x7FF) << 8, card_buf, n << 8);
	if (in_prefetch)
	{
		fgx_card_pftiles += n;
		return;
	}
	fgx_card_tilebytes += (unsigned long)n << 8;
	fgx_card_regbytes += 3;
	fgx_card_uploads += n;
	fgx_card_lines += lines_since(t0);
}

/* A sheet's data is read after its hook: pend[] holds it till then. */
static int hint_e = -1;             /* after a miss: what to fetch first */
static unsigned hint_i, hint_n;
static unsigned pf_sheet, pf_index = 1;   /* the next pattern to prefetch */

bool fgx_ed_valid;

void fgx_card_sheet_loaded(const Uint8 *data)
{
	unsigned i;

	fgx_ed_valid = false;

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
			fgxc_sheet_lo[i] = 0;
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
	st->any_pending = true;
	pf_sheet = 0;
	pf_index = 1;
}

void fgx_card_sheet_freed(const Uint8 *data)
{
	unsigned i;

	fgx_page_forget();
	fgx_card_sheet_loaded(data);
	for (i = 0; i < NSHEET; i++)
		if (pend[i] == data)
			pend[i] = NULL;
}

void fgx_card_shapes_loaded(unsigned table)
{
	if (st == NULL)
		return;
	fgx_page_forget();
	memset(st->key1, 0, sizeof(st->key1));
	memset(st->memo, 0, sizeof(st->memo));
	forget_text();
	if (table < SPRITE_TABLES_MAX && shape_tile[table])
		memset(shape_tile[table], 0, SPRITES_PER_TABLE_MAX * sizeof(Uint16));
}

/* The sheet's entry, made the first time it is drawn from; -1 if none. */
static int sheet_entry(const Uint8 *data)
{
	unsigned i, free_i = NSHEET;

	if (data == last_data)
		return last_entry;
	fgxd_w0 = (int)(unsigned long)data;
	/* From the first, where they are, and the last is always it. */
	__asm("LDX #$FFFE", "LDA fgxd_w0", "STA fgxc_sheet_lo+32",
	    "@she_l", "INX", "INX", "CMP fgxc_sheet_lo,X", "BNE @she_l",
	    "STX fgxd_w0");
	if (fgxd_w0 < 2 * NSHEET)
	{
		i = (unsigned)fgxd_w0 >> 1;
		if (sheet[i].data == data)
		{
			last_data = data;
			last_entry = i;
			return i;
		}
	}
	for (i = 0; i < NSHEET; i++)
	{
		if (sheet[i].data == data)
		{
			last_data = data;
			last_entry = i;
			return i;
		}
		if (sheet[i].data == NULL && free_i == NSHEET)
			free_i = i;
	}
	if (free_i == NSHEET || data == NULL)
		return -1;
	sheet[free_i].count = ((const Uint16 *)data)[0] / 2 + 1;   /* the offsets come first */
	sheet[free_i].tile = calloc(sheet[free_i].count * 2, sizeof(Uint16));
	if (sheet[free_i].tile == NULL)
		return -1;
	sheet[free_i].data = data;
	sheet_file(&sheet[free_i]);
	fgxc_sheet_lo[free_i] = (Uint16)(unsigned long)data;
	last_data = data;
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

	fgxd_p0 = (char *)card_buf;
	fgxd_w0 = (unsigned)(unsigned long)p;
	fgxd_w1 = (unsigned)((unsigned long)p >> 16);
	__asm("LDA fgxd_p0", "STA _fcc_fpr1", "LDA fgxd_p0+2", "STA _fcc_fpr1+2",
	    "LDX fgxd_w0", "LDY #0", "PHB",
	    "SEP #$20", "MX %10", "LDA fgxd_w1", "PHA", "PLB", "REP #$20", "MX %00",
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
 * tile | show, size | mode << 8. */

/* tile: as KEEP has it */
static void add(int x, int y, unsigned tile, unsigned w, unsigned h, unsigned mode)
{
	if (ndesc >= fgxc_max)
	{
		st->full++;
		return;
	}
	ndesc++;
	fc_x = x;
	fc_y = y;
	fc_t = (tile & 0x7FF) | fgxc_show;
	fc_m = ((w - 1) | ((h - 1) << 2)) | (tile & 0x8000 ? 0x10 : 0) | (mode << 8);
	FGX_CARD_PUT();
}


/* Is it a level's, for the card to draw?  Between levels the game's other
 * surfaces are only memory. */
#define ON_CARD(surface) (on && (surface) != VGAScreenSeg && ((surface) == game_screen ? fgxc_level : st->playing))

Uint16 *fgx_card_sheet(Sprite2_array s, unsigned *slots)
{
	const int e = s.data == NULL ? -1 : sheet_entry(s.data);

	if (e < 0)
		return NULL;
	cur_tiles = sheet[e].tile;     /* what goes with last_data */
	cur_slots = sheet[e].count * 2;
	*slots = cur_slots;
	return cur_tiles;
}

void fgx_card_sprite2(SDL_Surface *surface, int x, int y, const Uint8 *data, unsigned index, unsigned mode, bool twobytwo)
{
	Sprite2_array s;
	unsigned slot, t;

	if (!on || index == 0)
		return;
	if (!ON_CARD(surface))
	{
		s.data = (Uint8 *)data;
		s.size = 0;
		if (fgxp_listing && surface == VGAScreenSeg &&
		    fgx_page_list(FGXP_SPRITE2, x, y, twobytwo ? 24 : 12, twobytwo ? 28 : 14, data, index, twobytwo))
			return;
		fgx_card_dirty(surface, x, y, twobytwo ? 24 : 12, twobytwo ? 28 : 14);
		if (twobytwo)
			fgx_sw_blit_sprite2x2(surface, x, y, s, index);
		else
			fgx_sw_blit_sprite2(surface, x, y, s, index);
		return;
	}
	if (data != last_data)
	{
		int e = sheet_entry(data);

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
			s.data = (Uint8 *)data;
			s.size = 0;
			memset(card_buf, 0, 1024);
			decode2(s, index, 32, 0, 0);
			decode2(s, index + 1, 32, 12, 0);
			decode2(s, index + 19, 32, 0, 14);
			decode2(s, index + 20, 32, 12, 14);
			to_tiles(2, 2);
			upload(t, 4);
		}
		else
		{
			memset(card_buf, 0, 256);
			decode1(data, index);
			upload(t, 1);
			if (sheet[last_entry].left == 0)
			{
				hint_e = last_entry;        /* animations go on: their next */
				hint_i = index + 1;
				hint_n = 16;
			}
		}
		t = KEEP(t);
		cur_tiles[slot] = t;
	}
	add(x, y, t, twobytwo ? 2 : 1, twobytwo ? 2 : 1, mode);
}

/* Between ticks: the patterns of the sheets loaded, uploaded before they are
 * drawn: all of them at the end of a level's first tick, and later for as
 * long as the tick's time allows.  The time from the end of
 * the last prefetch (about where the last tick began) is the tick's so far;
 * an upload is started only if one more (~2.7 ms) still ends within
 * PF_BUDGET.  FGX's SDL_Delay waits on a virtual clock, so the game's own
 * wait is not where this can go: it runs at the end of fgx_card_frame(), and
 * its lines are logged apart (fgx_card_pflines) to be taken off the tick. */
/* The next patterns of a sheet that is in card.dat, `most' of them, straight to
 * the card.  A block is four tiles, so they are given out by fours. */
#define PF_DIRECT  16
#define PF_RESERVE 512             /* tiles kept for what is drawn first */
#define LEVEL_ROOM 1400            /* and what most levels bring */
static void direct_patterns(struct sheet *sh, unsigned most)
{
	const Uint16 *const at = (const Uint16 *)sh->data;
	unsigned n = sh->left < most ? sh->left : most, tiles = (n + 3) & ~3U, room, t;

	if (next_tile2 + 4 <= TILES2)
	{
		room = (TILES2 - next_tile2) & ~3U;
		t = next_tile2;
	}
	else
	{
		room = (TILES - PF_RESERVE - next_tile) & ~3U;
		t = next_tile;
	}
	if (tiles > room)
		n = tiles = room;
	if (tiles == 0)
	{
		sh->left = 0;
		return;
	}
	if (t & 0x800)
		next_tile2 += tiles;
	else
		next_tile += tiles;
	io_reg(CR_TARGET, t & 0x800 ? CT_TILES2 : CT_TILES);
	if (!direct((long)(t & 0x7FF) << 8, sh->block, tiles >> 2))
	{
		sh->left = 0;                    /* they are decoded, then */
		return;
	}
	fgx_card_pftiles += n;
	sh->block += tiles >> 2;
	sh->left -= n;
	/* which is which: those that are not empty, in order; and to the end if
	 * these were the last */
	for (; sh->next < sh->count && (n != 0 || sh->left == 0); sh->next++)
		if (sh->data[at[sh->next - 1]] == 0x0F)
			sh->tile[sh->next * 2] = KEEP(2048);
		else if (n != 0)
		{
			sh->tile[sh->next * 2] = KEEP(t);
			t++;
			n--;
		}
}

#define PF_BUDGET  420             /* lines: 26.8 ms of the 28.57 ms tick */
#define PF_ONE     50              /* lines one upload may take */
static long tick_t0;
unsigned fgx_card_pflines;

static void prefetch(void)
{
	long now, start;
	unsigned i;

	/* Mostly there is nothing left to do.  With no time kept the next tick
	 * that has something only starts the clock. */
	if (!st->fresh && !st->any_pending &&
	    ((hint_n == 0 && pf_sheet >= NSHEET) || next_tile + PF_RESERVE >= TILES))
	{
		tick_t0 = 0;
		return;
	}
	now = start = fgx_lclock();
	st->any_pending = false;
	for (i = 0; i < NSHEET; i++)
		if (pend[i] != NULL)
		{
			const Uint8 *const data = pend[i];

			pend[i] = NULL;
			sheet_entry(data);
		}
	last_data = NULL;          /* sheet_entry moved it; the fast path rereads */
	in_prefetch = true;
	while ((st->fresh || (tick_t0 != 0 && now - tick_t0 < PF_BUDGET - PF_ONE)) && next_tile + PF_RESERVE < TILES)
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
				sh->tile[hint_i * 2] = KEEP(t);
				now = fgx_lclock();
			}
			hint_i++;
			continue;
		}
		hint_n = 0;
		if (pf_sheet >= NSHEET)
			break;
		sh = &sheet[pf_sheet];
		if (sh->data != NULL && sh->left != 0)
		{
			direct_patterns(sh, st->fresh ? 0x7FFF : PF_DIRECT);
			now = fgx_lclock();
			continue;
		}
		if (sh->data == NULL || pf_index >= sh->count || sh->next >= sh->count)
		{
			pf_sheet++;
			pf_index = 1;
			continue;
		}
		if (sh->data[((const Uint16 *)sh->data)[pf_index - 1]] == 0x0F)
			sh->tile[pf_index * 2] = KEEP(2048);      /* nothing in it */
		if (sh->tile[pf_index * 2] == 0)
		{
			t = alloc_tiles(1);
			if (t == 0)
				break;
			memset(card_buf, 0, 256);
			decode1(sh->data, pf_index);
			upload(t, 1);
			sh->tile[pf_index * 2] = KEEP(t);
			now = fgx_lclock();
		}
		pf_index++;
	}
	in_prefetch = false;
	st->fresh = false;
	fgx_card_pflines += now - start;
	tick_t0 = now;
}

/* What a shape's pixels become: as they are, hv (hue and value + v, the
 * value kept to 4 bits or, clamped, to 0-15), darkening, or black. */
#define OP_PLAIN  0
#define OP_HV     1
#define OP_CLAMP  2
#define OP_DARK   3
#define OP_BLACK  4
#define OP_SHADED 5                /* hv with a black edge all round */
#define OP_RECT   6
#define OP_BAR    7

static Uint8 op_pixel(unsigned op, unsigned hue, int value, unsigned c)
{
	unsigned v;

	switch (op)
	{
	case OP_HV:
		c = (hue << 4) | (((c & 0x0F) + value) & 0xFF);
		break;
	case OP_CLAMP:
		v = ((c & 0x0F) + value) & 0xFF;
		if (v > 0x0F)
			v = v >= 0x1F ? 0 : 0x0F;
		c = (hue << 4) | v;
		break;
	case OP_DARK:
		return 1;
	case OP_BLACK:
		return BLACK;
	}
	return c == 0 ? BLACK : (Uint8)c;
}

/* The shape into card_buf, rows `pitch' long, at (ox, oy). */
static void decode_shape(const Sprite *sp, unsigned pitch, unsigned ox, unsigned oy, unsigned op, unsigned hue, int value)
{
	const Uint8 *data = sp->data, *end = sp->data + sp->size;
	unsigned px = 0, py = 0;

	for (; data < end; ++data)
	{
		switch (*data)
		{
		case 255: data++; px += *data; break;
		case 254: px = sp->width; break;
		case 253: px++; break;
		default:
			if (px < 64 && py < 64)
				card_buf[(py + oy) * pitch + px + ox] = op_pixel(op, hue, value, *data);
			px++;
			break;
		}
		if (px >= sp->width)
		{
			px = 0;
			py++;
		}
	}
}

/* A shape (sprite_table) up to 64x64, its pixels changed by `op', shown in
 * `mode'.  Plain ones are kept by table and index; the others by what they
 * were made of too. */
static void shape_find(int x, int y, unsigned table, unsigned index, unsigned op, unsigned hue, int value, unsigned mode)
{
	const Sprite *sp;
	unsigned w, h, t = 0, k = 0, edge = op == OP_SHADED;
	const unsigned k1 = 0x8000 | (op << 12) | (table << 8) | index, k2 = (hue << 8) | (value & 0xFF);
	Uint16 *kept = NULL;           /* the table's plain ones */
	struct memo *m;

	if (table >= SPRITE_TABLES_MAX || index >= sprite_table[table].count || !sprite_exists(table, index))
		return;
	sp = sprite(table, index);
	w = (sp->width + 2 * edge + 15) / 16;
	h = (sp->height + 2 * edge + 15) / 16;
	if (w == 0 || h == 0)
		return;
	if (w > 4 || h > 4)
	{
		st->dropped++;
		return;
	}
	if (op == OP_PLAIN)
	{
		if (shape_tile[table] == NULL &&
		    (shape_tile[table] = calloc(SPRITES_PER_TABLE_MAX, sizeof(Uint16))) == NULL)
			return;
		kept = shape_tile[table];
		t = kept[index];
	}
	else
	{
		k = (index * 5 + op * 64 + hue * 8 + value) & (NKEY - 1);
		while (st->key1[k] != 0)
		{
			if (st->key1[k] == k1 && st->key2[k] == k2)
			{
				t = st->key_tile[k];
				break;
			}
			k = (k + 1) & (NKEY - 1);
		}
	}
	if (t == 0)
	{
		unsigned pitch = w * 16;

		t = alloc_tiles(w * h);
		if (t == 0)
			return;
		memset(card_buf, 0, w * h * 256);
		if (edge)
		{
			decode_shape(sp, pitch, 0, 1, OP_BLACK, 0, 0);
			decode_shape(sp, pitch, 2, 1, OP_BLACK, 0, 0);
			decode_shape(sp, pitch, 1, 0, OP_BLACK, 0, 0);
			decode_shape(sp, pitch, 1, 2, OP_BLACK, 0, 0);
			decode_shape(sp, pitch, 1, 1, OP_HV, hue, value);
		}
		else
			decode_shape(sp, pitch, 0, 0, op, hue, value);
		if (w * h > 1)
			to_tiles(w, h);
		upload(t, w * h);
		t = KEEP(t);
		if (op == OP_PLAIN)
			kept[index] = t;
		else
		{
			st->key1[k] = k1;
			st->key2[k] = k2;
			st->key_tile[k] = t;
		}
	}
	m = &st->memo[(index + value + (hue << 2)) & (NMEMO - 1)];
	m->k1 = k1;
	m->k2 = k2;
	m->tile = t & 0x7FF;
	m->size = (w - 1) | ((h - 1) << 2) | (t & 0x8000 ? 0x10 : 0);
	add(x - edge, y - edge, t, w, h, mode);
}

/* The same shapes are drawn tick after tick, a line of text a letter at a
 * time, and shape_find() takes 1,000 clocks: so what it found is kept by what
 * was asked, the arguments (x 6, y 8, table 10, index 12, op 14, hue 16, value
 * 18, mode 20 past the frame) but for the place and the mode, and looked for
 * here first.  fc_x, fc_y: k1, k2, then the place. */
#define SA(n) #n "+_fgx_card_shape_FRAMESIZE,S"
static void shape(int x, int y, unsigned table, unsigned index, unsigned op, unsigned hue, int value, unsigned mode)
{
	fgxd_p0 = (char *)st->memo;
	__asm("LDA fgxd_p0", "STA _fcc_fpr0", "LDA fgxd_p0+2", "STA _fcc_fpr0+2",
	    "STZ fgxd_w0",
	    "LDA " SA(14), "ASL", "ASL", "ASL", "ASL", "ORA " SA(10), "XBA", "ORA " SA(12), "ORA #$8000", "STA fc_x",
	    "LDA " SA(18), "AND #$00FF", "STA fc_y",
	    "LDA " SA(16), "AND #$00FF", "XBA", "ORA fc_y", "STA fc_y",
	    "LDA " SA(16), "ASL", "ASL", "CLC", "ADC " SA(12), "CLC", "ADC " SA(18), "AND #63", "ASL", "ASL", "ASL", "TAY",
	    "LDA [_fcc_fpr0],Y", "CMP fc_x", "BNE @sk_no",
	    "INY", "INY", "LDA [_fcc_fpr0],Y", "CMP fc_y", "BNE @sk_no",
	    "LDA fgxc_n", "CMP fgxc_max", "BCS @sk_no",
	    "INC fgxc_n", "INC fgxd_w0",
	    "INY", "INY", "LDA [_fcc_fpr0],Y", "ORA fgxc_show", "STA fc_t",
	    "INY", "INY", "LDA " SA(20), "AND #$00FF", "XBA", "ORA [_fcc_fpr0],Y", "STA fc_m",
	    "LDY #0", "LDA " SA(14), "CMP #5", "BNE *+3", "DEY", "STY fc_x",   /* OP_SHADED: its edge */
	    "LDA " SA(8), "CLC", "ADC #80", "CLC", "ADC fc_x", "TAY",
	    "LDA " SA(6), "CLC", "ADC #136", "CLC", "ADC fc_x", "TAX",
	    "TSC", "STA _fcc_fpr0", "LDA fgxc_p", "DEC", "TCS ; fccstk away",
	    "LDA fc_m", "PHA", "LDA fc_t", "PHA", "PHY", "PHX",
	    "TSC", "INC", "STA fgxc_p", "LDA _fcc_fpr0", "TCS ; fccstk back",
	    "@sk_no");
	if (fgxd_w0 == 0)
		shape_find(x, y, table, index, op, hue, value, mode);
}

/* Does this draw go to the card?  Not the HUD's and the menus'. */

void fgx_card_shape(SDL_Surface *surface, int x, int y, unsigned table, unsigned index, unsigned mode)
{
	if (ON_CARD(surface))
		shape(x, y, table, index, OP_PLAIN, 0, 0, mode);
}

void fgx_card_full(unsigned n)
{
	st->full += n;
}

const char *fgx_card_cash(unsigned i, unsigned long cash)
{
	if (st->cash[i].s[0] == '\0' || st->cash[i].n != cash) {
		st->cash[i].n = cash;
		snprintf(st->cash[i].s, sizeof(st->cash[i].s), "%lu", cash);
	}
	return st->cash[i].s;
}

/* Strings are drawn tick after tick, the same and in the same place.  True:
 * this one was, and its entries are in the table again.  False: draw it, then
 * call fgx_card_record(). */
bool fgx_card_replay(SDL_Surface *surface, int x, int y, const char *s, unsigned how)
{
	unsigned i, n;
	struct text *t;

	if (!ON_CARD(surface))
		return false;
	st->rec = NULL;
	if (fgxc_show != SHOW)
		return false;
	for (i = 0, t = st->text; i < NTEXT; i++, t++)
		if (t->n != 0 && t->x == x && t->y == y && t->how == how && strcmp(t->s, s) == 0)
		{
			n = t->n;
			if (ndesc + n > fgxc_max)
				return false;
			ndesc += n;
			tblp -= n * 8;
			memcpy(tblp, t->desc, n * 8);
			return true;
		}
	if (strlen(s) >= TEXT_LEN)
		return false;
	/* over the same place's last string, or the oldest */
	for (i = 0, t = st->text; i < NTEXT; i++, t++)
		if (t->x == x && t->y == y)
			break;
	if (i == NTEXT)
	{
		t = st->text + st->text_next;
		st->text_next = (st->text_next + 1) % NTEXT;
	}
	t->n = 0;
	t->x = x;
	t->y = y;
	t->how = how;
	strcpy(t->s, s);
	st->rec = t;
	st->rec_n = ndesc;
	return false;
}

void fgx_card_record(void)
{
	unsigned n;
	struct text *t = st == NULL ? NULL : st->rec;

	if (t == NULL)
		return;
	n = ndesc - st->rec_n;
	if (n <= TEXT_DESC)
	{
		memcpy(t->desc, tblp, n * 8);
		t->n = n;
	}
	st->rec = NULL;
}

/* JE_outText five times over, black at each side and then in colour: one
 * sprite a letter here.  False: not the card's, draw it. */
bool fgx_card_text(SDL_Surface *surface, int x, int y, const char *s, unsigned hue, int value)
{
	int bright = 0;

	if (!ON_CARD(surface) || value < 0)
		return false;
	if (fgx_card_replay(surface, x, y, s, (hue << 8) | value | 0x80))
		return true;
	for (; *s != '\0'; ++s)
	{
		int id = fontMap[(unsigned char)*s];

		if (*s == ' ')
			x += 6;
		else if (*s == '~')
			bright = 4 - bright;
		else if (id != -1 && sprite_exists(TINY_FONT, id))
		{
			shape(x, y, TINY_FONT, id, OP_SHADED, hue, value + bright, FGX_COVER);
			x += sprite(TINY_FONT, id)->width + 1;
		}
	}
	fgx_card_record();
	return true;
}

/* A rectangle of one colour (OP_RECT) or a bar (OP_BAR) as sprites: one to 16
 * pixels, or to 64 where it is that wide (or 0x100 says so), which is four
 * tiles to an entry.  The warning that the armor is low is 33 of 16, every
 * tick; a boss's two bars were 24. */
static void rect_sprites(int x0, int y0, int rw, int rh, int color, unsigned op)
{
	const int w = rw >= 64 ? 64 : rw < 16 || (op & 0x100) ? rw : 16, h = rh < 16 ? rh : 16;
	const unsigned n = (w + 15) >> 4;
	unsigned k1, k2, k, t;
	int x, y, ax, ay;

	op &= 0xFF;
	if (color == 0)
		color = BLACK;
	k1 = 0x8000 | (op << 12) | color;
	k2 = (w << 8) | h;
	k = (color * 3 + w * 16 + h) & (NKEY - 1);
	while (st->key1[k] != 0 && (st->key1[k] != k1 || st->key2[k] != k2))
		k = (k + 1) & (NKEY - 1);
	if (st->key1[k] == 0)
	{
		t = alloc_tiles(n);
		if (t == 0)
			return;
		memset(card_buf, 0, n << 8);
		for (x = 0; x < (int)n; x++)
			for (y = 0; y < h; y++)
				memset(card_buf + (x << 8) + y * 16,
				    op == OP_RECT ? color : y == 0 ? color + 1 : y == h - 1 ? color - 1 : color,
				    w - x * 16 < 16 ? w - x * 16 : 16);
		upload(t, n);
		t = KEEP(t);
		st->key1[k] = k1;
		st->key2[k] = k2;
		st->key_tile[k] = t;
	}
	t = st->key_tile[k];
	/* the last of a row or column is moved back to end with the rectangle */
	for (y = 0; y < rh; y += 16)
	{
		ay = y + h > rh ? rh - h : y;
		for (x = 0; x < rw; x += (int)(n << 4))
		{
			ax = x + w > rw ? rw - w : x;
			add(x0 + ax, y0 + ay, t, n, 1, FGX_COVER);
		}
	}
}

/* SDL_FillRect.  True: it is on the card (or of no use there) and is done. */
bool fgx_card_fill(SDL_Surface *surface, const SDL_Rect *rect, int color)
{
	if (!on || st == NULL)
		return false;
	if (fgxp_tracking)
	{
		if (rect == NULL)
			fgx_touch(surface, 0, 0, 320, 200);
		else if (fgxp_listing && surface == VGAScreenSeg &&
		    fgx_page_list(FGXP_FILL, rect->x, rect->y, rect->w, rect->h, NULL, color & 0xFF, 0))
			return true;
		else
			fgx_touch(surface, rect->x, rect->y, rect->w, rect->h);
		return false;
	}
	if (surface == VGAScreenSeg)
	{
		if (rect == NULL)
			st->hud_all = true;
		else
			fgx_card_dirty(surface, rect->x, rect->y, rect->w, rect->h);
		return false;
	}
	if (!st->playing || (surface != game_screen && surface != VGAScreen2))
		return false;
	if (rect == NULL || rect->w == 0 || rect->h == 0)
		return true;                 /* nothing is under the backgrounds */
	rect_sprites(rect->x, rect->y, (int)rect->w, (int)rect->h, color & 0xFF, OP_RECT);
	return true;
}

/* tyrian2.c's JE_barX, the bars of a boss: a line of col + 1, col, and a line
 * of col - 1.  In 16s, or whole. */
bool fgx_card_bar(SDL_Surface *surface, int x, int y, int w, int h, int col, bool whole)
{
	if (!on || st == NULL || fgxp_tracking || !st->playing || surface != game_screen || h > 16)
		return false;
	rect_sprites(x, y, w, h, col, whole ? OP_BAR | 0x100 : OP_BAR);
	return true;
}

/* Part of the HUD was drawn. */
void fgx_card_dirty(SDL_Surface *surface, int x, int y, int w, int h)
{
	unsigned i;

	if (fgxp_tracking)
	{
		fgx_touch(surface, x, y, w, h);
		return;
	}
	if (!on || surface != VGAScreenSeg || st->hud_all || st->in_gauge)
		return;
	if (x < 0) { w += x; x = 0; }
	if (y < 0) { h += y; y = 0; }
	if (x + w > 320) w = 320 - x;
	if (y + h > 200) h = 200 - y;
	if (w <= 0 || h <= 0)
		return;
	for (i = 0; i < st->nrect; i++)      /* gauges are drawn a piece at a time */
	{
		int ax = st->rect[i].x, ay = st->rect[i].y;
		int bx = ax + st->rect[i].w, by = ay + st->rect[i].h;

		if (i + 1 < NRECT && (x > bx + 2 || x + w + 2 < ax || y > by + 2 || y + h + 2 < ay))
			continue;
		if (x < ax) ax = x;
		if (y < ay) ay = y;
		if (x + w > bx) bx = x + w;
		if (y + h > by) by = y + h;
		st->rect[i].x = ax;
		st->rect[i].y = ay;
		st->rect[i].w = bx - ax;
		st->rect[i].h = by - ay;
		return;
	}
	st->rect[i].x = x;
	st->rect[i].y = y;
	st->rect[i].w = w;
	st->rect[i].h = h;
	st->nrect++;
}

/* Rows of the HUD to the page, all of them or only those that have changed
 * since they were last sent (st->sent is the screen as it is on the card). */
static void hud_rows(int x, int y, int w, int h, bool all)
{
	char *p = (char *)VGAScreenSeg->pixels + (unsigned)y * 320 + x;
	char *old = (char *)st->sent + (unsigned)y * 320 + x;
	long at = (long)(SCREEN_Y + y) * 640 + SCREEN_X + x;

	fgxd_p0 = p;
	fc_pa = old;
	fc_pb = (char *)at;
	fc_x = h;
	fc_y = 0;                          /* rows sent */
	fc_t = all;
	fgxd_w1 = w;
	__asm("LDA fgxd_p0", "STA _fcc_fpr0", "LDA fgxd_p0+2", "STA _fcc_fpr0+2",
	    "LDA fc_pa", "STA _fcc_fpr1", "LDA fc_pa+2", "STA _fcc_fpr1+2",
	    "LDA fc_pb", "STA _fcc_fpr2", "LDA fc_pb+2", "STA _fcc_fpr2+2",
	    "@hr_row", "SEP #$20", "MX %10", "LDY #0", "LDA fc_t", "BNE @hr_send",
	    "@hr_cmp", "LDA [_fcc_fpr0],Y", "CMP [_fcc_fpr1],Y", "BNE @hr_send",
	    "INY", "CPY fgxd_w1", "BCC @hr_cmp", "BRA @hr_next",
	    "@hr_send", "LDY #0",
	    "LDA _fcc_fpr2", "STAL $E0C0B3", "LDA _fcc_fpr2+1", "STAL $E0C0B4",
	    "LDA _fcc_fpr2+2", "STAL $E0C0B6",
	    "@hr_px", "LDA [_fcc_fpr0],Y", "STA [_fcc_fpr1],Y", "STAL $E0C0B2",
	    "INY", "CPY fgxd_w1", "BCC @hr_px",
	    "REP #$20", "MX %00", "INC fc_y", "SEP #$20", "MX %10",
	    "@hr_next", "REP #$20", "MX %00",
	    "LDA _fcc_fpr0", "CLC", "ADC #320", "STA _fcc_fpr0",
	    "LDA _fcc_fpr1", "CLC", "ADC #320", "STA _fcc_fpr1",
	    "LDA _fcc_fpr2", "CLC", "ADC #640", "STA _fcc_fpr2",
	    "LDA _fcc_fpr2+2", "ADC #0", "STA _fcc_fpr2+2",
	    "DEC fc_x", "BEQ *+5", "BRL @hr_row");
}

static void hud_rect(int x, int y, int w, int h, bool all)
{
	unsigned n;

	hud_rows(x, y, w, h, all);
	n = (unsigned)w * (unsigned)fc_y;
	fgx_card_tilebytes += n;
}

/* A gauge is about to be drawn, a rectangle at a time, all of it in this. */
void fgx_card_gauge(SDL_Surface *surface, int x, int y, int w, int h)
{
	fgx_card_dirty(surface, x, y, w, h);
	if (st != NULL)
		st->in_gauge = w != 0;
}

static void hud(void)
{
	unsigned i;

	if (!st->hud_all && st->nrect == 0)
		return;
	io_reg(CR_TARGET, CT_PAGE);
	if (st->hud_all)
	{
		hud_rect(264, 0, 56, 184, true);
		hud_rect(0, 184, 320, 16, true);
		st->hud_all = false;
	}
	else
		for (i = 0; i < st->nrect; i++)
			hud_rect(st->rect[i].x, st->rect[i].y, st->rect[i].w, st->rect[i].h, false);
	st->nrect = 0;
}

/* VGAScreenSeg on the card's page with nothing over it: a picture that is not
 * a level's.  What has changed since it was last sent is fgx_page.c's to say. */
static void send_page(void)
{
	io_reg(CR_TARGET, CT_PAGE);
	fgx_card_tilebytes += fgx_page_send((char *)st->sent, (long)SCREEN_Y * 640 + SCREEN_X);
}

void fgx_card_showvga(void)
{
	if (!on)
		return;
	fgx_page_flush();
	if (pal_dirty)
		send_palette();
	if (!st->page_full)
	{
		io_reg(CR_SCROLLS + 8, 1);       /* the page alone */
		st->layers_sent = 1;
		st->page_full = true;
		fgx_page_start();
	}
	send_page();
	st->hud_all = true;
	st->playing = false;
}

/* ---- pictures that move ----
 *
 * The card copies rectangles between its two pages by itself, 320x200 in under
 * 6 ms, for 15 bytes.  So what a slide is made of goes to the page that is not
 * shown, once, and each step is a copy or three.  Not when keys come from a
 * script: then every step's picture is made in memory, to be compared. */
#define BLIT_FILL  1
#define BLIT_COPY  2
#define BLIT_CLEAR 3                /* leaves out the key's pixels */
#define BLIT_TABLE 4                /* each byte as CR_COLOURS has it */
#define PAGE1_FROM 0x10
#define PAGE1_TO   0x20

static bool can_blit(void)
{
	return (io_get(0x000D) & 0x80) != 0;     /* feature 7 */
}

/* 20 ms is the most a copy takes; a card that does not answer is not waited
 * for for ever. */
static void blit_wait(int bits)
{
	unsigned n;

	for (n = 0; n < 20000 && (io_rd(14) & bits); n++)
		;
}

static void blit(int op, int dx, int dy, int w, int h, int sx, int sy, int key)
{
	Uint16 *const p = (Uint16 *)card_buf;

	if (w <= 0 || h <= 0)
		return;
	blit_wait(0x20);
	p[0] = dx;
	p[1] = dy;
	p[2] = w;
	p[3] = h;
	p[4] = sx;
	p[5] = sy;
	card_buf[12] = key;
	io_wr(6, 0x80);
	fgxd_p0 = (char *)card_buf;
	__asm("LDA fgxd_p0", "STA _fcc_fpr0", "LDA fgxd_p0+2", "STA _fcc_fpr0+2",
	    "SEP #$20", "MX %10", "LDY #0",
	    "@bl_l", "LDA [_fcc_fpr0],Y", "STAL $E0C0B2", "INY", "CPY #13", "BCC @bl_l",
	    "REP #$20", "MX %00");
	io_wr(6, 0xC0 | op);
}

/* h rows of 320 to page 1, at x, 0. */
static void to_page1(int x, const Uint8 *p, int h)
{
	int y;

	io_reg(CR_TARGET, CT_PAGE);
	io_wr(0, 0x98);                    /* page 1 is written, 0 goes on being shown */
	for (y = 0; y < h; y++, p += 320)
		io_stream((long)y * 640 + x, p, 320);
	blit_wait(0x41);                   /* until it is all there */
	io_wr(0, 0x88);
}

/* A slide of a new picture over the one that is shown: true, and the steps
 * are fgx_card_slide's; false, make them in memory. */
bool fgx_card_slide_start(const Uint8 *pic)
{
	if (!on || !can_blit() || trace_virtual() || !st->page_full)
		return false;
	blit(BLIT_COPY | PAGE1_TO, 0, 0, 320, 200, SCREEN_X, SCREEN_Y, 0);
	blit_wait(0x61);
	to_page1(320, pic, 200);
	return true;
}

/* Step z of tyrian2.c's 'U' (both go down, the new one from above), 'V' (the
 * new one comes up over the old) or 'R' (both go left). */
void fgx_card_slide(int how, int z)
{
	const int copy = BLIT_COPY | PAGE1_FROM;

	switch (how)
	{
	case 'U':
		blit(copy, SCREEN_X, SCREEN_Y, 320, z + 1, 320, 199 - z, 0);
		blit(copy, SCREEN_X, SCREEN_Y + z + 1, 320, 199 - z, 0, 0, 0);
		break;
	case 'V':
		blit(copy, SCREEN_X, SCREEN_Y + 200 - z, 320, z, 320, 0, 0);
		break;
	case 'R':
		blit(copy, SCREEN_X, SCREEN_Y, 320 - z, 200, z, 0, 0);
		blit(copy, SCREEN_X + 320 - z, SCREEN_Y, z, 200, 320, 0, 0);
		break;
	}
	blit_wait(0x20);
}

/* However far it came: the new picture, which VGAScreenSeg has too. */
void fgx_card_slide_end(void)
{
	blit(BLIT_COPY | PAGE1_FROM, SCREEN_X, SCREEN_Y, 320, 200, 320, 0, 0);
	blit_wait(0x61);
	fgx_page_is_sent((char *)st->sent);
}

/* A sprite over VGAScreen2's picture, the one shown but for the sprite: page 1
 * gets the picture, the sprite beside it, and below it is where the two are
 * put together out of sight. */
static int float_h;

bool fgx_card_float_start(int x, unsigned table, unsigned index)
{
	SDL_Surface s;
	Uint8 *p;

	if (!on || !can_blit() || trace_virtual() || !st->page_full || !sprite_exists(table, index))
		return false;
	float_h = sprite(table, index)->height;
	if (float_h > 150 || (p = calloc(float_h + 1, 320)) == NULL)
		return false;
	s = *VGAScreenSeg;
	s.pixels = p;
	s.h = float_h;
	fgx_page_blit(&s, x, 0, table, index, FGXP_COPY, 0, 0);
	to_page1(320, p, float_h);
	free(p);
	to_page1(0, VGAScreen2->pixels, 200);
	return true;
}

/* It is to be at y, and was at most `moved' rows from there. */
void fgx_card_float(int y, int moved)
{
	const int top = y - moved < 0 ? 0 : y - moved;
	const int h = (y + float_h + moved > 200 ? 200 : y + float_h + moved) - top;

	blit(BLIT_COPY | PAGE1_FROM | PAGE1_TO, 320, 200, 320, h, 0, top, 0);
	blit(BLIT_CLEAR | PAGE1_FROM | PAGE1_TO, 320, 200 + y - top, 320, float_h, 320, 0, 0);
	blit(BLIT_COPY | PAGE1_FROM, SCREEN_X, SCREEN_Y + top, 320, h, 320, 200, 0);
}

/* VGAScreenSeg has it where it was last put. */
void fgx_card_float_end(void)
{
	blit_wait(0x61);
	fgx_page_is_sent((char *)st->sent);
}

/* The level's picture goes on being there while it fades; any other is sent
 * first, since what a fade brings up has only been drawn. */
void fgx_card_fade(void)
{
	if (on && !st->playing)
		fgx_card_showvga();
}

void fgx_card_palette_now(void)
{
	if (!on)
		return;
	st->pal_new = true;
	send_palette();
}

/* A fade: the card's colours, up to date, to be changed in place and shown. */
Uint16 *fgx_card_colours(void)
{
	if (!on)
		return NULL;
	if (st->pal_new || pal_dirty)
		send_palette();
	return st->pal;
}

void fgx_card_colours_now(void)
{
	send_palette();
}

void fgx_card_level_over(void)
{
	if (on)
		fgxc_level = false;
}

/* From a whole picture to a level's: the page keeps the HUD, and is clear
 * where the layers show. */
static void page_clear(void)
{
	char *p = VGAScreenSeg->pixels;
	int y;

	fgx_page_flush();
	for (y = 0; y < 184; y++, p += 320)
		memset(p, 0, 264);
	fgx_page_start();                /* all of it is to be looked at */
	send_page();
	fgxp_tracking = false;
	st->page_full = false;
}

/* The backgrounds. */

/* Each layer's first cell, and its first row in a page of 640 that begins at
 * cell 0: five cells are eight rows, and each layer has 75, a rectangle of 120
 * rows for the blitter.  Cells PLAIN on are the same as they were loaded. */
static const Uint8 first[3] = { 5, 80, 155 };
#define FX_ROW(layer) (0x8000U + 8 + (layer) * 120U)
#define PLAIN 512
#define PAGE_OF(cell) (128 + (cell) / 32)
#define MAPS_PAGE 113               /* where the cells' maps begin, 32 KB a step */

/* A layer's map as cell numbers, 16 to a row, 0 for none.  A level's rows
 * follow one another in memory and the window can start at any tile, so what
 * is past the end of a row here is the next one's start, as it is there. */
void fgx_card_map(int layer, const Uint8 *map, int width, int rows, Uint8 *const *ref)
{
	unsigned x, y, left, c;
	Uint16 cell[128];                    /* a shape's, 0 if it is blank */
	Uint16 *out;
	const Uint8 *in = map;

	if (!on)
		return;
	for (c = 0; c < 128; c++)
		cell[c] = ref[c] != NULL ? first[layer] + c : 0;
	io_reg(CR_TARGET, CT_MAPS);
	left = (unsigned)width * rows;       /* from this row's start */
	for (y = 0; y < (unsigned)rows; y++)
	{
		out = (Uint16 *)card_buf;
		for (x = 0; x < 16; x++)
			*out++ = x < left ? cell[in[x] & 127] : 0;
		left -= width;
		in += width;
		io_stream(((long)layer << 15) + y * 32, card_buf, 32);
	}
	st->off[layer] = 0;
	st->row[layer] = 0;
}

static void cells(unsigned first, const Uint8 *sh, unsigned stride, unsigned n)
{
	unsigned i, y;

	for (i = 0; i < n; i++, sh += stride)
	{
		for (y = 0; y < 28; y++)
			memcpy(card_buf + y * 32, sh + y * 24, 24);
		io_stream((long)(first + i) << 10, card_buf, 28 * 32);
		NETWORK_LOADING();
	}
}

void fgx_card_level(void)
{
	if (!on)
		return;
	/* All the sheets' patterns, too.  A level brings about a thousand and
	 * nothing is given back, so after two or three of them there is no room
	 * for the next one's: then it starts with the memory empty, and not in the
	 * middle of it. */
	if (TILES2 - next_tile2 + TILES - next_tile < LEVEL_ROOM + PF_RESERVE)
		forget_all();
	st->fresh = true;
	fgxc_level = true;
	if (!st->cells_there)
	{
		io_reg(CR_TARGET, CT_CELLS);
		cells(first[0], (const Uint8 *)megaData1.shapes[0].sh, sizeof megaData1.shapes[0], 72);
		cells(first[1], (const Uint8 *)megaData2.shapes[0].sh, sizeof megaData2.shapes[0], 71);
		cells(first[2], (const Uint8 *)megaData3.shapes[0].sh, sizeof megaData3.shapes[0], 70);
	}
	st->cells_there = false;
	if (st->fx_can)
	{
		blit_wait(0x41);
		io_reg(CR_READS, PAGE_OF(0));
		io_reg(CR_WRITES, PAGE_OF(PLAIN));
		blit(BLIT_COPY, 0, FX_ROW(0), 640, 360, 0, FX_ROW(0), 0);
		blit_wait(0x20);
		io_reg(CR_ROWS_AT + 4, 0);
		memset(&st->fx, 0, sizeof st->fx);
	}
}

/* ---- the smoothies ---- */

/* How far to the right lava shows what is in the playfield's row y: the game's
 * lava_filter, which changes it every 512 pixels, at the middle of the row. */
static int fx_wave(int y)
{
	int w = ((((unsigned)y * 320 + 160) >> 9) & 15) - 8;

	return (w < 0 ? -w : w) - 1;
}

/* lava_filter(), water_filter() and iced_blur_filter() are called where the
 * game has them, with what is drawn already in VGAScreen.  Of that the sprites
 * are changed here, and the layers, if this is not as in the last tick, by
 * fx_apply(). */
void fgx_card_fx(int kind, int hue)
{
	unsigned i;
	int y;
	Uint8 *p;

	if (!on || !st->fx_can)
		return;
	hue <<= 4;
	st->fx_want.kind = kind;
	st->fx_want.hue = hue;
	st->fx_want.layers = st->seen;
	for (i = 0, p = (Uint8 *)tblp; i < ndesc; i++, p += 8)
	{
		if ((p[7] & 3) == 0)
			p[7] = hue | 3;
		else if ((p[7] & 3) == 3)
			p[7] = hue | (p[7] & 0x0F);
		if (kind == FGX_FX_LAVA)
		{
			y = *(int *)(p + 2) - FIELD_Y + 8;
			if (y >= 0 && y < 184)
				*(int *)p -= fx_wave(y);
		}
	}
}

/* The layers and the rows as fx_want has them.  A filter of the game's leaves a
 * pixel its shade, but for the blur, which makes the mean of a bright one's
 * neighbours darker: the shades here are the means of what it made of each. */
static void fx_apply(void)
{
	static const Uint8 lava[16] = { 0, 1, 2, 3, 3, 4, 5, 6, 7, 8, 8, 9, 10, 10, 11, 11 };
	static const Uint8 water[16] = { 1, 1, 2, 3, 3, 4, 5, 6, 7, 7, 8, 9, 9, 10, 11, 12 };
	static const Uint8 bit[3] = { 2, 4, 16 };
	const struct fx *const w = &st->fx_want;
	unsigned c, l;
	int y, q, by, down;
	Uint8 *p;

	if (w->kind != st->fx.kind || w->hue != st->fx.hue || w->layers != st->fx.layers)
	{
		blit_wait(0x61);
		io_reg(CR_READS, PAGE_OF(PLAIN));
		io_reg(CR_WRITES, PAGE_OF(0));
		if (w->kind != 0)
		{
			for (c = 0; c < 256; c++)
			{
				unsigned v = c & 0x0F;

				if (w->kind == FGX_FX_WATER && (c & 0x30) == 0)
					card_buf[c] = c;             /* gray and cloud blue stay */
				else
					card_buf[c] = w->hue | (w->kind == FGX_FX_LAVA ? lava[v] : w->kind == FGX_FX_WATER ? water[v] : v);
			}
			io_regs(CR_COLOURS, card_buf, 256);
		}
		for (l = 0; l < 3; l++)
		{
			if ((w->layers | st->fx.layers) & bit[l])
				blit(w->layers & bit[l] ? BLIT_TABLE : BLIT_COPY, 0, FX_ROW(l), 640, 120, 0, FX_ROW(l), 0);
			blit_wait(0x20);
			if (l == 0)
				io_reg(CR_COLOURS, 0);   /* the other two are see-through there */
		}
	}
	if ((w->kind == FGX_FX_LAVA) != (st->fx.kind == FGX_FX_LAVA) || w->flip != st->fx.flip ||
	    (w->kind == FGX_FX_LAVA && w->layers != st->fx.layers))
	{
		/* A row: how far across for each layer, times the pan's 64, and how
		 * far down; the flipped screen's is from the other end. */
		for (y = 0, p = card_buf; y < 184; y++, p += 8)
		{
			q = w->flip ? 183 - y : y;
			by = w->kind == FGX_FX_LAVA ? fx_wave(q) : 0;
			down = q - y;
			p[0] = w->layers & bit[0] ? by : 0;
			p[1] = w->layers & bit[1] ? by : 0;
			p[2] = w->layers & bit[2] ? by : 0;
			p[3] = down;
			p[4] = (down < 0) | (w->flip ? 0x0E : 0);
			p[5] = p[6] = p[7] = 0;
		}
		io_regs(CR_ROWS + SCREEN_Y * 8, card_buf, 184 * 8);
		card_buf[0] = 64;
		card_buf[1] = card_buf[2] = card_buf[3] = 0;
		card_buf[4] = w->flip || w->kind == FGX_FX_LAVA;
		io_regs(CR_ROWS_AT, card_buf, 5);
	}
	st->fx = *w;
}

/* The tick's sprites the other way up, in the playfield; or back: y is
 * 2 * FIELD_Y + 184 less y and the height, 16 and 4 * (byte 6 & $0C).  The table
 * is in bank 0. */
static void flip_sprites(void)
{
	if (ndesc == 0)
		return;
	__asm("LDY fgxc_n", "LDX fgxc_p",
	    "@fl", "LDAL $000006,X", "AND #$000C", "ASL", "ASL", "CLC", "ADCL $000002,X",
	    "EOR #$FFFF", "SEC", "ADC #328", "STAL $000002,X",
	    "LDAL $000004,X", "EOR #$2000", "STAL $000004,X",
	    "TXA", "CLC", "ADC #8", "TAX", "DEY", "BNE @fl");
}

/* n tiles for the headlight, 4x4: dark, or only left of and on the diagonal. */
static unsigned dark_tiles(bool edge)
{
	unsigned t = alloc_tiles(16), x, y;

	if (t == 0)
		return 0;
	for (y = 0; y < 64; y++)
		for (x = 0; x < 64; x++)
			card_buf[((y >> 4) * 4 + (x >> 4)) * 256 + (y & 15) * 16 + (x & 15)] = !edge || x <= y;
	upload(t, 16);
	return KEEP(t);
}

/* The dark left of lx + y and right of rx - y in the playfield's row y, and
 * all of it below where they meet, half as bright. */
static void dark(int lx, int rx)
{
	const int show = fgxc_show;
	int x, y, a = (rx - lx + 1) >> 1;    /* the last row with light */

	for (y = a - 63; y > -64; y -= 64)
	{
		x = lx + y + 63 - 64;
		if (x > -64)
			add(24 + x, y, st->dark_edge, 4, 4, FGX_SHADOW);
		for (x -= 64; x > -64; x -= 64)
			if (x < 264)
				add(24 + x, y, st->dark, 4, 4, FGX_SHADOW);
		x = rx - y - 63 + 1;
		if (x < 264)
		{
			fgxc_show = show | 0x4000;       /* the other way round */
			add(24 + x, y, st->dark_edge, 4, 4, FGX_SHADOW);
			fgxc_show = show;
		}
		for (x += 64; x < 264; x += 64)
			if (x > -64)
				add(24 + x, y, st->dark, 4, 4, FGX_SHADOW);
	}
	for (y = a + 1; y < 184; y += 64)
		for (x = 0; x < 264; x += 64)
			add(24 + x, y, st->dark, 4, 4, FGX_SHADOW);
}

static bool headlit(void)
{
	return starShowVGASpecialCode == 2 && processorType >= 2;
}

static unsigned text_room;         /* what was wanted after the particles */
static unsigned after_n, after_full;  /* entries and st->full then */
static bool after;                 /* that is this tick's */

/* From here on a tick's draws leave `later' entries free, and the headlight's. */
static void leave_room(unsigned later)
{
	fgxc_max = MAXDESC - later - (headlit() ? LIGHT_ROOM : 0);
}

/* showHeadlight(): a quarter as bright but for the light ahead of the ship,
 * with an edge of 5 pixels: here a half twice, the second 3 pixels wider. */
static void headlight(int px, int py)
{
	const int show = fgxc_show;

	if (st->dark == 0 && (st->dark = dark_tiles(false)) == 0)
		return;
	if (st->dark_edge == 0 && (st->dark_edge = dark_tiles(true)) == 0)
		return;
	fgxc_show = SHOW;
	fgxc_max = MAXDESC;
	dark(px - 17 - (py + 12) + 1, px - 17 + py + 12);
	dark(px - 17 - (py + 12) + 1 - 3, px - 17 + py + 12 + 3);
	fgxc_show = show;
}

/* JE_loadMap's shapes, from card.dat: shape[layer] has the level's numbers for a
 * layer's cells, and ref is to be NULL for those that are blank.  Nothing here
 * looks at what else it points to.  False: read them from the game's file. */
bool fgx_card_cells(int set, Uint16 shape[3][128], Uint8 *ref[3][128])
{
	static const Uint8 most[3] = { 72, 71, 70 };
	const Uint16 *const cell = (const Uint16 *)card_buf;
	const Uint8 *e;
	unsigned i, l, x, z, k, block, from, to, n;

	if (!on || gfx < 0)
		return false;
	set = tolower(set);
	for (i = gfx_head[2], e = (const Uint8 *)(gfx_head + 4); i != 0 && *e != set; i--)
		e += 6;
	if (i == 0)
		return false;
	block = ((const Uint16 *)e)[1];
	if (lseek(gfx, (long)block << 10, SEEK_SET) < 0 || read(gfx, card_buf, 1200) != 1200)
		return false;
	block += 2 - 1;                      /* its cells are numbered from 1 */
	io_reg(CR_TARGET, CT_CELLS);
	for (l = 0; l < 3; l++)
	{
		from = to = n = 0;
		for (x = 0; x < 128; x++)
		{
			z = x < most[l] ? shape[l][x] : 0;
			k = z - 1 < 600 ? cell[z - 1] : 0;
			ref[l][x] = k != 0 ? (Uint8 *)megaData1.shapes : NULL;
			if (n != 0 && k == from + n)
			{
				n++;
				continue;
			}
			if (n != 0 && !direct((long)(first[l] + to) << 10, block + from, n))
				return false;
			from = k;
			to = x;
			n = k != 0;
		}
	}
	st->cells_there = true;
	return true;
}

/* What is drawn already is behind the layer drawn now. */
static void put_behind(unsigned bit)
{
	unsigned i;
	Uint8 *p = (Uint8 *)tblp + 5;

	for (i = 0; i < ndesc; i++, p += 8)
		*p |= bit;
}

/* Layer 0-2 is drawn: rows of 24x28 tiles from map pointer `at', the first
 * at (x, y - 28), as draw_background_1 to _3 have it.  x is 0-23, y 0-27. */
void fgx_card_bg(int layer, const char *at, const char *base, unsigned rowbytes, int x, int y, bool blend)
{
	unsigned d = (unsigned)(unsigned long)at - (unsigned)(unsigned long)base;
	unsigned in = d - st->off[layer];
	int row, down;
	Uint8 *p;

	if (!on)
		return;
	if (in >= rowbytes)
	{
		if (in + rowbytes < rowbytes)        /* up a row, as scrolling does */
		{
			st->off[layer] -= rowbytes;
			st->row[layer]--;
		}
		else if (d >= 0xF000)
		{
			st->off[layer] = -rowbytes;
			st->row[layer] = -1;
		}
		else
		{
			st->row[layer] = d / rowbytes;
			st->off[layer] = st->row[layer] * rowbytes;
		}
		in = d - st->off[layer];
	}
	in >>= 2;
	row = st->row[layer];
	down = 28 - y;
	if (y == 0)
	{
		row++;
		down = 0;
	}
	if (x == 0)
		in++;
	else
		x = 24 - x;
	if (in > 5)
		st->column++;                    /* past the 16 on the card */
	p = st->places + layer * 4;
	p[0] = x;
	p[1] = in;
	p[2] = row;
	p[3] = (Uint8)(((row >> 8) & 3) | (down << 3));
	switch (layer)
	{
	case 0:
		st->playing = true;
		st->seen |= 2;
		break;
	case 1:
		if (!(st->expect & 4))
			put_behind(BEHIND_A >> 8);
		if (st->seen & 16)
			st->order++;                 /* over layer 3: the card has it under */
		st->seen |= 4;
		st->places[12] = blend ? 3 : 1;
		fgxc_show = (st->expect & 16) && !(st->seen & 16) ? SHOW | BEHIND_C : SHOW;
		break;
	case 2:
		if (!(st->expect & 16))
			put_behind(BEHIND_C >> 8);
		st->seen |= 16;
		fgxc_show = (st->expect & 4) && !(st->seen & 4) ? SHOW | BEHIND_A : SHOW;
		break;
	}
}

/* The stars, moved and drawn from the last to the first: position += (speed +
 * move) * 320, mod 2^16, and those above row 177 drawn at x 23 to 288.  Each
 * is kept as its row and column past the table, in the table's bank, and
 * goes back to starfield_stars only when fgx_card_stars_sync() is called for
 * the state log: a move is then an addition, and a wrap 205 rows less, 64
 * columns more.  Ten bytes a star: row, rows a tick, x on the card (0: not in
 * the picture), tile | show, column.  False if it is not for this to do. */
static int star_move;
bool fgxc_stars_kept;              /* the rows and columns are the truth */

void fgx_card_stars_sync(void)
{
	int i;
	const int *s = star;

	if (!fgxc_stars_kept)
		return;
	for (i = 0; i < MAX_STARS; i++, s += 5)
		starfield_stars[i].position = (Uint16)s[0] * 320 + s[4];
}

bool fgx_card_stars(int move)
{
	int i, x;
	int *s = star;

	if (!on || move < 0 || move > 90)
		return false;
	if (!fgxc_stars_kept || move != star_move)
	{
		for (i = 0; i < MAX_STARS; i++, s += 5)
		{
			if (!fgxc_stars_kept)
			{
				s[0] = starfield_stars[i].position / 320;
				s[4] = x = starfield_stars[i].position % 320;
				s[2] = x >= 23 && x < 289 ? x + FIELD_X - 1 : 0;
				s[3] = (starfield_stars[i].color & 0x0F) | 0x9EF0;
			}
			s[1] = starfield_stars[i].speed + move;
		}
		star_move = move;
		fgxc_stars_kept = true;
	}
	fgxd_p0 = (char *)star;
	fgxd_w0 = (int)(unsigned)(unsigned long)tbl;
	/* X: the star; _fcc_fpr0: the first; the stack pointer: the table (_fcc_fpr1
	 * where it was; _fcc_fpr0+2 when it is full).  Always-taken conditional
	 * jumps for BRA: past one, stack_check.py stops counting. */
	__asm("LDA fgxd_p0", "STA _fcc_fpr0", "CLC", "ADC #990", "TAX",
	    "LDA fgxd_w0", "DEC", "STA _fcc_fpr0+2",
	    "LDA fgxc_p", "DEC", "STA _fcc_fpr1+2",
	    "PHB", "SEP #$20", "MX %10", "LDA fgxd_p0+2", "PHA", "PLB", "REP #$20", "MX %00",
	    "TSC", "STA _fcc_fpr1", "LDA _fcc_fpr1+2", "TCS ; fccstk away",
	    "@cs_l",
	    "LDA |$0000,X", "CLC", "ADC |$0002,X", "CMP #204", "BCS @cs_w", "STA |$0000,X",
	    "@cs_c", "CMP #177", "BCS @cs_n",
	    "ADC #79", "TAY",          /* + FIELD_Y - 1; carry is clear */
	    "TSC", "CMP _fcc_fpr0+2", "BEQ @cs_n",
	    "LDA |$0004,X", "BEQ @cs_n", "STA _fcc_fpr2",
	    "PEA 0", "LDA |$0006,X", "PHA", "PHY", "PEI _fcc_fpr2",
	    "@cs_n",
	    "TXA", "SEC", "SBC #10", "TAX", "CPX _fcc_fpr0", "BCS @cs_l",
	    "TSC", "INC", "TAY", "LDA _fcc_fpr1", "TCS ; fccstk back",
	    "PLB",
	    "STY fgxc_p",
	    "LDA fgxd_w0", "CLC", "ADC #2048", "SEC", "SBC fgxc_p", "LSR", "LSR", "LSR", "STA fgxc_n",
	    "BRL @cs_x",
	    /* row 204 has columns 0 to 255 only */
	    "@cs_w", "BNE @cs_w1",
	    "LDA |$0008,X", "CMP #256", "LDA #204", "BCS @cs_w1", "STA |$0000,X", "LDA #204", "BNE @cs_c",
	    "@cs_w1", "SEC", "SBC #205", "STA |$0000,X",
	    "LDA |$0008,X", "CLC", "ADC #64", "CMP #320", "BCC @cs_w2", "SBC #320", "INC |$0000,X",
	    "@cs_w2", "STA |$0008,X",
	    "SEC", "SBC #23", "CMP #266", "BCC @cs_w3", "LDA #0", "BEQ @cs_w4",
	    "@cs_w3", "ADC #158", "@cs_w4", "STA |$0004,X",
	    "LDA |$0000,X", "BRL @cs_c",
	    "@cs_x");
	return true;
}

/* The n particles of fgx_sp_draw (varz.c), z already counted down. */
static void particles(int n)
{
	fgxd_w1 = n * 2;
	fgxd_p0 = (char *)&superpixels[0];
	__asm("LDA fgxd_p0", "STA _fcc_fpr0", "LDA fgxd_p0+2", "STA _fcc_fpr0+2",
	    "TSC", "STA _fcc_fpr1", "LDA fgxc_p", "DEC", "TCS ; fccstk away",
	    "LDX #0",
	    "@cp_l",
	    "CPX fgxd_w1", "BCC *+5", "BRL @cp_out",
	    "LDA fgxc_n", "CMP fgxc_max", "BCC *+5", "BRL @cp_out",
	    "LDA fgx_sp_draw,X", "INX", "INX",
	    "ASL", "ASL", "STA fc_t", "ASL", "CLC", "ADC fc_t", "TAY",   /* * 12 */
	    "LDA [_fcc_fpr0],Y", "CMP #320", "BCS @cp_l",
	    "ADC #135", "STA fc_x",    /* + FIELD_X - 1; carry is clear */
	    "INY", "INY", "LDA [_fcc_fpr0],Y", "CMP #200", "BCS @cp_l",
	    "ADC #79", "STA fc_y",
	    "INY", "INY", "LDA [_fcc_fpr0],Y", "INC", "AND #$000F", "STA fc_t",
	    "TYA", "CLC", "ADC #6", "TAY",
	    "LDA [_fcc_fpr0],Y", "AND #$00F0", "ORA fc_t", "ORA #$0700", "ORA fgxc_show",
	    "PEA $0200", "PHA",        /* average */
	    "LDA fc_y", "PHA", "LDA fc_x", "PHA",
	    "INC fgxc_n",
	    "BRL @cp_l",
	    "@cp_out",
	    "TSC", "INC", "STA fgxc_p", "LDA _fcc_fpr1", "TCS ; fccstk back");
}

void fgx_card_particles(int n)
{
	if (!on)
		return;
	if (n != 0)
		particles(n);
	leave_room(0);                       /* the rest is what it was kept for */
	after_n = ndesc;
	after_full = st->full;
	after = true;
}

/* A cross of 3x3 in the corner of tile t. */
static void cross(unsigned t, unsigned c, unsigned arm)
{
	memset(card_buf, 0, 256);
	card_buf[1] = card_buf[16] = card_buf[18] = card_buf[33] = arm;
	card_buf[17] = c;
	io_stream((long)t << 8, card_buf, 256);
}

static void fixed_tiles(void)
{
	unsigned i;

	memset(card_buf, 0, 256);
	io_reg(CR_TARGET, CT_TILES2);
	io_stream(0, card_buf, 256);
	io_reg(CR_TARGET, CT_TILES);
	io_stream(0, card_buf, 256);
	for (i = 0; i < 16; i++)
		cross(STAR_TILES + i, 0x90 | i, i >= 4 ? 0x90 | (i - 4) : 0);
	for (i = 0; i < 256; i++)
		cross(DOT_TILES + i, i, (i & 0xF0) | ((i & 0x0F) >> 1));
}

/* The end of a tick's drawing: every pixel's hue is `hue' and its value
 * `brightness' more, unless they are -99. */
void fgx_card_filter(int hue, int brightness)
{
	if (st == NULL || (st->hue == hue && st->brightness == brightness))
		return;
	st->hue = hue;
	st->brightness = brightness;
	pal_dirty = true;
}

void fgx_card_palette_changed(void)
{
	pal_dirty = true;
	if (st != NULL)
		st->pal_new = true;
}

/* The palette as the card has it, through the screen filter. */
static void send_palette(void)
{
	unsigned h, v, from;
	int b;
	Uint16 *out = (Uint16 *)card_buf, *in, *pal = st->pal;
	Uint8 *value = st->value;

	if (st->pal_new)
	{
		/* rgb_palette: 0x00RRGGBB (fgx_sdl.c's SDL_MapRGB), set with it */
		for (h = 0; h < 256; h++)
		{
			Uint32 c = rgb_palette[h];

			pal[h] = (Uint16)((((unsigned)c >> 8) & 0xF0) | (((unsigned)c >> 4) & 0x0F) |
			    ((unsigned)(c >> 12) & 0x0F00));
		}
		st->pal_new = false;
	}
	for (v = 0; v < 16; v++)
	{
		b = v;
		if (st->brightness != -99)
		{
			b += st->brightness;
			b = b < 0 || b > 0x1E ? 0 : b > 0x0F ? 0x0F : b;
		}
		value[v] = b * 2;
	}
	for (h = 0; h < 16; h++)
	{
		from = st->hue != -99 ? st->hue & 0x0F : h;
		in = pal + from * 16;
		fgxd_p0 = (char *)in;
		fc_pa = (char *)value;
		fc_pb = (char *)(out + h * 16);
		__asm("LDA fgxd_p0", "STA _fcc_fpr0", "LDA fgxd_p0+2", "STA _fcc_fpr0+2",
		    "LDA fc_pa", "STA _fcc_fpr1", "LDA fc_pa+2", "STA _fcc_fpr1+2",
		    "LDA fc_pb", "STA _fcc_fpr2", "LDA fc_pb+2", "STA _fcc_fpr2+2",
		    "LDX #15",
		    "@pal_l", "TXY", "LDA [_fcc_fpr1],Y", "AND #$00FF", "TAY",
		    "LDA [_fcc_fpr0],Y", "STA _fcc_tmp_b",
		    "TXA", "ASL", "TAY", "LDA _fcc_tmp_b", "STA [_fcc_fpr2],Y",
		    "DEX", "BPL @pal_l");
	}
	io_regs(CR_PALETTE, card_buf, 512);
	fgx_card_regbytes += 512 + 2 * 8;
	pal_dirty = false;
}

/* io_reg(), and the picture's size.  The game is the middle 320x200 of 640x360,
 * which a card that can shows three times as large and not twice, till the
 * console's mode puts that away.  It is called as io_reg() is, so that
 * fgx_card_init() is as long as it was and nothing in FGX's link.order moves. */
static void size_reg(unsigned reg, unsigned v)
{
	io_reg(reg, v);
	if (io_get(CR_FEATURES4) & 1)
		io_reg(CR_PAGE_AT, 8);
}

/* The card's 640x360 picture, taken from the console as
 * card_mode() does; given back as the console's text mode. */
void fgx_card_init(void)
{
	unsigned i;

	if (!card_present())
	{
		fprintf(stderr, "tyrian: no A2FPGA card; drawing nothing\n");
		return;
	}
	fgxc_wide = (io_get(0x000E) & 0x80) != 0 && getenv("TYR_NARROW") == NULL;
	card_buf = malloc(4096);
	st = calloc(1, sizeof *st);
	star = calloc(MAX_STARS, 10);
	if (star != NULL && ((unsigned long)star >> 16) != ((unsigned long)(star + MAX_STARS * 5 - 1) >> 16))
	{
		fprintf(stderr, "tyrian: the stars cross a bank\n");
		return;
	}
	tbl = (Uint8 *)fgx_card_room + FGX_CARD_BELOW;
	tblp = (char *)tbl + MAXDESC * 8;
	sheet = calloc(NSHEET, sizeof *sheet);
	if (card_buf == NULL || st == NULL || (st->sent = malloc(64000)) == NULL || star == NULL || sheet == NULL)
	{
		fprintf(stderr, "tyrian: no memory for the card\n");
		return;
	}
	/* The console leaves the card alone, and its idle blanking (10 minutes
	 * without a key) does not put the IIgs's own screen over the game. */
	screen_ctl(1);
	io_wr(0, 0x88);
	size_reg(0x010A, 8);
	st->fx_can = (io_get(CR_FEATURES3) & 0x51) == 0x51 && can_blit();   /* rows, table, movable page */
	/* An empty page and empty maps.  The window: $0150-$0157. */
	memset(card_buf, 0, 4096);
	if (st->fx_can)
	{
		/* by the card itself; 96 KB of maps are 153 rows of 640 and 384 */
		blit(BLIT_FILL, 0, 0, 640, 360, 0, 0, 0);
		blit_wait(0x20);
		io_reg(CR_WRITES, MAPS_PAGE);
		blit(BLIT_FILL, 0, 0x8000, 640, 153, 0, 0, 0);
		blit(BLIT_FILL, 0, 0x8000 + 153, 384, 1, 0, 0, 0);
		blit_wait(0x20);
		memset(card_buf, 0, 16);         /* the last one's place */
	}
	else
	{
		io_reg(CR_TARGET, CT_PAGE);
		for (i = 0; i < 57; i++)
			io_stream((long)i << 12, card_buf, 4096);
		io_reg(CR_TARGET, CT_MAPS);
		for (i = 0; i < 24; i++)
			io_stream((long)i << 12, card_buf, 4096);
	}
	fixed_tiles();
	((Uint16 *)card_buf)[0] = SCREEN_X;
	((Uint16 *)card_buf)[1] = SCREEN_X + 264;
	((Uint16 *)card_buf)[2] = SCREEN_Y;
	((Uint16 *)card_buf)[3] = SCREEN_Y + 184;
	io_regs(CR_PLACES, card_buf, 8);
	gfx_open();
	shown = MAXDESC;                     /* by whoever had the card before */
	fgxc_show = SHOW;
	st->places[12] = 1;
	st->hue = st->brightness = -99;
	st->hud_all = true;
	st->pal_new = true;
	pal_dirty = true;
	on = true;
}

/* The palette the console draws its text with, xterm's 256 colours: the
 * sixteen system ones, the 6x6x6 cube and the greys, 4 bits a channel, as
 * card_palette(0) has them (src/userland/card/card.c in FGX).  Nothing else
 * puts it back, and the text would be left in the game's. */
static void console_palette(void)
{
	static const Uint16 system16[16] = {
		0x000, 0xC00, 0x0C0, 0xCC0, 0x00E, 0xC0C, 0x0CC, 0xDDD,
		0x777, 0xF00, 0x0F0, 0xFF0, 0x55F, 0xF0F, 0x0FF, 0xFFF };
	static const Uint8 cube[6] = { 0, 6, 8, 10, 13, 15 };
	static const Uint8 grey[24] = {
		0, 1, 2, 2, 3, 3, 4, 5, 5, 6, 6, 7, 8, 8, 9, 9, 10, 10, 11, 12, 12,
		13, 13, 14 };
	Uint16 *const p = (Uint16 *)card_buf;
	unsigned n;

	for (n = 0; n < 16; n++)
		p[n] = system16[n];
	for (n = 0; n < 216; n++)
		p[16 + n] = (Uint16)cube[n / 36] << 8 | (Uint16)cube[n / 6 % 6] << 4 | cube[n % 6];
	for (n = 0; n < 24; n++)
		p[232 + n] = grey[n] * 0x111;
	io_regs(CR_PALETTE, card_buf, 512);
}

void fgx_card_close(void)
{
	unsigned n;

	if (!on)
		return;
	on = false;
	/* Nothing is shown, from the card's next frame on, before the colours
	 * are no longer the picture's. */
	io_reg(CR_SCROLLS + 8, 0);
	for (n = 0; n < 20000 && (io_rd(14) & 4); n++)
		;
	for (n = 0; n < 20000 && !(io_rd(14) & 4); n++)
		;
	console_palette();
	io_reg(0x010A, 8);
	io_wr(0, 0x8F);
	screen_ctl(0);
	fprintf(stderr, "card: %u dropped %u order %u column %u full %u forgot\n", st->dropped, st->order, st->column, st->full, st->forgot);
	trace_ended();
}

/* The drawing of a tick is over, shown or not: ready for the next one's. */
static void tick_over(void)
{
	tblp = (char *)tbl + MAXDESC * 8;
	ndesc = 0;
	leave_room(text_room);
	after = false;
	st->expect = st->seen;
	st->seen = 0;
	st->places[12] = 1;
	fgxc_show = st->expect & 4 ? SHOW | BEHIND_A : st->expect & 16 ? SHOW | BEHIND_C : SHOW;
	st->fx_want.kind = st->fx_want.hue = st->fx_want.layers = 0;
}

/* -F, one in 3 unless it is given: a tick that is late already when its picture could go to the card is
 * played, and not shown: the card keeps the last one, whole.  What the picture
 * would have changed, the HUD, the palette, the layers, is still noted as not
 * sent, and goes with the next.  Late is half of what setFrameCountLate()
 * makes up.  TYR_SKIP=1 calls every tick late, for a test. */
#define LATE 21                    /* ms */
bool fgx_card_late = true;
unsigned fgx_card_skip = 3, fgx_card_skipped;

void fgx_card_tick(void)
{
	static unsigned since;
	static int test = -1;

	if (after)
	{
		text_room = ndesc - after_n + (st->full - after_full);
		if (text_room > 64)
			text_room = 64;
	}
	if (fgx_card_skip != 0 && on)
	{
		if (test < 0)
			test = getenv("TYR_SKIP") != NULL;
		if (++since >= fgx_card_skip && !st->page_full && (test || getFrameLate() > LATE))
		{
			since = 0;
			++fgx_card_skipped;
			fgx_card_ndesc = 0;
			tick_over();
			return;
		}
	}
	fgx_card_frame();
}

/* The tick to the card: the table, last drawn first, and the rest hidden;
 * the HUD's changes; and where the layers are. */
void fgx_card_frame(void)
{
	unsigned i, n;
	int t0;

	if (!on)
		return;
	t0 = fgx_line();
	if (st->page_full)
		page_clear();
	if (pal_dirty)
		send_palette();
	if (headlit())
		headlight(player[0].x, player[0].y);
	if (st->fx_can)
	{
		st->fx_want.flip = starShowVGASpecialCode == 1;
		if (st->fx_want.flip)
			flip_sprites();
		if (memcmp(&st->fx, &st->fx_want, sizeof st->fx) != 0)
			fx_apply();
	}
	n = ndesc;
	i = n > shown ? n : shown;
	if (fgxc_wide)
		io_table(tbl + (unsigned)(MAXDESC - n) * 8, n, i - n);
	else
	{
		io_regs(CR_TABLE, tbl + (unsigned)(MAXDESC - n) * 8, n * 8);
		memset(card_buf, 0, (i - n) * 8);
		io_regs(CR_TABLE + n * 8, card_buf, (i - n) * 8);
	}
	hud();
	io_regs(CR_PLACES + 8, st->places, 12);
	st->layers = 1 | 8 | st->seen;
	if (st->layers != st->layers_sent)
	{
		io_reg(CR_SCROLLS + 8, st->layers);
		st->layers_sent = st->layers;
	}
	/* What the card takes at its next blank: CR_SPRITES, then CR_CELLS.  The
	 * writes are together so that a blank between them, which shows a tick's
	 * sprites over the layers of another, is as rare as can be. */
	fgxd_w0 = st->places[12];
	__asm("PHP", "SEI", "SEP #$20", "MX %10",
	    "LDA #$49", "STAL $E0C0B7", "LDA #$01", "STAL $E0C0BC", "STAL $E0C0BD",
	    "LDA #$64", "STAL $E0C0B7", "LDA #$01", "STAL $E0C0BC",
	    "LDA fgxd_w0", "STAL $E0C0BD",
	    "PLP", "MX %00");
	fgx_card_regbytes += i * 8 + 2 * ((i * 8 + 63) / 64) + 3 + 15;
	fgx_card_ndesc = n;
	shown = n;
	tick_over();
	fgx_card_lines += lines_since(t0);
	prefetch();
}

/* The tick's sprites shown with some more on top, for as long as the game is
 * stopped, and then the tick goes on without those: keep, draw them,
 * fgx_card_frame, and again. */
static struct { unsigned n, show; char *p; Uint8 seen, expect, places12; } kept;

void fgx_card_keep(void)
{
	if (!on)
		return;
	kept.n = ndesc;
	kept.p = tblp;
	kept.show = fgxc_show;
	kept.seen = st->seen;
	kept.expect = st->expect;
	kept.places12 = st->places[12];
}

void fgx_card_again(void)
{
	if (!on)
		return;
	ndesc = kept.n;
	leave_room(0);
	tblp = kept.p;
	fgxc_show = kept.show;
	st->seen = kept.seen;
	st->expect = kept.expect;
	st->places[12] = kept.places12;
	st->fx_want = st->fx;
	if (st->fx.flip)
		flip_sprites();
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
	"LDA fgxc_level", "AND #$00FF", "BNE *+5", "BRL @" #fn "_slow", \
	"LDA " FGXC_AT(6, fn), "CMP game_screen", "BEQ *+5", "BRL @" #fn "_slow", \
	"LDA " FGXC_AT(8, fn), "EOR game_screen+2", "AND #$00FF", "BEQ *+5", "BRL @" #fn "_slow", \
	"LDA " FGXC_AT(18, fn), "CMP fgxc_data", "BEQ *+5", "BRL @" #fn "_slow", \
	"LDA " FGXC_AT(20, fn), "EOR fgxc_data+2", "AND #$00FF", "BEQ *+5", "BRL @" #fn "_slow", \
	"LDA " FGXC_AT(22, fn), "BNE *+5", "BRL @" #fn "_slow", \
	"ASL", "ORA #" #two, "CMP fgxc_slots", "BCC *+5", "BRL @" #fn "_slow", \
	"ASL", "TAY", \
	"LDA fgxc_tiles", "STA _fcc_fpr0", "LDA fgxc_tiles+2", "STA _fcc_fpr0+2", \
	"LDA [_fcc_fpr0],Y", "BNE *+5", "BRL @" #fn "_slow", "STA fc_m", "ORA fgxc_show", "TAY", \
	"LDA fgxc_n", "CMP fgxc_max", "BCC *+5", "BRL @" #fn "_slow", "INC fgxc_n", \
	"LDA " FGXC_AT(12, fn), "CLC", "ADC #80", "TAX", \
	"LDA " FGXC_AT(10, fn), "CLC", "ADC #136", "STA _fcc_fpr0", \
	__VA_ARGS__, "BIT fc_m", "BPL *+5", "ORA #$0010", "STA _fcc_fpr0+2", \
	"TSC", "STA _fcc_fpr1", "LDA fgxc_p", "DEC", "TCS ; fccstk away", \
	"PEI _fcc_fpr0+2", "PHY", "PHX", "PEI _fcc_fpr0", \
	"TSC", "INC", "STA fgxc_p", "LDA _fcc_fpr1", "TCS ; fccstk back", \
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
/* A filter (hue | shade to OR in) as the recolour mode's byte 7.  The card ORs
 * in 8 and 1, its bits 3 and 2: the 9 of ice and of the zinglon's flash. */
#define FGXC_F(fn) \
	"LDA " FGXC_AT(24, fn), "AND #$0001", "ASL", "ASL", "STA _fcc_tmp_b", \
	"LDA " FGXC_AT(24, fn), "AND #$00F8", "ORA _fcc_tmp_b", "ORA #$0003", "XBA"

void blit_sprite(SDL_Surface *surface, int x, int y, unsigned int table, unsigned int index)
{
	if (ON_CARD(surface))
		shape(x, y, table, index, OP_PLAIN, 0, 0, FGX_COVER);
	else
	{
		fgx_page_blit(surface, x, y, table, index, FGXP_COPY, 0, 0);
	}
}

void blit_sprite_blend(SDL_Surface *surface, int x, int y, unsigned int table, unsigned int index)
{
	if (ON_CARD(surface))
		shape(x, y, table, index, OP_PLAIN, 0, 0, FGX_AVERAGE);
	else
	{
		fgx_page_blit(surface, x, y, table, index, FGXP_BLEND, 0, 0);
	}
}

void blit_sprite_hv_unsafe(SDL_Surface *surface, int x, int y, unsigned int table, unsigned int index, Uint8 hue, Sint8 value)
{
	if (ON_CARD(surface))
		shape(x, y, table, index, OP_HV, hue, value, FGX_COVER);
	else
	{
		fgx_page_blit(surface, x, y, table, index, FGXP_HV, hue, value);
	}
}

void blit_sprite_hv(SDL_Surface *surface, int x, int y, unsigned int table, unsigned int index, Uint8 hue, Sint8 value)
{
	if (ON_CARD(surface))
		shape(x, y, table, index, OP_CLAMP, hue, value, FGX_COVER);
	else
	{
		fgx_page_blit(surface, x, y, table, index, FGXP_CLAMP, hue, value);
	}
}

void blit_sprite_hv_blend(SDL_Surface *surface, int x, int y, unsigned int table, unsigned int index, Uint8 hue, Sint8 value)
{
	if (ON_CARD(surface))
		shape(x, y, table, index, OP_CLAMP, hue, value, FGX_AVERAGE);
	else
	{
		fgx_page_blit(surface, x, y, table, index, FGXP_CLAMPBLEND, hue, value);
	}
}

void blit_sprite_dark(SDL_Surface *surface, int x, int y, unsigned int table, unsigned int index, bool black)
{
	if (ON_CARD(surface))
		shape(x, y, table, index, black ? OP_BLACK : OP_DARK, 0, 0, black ? FGX_COVER : FGX_SHADOW);
	else
	{
		fgx_page_blit(surface, x, y, table, index, black ? FGXP_BLACK : FGXP_DARK, 0, 0);
	}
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
	FGXC_S2(blit_sprite2_filter, 0, FGXC_F(blit_sprite2_filter), "ORA #0");
}

void blit_sprite2_filter_clip(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index, Uint8 filter)
{
	FGXC_S2(blit_sprite2_filter_clip, 0, FGXC_F(blit_sprite2_filter_clip), "ORA #0");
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
	FGXC_S2(blit_sprite2x2_filter, 1, FGXC_F(blit_sprite2x2_filter), "ORA #5");
}

void blit_sprite2x2_filter_clip(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index, Uint8 filter)
{
	FGXC_S2(blit_sprite2x2_filter_clip, 1, FGXC_F(blit_sprite2x2_filter_clip), "ORA #5");
}

#endif
