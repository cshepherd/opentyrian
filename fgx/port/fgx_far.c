/* FGX: the big tables' storage (see fgx_port.h).
 *
 * Every object is cut from a block malloc gives a bank of its own (a request
 * of $F000 or more is a dedicated, bank-aligned block at offset 0), first fit,
 * largest first, so none straddles a bank: pointer arithmetic inside an object
 * then never carries out of its bank (docs/userland-abi.md, B-11).  Storage is
 * zeroed, as the globals it replaces were. */
#include "config.h"
#include "episodes.h"
#include "helptext.h"
#include "mtrand.h"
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
void fgx_far_init_starlib(void);

#define BANK_ROOM 0xFFF0UL     /* what one bank-aligned block offers */
#define MAX_BANKS 16

static char *bank_at[MAX_BANKS];
static unsigned long bank_used[MAX_BANKS];
static int n_banks;
unsigned long fgx_far_bytes;

#undef memcpy
extern char *__asm_p0, *__asm_p1;
extern int __asm_w0;

/* Screens, eight bytes to a turn; anything shorter is libc's.  X: from, in
 * the data bank's place; Y: to.  Neither crosses a bank. */
void *fgx_memcpy(void *to, const void *from, unsigned int n)
{
	if (n < 0x8000U)
		return memcpy(to, (void *)from, n);
	__asm_p0 = (char *)to;
	__asm_p1 = (char *)from;
	__asm_w0 = n >> 3;
	__asm("LDA __asm_p0", "STA _fcc_fpr0", "LDA __asm_p0+2", "STA _fcc_fpr0+2",
	    "LDA __asm_w0", "STA _fcc_fpr1",
	    "LDX __asm_p1", "LDY #0",
	    "PHB", "SEP #$20", "MX %10", "LDA __asm_p1+2", "PHA", "PLB", "REP #$20", "MX %00",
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
	fgx_far_init_starlib();                                             /* 10000 */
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

	for (i = 0; i <= ENEMY_NUM; i++)
		enemyDat[i].egraphic = egr + i * 20;
}
