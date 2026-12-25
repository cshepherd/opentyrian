/* FGX: the big tables' storage (see fgx_port.h).
 *
 * Every object is cut from a block malloc gives a bank of its own (a request
 * of $F000 or more is a dedicated, bank-aligned block at offset 0), first fit,
 * largest first, so none straddles a bank: pointer arithmetic inside an object
 * then never carries out of its bank (docs/userland-abi.md, B-11).  Storage is
 * zeroed, as the globals it replaces were. */
#include "config.h"
#include "fgx_card.h"
#include "episodes.h"
#include "file.h"
#include "helptext.h"
#include "mtrand.h"
#include "network.h"
#include "palette.h"
#include "shots.h"
#include "sprite.h"
#include "tyrian2.h"
#include "varz.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the pointers fgx_port.h's names stand for that no header declares */
JE_byte (*fgx_mapBuf_p)[15 * 600];
JE_byte (*fgx_picbuf_p)[320 * 200];

void fgx_far_init_game_menu(void);

#define BANK_ROOM 0xFFF0UL     /* what one bank-aligned block offers */
#define MAX_BANKS 16

static char *bank_at[MAX_BANKS];
static unsigned long bank_used[MAX_BANKS];
static int n_banks;
unsigned long fgx_far_bytes;

/* The cells C and assembly pass values in.  With pointers used all over they
 * are in the direct page (src/userland/tyrian/dp.list in FGX), where a pointer
 * is read through without a copy. */
char *fgxd_p0, *fgxd_p1;
int fgxd_w0, fgxd_w1, fgxd_w2;

#undef memcpy

/* Screens, eight bytes to a turn; anything shorter is libc's.  X: from, in
 * the data bank's place; Y: to.  Neither crosses a bank. */
void *fgx_memcpy(void *to, const void *from, unsigned int n)
{
#ifdef TYR_CARD
	if (fgxp_tracking && fgx_page_copy(to, from, n))
		return to;
#endif
	if (n < 0x8000U)
		return memcpy(to, (void *)from, n);
	fgxd_p0 = (char *)to;
	fgxd_p1 = (char *)from;
	fgxd_w0 = n >> 3;
	__asm("LDA fgxd_p0", "STA _fcc_fpr0", "LDA fgxd_p0+2", "STA _fcc_fpr0+2",
	    "LDA fgxd_w0", "STA _fcc_fpr1",
	    "LDX fgxd_p1", "LDY #0",
	    "PHB", "SEP #$20", "MX %10", "LDA fgxd_p1+2", "PHA", "PLB", "REP #$20", "MX %00",
	    "@mc_l",
	    "LDA |$0000,X", "STA [_fcc_fpr0],Y", "INY", "INY",
	    "LDA |$0002,X", "STA [_fcc_fpr0],Y", "INY", "INY",
	    "LDA |$0004,X", "STA [_fcc_fpr0],Y", "INY", "INY",
	    "LDA |$0006,X", "STA [_fcc_fpr0],Y", "INY", "INY",
	    "TXA", "CLC", "ADC #8", "TAX",
	    "DEC _fcc_fpr1", "BNE @mc_l",
	    "PLB");
	if (n & 7)
		memcpy((char *)to + (n & ~7U), (char *)from + (n & ~7U), n & 7);
	return to;
}

void *fgx_far_alloc(unsigned long size)
{
	int b;
	char *p;

	size = (size + 1) & ~1UL;
	for (b = 0; b < n_banks; b++)
		if (bank_used[b] + size <= BANK_ROOM)
			break;
	if (b == n_banks) {
		if (n_banks == MAX_BANKS || size > BANK_ROOM) {
			fprintf(stderr, "fgx_far_alloc: no room for %lu bytes\n", size);
			exit(1);
		}
		bank_at[b] = malloc(BANK_ROOM);
		if (bank_at[b] == NULL) {
			fprintf(stderr, "fgx_far_alloc: no bank (%d in use)\n", n_banks);
			exit(1);
		}
		memset(bank_at[b], 0, BANK_ROOM);
		bank_used[b] = 0;
		n_banks++;
	}
	p = bank_at[b] + (unsigned)bank_used[b];
	bank_used[b] += size;
	fgx_far_bytes += size;
	return p;
}

void fgx_far_init(void)
{
	JE_word *egr;
	int i;

	/* largest first */
	megaData1_p    = fgx_far_alloc(sizeof(megaData1));                  /* 65185 */
	fgx_picbuf_p   = fgx_far_alloc(sizeof(*fgx_picbuf_p));              /* 64000 */
	weapons_p      = fgx_far_alloc(sizeof(weapons));                    /* 62480 */
	megaData2_p    = fgx_far_alloc(sizeof(megaData2));                  /* 33605 */
	megaData2.shapes = fgx_far_alloc(71 * sizeof(struct JE_MegaShape)); /* 47996 */
	megaData3_p    = fgx_far_alloc(sizeof(megaData3));                  /* 36005 */
	megaData3.shapes = fgx_far_alloc(70 * sizeof(struct JE_MegaShape)); /* 47320 */
	enemyDat_p     = fgx_far_alloc(sizeof(enemyDat));                   /* 37444 */
	egr            = fgx_far_alloc((ENEMY_NUM + 1) * 20 * sizeof(JE_word)); /* 34040 */
	eventRec_p     = fgx_far_alloc(sizeof(eventRec));                   /* 30000 */
	palettes       = fgx_far_alloc(23 * sizeof(Palette));               /* 23552 */
	fgx_far_init_game_menu();                                           /* 13352 */
	sprite_table_p = fgx_far_alloc(sizeof(sprite_table));               /* 12112 */
	helpTxt        = fgx_far_alloc(HELPTEXT_HELPTXT_COUNT * sizeof *helpTxt);
	fgx_mapBuf_p   = fgx_far_alloc(sizeof(*fgx_mapBuf_p));
	shipInfo       = fgx_far_alloc(HELPTEXT_SHIPINFO_COUNT * sizeof *shipInfo);
	weaponPort_p   = fgx_far_alloc(sizeof(weaponPort));
	playerShotData_p = fgx_far_alloc(sizeof(playerShotData)
#ifdef TYR_CARD
	    + FGX_SHOT_ROOM     /* fgx_shot_run's, shots.c */
#endif
	    );
	menuInt        = fgx_far_alloc((MENU_MAX + 1) * sizeof *menuInt);
	miscText       = fgx_far_alloc(HELPTEXT_MISCTEXT_COUNT * sizeof *miscText);
	mt_global_p    = fgx_far_alloc(sizeof(mt_global));
	saveFiles_p    = fgx_far_alloc(sizeof(saveFiles));
	explosions_p   = fgx_far_alloc(sizeof(explosions) + 2 * MAX_EXPLOSIONS); /* and FGX_EX_DRAW, tyrian2.c */
	mainMenuHelp   = fgx_far_alloc(HELPTEXT_MAINMENUHELP_COUNT * sizeof *mainMenuHelp);
	enemyShot_p    = fgx_far_alloc(sizeof(enemyShot));
	link_guns      = fgx_far_alloc(LINK_GUNS * sizeof *link_guns);      /* 16384 */

	for (i = 0; i <= ENEMY_NUM; i++)
		enemyDat[i].egraphic = egr + i * 20;
}

/* fileReadExactly for a few bytes, up to 16, that stdio has read already.
 * The arguments are at 6, 10 and 14.  fpr0 the File, then where to; fpr1 the
 * FILE (_cnt, _ptr), fpr2 _ptr, fpr3 how many. */
#undef fileReadExactly
#define AT(n) #n "+fgx_file_read_FRAMESIZE,S"
void fgx_file_read(File *file, void *data, size_t size)
{
	__asm("STZ fgxd_w0",
	    "LDA " AT(16), "BNE @fr_x", "LDA " AT(14), "BEQ @fr_x", "CMP #17", "BCS @fr_x", "STA _fcc_fpr3",
	    "LDA " AT(6), "STA _fcc_fpr0", "LDA " AT(8), "STA _fcc_fpr0+2",
	    "LDY #6", "LDA [_fcc_fpr0],Y", "AND #$00FF", "BNE @fr_x",
	    "LDA [_fcc_fpr0]", "STA _fcc_fpr1", "LDY #2", "LDA [_fcc_fpr0],Y", "STA _fcc_fpr1+2",
	    "LDA [_fcc_fpr1]", "BMI @fr_x", "CMP _fcc_fpr3", "BCC @fr_x",
	    "SBC _fcc_fpr3", "STA [_fcc_fpr1]",
	    "INY", "INY", "LDA [_fcc_fpr1],Y", "STA _fcc_fpr2+2",
	    "DEY", "DEY", "LDA [_fcc_fpr1],Y", "STA _fcc_fpr2",
	    "CLC", "ADC _fcc_fpr3", "STA [_fcc_fpr1],Y",
	    "LDA " AT(10), "STA _fcc_fpr0", "LDA " AT(12), "STA _fcc_fpr0+2",
	    "SEP #$20", "MX %10", "LDY #0",
	    "@fr_l", "LDA [_fcc_fpr2],Y", "STA [_fcc_fpr0],Y", "INY", "CPY _fcc_fpr3", "BCC @fr_l",
	    "REP #$20", "MX %00", "INC fgxd_w0",
	    "@fr_x");
	if (!fgxd_w0)
	{
		fileReadExactly(file, data, size);
		NETWORK_LOADING();
	}
}
