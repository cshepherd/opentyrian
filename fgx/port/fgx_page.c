/* FGX: whole pictures -- titles, menus, the shop -- made and sent without
 * going over all 64,000 bytes of them, or drawing all of them, each time.
 *
 * The game makes such a picture afresh for every change: VGAScreen2, the bare
 * background, is copied over the screen, everything is drawn on it again, some
 * 280 sprites in the shop, and JE_showVGA shows it.  At 10 MHz that took 0.6
 * to 1.3 seconds, when all that had changed was which line is bright.
 *
 * So the screen is taken as cells, BAND rows by half its width, and:
 *
 * - The copy only starts a list; what is drawn after it goes on the list, and
 *   into a signature of each cell it is in.  When the picture is wanted
 *   (fgx_page_flush), a cell whose signature is the last picture's is right as
 *   it is.  The others get the background back and what the list has for them.
 *   A drawing is in whole or not at all: one that is in a cell to be done has
 *   its other cells done too.
 * - For each cell the first and last column are kept where the screen may
 *   differ from VGAScreen2, and from what the card has; the copy and
 *   JE_showVGA go over those.
 *
 * Everything that is about to write into the two surfaces, or to read the
 * screen, has to say so (fgx_touch; memcpy and SDL_FillRect do), or be a
 * drawing the list knows.  Built with TYR_PAGECHECK, every picture is compared
 * in full as well and what was missed is reported. */
#include "fgx_card.h"
#ifdef TYR_CARD
#include "fgx_page.h"
#include "palette.h"
#include "sprite.h"
#include "vga256d.h"
#include "video.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#undef memcpy                      /* libc's: nothing here is a whole screen */

extern char *__asm_p0, *__asm_p1;
extern int __asm_w0, __asm_w1;

#define BAND   4
#define NBANDS 50
#define NCELLS (NBANDS * 2)        /* cell: band * 2, and 1 for the right half */

/* Columns [0, 1) of each cell: where the screen may differ from what the card
 * has, and from VGAScreen2.  All are even. */
int fgxp_unsent0[NCELLS], fgxp_unsent1[NCELLS];
int fgxp_apart0[NCELLS], fgxp_apart1[NCELLS];
int fgxp_seg;
#define unsent0 fgxp_unsent0
#define unsent1 fgxp_unsent1
#define apart0 fgxp_apart0
#define apart1 fgxp_apart1
/* What the list has drawn in each cell, and what the screen shows there: the
 * same if the signatures are.  0, 0 is the background alone. */
unsigned fgxp_now1[NCELLS], fgxp_now2[NCELLS];
static unsigned was1[NCELLS], was2[NCELLS];
/* The columns the list draws in. */
int fgxp_in0[NCELLS], fgxp_in1[NCELLS];
/* Drawn on past the list, or the background was; in a flush, to be done. */
int fgxp_other[NCELLS];
#define other fgxp_other

unsigned fgxp_copies;              /* how often the background was put back */
bool fgxp_tracking;                /* a whole picture is up, and its changes noted */
bool fgxp_listing;                 /* the copy was made, and the list is open */
static unsigned seg_bank, two_bank;

#define NCMD 450
/* first and last: cells of its left half, or its only one, times 2; both: 2, it
 * is in the right half too, or 0.  The assembly has the places as numbers. */
struct cmd { int kind, x, y, w, h; const Uint8 *p; int a, b; int first, last, both, todo; };
static struct cmd *cmds;
struct cmd *fgxp_k;
static int ncmd;

#define ARG(n) "LDA " #n "+fgx_page_list_FRAMESIZE,S", "STA [_fcc_fpr0],Y", "INY", "INY"
#define ARG_ADD(n) "ADC " #n "+fgx_page_list_FRAMESIZE,S", "TAX", \
	"LDA " #n "+fgx_page_list_FRAMESIZE,S", "STA [_fcc_fpr0],Y", "INY", "INY", "TXA"
#define BANK(p) ((unsigned)((unsigned long)(p) >> 16) & 0xFF)

static void all_of(int *from, int *to)
{
	int c;

	for (c = 0; c < NCELLS; c += 2)
	{
		from[c] = 0;
		to[c] = from[c + 1] = 160;
		to[c + 1] = 320;
	}
}

static void none_of(int *from, int *to)
{
	int c;

	for (c = 0; c < NCELLS; c++)
	{
		from[c] = 320;
		to[c] = 0;
	}
}

/* A picture comes up where a level was (or nothing): all of it may differ. */
void fgx_page_start(void)
{
	all_of(unsent0, unsent1);
	all_of(apart0, apart1);
	fgx_page_forget();
	seg_bank = BANK(VGAScreenSeg->pixels);
	two_bank = BANK(VGAScreen2->pixels);
	if (cmds == NULL)
		cmds = malloc(NCMD * sizeof *cmds);
	fgxp_listing = false;
	fgxp_tracking = true;
}

/* The bands and halves of a rectangle; false, it is not on the screen.  What
 * is past the left or right edge is in the row before or after. */
int fgxp_b0, fgxp_b1;              /* bands, times 4: a cell's place in an array */
int fgxp_x0, fgxp_x1;
#define in_b0 fgxp_b0
#define in_b1 fgxp_b1
#define in_x0 fgxp_x0
#define in_x1 fgxp_x1

static bool where(int x, int y, int w, int h)
{
	int last;

	if (w <= 0 || h <= 0)
		return false;
	in_x0 = x;
	in_x1 = x + w;
	last = y + h - 1;
	if (x < 0 || in_x1 > 320)
	{
		in_x0 = 0;
		in_x1 = 320;
		y--;
		last++;
	}
	if (y < 0)
		y = 0;
	if (last > 199)
		last = 199;
	if (y > last)
		return false;
	in_x0 &= ~1;
	in_x1 = (in_x1 + 1) & ~1;
	in_b0 = y & ~3;
	in_b1 = last & ~3;
	return true;
}

static void widen(int *from, int *to, int x0, int x1)
{
	if (x0 < *from)
		*from = x0;
	if (x1 > *to)
		*to = x1;
}

/* Something is about to draw there, or read. */
void fgx_touch(SDL_Surface *surface, int x, int y, int w, int h)
{
	bool seg;

	if (!fgxp_tracking)
		return;
	seg = surface == VGAScreenSeg;
	if (!seg && surface != VGAScreen2)
		return;
	if (fgxp_listing)
		fgx_page_flush();
	if (!where(x, y, w, h))
		return;
	fgxp_seg = seg;
	/* X the cell, fpr1 its half's last, fpr1+2 whether there is another half,
	 * fpr2 and fpr2+2 the columns */
	__asm("STZ _fcc_fpr1+2", "LDX fgxp_b0", "LDA fgxp_b1", "STA _fcc_fpr1",
	    "LDA fgxp_x1", "STA _fcc_fpr2+2",
	    "LDA fgxp_x0", "STA _fcc_fpr2", "CMP #160", "BCC @to_a",
	    "INX", "INX", "INC _fcc_fpr1", "INC _fcc_fpr1", "BNE @to_l",
	    "@to_a", "LDA #160", "CMP fgxp_x1", "BCS @to_l", "STA _fcc_fpr2+2", "INC _fcc_fpr1+2",
	    "@to_l", "LDA _fcc_fpr2", "CMP fgxp_apart0,X", "BCS @to_b", "STA fgxp_apart0,X",
	    "@to_b", "LDA _fcc_fpr2+2", "CMP fgxp_apart1,X", "BCC @to_c", "STA fgxp_apart1,X",
	    "@to_c", "LDA fgxp_seg", "BEQ @to_e",
	    "LDA _fcc_fpr2", "CMP fgxp_unsent0,X", "BCS @to_d", "STA fgxp_unsent0,X",
	    "@to_d", "LDA _fcc_fpr2+2", "CMP fgxp_unsent1,X", "BCC @to_e", "STA fgxp_unsent1,X",
	    "@to_e", "LDA #1", "STA fgxp_other,X",
	    "INX", "INX", "INX", "INX", "CPX _fcc_fpr1", "BCC @to_l", "BEQ @to_l",
	    "LDA _fcc_fpr1+2", "BEQ @to_x", "STZ _fcc_fpr1+2",
	    "LDA #160", "STA _fcc_fpr2", "LDA fgxp_x1", "STA _fcc_fpr2+2",
	    "INC _fcc_fpr1", "INC _fcc_fpr1", "LDX fgxp_b0", "INX", "INX", "BNE @to_l",
	    "@to_x");
}

/* h rows of w (even) bytes, 320 apart, from one bank to another. */
static void copy_rows(char *to, const char *from, int w, int h)
{
	__asm_p0 = to;
	__asm_p1 = (char *)from;
	__asm_w0 = w - 2;
	__asm_w1 = h;
	__asm("LDA __asm_p0", "STA _fcc_fpr0", "LDA __asm_p0+2", "STA _fcc_fpr0+2",
	    "LDA __asm_p1", "STA _fcc_fpr1", "LDA __asm_p1+2", "STA _fcc_fpr1+2",
	    "LDX __asm_w1",
	    "@cr_r", "LDY __asm_w0",
	    "@cr_l", "LDA [_fcc_fpr1],Y", "STA [_fcc_fpr0],Y", "DEY", "DEY", "BPL @cr_l",
	    "LDA _fcc_fpr0", "CLC", "ADC #320", "STA _fcc_fpr0",
	    "LDA _fcc_fpr1", "CLC", "ADC #320", "STA _fcc_fpr1",
	    "DEX", "BNE @cr_r");
}

/* A cell's part that may differ, from one surface to the other. */
static void even_up(int c, char *to, const char *from)
{
	const unsigned at = (unsigned)(c >> 1) * (320U * BAND) + apart0[c];

	copy_rows(to + at, from + at, apart1[c] - apart0[c], BAND);
	apart0[c] = 320;
	apart1[c] = 0;
}

/* The list.  A drawing goes on it: true.  False: it is to be made at once. */
bool fgx_page_list(int kind, int x, int y, int w, int h, const Uint8 *p, int a, int b)
{
	if (ncmd >= NCMD || cmds == NULL)
		return false;
	if (!where(x, y, w, h))
		return true;
	fgxp_k = cmds + ncmd++;
	/* The entry, and two sums over all of it.  The arguments are at 6 on. */
	__asm("LDA fgxp_k", "STA _fcc_fpr0", "LDA fgxp_k+2", "STA _fcc_fpr0+2",
	    "LDY #0",
	    ARG(6),                          /* kind */
	    "ASL", ARG_ADD(8), "ASL", ARG_ADD(10), "ASL", ARG_ADD(12), "ASL", ARG_ADD(14),
	    "ASL", ARG_ADD(16), "ASL", ARG_ADD(18), "ASL", ARG_ADD(20), "ASL", ARG_ADD(22),
	    "STA _fcc_fpr1",
	    "LDA 10+fgx_page_list_FRAMESIZE,S", "XBA", "CLC", "ADC 8+fgx_page_list_FRAMESIZE,S",
	    "ADC 16+fgx_page_list_FRAMESIZE,S", "XBA", "ADC 20+fgx_page_list_FRAMESIZE,S",
	    "ASL", "ADC 22+fgx_page_list_FRAMESIZE,S", "ADC 6+fgx_page_list_FRAMESIZE,S",
	    "XBA", "ADC 14+fgx_page_list_FRAMESIZE,S", "STA _fcc_fpr1+2",
	    /* its cells: X the first, fpr2 the last, fpr2+2 whether there are two halves */
	    "STZ _fcc_fpr2+2",
	    "LDA fgxp_x0", "STA _fcc_fpr3", "LDA fgxp_x1", "STA _fcc_fpr3+2",
	    "LDX fgxp_b0", "LDA fgxp_b1", "STA _fcc_fpr2",
	    "LDA fgxp_x0", "CMP #160", "BCC @li_a",
	    "INX", "INX", "INC _fcc_fpr2", "INC _fcc_fpr2", "BNE @li_b",
	    "@li_a", "LDA #160", "CMP fgxp_x1", "BCS @li_b",
	    "STA _fcc_fpr3+2", "INC _fcc_fpr2+2", "INC _fcc_fpr2+2",
	    "@li_b", "TXA", "STA [_fcc_fpr0],Y", "INY", "INY",
	    "LDA _fcc_fpr2", "STA [_fcc_fpr0],Y", "INY", "INY",
	    "LDA _fcc_fpr2+2", "STA [_fcc_fpr0],Y",
	    "@li_h",
	    "@li_l", "LDA fgxp_now1,X", "ASL", "ADC #1", "EOR _fcc_fpr1", "STA fgxp_now1,X",
	    "LDA fgxp_now2,X", "XBA", "CLC", "ADC _fcc_fpr1+2", "STA fgxp_now2,X",
	    "LDA _fcc_fpr3", "CMP fgxp_in0,X", "BCS @li_c", "STA fgxp_in0,X",
	    "@li_c", "LDA _fcc_fpr3+2", "CMP fgxp_in1,X", "BCC @li_d", "STA fgxp_in1,X",
	    "@li_d", "INX", "INX", "INX", "INX", "CPX _fcc_fpr2", "BCC @li_l", "BEQ @li_l",
	    "LDA _fcc_fpr2+2", "BEQ @li_x",
	    /* and the right half */
	    "STZ _fcc_fpr2+2", "LDA #160", "STA _fcc_fpr3", "LDA fgxp_x1", "STA _fcc_fpr3+2",
	    "INC _fcc_fpr2", "INC _fcc_fpr2", "LDX fgxp_b0", "INX", "INX", "BNE @li_h",
	    "@li_x");
	return true;
}

static void draw_cmd(const struct cmd *k)
{
	switch (k->kind)
	{
	case FGXP_FILL:
		fill_rectangle_wh(VGAScreenSeg, k->x, k->y, k->w, k->h, k->a);
		break;
	case FGXP_RECT:
		JE_rectangle(VGAScreenSeg, k->x, k->y, k->x + k->w - 1, k->y + k->h - 1, k->a);
		break;
	case FGXP_SHADE:
		JE_barShade(VGAScreenSeg, k->x, k->y, k->x + k->w - 1, k->y + k->h - 1);
		break;
	case FGXP_BRIGHT:
		JE_barBright(VGAScreenSeg, k->x, k->y, k->x + k->w - 1, k->y + k->h - 1);
		break;
	case FGXP_PIX:
		JE_pix(VGAScreenSeg, k->x, k->y, k->a);
		break;
	case FGXP_SPRITE2:
		fgx_card_sprite2(VGAScreenSeg, k->x, k->y, k->p, k->a, 0, k->b);
		break;
	default:
		fgx_page_draw(VGAScreenSeg, k->x, k->y, (const Sprite *)k->p, k->kind, k->a, k->b);
		break;
	}
}

/* Which of the list are in a cell to be done (todo): all their cells are,
 * then.  True: that has added some. */
static bool pick(void)
{
	fgxp_k = cmds;
	__asm_w0 = ncmd;
	__asm_w1 = 0;
	__asm("LDA fgxp_k", "STA _fcc_fpr0", "LDA fgxp_k+2", "STA _fcc_fpr0+2",
	    "@pk_k",
	    "STZ _fcc_fpr2", "STZ _fcc_fpr2+2",   /* cells to be done, and not */
	    "LDY #18", "LDA [_fcc_fpr0],Y", "TAX", "INY", "INY",
	    "LDA [_fcc_fpr0],Y", "STA _fcc_fpr1", "INY", "INY",
	    "LDA [_fcc_fpr0],Y", "STA _fcc_fpr1+2",
	    "@pk_l", "LDA fgxp_other,X", "BEQ @pk_n", "STA _fcc_fpr2", "BNE @pk_m",
	    "@pk_n", "INC _fcc_fpr2+2",
	    "@pk_m", "INX", "INX", "INX", "INX", "CPX _fcc_fpr1", "BCC @pk_l", "BEQ @pk_l",
	    "LDA _fcc_fpr1+2", "BEQ @pk_e", "STZ _fcc_fpr1+2",
	    "LDY #18", "LDA [_fcc_fpr0],Y", "TAX", "INX", "INX",
	    "INC _fcc_fpr1", "INC _fcc_fpr1", "BNE @pk_l",
	    "@pk_e", "LDY #24", "LDA _fcc_fpr2", "STA [_fcc_fpr0],Y", "BEQ @pk_x",
	    "LDA _fcc_fpr2+2", "BEQ @pk_x",
	    /* some are and some are not */
	    "LDA #1", "STA __asm_w1",
	    "LDY #20", "LDA [_fcc_fpr0],Y", "STA _fcc_fpr1", "INY", "INY",
	    "LDA [_fcc_fpr0],Y", "STA _fcc_fpr1+2",
	    "LDY #18", "LDA [_fcc_fpr0],Y", "TAX",
	    "@pk_s", "LDA #1", "STA fgxp_other,X", "INX", "INX", "INX", "INX",
	    "CPX _fcc_fpr1", "BCC @pk_s", "BEQ @pk_s",
	    "LDA _fcc_fpr1+2", "BEQ @pk_x", "STZ _fcc_fpr1+2",
	    "LDA [_fcc_fpr0],Y", "TAX", "INX", "INX",
	    "INC _fcc_fpr1", "INC _fcc_fpr1", "BNE @pk_s",
	    "@pk_x", "LDA _fcc_fpr0", "CLC", "ADC #26", "STA _fcc_fpr0",
	    "DEC __asm_w0", "BEQ *+5", "BRL @pk_k");
	return __asm_w1 != 0;
}

/* The picture is wanted: make what the list has changed. */
void fgx_page_flush(void)
{
	char *seg = VGAScreenSeg->pixels;
	const char *two = VGAScreen2->pixels;
	int c, i, todo = 0;
	struct cmd *k;

	if (!fgxp_listing)
		return;
	fgxp_listing = false;
	for (c = 0; c < NCELLS; c++)
	{
		if (fgxp_now1[c] != was1[c] || fgxp_now2[c] != was2[c])
			other[c] = 1;
		todo |= other[c];
	}
	if (todo == 0)
		return;
	if (ncmd != 0)
		while (pick())
			;
	for (c = 0; c < NCELLS; c++)
		if (other[c])
		{
			if (apart0[c] < apart1[c])
			{
				widen(&unsent0[c], &unsent1[c], apart0[c], apart1[c]);
				even_up(c, seg, two);
			}
			if (fgxp_in0[c] < fgxp_in1[c])
			{
				widen(&unsent0[c], &unsent1[c], fgxp_in0[c], fgxp_in1[c]);
				apart0[c] = fgxp_in0[c];
				apart1[c] = fgxp_in1[c];
			}
			was1[c] = fgxp_now1[c];
			was2[c] = fgxp_now2[c];
			other[c] = 0;
		}
	fgxp_tracking = false;             /* it has just been noted */
	for (i = ncmd, k = cmds; i != 0; i--, k++)
		if (k->todo)
			draw_cmd(k);
	fgxp_tracking = true;
}

/* Pictures are about to go, or come in the place of others: a signature made
 * with them says nothing any more. */
void fgx_page_forget(void)
{
	int c;

	fgx_page_flush();
	fgxp_copies++;
	for (c = 0; c < NCELLS; c++)
		other[c] = 1;
}

/* A copy the game makes, to or from one of the two surfaces: true, it is done;
 * false, it is to be done, and has been noted. */
bool fgx_page_copy(void *to, const void *from, unsigned n)
{
	const unsigned tb = BANK(to), fb = BANK(from);
	SDL_Surface *s;
	unsigned at;
	int c;

	if (fb == seg_bank)
		fgx_page_flush();
	if (tb != seg_bank && tb != two_bank)
		return false;
	if (n == 64000U && fb == two_bank && tb == seg_bank)
	{
		/* everything on the screen goes, and what is on the list */
		memset(fgxp_now1, 0, sizeof fgxp_now1);
		memset(fgxp_now2, 0, sizeof fgxp_now2);
		none_of(fgxp_in0, fgxp_in1);
		ncmd = 0;
		fgxp_copies++;
		fgxp_listing = true;
		return true;
	}
	if (n == 64000U && fb == seg_bank && tb == two_bank)
	{
		for (c = 0; c < NCELLS; c++)
		{
			if (apart0[c] < apart1[c])
				even_up(c, to, from);
			was1[c] = was2[c] = 0;       /* the background alone */
			other[c] = 0;
		}
		return true;
	}
	s = tb == seg_bank ? VGAScreenSeg : VGAScreen2;
	at = (unsigned)(unsigned long)to - (unsigned)(unsigned long)s->pixels;
	if (n != 0)
		fgx_touch(s, n > 320 ? 0 : at % 320, at / 320, n > 320 ? 320 : (int)n, (int)((at % 320 + n - 1) / 320) + 1);
	return false;
}

/* What was touched, to the card's page where it differs from `sent', what the
 * card has: of each row, from the first byte that differs to the last. */
unsigned fgx_page_send(char *sent, long at)
{
	int c;
	char *const p = VGAScreenSeg->pixels;

	fgxp_bytes = 0;
	for (c = 0; c < NCELLS; c++)
	{
		const int x = unsent0[c];
		unsigned off;

		if (x >= unsent1[c])
			continue;
		off = (unsigned)(c >> 1) * (320U * BAND) + x;
		__asm_p0 = p + off;
		__asm_p1 = sent + off;
		__asm_w0 = unsent1[c] - x;
		fgxp_at = at + (long)(c >> 1) * (640 * BAND) + x;
		/* fpr0 the picture, fpr1 what the card has, fpr2 the card's
		 * address, fpr3 width; fpr4 first, fpr4+2 past the last */
		__asm("LDA __asm_p0", "STA _fcc_fpr0", "LDA __asm_p0+2", "STA _fcc_fpr0+2",
		    "LDA __asm_p1", "STA _fcc_fpr1", "LDA __asm_p1+2", "STA _fcc_fpr1+2",
		    "LDA fgxp_at", "STA _fcc_fpr2", "LDA fgxp_at+2", "STA _fcc_fpr2+2",
		    "LDA __asm_w0", "STA _fcc_fpr3",
		    "LDX #4",
		    "@ps_r", "LDY #0",
		    "@ps_c", "LDA [_fcc_fpr0],Y", "CMP [_fcc_fpr1],Y", "BNE @ps_d",
		    "INY", "INY", "CPY _fcc_fpr3", "BCC @ps_c", "BCS @ps_n",
		    "@ps_d", "STY _fcc_fpr4", "LDY _fcc_fpr3",
		    "@ps_e", "DEY", "DEY", "LDA [_fcc_fpr0],Y", "CMP [_fcc_fpr1],Y", "BEQ @ps_e",
		    "INY", "INY", "STY _fcc_fpr4+2",
		    "TYA", "SEC", "SBC _fcc_fpr4", "CLC", "ADC fgxp_bytes", "STA fgxp_bytes",
		    "LDA _fcc_fpr2", "CLC", "ADC _fcc_fpr4", "STA _fcc_fpr5",
		    "LDA _fcc_fpr2+2", "ADC #0", "STA _fcc_fpr5+2",
		    "LDY _fcc_fpr4", "SEP #$20", "MX %10",
		    "LDA _fcc_fpr5", "STAL $E0C0B3", "LDA _fcc_fpr5+1", "STAL $E0C0B4",
		    "LDA _fcc_fpr5+2", "STAL $E0C0B6",
		    "@ps_p", "LDA [_fcc_fpr0],Y", "STA [_fcc_fpr1],Y", "STAL $E0C0B2",
		    "INY", "CPY _fcc_fpr4+2", "BCC @ps_p",
		    "REP #$20", "MX %00",
		    "@ps_n", "LDA _fcc_fpr0", "CLC", "ADC #320", "STA _fcc_fpr0",
		    "LDA _fcc_fpr1", "CLC", "ADC #320", "STA _fcc_fpr1",
		    "LDA _fcc_fpr2", "CLC", "ADC #640", "STA _fcc_fpr2",
		    "LDA _fcc_fpr2+2", "ADC #0", "STA _fcc_fpr2+2",
		    "DEX", "BEQ *+5", "BRL @ps_r");
	}
	none_of(unsent0, unsent1);
#ifdef TYR_PAGECHECK
	fgx_page_check(sent);
#endif
	return fgxp_bytes;
}

long fgxp_at;
unsigned fgxp_bytes;

/* The card has VGAScreenSeg already, by another way (fgx_card.c's slides). */
void fgx_page_is_sent(char *sent)
{
	int c;
	const char *p = VGAScreenSeg->pixels;

	fgx_page_flush();
	for (c = 0; c < NCELLS; c++)
		if (unsent0[c] < unsent1[c])
		{
			const unsigned at = (unsigned)(c >> 1) * (320U * BAND) + unsent0[c];

			copy_rows(sent + at, p + at, unsent1[c] - unsent0[c], BAND);
		}
	none_of(unsent0, unsent1);
}

#ifdef TYR_PAGECHECK
void fgx_page_check(const char *sent)
{
	const char *p = VGAScreenSeg->pixels, *q = VGAScreen2->pixels;
	unsigned i, n = 0, m = 0, first = 0, mfirst = 0;

	for (i = 0; i < 64000U; i++)
	{
		if (p[i] != sent[i] && n++ == 0)
			first = i;
		if (p[i] != q[i])
		{
			int x = i % 320, c = i / (320 * BAND) * 2 + (x >= 160);

			if ((x < apart0[c] || x >= apart1[c]) && m++ == 0)
				mfirst = i;
		}
	}
	if (n != 0)
		fprintf(stderr, "PAGE: %u bytes not sent, first %u,%u\n", n, first % 320, first / 320);
	if (m != 0)
		fprintf(stderr, "PAGE: %u bytes apart unnoted, first %u,%u\n", m, mfirst % 320, mfirst / 320);
}
#endif

/* ---- sprites in memory ---- */

/* sprite.c's format: 253 one transparent, 254 the next row, 255 and a count
 * that many transparent, anything else a pixel.  X: where to, in the
 * screen's bank (the data bank's place); Y: up to 0 from minus the size;
 * fpr0 the data less 64 KB, fpr1 the row's end, fpr1+2 the width, fpr2 the
 * hue, fpr2+2 the value.  l makes the labels each loop's own. */
#define BLIT(l, ...) \
	__asm("LDA __asm_p0", "STA _fcc_fpr0", "LDA __asm_p0+2", "STA _fcc_fpr0+2", \
	    "LDX __asm_p1", "LDY __asm_w0", \
	    "LDA __asm_w1", "STA _fcc_fpr1+2", "CLC", "ADC __asm_p1", "STA _fcc_fpr1", \
	    "LDA fgxp_hue", "STA _fcc_fpr2", "LDA fgxp_value", "STA _fcc_fpr2+2", \
	    "PHB", "SEP #$20", "MX %10", "LDA __asm_p1+2", "PHA", "PLB", \
	    "@" l "l", "LDA [_fcc_fpr0],Y", "CMP #253", "BCS @" l "s", \
	    __VA_ARGS__, "STA |$0000,X", "INX", \
	    "@" l "n", "INY", "BEQ @" l "d", "CPX _fcc_fpr1", "BCC @" l "l", \
	    "REP #$21", "MX %00", "LDA _fcc_fpr1", "ADC #320", "STA _fcc_fpr1", \
	    "SEC", "SBC _fcc_fpr1+2", "TAX", "SEP #$20", "MX %10", \
	    "CPX #64000", "BCC @" l "l", "BCS @" l "d", \
	    "@" l "s", "BNE @" l "t", "INX", "BNE @" l "n", \
	    "@" l "t", "CMP #254", "BNE @" l "u", "LDX _fcc_fpr1", "BNE @" l "n", \
	    "@" l "u", "INY", "LDA [_fcc_fpr0],Y", "REP #$21", "MX %00", "AND #$00FF", \
	    "STA _fcc_fpr3", "TXA", "ADC _fcc_fpr3", "TAX", "SEP #$20", "MX %10", "BCC @" l "n", \
	    "@" l "d", "REP #$20", "MX %00", "PLB")

int fgxp_hue, fgxp_value;

/* Where the data goes on after so many rows. */
static const Uint8 *after_rows(const Uint8 *p, unsigned left, unsigned width, int rows)
{
	unsigned at = 0;

	while (rows > 0 && left != 0)
	{
		unsigned c = *p++;

		left--;
		if (c == 255 && left != 0)
		{
			at += *p++;
			left--;
		}
		else if (c == 254)
			at = width;
		else
			at++;
		if (at >= width)
		{
			at = 0;
			rows--;
		}
	}
	return p;
}

#define CLAMP(l) "AND #$0F", "CLC", "ADC _fcc_fpr2+2", "CMP #$10", "BCC @" l "v", \
	"CMP #$1F", "LDA #$0F", "BCC @" l "v", "LDA #$00", "@" l "v"

/* A table's sprite. */
void fgx_page_blit(SDL_Surface *surface, int x, int y, unsigned table, unsigned index, int how, int hue, int value)
{
	const Sprite *const sp = sprite(table, index);

	if (index >= sprite_table[table].count || sp->data == NULL)
		return;
	if (fgxp_listing && surface == VGAScreenSeg &&
	    fgx_page_list(how, x, y, sp->width, sp->height, (const Uint8 *)sp, hue, value))
		return;
	fgx_card_dirty(surface, x, y, sp->width, sp->height);
	fgx_page_draw(surface, x, y, sp, how, hue, value);
}

/* In memory.  What is past the left or right edge comes out in the row before
 * or after, as elsewhere; but the first row, if that would be before the
 * picture, and the last, if after, are left out whole. */
void fgx_page_draw(SDL_Surface *surface, int x, int y, const Sprite *sp, int how, int hue, int value)
{
	const Uint8 *from;
	unsigned size, width;
	int skip;

	from = sp->data;
	size = sp->size;
	width = sp->width;
	if (y >= surface->h || surface->pitch != 320)
		return;
	if (y < 0 || (y == 0 && x < 0))
	{
		const Uint8 *p;

		skip = x < 0 ? 1 - y : -y;
		p = after_rows(from, size, width, skip);
		size -= (unsigned)(p - from);
		from = p;
		y += skip;
	}
	if (x + (int)width > 320 && y + (int)sp->height >= surface->h)
		size = (unsigned)(after_rows(from, size, width, surface->h - 1 - y) - from);
	if (size == 0)
		return;
	__asm_p0 = (char *)((unsigned long)from + size - 0x10000UL);
	__asm_p1 = (char *)surface->pixels + (unsigned)y * 320U + x;
	__asm_w0 = -(int)size;
	__asm_w1 = width;
	fgxp_hue = (hue << 4) & 0xF0;
	fgxp_value = value & 0xFF;
	switch (how)
	{
	case FGXP_COPY:
		BLIT("ba", "NOP");
		break;
	case FGXP_HV:
		BLIT("bb", "AND #$0F", "CLC", "ADC _fcc_fpr2+2", "ORA _fcc_fpr2");
		break;
	case FGXP_CLAMP:
		BLIT("bc", CLAMP("bc"), "ORA _fcc_fpr2");
		break;
	case FGXP_DARK:
		BLIT("bd", "LDA |$0000,X", "AND #$0F", "LSR", "STA _fcc_fpr3",
		    "LDA |$0000,X", "AND #$F0", "ORA _fcc_fpr3");
		break;
	case FGXP_BLACK:
		BLIT("be", "LDA #$00");
		break;
	case FGXP_BLEND:
		BLIT("bf", "STA _fcc_fpr3+1", "AND #$0F", "STA _fcc_fpr3", "LDA |$0000,X", "AND #$0F",
		    "CLC", "ADC _fcc_fpr3", "LSR", "STA _fcc_fpr3", "LDA _fcc_fpr3+1", "AND #$F0", "ORA _fcc_fpr3");
		break;
	case FGXP_CLAMPBLEND:
		BLIT("bg", CLAMP("bg"), "STA _fcc_fpr3", "LDA |$0000,X", "AND #$0F",
		    "CLC", "ADC _fcc_fpr3", "LSR", "ORA _fcc_fpr2");
		break;
	}
}

/* h rows of w bytes, 320 apart. */
void fgx_page_fill(Uint8 *to, int w, int h, int color)
{
	if (w <= 0 || h <= 0)
		return;
	__asm_p0 = (char *)to;
	__asm_w0 = (w >> 1) - 1;
	__asm_w1 = h;
	fgxp_hue = (color & 0xFF) | (color << 8);
	fgxp_value = w & 1;
	/* X a word, fpr0 how many less one, fpr1 rows, fpr2 the odd byte */
	__asm("LDA __asm_w0", "STA _fcc_fpr0", "LDA __asm_w1", "STA _fcc_fpr1",
	    "LDA fgxp_value", "STA _fcc_fpr2", "LDA fgxp_hue", "STA _fcc_fpr2+2",
	    "LDX __asm_p0",
	    "PHB", "SEP #$20", "MX %10", "LDA __asm_p0+2", "PHA", "PLB", "REP #$20", "MX %00",
	    "@fi_r", "STX _fcc_fpr3", "LDA _fcc_fpr2+2",
	    "LDY _fcc_fpr0", "BMI @fi_o",
	    "@fi_l", "STA |$0000,X", "INX", "INX", "DEY", "BMI @fi_o",
	    "STA |$0000,X", "INX", "INX", "DEY", "BPL @fi_l",
	    "@fi_o", "LDY _fcc_fpr2", "BEQ @fi_n",
	    "SEP #$20", "MX %10", "STA |$0000,X", "REP #$20", "MX %00",
	    "@fi_n", "LDA _fcc_fpr3", "CLC", "ADC #320", "TAX",
	    "DEC _fcc_fpr1", "BNE @fi_r",
	    "PLB");
}

/* JE_pix3's cross. */
void fgx_page_cross(Uint8 *pixels, int x, int y, int color)
{
	fgxp_hue = color;
	__asm_p0 = (char *)pixels + (unsigned)(y - 1) * 320U + x;   /* the top one */
	__asm("LDX __asm_p0", "LDA fgxp_hue", "PHB",
	    "SEP #$20", "MX %10", "PHA", "LDA __asm_p0+2", "PHA", "PLB", "PLA",
	    "STA |$0000,X", "STA |$013F,X", "STA |$0140,X", "STA |$0141,X", "STA |$0280,X",
	    "REP #$20", "MX %00", "PLB");
}

/* ---- pictures ---- */

/* A PCX's bytes, or tyrian.pic's: $C0 and up is a count, of the byte after. */
void fgx_unpcx(Uint8 *to, const Uint8 *from, unsigned size)
{
	__asm_p0 = (char *)to;
	__asm_p1 = (char *)from;
	__asm_w0 = size;
	__asm("LDA __asm_p1", "STA _fcc_fpr0", "LDA __asm_p1+2", "STA _fcc_fpr0+2",
	    "LDA __asm_w0", "STA _fcc_fpr1+2",
	    "LDX __asm_p0", "TXA", "CLC", "ADC #64000", "STA _fcc_fpr1", "LDY #0",
	    "PHB", "SEP #$20", "MX %10", "LDA __asm_p0+2", "PHA", "PLB",
	    "@up_l", "CPY _fcc_fpr1+2", "BCS @up_d",
	    "LDA [_fcc_fpr0],Y", "INY", "CMP #$C0", "BCS @up_r",
	    "STA |$0000,X", "INX", "CPX _fcc_fpr1", "BCC @up_l", "BCS @up_d",
	    "@up_r", "AND #$3F", "STA _fcc_fpr2", "LDA [_fcc_fpr0],Y", "INY",
	    "XBA", "LDA _fcc_fpr2", "BEQ @up_l", "XBA",
	    "@up_f", "STA |$0000,X", "INX", "CPX _fcc_fpr1", "BCS @up_d",
	    "DEC _fcc_fpr2", "BNE @up_f", "BEQ @up_l",
	    "@up_d", "REP #$20", "MX %00", "PLB");
}

/* ---- fades ---- */

/* The palette goes from what it is to what it is to be in equal steps, a
 * colour's three parts as running sums in 8.8; the card has 4 bits of each. */
static struct fade { Uint16 at[3][256], by[3][256], out[256], step[256]; } *fd;

bool fgx_fade_start(const SDL_Color *from, const SDL_Color *to, const SDL_Color *solid, int steps, unsigned first, unsigned last)
{
	unsigned i, q, r, e, v;

	if (fd == NULL && (fd = malloc(sizeof *fd)) == NULL)
		return false;
	/* step[d]: 256 d / steps */
	q = 256U / steps;
	r = 256U % steps;
	for (i = e = v = 0; i < 256; i++)
	{
		fd->step[i] = v;
		v += q;
		e += r;
		if (e >= (unsigned)steps)
		{
			e -= steps;
			v++;
		}
	}
	for (i = first; i <= last; i++)
	{
		const SDL_Color *c = solid != NULL ? solid : &to[i];
		const SDL_Color *p = &from[i];
		unsigned a, b;

#define PART(k, f) \
		a = p->f; b = c->f; \
		fd->at[k][i] = (a << 8) | (a < b ? 0 : 0xFF); \
		fd->by[k][i] = a < b ? fd->step[b - a] : (unsigned)-(int)fd->step[a - b];
		PART(0, r)
		PART(1, g)
		PART(2, b)
#undef PART
	}
	return true;
}

/* A step; pal, the card's colours, gets those from first to last. */
void fgx_fade_step(Uint16 *pal, unsigned first, unsigned last)
{
	__asm_p0 = (char *)fd;
	__asm_w0 = first * 2;
	__asm_w1 = last - first + 1;
	/* X: the entry in at[0]; at[1] 512 on, by[] 1,536 on, out 3,072 on */
	__asm("LDA __asm_w1", "STA _fcc_fpr1",
	    "LDA __asm_p0", "CLC", "ADC __asm_w0", "TAX",
	    "PHB", "SEP #$20", "MX %10", "LDA __asm_p0+2", "PHA", "PLB", "REP #$20", "MX %00",
	    "@fs_l",
	    "LDA |$0000,X", "CLC", "ADC |$0600,X", "STA |$0000,X",
	    "AND #$F000", "LSR", "LSR", "LSR", "LSR", "STA _fcc_fpr0",
	    "LDA |$0200,X", "CLC", "ADC |$0800,X", "STA |$0200,X",
	    "XBA", "AND #$00F0", "ORA _fcc_fpr0", "STA _fcc_fpr0",
	    "LDA |$0400,X", "CLC", "ADC |$0A00,X", "STA |$0400,X",
	    "AND #$F000", "XBA", "LSR", "LSR", "LSR", "LSR", "ORA _fcc_fpr0", "STA |$0C00,X",
	    "INX", "INX", "DEC _fcc_fpr1", "BNE @fs_l",
	    "PLB");
	memcpy(pal + first, fd->out + first, (last - first + 1) * 2);
}
#endif
