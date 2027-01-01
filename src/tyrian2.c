/*
 * OpenTyrian: A modern cross-platform port of Tyrian
 * Copyright (C) The OpenTyrian Development Team
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 */
#include "trace.h"
#if defined(TYR_TRACE) || defined(TYR_TIMING)
#define TRACE_OR_AUTODEMO || trace_autodemo
#else
#define TRACE_OR_AUTODEMO
#endif
#include "tyrian2.h"
#if defined(__FGX__) && defined(TYR_CARD)
#include "fgx_card.h"
static bool pause_waits;  // a pause asked for, until the tick is drawn
#endif

#include "animlib.h"
#include "backgrnd.h"
#include "demo.h"
#include "episodes.h"
#include "file.h"
#include "font.h"
#include "fonthand.h"
#include "game_menu.h"
#include "joystick.h"
#include "keyboard.h"
#include "lds_play.h"
#include "logging.h"
#include "loudness.h"
#include "lvllib.h"
#include "menus.h"
#include "mainint.h"
#include "mouse.h"
#include "mtrand.h"
#include "musmast.h"
#include "network.h"
#include "nortsong.h"
#include "opentyr.h"
#include "params.h"
#include "pcxload.h"
#include "pcxmast.h"
#include "picload.h"
#include "shots.h"
#include "sprite.h"
#include "vga256d.h"
#include "video.h"

#include <assert.h>
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

inline static void blit_enemy(SDL_Surface *surface, const struct JE_SingleEnemyType *e, signed int x_offset, signed int y_offset, signed int sprite_offset);

boss_bar_t boss_bar[2];

/* Level Event Data */
JE_boolean quit, loadLevelOk;

struct JE_EventRecType eventRec[EVENT_MAXIMUM]; /* [1..eventMaximum] */
JE_word levelEnemyMax;
JE_word levelEnemyFrequency;
JE_word levelEnemy[40]; /* [1..40] */

char tempStr[31];

/* Data used for ItemScreen procedure to indicate items available */
JE_byte itemAvail[9][10]; /* [1..9, 1..10] */
JE_byte itemAvailMax[9]; /* [1..9] */

inline static void blit_enemy(SDL_Surface *surface, const struct JE_SingleEnemyType *e, signed int x_offset, signed int y_offset, signed int sprite_offset)
{
#if defined(__FGX__) && defined(TYR_NODRAW) && !defined(TYR_CARD)
	return;  /* FGX timing: Phase 0 B.3's headless tick -- pixels only, no state */
#endif
	if (e->sprite2s == NULL)
		return;
	
	const int x = e->ex + x_offset + tempMapXOfs,
	          y = e->ey + y_offset;
	const unsigned int index = e->egr[e->enemycycle - 1] + sprite_offset;

	if (e->filter != 0)
		blit_sprite2_filter(surface, x, y, *e->sprite2s, index, e->filter);
	else
		blit_sprite2(surface, x, y, *e->sprite2s, index);
}

#ifdef __FGX__
/* i = the first of array[i..end-1] (bytes, in the data bank) that the last
 * arguments, given its value, leave for @L_o; else end: what a loop over
 * mostly unused slots spends its
 * time on.  L makes the labels the caller's own. */
extern int fgxd_w0, fgxd_w1;
#define FGX_SCAN(L, i, array, end, ...) \
	fgxd_w0 = (i); \
	fgxd_w1 = (end); \
	__asm("LDX fgxd_w0", "SEP #$20", "MX %10", \
	    "@" #L "_l", "CPX fgxd_w1", "BCS @" #L "_o", \
	    "LDA " #array ",X", __VA_ARGS__, \
	    "INX", "BNE @" #L "_l", \
	    "@" #L "_o", "REP #$20", "MX %00", "STX fgxd_w0"); \
	(i) = fgxd_w0
#endif

#if defined(__FGX__) && defined(TYR_CARD)
/* JE_drawEnemy's enemies from *i to end - 1, in assembly, until one needs its
 * C: 0, there are no more; 1, *i is all C's, nothing of it done yet, for it
 * speeds up at random, is iced, or has a picture that is not on the card; 3,
 * *i fires or launches this tick, and is done but for that.  The others are
 * drawn as blit_enemy and blit_sprite2 do, and moved as below.  The fields are
 * at fcc's offsets, checked by fgx_check_enemy_layout().
 *
 * The stack pointer is in the card's table meanwhile (fgx_card.h): an entry is
 * four pushes.
 *
 * _fcc_fpr0: the sheet's tiles; 1: the stack pointer to go back to; 2: the
 * place; 3: the
 * picture and aniactive to be; 4, 5: tiles; 6: the mode, the sheet; 7: the
 * sheet's slots, the index, then which pair is being drawn.  X: the enemy,
 * in the data bank.  The bounds are taken to be within 32,000 of the
 * screen.  No BRA in it: stack_check.py would lose the width of A. */
extern char *fgxd_p0, *fgxd_p1;
extern int fgxd_w2;
int fgx_ed_key[8], fgx_ed_lo[8], fgx_ed_hi[8];     /* sheets, by Sprite2_array */
unsigned int fgx_ed_slots[8];

/* the sheet of enemy i noted; false if there is none to draw from */
static bool fgx_enemy_sheet(int i)
{
	const Sprite2_array *const s = enemy[i].sprite2s;
	unsigned int slots;
	unsigned long t;

	if (s == NULL || s->data == NULL ||
	    ((unsigned long)s >> 16) != ((unsigned long)(const char *)enemy >> 16))
		return false;
	t = (unsigned long)fgx_card_sheet(*s, &slots);
	if (t == 0)
		return false;
	for (i = 0; i < 7 && fgx_ed_key[i] != 0; i++)
		;
	fgx_ed_key[i] = (int)(unsigned int)(unsigned long)s;
	fgx_ed_lo[i] = (int)(unsigned int)t;
	fgx_ed_hi[i] = (int)(unsigned int)(t >> 16);
	fgx_ed_slots[i] = slots;
	return true;
}

static int fgx_enemies(int *i, int end)
{
	if (!fgx_card_on || VGAScreen != game_screen)
		return 1;
	if (!fgx_ed_valid)
		memset(fgx_ed_key, 0, sizeof(fgx_ed_key));
	fgx_ed_valid = true;
	fgxd_w0 = *i;
	do
	{
		fgxd_w1 = end;
		__asm(
		    "TSC",
		    "STA _fcc_fpr1",
		    "LDA fgxc_p",
		    "DEC",
		    "TCS ; fccstk away",
		    "STZ _fcc_fpr6+2",
		    /* the next slot in use; four at a time, so up to three past the end are read */
		    "@ed_lp",
		    "LDX fgxd_w0",
		    "SEP #$20",
		    "MX %10",
		    "LDA #1",
		    "@ed_s",
		    "CPX fgxd_w1",
		    "BCS @ed_done8",
		    "CMP enemyAvail,X",
		    "BNE @ed_f",
		    "CMP enemyAvail+1,X",
		    "BNE @ed_f1",
		    "CMP enemyAvail+2,X",
		    "BNE @ed_f2",
		    "CMP enemyAvail+3,X",
		    "BNE @ed_f3",
		    "INX",
		    "INX",
		    "INX",
		    "INX",
		    "BNE @ed_s",
		    "@ed_f3",
		    "INX",
		    "@ed_f2",
		    "INX",
		    "@ed_f1",
		    "INX",
		    "CPX fgxd_w1",
		    "BCC @ed_f",
		    "@ed_done8",
		    "REP #$20",
		    "MX %00",
		    "LDX fgxd_w1",
		    "STX fgxd_w0",
		    "LDY #0",
		    "BRL @ed_out",
		    "@ed_bail",
		    "LDY #1",
		    "BRL @ed_out",
		    "@ed_f",
		    "REP #$20",
		    "MX %00",
		    "STX fgxd_w0",
		    /* i * 138 = ((i * 16 + i) * 4 + i) * 2 */
		    "TXA",
		    "ASL",
		    "ASL",
		    "ASL",
		    "ASL",
		    "ADC fgxd_w0",
		    "ASL",
		    "ASL",
		    "ADC fgxd_w0",
		    "ASL",
		    "ADC #enemy",
		    "TAX",
		    /* what is all C's: it speeds up at random, or is iced */
		    "LDA |$006D,X",
		    "BNE @ed_bail",
		    "LDA |$007C,X",
		    "AND #$00FF",
		    "BNE @ed_bail",
		    "BEQ @ed_c3",              /* always */
		    "@ed_bailb",
		    "LDY #1",
		    "BRL @ed_out",
		    "@ed_c3",
		    "LDA tempMapXOfs",
		    "STA |$0076,X",
		    "CLC",
		    "ADC |$0002,X",
		    "STA _fcc_fpr2",
		    "CLC",
		    "ADC #28",
		    "CMP #328",
		    "BCC @ed_vis",
		    "BRL @ed_move",
		    /* on the screen: the next picture, not stored until nothing can stop it */
		    "@ed_vis",
		    "LDA |$0015,X",
		    "AND #$00FF",
		    "STA _fcc_fpr3",
		    "LDA |$0042,X",
		    "STA _fcc_fpr3+2",
		    "AND #$00FF",
		    "CMP #1",
		    "BNE @ed_a",
		    "SEP #$20",
		    "MX %10",
		    "LDA _fcc_fpr3",
		    "INC",
		    "CMP |$0043,X",
		    "BEQ @ed_amax",
		    "CMP |$0016,X",
		    "BEQ @ed_ast",
		    "BCC @ed_ast",
		    "LDA |$005A,X",
		    "SEC",
		    "BCS @ed_ast",
		    "@ed_amax",
		    "STA _fcc_fpr3",
		    "LDA |$0044,X",
		    "STA _fcc_fpr3+2",
		    "LDA _fcc_fpr3",
		    "@ed_ast",
		    "STA _fcc_fpr3",
		    "REP #$20",
		    "MX %00",
		    "@ed_a",
		    "TXA",
		    "CLC",
		    "ADC _fcc_fpr3",
		    "ADC _fcc_fpr3",
		    "TAY",
		    "LDA |$0016,Y",
		    "CMP #999",
		    "BEQ @ed_bailb",
		    "STA _fcc_fpr7+2",
		    /* its sheet, the last one's as a rule */
		    "LDA |$0046,X",
		    "BEQ @ed_bailb",
		    "CMP _fcc_fpr6+2",
		    "BEQ @ed_sh",
		    "LDY #14",
		    "@ed_d",
		    "CMP fgx_ed_key,Y",
		    "BEQ @ed_dg",
		    "DEY",
		    "DEY",
		    "BPL @ed_d",
		    "LDY #2",
		    "BRL @ed_out",
		    "@ed_dg",
		    "STA _fcc_fpr6+2",
		    "LDA fgx_ed_lo,Y",
		    "STA _fcc_fpr0",
		    "LDA fgx_ed_hi,Y",
		    "STA _fcc_fpr0+2",
		    "LDA fgx_ed_slots,Y",
		    "STA _fcc_fpr7",
		    "@ed_sh",
		    "LDA fgxc_n",
		    "CMP #252",
		    "BCS @ed_bailc",
		    "STZ _fcc_fpr6",
		    "LDA |$0061,X",
		    "AND #$00FF",
		    "BEQ @ed_m",
		    /* FGXC_F's recolour byte (fgx_card.c) */
		    "AND #$0001",
		    "ASL",
		    "ASL",
		    "STA _fcc_fpr6",
		    "LDA |$0061,X",
		    "AND #$00F8",
		    "ORA _fcc_fpr6",
		    "ORA #$0003",
		    "XBA",
		    "STA _fcc_fpr6",
		    "@ed_m",
		    "LDA |$0040,X",
		    "AND #$00FF",
		    "CMP #1",
		    "BEQ @ed_big",
		    /* one sprite, for y > -13 */
		    "LDA _fcc_fpr7+2",
		    "BEQ @ed_bailc",
		    "ASL",
		    "CMP _fcc_fpr7",
		    "BCS @ed_bailc",
		    "ASL",
		    "TAY",
		    "LDA [_fcc_fpr0],Y",
		    "BEQ @ed_bailc",
		    "STA _fcc_fpr4",
		    "LDA |$0004,X",
		    "CLC",
		    "ADC #12",
		    "BMI @ed_drawn1",
		    "CLC",
		    "ADC #68",
		    "TAY",
		    "INC fgxc_n",
		    "LDA _fcc_fpr6",
		    "BIT _fcc_fpr4",
		    "BPL *+5",
		    "ORA #$0010",
		    "PHA",
		    "LDA _fcc_fpr4",
		    "ORA fgxc_show",
		    "PHA",
		    "PHY",
		    "LDA _fcc_fpr2",
		    "CLC",
		    "ADC #136",
		    "PHA",
		    "@ed_drawn1",
		    "BRL @ed_drawn",
		    "@ed_bailc",
		    "LDY #1",
		    "BRL @ed_out",
		    /* four: index, + 1 over + 19, + 20 */
		    "@ed_big",
		    "LDA _fcc_fpr7+2",
		    "BEQ @ed_bailc",
		    "CLC",
		    "ADC #20",
		    "ASL",
		    "CMP _fcc_fpr7",
		    "BCS @ed_bailc",
		    "LDA _fcc_fpr7+2",
		    "ASL",
		    "ASL",
		    "TAY",
		    "LDA [_fcc_fpr0],Y",
		    "BEQ @ed_bailc",
		    "STA _fcc_fpr4",
		    "INY",
		    "INY",
		    "INY",
		    "INY",
		    "LDA [_fcc_fpr0],Y",
		    "BEQ @ed_bailc",
		    "STA _fcc_fpr4+2",
		    "TYA",
		    "CLC",
		    "ADC #72",
		    "TAY",
		    "LDA [_fcc_fpr0],Y",
		    "BEQ @ed_bailc",
		    "STA _fcc_fpr5",
		    "INY",
		    "INY",
		    "INY",
		    "INY",
		    "LDA [_fcc_fpr0],Y",
		    "BEQ @ed_bailc",
		    "STA _fcc_fpr5+2",
		    /* the upper two for y > -13, the lower for -26 < y < 182 */
		    "STZ _fcc_fpr7+2",
		    "LDA |$0004,X",
		    "CLC",
		    "ADC #12",
		    "BMI @ed_low",
		    "CLC",
		    "ADC #61",
		    "@ed_two",
		    "TAY",
		    "INC fgxc_n",
		    "INC fgxc_n",
		    "LDA _fcc_fpr6",
		    "BIT _fcc_fpr4",
		    "BPL *+5",
		    "ORA #$0010",
		    "PHA",
		    "LDA _fcc_fpr4",
		    "ORA fgxc_show",
		    "PHA",
		    "PHY",
		    "LDA _fcc_fpr2",
		    "CLC",
		    "ADC #130",
		    "PHA",
		    "LDA _fcc_fpr6",
		    "BIT _fcc_fpr4+2",
		    "BPL *+5",
		    "ORA #$0010",
		    "PHA",
		    "LDA _fcc_fpr4+2",
		    "ORA fgxc_show",
		    "PHA",
		    "PHY",
		    "LDA _fcc_fpr2",
		    "CLC",
		    "ADC #142",
		    "PHA",
		    "LDA _fcc_fpr7+2",
		    "BNE @ed_drawn",
		    "@ed_low",
		    "INC _fcc_fpr7+2",
		    "LDA |$0004,X",
		    "CLC",
		    "ADC #25",
		    "CMP #207",
		    "BCS @ed_drawn",
		    "LDY _fcc_fpr5",
		    "STY _fcc_fpr4",
		    "LDY _fcc_fpr5+2",
		    "STY _fcc_fpr4+2",
		    "ADC #62",
		    "BNE @ed_two",
		    "@ed_drawn",
		    "SEP #$20",
		    "MX %10",
		    "LDA _fcc_fpr3",
		    "STA |$0015,X",
		    "LDA _fcc_fpr3+2",
		    "STA |$0042,X",
		    "STZ |$0061,X",
		    "REP #$20",
		    "MX %00",
		    /* excc, eycc: at --exccw <= 0 exc gains exccadd, and at exrev it turns */
		    "@ed_move",
		    "LDA |$000A,X",
		    "BNE *+5",
		    "BRL @ed_v",
		    "SEP #$20",
		    "MX %10",
		    "LDA |$000A,X",
		    "BEQ @ed_v1",
		    "DEC |$000C,X",
		    "BEQ @ed_tx",
		    "BPL @ed_v1",
		    "@ed_tx",
		    "LDA |$0006,X",
		    "CMP |$004A,X",
		    "BEQ @ed_fx",
		    "CLC",
		    "ADC |$004C,X",
		    "STA |$0006,X",
		    "LDA |$0050,X",
		    "STA |$000C,X",
		    "LDA |$0006,X",
		    "CMP |$004A,X",
		    "BNE @ed_v1",
		    "@ed_fx",
		    "LDA #0",
		    "SEC",
		    "SBC |$000A,X",
		    "STA |$000A,X",
		    "LDA #0",
		    "SEC",
		    "SBC |$004A,X",
		    "STA |$004A,X",
		    "LDA #0",
		    "SEC",
		    "SBC |$004C,X",
		    "STA |$004C,X",
		    "LDA #0",
		    "SBC |$004D,X",
		    "STA |$004D,X",
		    "@ed_v1",
		    "LDA |$000B,X",
		    "BEQ @ed_v2",
		    "DEC |$000D,X",
		    "BEQ @ed_ty",
		    "BPL @ed_v2",
		    "@ed_ty",
		    "LDA |$0007,X",
		    "CMP |$004B,X",
		    "BEQ @ed_fy",
		    "CLC",
		    "ADC |$004E,X",
		    "STA |$0007,X",
		    "LDA |$0051,X",
		    "STA |$000D,X",
		    "LDA |$0007,X",
		    "CMP |$004B,X",
		    "BNE @ed_v2",
		    "@ed_fy",
		    "LDA #0",
		    "SEC",
		    "SBC |$000B,X",
		    "STA |$000B,X",
		    "LDA #0",
		    "SEC",
		    "SBC |$004B,X",
		    "STA |$004B,X",
		    "LDA #0",
		    "SEC",
		    "SBC |$004E,X",
		    "STA |$004E,X",
		    "LDA #0",
		    "SBC |$004F,X",
		    "STA |$004F,X",
		    "@ed_v2",
		    "REP #$20",
		    "MX %00",
		    "@ed_v",
		    "LDA |$0004,X",
		    "CLC",
		    "ADC |$0064,X",
		    "STA |$0004,X",
		    "LDA |$0006,X",
		    "AND #$00FF",
		    "EOR #$0080",
		    "SEC",
		    "SBC #$0080",
		    "CLC",
		    "ADC |$0002,X",
		    "STA |$0002,X",
		    "CLC",
		    "ADC #80",
		    "CMP #421",
		    "BCS @ed_gone",
		    "LDA |$0007,X",
		    "AND #$00FF",
		    "EOR #$0080",
		    "SEC",
		    "SBC #$0080",
		    "CLC",
		    "ADC |$0004,X",
		    "STA |$0004,X",
		    "CLC",
		    "ADC #112",
		    "CMP #303",
		    "BCC @ed_still",
		    "@ed_gone",
		    "LDX fgxd_w0",
		    "SEP #$20",
		    "MX %10",
		    "LDA #1",
		    "STA enemyAvail,X",
		    "REP #$20",
		    "MX %00",
		    "BRL @ed_next",
		    /* the bounds: ex <= min || ex >= max turns it back */
		    "@ed_still",
		    "LDA |$007E,X",
		    "SEC",
		    "SBC |$0002,X",
		    "BPL @ed_bx",
		    "LDA |$0002,X",
		    "SEC",
		    "SBC |$0080,X",
		    "BMI @ed_by",
		    "@ed_bx",
		    "SEP #$20",
		    "MX %10",
		    "LDA #0",
		    "SEC",
		    "SBC |$0006,X",
		    "STA |$0006,X",
		    "REP #$20",
		    "MX %00",
		    "@ed_by",
		    "LDA |$0082,X",
		    "SEC",
		    "SBC |$0004,X",
		    "BPL @ed_by1",
		    "LDA |$0004,X",
		    "SEC",
		    "SBC |$0084,X",
		    "BMI @ed_sc",
		    "@ed_by1",
		    "SEP #$20",
		    "MX %10",
		    "LDA #0",
		    "SEC",
		    "SBC |$0007,X",
		    "STA |$0007,X",
		    "REP #$20",
		    "MX %00",
		    "@ed_sc",
		    "LDA |$0078,X",
		    "AND #$00FF",
		    "BEQ @ed_bm",
		    "LDA |$0002,X",
		    "CLC",
		    "ADC #5",
		    "BPL @ed_sc1",
		    "INC |$0002,X",
		    "@ed_sc1",
		    "LDA #245",
		    "SEC",
		    "SBC |$0002,X",
		    "BPL @ed_bm",
		    "DEC |$0002,X",
		    "@ed_bm",
		    "LDA |$0004,X",
		    "CLC",
		    "ADC tempBackMove",
		    "STA |$0004,X",
		    "LDA |$0002,X",
		    "CLC",
		    "ADC #23",
		    "CMP #319",
		    "BCS @ed_next9",
		    "SEP #$20",
		    "MX %10",
		    "LDA |$0058,X",
		    "STA temp",
		    "LDA |$0056,X",
		    "CMP #1",
		    "BEQ @ed_next9",
		    "REP #$20",
		    "MX %00",
		    "INC enemyOnScreen",
		    /* does it fire or launch now?  Then the shots are C's, none counted yet */
		    "LDA |$0066,X",
		    "ORA |$0067,X",
		    "BEQ @ed_g3",
		    "SEP #$20",
		    "MX %10",
		    "LDA |$0066,X",
		    "BEQ @ed_g0",
		    "LDA |$000F,X",
		    "CMP #1",
		    "BNE @ed_g0",
		    "LDA |$006F,X",
		    "BNE @ed_fire",
		    "@ed_g0",
		    "LDA |$0067,X",
		    "BEQ @ed_g1",
		    "LDA |$0010,X",
		    "CMP #1",
		    "BNE @ed_g1",
		    "LDA |$0070,X",
		    "BNE @ed_fire",
		    "@ed_g1",
		    "LDA |$0068,X",
		    "BEQ @ed_g2",
		    "LDA |$0011,X",
		    "CMP #1",
		    "BNE @ed_g2",
		    "LDA |$0071,X",
		    "BNE @ed_fire",
		    "@ed_g2",
		    "REP #$20",
		    "MX %00",
		    "@ed_g3",
		    "LDA |$006C,X",
		    "AND #$00FF",
		    "BEQ @ed_g4",
		    "LDA |$0069,X",
		    "AND #$00FF",
		    "CMP #1",
		    "BNE @ed_g4",
		    "@ed_fire",
		    "REP #$20",
		    "MX %00",
		    "LDY #3",
		    "BRL @ed_out",
		    "@ed_next9",
		    "REP #$20",
		    "MX %00",
		    "BRL @ed_next",
		    "@ed_g4",
		    "LDA |$0066,X",
		    "ORA |$0067,X",
		    "BEQ @ed_l",
		    "SEP #$20",
		    "MX %10",
		    "LDA |$0068,X",
		    "BEQ @ed_w2",
		    "LDA |$0071,X",
		    "STA temp3",
		    "DEC |$0011,X",
		    "@ed_w2",
		    "LDA |$0067,X",
		    "BEQ @ed_w1",
		    "LDA |$0070,X",
		    "STA temp3",
		    "DEC |$0010,X",
		    "@ed_w1",
		    "LDA |$0066,X",
		    "BEQ @ed_w0",
		    "LDA |$006F,X",
		    "STA temp3",
		    "DEC |$000F,X",
		    "@ed_w0",
		    "REP #$20",
		    "MX %00",
		    "@ed_l",
		    "SEP #$20",
		    "MX %10",
		    "LDA |$006C,X",
		    "BEQ @ed_next8",
		    "DEC |$0069,X",
		    "@ed_next8",
		    "REP #$20",
		    "MX %00",
		    "@ed_next",
		    "INC fgxd_w0",
		    "BRL @ed_lp",
		    "@ed_out",
		    "STY fgxd_w2",
		    "TSC",
		    "INC",
		    "STA fgxc_p",
		    "LDA _fcc_fpr1",
		    "TCS ; fccstk back"
		);
		*i = fgxd_w0;
		if (fgxd_w2 != 2)
			return fgxd_w2;
	} while (fgx_enemy_sheet(*i) && ((fgxd_w0 = *i), true));
	return 1;
}
#endif

#if defined(__FGX__) && defined(TYR_CARD)
/* JE_drawEnemy's loop, from the enemy fgx_enemies() stopped at.  Apart from it
 * because it keeps sixteen words in registers, which saving and putting back
 * takes as long as four enemies, and most calls never get here. */
static void fgx_draw_enemies(int i, const int enemyOffset, int fgx_how)
{
	for (; fgx_how != 0; i++, fgx_how = i < enemyOffset ? fgx_enemies(&i, enemyOffset) : 0)
	{
#else
void JE_drawEnemy(int enemyOffset) // actually does a whole lot more than just drawing
{
	TRACE(trace_ev("ENEMYGRP %d", enemyOffset));
	player[0].x -= 25;

	for (int i = enemyOffset - 25; i < enemyOffset; i++)
	{
#endif
#ifdef __FGX__
		FGX_SCAN(sd, i, enemyAvail, enemyOffset, "CMP #1", "BNE @sd_o");
		if (i >= enemyOffset)
			break;
#endif
		if (enemyAvail[i] != 1)
		{
			/* One pointer for the enemy: fcc rebuilt &enemy[i] (i * 138)
			 * for every field read and written (Phase 0 B.4). */
			struct JE_SingleEnemyType *const ei = &enemy[i];

#if defined(__FGX__) && defined(TYR_CARD)
			if (fgx_how == 3)
				goto fgx_enemy_fires;
#endif

			ei->mapoffset = tempMapXOfs;

			if (ei->xaccel && ei->xaccel - 89u > mt_rand() % 11)
			{
				if (player[0].x > ei->ex)
				{
					if (ei->exc < ei->xaccel - 89)
						ei->exc++;
				}
				else
				{
					if (ei->exc >= 0 || -ei->exc < ei->xaccel - 89)
						ei->exc--;
				}
			}

			if (ei->yaccel && ei->yaccel - 89u > mt_rand() % 11)
			{
				if (player[0].y > ei->ey)
				{
					if (ei->eyc < ei->yaccel - 89)
						ei->eyc++;
				}
				else
				{
					if (ei->eyc >= 0 || -ei->eyc < ei->yaccel - 89)
						ei->eyc--;
				}
			}

 			if (ei->ex + (int)tempMapXOfs > -29 && ei->ex + (int)tempMapXOfs < 300)
			{
				if (ei->aniactive == 1)
				{
					ei->enemycycle++;

					if (ei->enemycycle == ei->animax)
						ei->aniactive = ei->aniwhenfire;
					else if (ei->enemycycle > ei->ani)
						ei->enemycycle = ei->animin;
				}

				if (ei->egr[ei->enemycycle - 1] == 999)
					goto enemy_gone;

				if (ei->size == 1) // 2x2 enemy
				{
					if (ei->ey > -13)
					{
						blit_enemy(VGAScreen, ei, -6, -7, 0);
						blit_enemy(VGAScreen, ei,  6, -7, 1);
					}
					if (ei->ey > -26 && ei->ey < 182)
					{
						blit_enemy(VGAScreen, ei, -6,  7, 19);
						blit_enemy(VGAScreen, ei,  6,  7, 20);
					}
				}
				else
				{
					if (ei->ey > -13)
						blit_enemy(VGAScreen, ei, 0, 0, 0);
				}

				ei->filter = 0;
			}

			if (ei->excc)
			{
				if (--ei->exccw <= 0)
				{
					if (ei->exc == ei->exrev)
					{
						ei->excc = -ei->excc;
						ei->exrev = -ei->exrev;
						ei->exccadd = -ei->exccadd;
					}
					else
					{
						ei->exc += ei->exccadd;
						ei->exccw = ei->exccwmax;
						if (ei->exc == ei->exrev)
						{
							ei->excc = -ei->excc;
							ei->exrev = -ei->exrev;
							ei->exccadd = -ei->exccadd;
						}
					}
				}
			}

			if (ei->eycc)
			{
				if (--ei->eyccw <= 0)
				{
					if (ei->eyc == ei->eyrev)
					{
						ei->eycc = -ei->eycc;
						ei->eyrev = -ei->eyrev;
						ei->eyccadd = -ei->eyccadd;
					}
					else
					{
						ei->eyc += ei->eyccadd;
						ei->eyccw = ei->eyccwmax;
						if (ei->eyc == ei->eyrev)
						{
							ei->eycc = -ei->eycc;
							ei->eyrev = -ei->eyrev;
							ei->eyccadd = -ei->eyccadd;
						}
					}
				}
			}

			ei->ey += ei->fixedmovey;

			ei->ex += ei->exc;
			if (ei->ex < -80 || ei->ex > 340)
				goto enemy_gone;

			ei->ey += ei->eyc;
			if (ei->ey < -112 || ei->ey > 190)
				goto enemy_gone;

			goto enemy_still_exists;

enemy_gone:
			/* ei->egr[10] &= 0x00ff; <MXD> madness? */
			enemyAvail[i] = 1;
			goto draw_enemy_end;

enemy_still_exists:

			/*X bounce*/
			if (ei->ex <= ei->xminbounce || ei->ex >= ei->xmaxbounce)
				ei->exc = -ei->exc;

			/*Y bounce*/
			if (ei->ey <= ei->yminbounce || ei->ey >= ei->ymaxbounce)
				ei->eyc = -ei->eyc;

			/* Evalue != 0 - score item at boundary */
			if (ei->scoreitem)
			{
				if (ei->ex < -5)
					ei->ex++;
				if (ei->ex > 245)
					ei->ex--;
			}

			ei->ey += tempBackMove;

			if (ei->ex <= -24 || ei->ex >= 296)
				goto draw_enemy_end;

#if defined(__FGX__) && defined(TYR_CARD)
fgx_enemy_fires: ;
#endif
			JE_integer tempX = ei->ex;
			JE_integer tempY = ei->ey;

			temp = ei->enemytype;

			/* Enemy Shots */
#if defined(__FGX__) && defined(TYR_CARD)
			if (fgx_how != 3)
			{
#endif
			if (ei->edamaged == 1)
				goto draw_enemy_end;

			enemyOnScreen++;

			if (ei->iced)
			{
				ei->iced--;
				if (ei->enemyground != 0)
				{
					ei->filter = 0x09;
				}
				goto draw_enemy_end;
			}
#if defined(__FGX__) && defined(TYR_CARD)
			}
#endif

			for (int j = 3; j > 0; j--)
			{
				if (ei->freq[j-1])
				{
					temp3 = ei->tur[j-1];

					if (--ei->eshotwait[j-1] == 0 && temp3)
					{
						ei->eshotwait[j-1] = ei->freq[j-1];
						if (difficultyLevel > DIFFICULTY_NORMAL)
						{
							ei->eshotwait[j-1] = (ei->eshotwait[j-1] / 2) + 1;
							if (difficultyLevel > DIFFICULTY_MANIACAL)
								ei->eshotwait[j-1] = (ei->eshotwait[j-1] / 2) + 1;
						}

						if (galagaMode && (ei->eyc == 0 || (mt_rand() % 400) >= galagaShotFreq))
							goto draw_enemy_end;

						switch (temp3)
						{
						case 252: /* Savara Boss DualMissile */
							if (ei->ey > 20)
							{
								JE_setupExplosion(tempX - 8 + tempMapXOfs, tempY - 20 - backMove * 8, -2, 6, false, false);
								JE_setupExplosion(tempX + 4 + tempMapXOfs, tempY - 20 - backMove * 8, -2, 6, false, false);
							}
							break;
						case 251:; /* Suck-O-Magnet */
							const JE_integer attraction = 4 - (abs(player[0].x - tempX) + abs(player[0].y - tempY)) / 100;
							if (attraction > 0)
								player[0].x_velocity += (player[0].x > tempX) ? -attraction : attraction;
							break;
						case 253: /* Left ShortRange Magnet */
							if (abs(player[0].x + 25 - 14 - tempX) < 24 && abs(player[0].y - tempY) < 28)
							{
								player[0].x_velocity += 2;
							}
							if (twoPlayerMode &&
							   (abs(player[1].x - 14 - tempX) < 24 && abs(player[1].y - tempY) < 28))
							{
								player[1].x_velocity += 2;
							}
							break;
						case 254: /* Left ShortRange Magnet */
							if (abs(player[0].x + 25 - 14 - tempX) < 24 && abs(player[0].y - tempY) < 28)
							{
								player[0].x_velocity -= 2;
							}
							if (twoPlayerMode &&
							   (abs(player[1].x - 14 - tempX) < 24 && abs(player[1].y - tempY) < 28))
							{
								player[1].x_velocity -= 2;
							}
							break;
						case 255: /* Magneto RePulse!! */
							if (difficultyLevel != DIFFICULTY_EASY) /*DIF*/
							{
								if (j == 3)
								{
									ei->filter = 0x70;
								}
								else
								{
									const JE_integer repulsion = 4 - (abs(player[0].x - tempX) + abs(player[0].y - tempY)) / 20;
									if (repulsion > 0)
										player[0].x_velocity += (player[0].x > tempX) ? repulsion : -repulsion;
								}
							}
							break;
						default:
						/*Rot*/
							for (int tempCount = weapons[temp3].multi; tempCount > 0; tempCount--)
							{
								for (b = 0; b < ENEMY_SHOT_MAX; b++)
								{
									if (enemyShotAvail[b] == 1)
										break;
								}
								if (b == ENEMY_SHOT_MAX)
									goto draw_enemy_end;

								enemyShotAvail[b] = !enemyShotAvail[b];

								if (weapons[temp3].sound > 0)
								{
									do
									{
										temp = mt_rand() % 8;
									} while (temp == 3);
									soundQueue[temp] = weapons[temp3].sound;
								}

								if (ei->aniactive == 2)
									ei->aniactive = 1;

								if (++ei->eshotmultipos[j-1] > weapons[temp3].max)
									ei->eshotmultipos[j-1] = 1;

								int tempPos = ei->eshotmultipos[j-1] - 1;

								if (j == 1)
									temp2 = 4;

								enemyShot[b].sx = tempX + weapons[temp3].bx[tempPos] + tempMapXOfs;
								enemyShot[b].sy = tempY + weapons[temp3].by[tempPos];
								enemyShot[b].sdmg = weapons[temp3].attack[tempPos];
								enemyShot[b].tx = weapons[temp3].tx;
								enemyShot[b].ty = weapons[temp3].ty;
								enemyShot[b].duration = weapons[temp3].del[tempPos];
								enemyShot[b].animate = 0;
								enemyShot[b].animax = weapons[temp3].weapani;

								enemyShot[b].sgr = weapons[temp3].sg[tempPos];
								switch (j)
								{
								case 1:
									enemyShot[b].syc = weapons[temp3].acceleration;
									enemyShot[b].sxc = weapons[temp3].accelerationx;

									enemyShot[b].sxm = weapons[temp3].sx[tempPos];
									enemyShot[b].sym = weapons[temp3].sy[tempPos];
									break;
								case 3:
									enemyShot[b].sxc = -weapons[temp3].acceleration;
									enemyShot[b].syc = weapons[temp3].accelerationx;

									enemyShot[b].sxm = -weapons[temp3].sy[tempPos];
									enemyShot[b].sym = -weapons[temp3].sx[tempPos];
									break;
								case 2:
									enemyShot[b].sxc = weapons[temp3].acceleration;
									enemyShot[b].syc = -weapons[temp3].acceleration;

									enemyShot[b].sxm = weapons[temp3].sy[tempPos];
									enemyShot[b].sym = -weapons[temp3].sx[tempPos];
									break;
								}

								if (weapons[temp3].aim > 0)
								{
									JE_byte aim = weapons[temp3].aim;

									/*DIF*/
									if (difficultyLevel > DIFFICULTY_NORMAL)
										aim += difficultyLevel - 2;

									JE_word targetX = player[0].x;
									JE_word targetY = player[0].y;

									if (twoPlayerMode)
									{
										// fire at live player(s)
										if (player[0].is_alive && !player[1].is_alive)
											temp = 0;
										else if (player[1].is_alive && !player[0].is_alive)
											temp = 1;
										else
											temp = mt_rand() % 2;

										if (temp == 1)
										{
											targetX = player[1].x - 25;
											targetY = player[1].y;
										}
									}

									JE_integer aimX = (targetX + 25) - tempX - tempMapXOfs - 4;
									if (aimX == 0)
										aimX = 1;
									JE_integer aimY = targetY - tempY;
									if (aimY == 0)
										aimY = 1;
									const JE_integer maxMagAim = MAX(abs(aimX), abs(aimY));
									enemyShot[b].sxm = roundf((float)aimX / maxMagAim * aim);
									enemyShot[b].sym = roundf((float)aimY / maxMagAim * aim);
								}
							}
							break;
						}
					}
				}
			}

			/* Enemy Launch Routine */
			if (ei->launchfreq)
			{
				if (--ei->launchwait == 0)
				{
					ei->launchwait = ei->launchfreq;

					if (ei->launchspecial != 0)
					{
						/*Type  1 : Must be inline with player*/
						if (abs(ei->ey - player[0].y) > 5)
							goto draw_enemy_end;
					}

					if (ei->aniactive == 2)
					{
						ei->aniactive = 1;
					}

					if (ei->launchtype == 0)
						goto draw_enemy_end;

					tempW = ei->launchtype;
					b = JE_newEnemy(enemyOffset == 50 ? 75 : enemyOffset - 25, tempW, 0);

					/*Launch Enemy Placement*/
					if (b > 0)
					{
						struct JE_SingleEnemyType* e = &enemy[b-1];

						e->ex = tempX;
						e->ey = tempY + enemyDat[e->enemytype].startyc;
						if (e->size == 0)
							e->ey -= 7;

						if (e->launchtype > 0 && e->launchfreq == 0)
						{
							if (e->launchtype > 90)
							{
								e->ex += mt_rand() % ((e->launchtype - 90) * 4) - (e->launchtype - 90) * 2;
							}
							else
							{
								JE_integer aimX = (player[0].x + 25) - tempX - tempMapXOfs - 4;
								if (aimX == 0)
									aimX = 1;
								JE_integer aimY = player[0].y - tempY;
								if (aimY == 0)
									aimY = 1;
								const JE_integer maxMagAim = MAX(abs(aimX), abs(aimY));
								e->exc = roundf((float)aimX / maxMagAim * e->launchtype);
								e->eyc = roundf((float)aimY / maxMagAim * e->launchtype);
							}
						}

						do
						{
							temp = mt_rand() % 8;
						} while (temp == 3);
						soundQueue[temp] = randomEnemyLaunchSounds[(mt_rand() % 3)];

						if (ei->launchspecial == 1 &&
						    ei->linknum < 100)
						{
							e->linknum = ei->linknum;
						}
					}
				}
			}
		}
draw_enemy_end:
		;
	}

#if defined(__FGX__) && defined(TYR_CARD)
}

void JE_drawEnemy(int enemyOffset)
{
	int i = enemyOffset - 25, how;

	player[0].x -= 25;
	how = fgx_enemies(&i, enemyOffset);
	if (how != 0)
		fgx_draw_enemies(i, enemyOffset, how);
#endif
	player[0].x += 25;
}

#ifdef __FGX__
/* The first enemy slot from i on that holds a live enemy (enemyAvail 0), or
 * 100 if none does: a byte scan through [dp],Y, as libc's memchr does, but
 * here so that no call into the shared libc is made per live enemy. */
extern char *fgxd_p0, *fgxd_p1;
extern int fgxd_w0, fgxd_w1, fgxd_w2;

static JE_integer fgx_next_live_enemy(JE_integer i)
{
	if (i >= 100)
		return 100;
	fgxd_p0 = (char *)enemyAvail;
	fgxd_w0 = i;
	__asm(
	    "LDA fgxd_p0",
	    "STA _fcc_fpr0",
	    "LDY fgxd_w0",
	    "SEP #$20",
	    "MX %10",
	    "LDA fgxd_p0+2",
	    "STA _fcc_fpr0+2",
	    "@fne_lp",
	    "LDA [_fcc_fpr0],Y",
	    "BEQ @fne_out",
	    "INY",
	    "CPY #100",
	    "BCC @fne_lp",
	    "@fne_out",
	    "REP #$20",
	    "MX %00",
	    "STY fgxd_w0"
	);
	return fgxd_w0;
}

/* The first enemy slot from i on whose enemy a plain player shot at (sx, sy)
 * hits, or 100 if none is hit: JE_main's default hit test (the `else' arm
 * below), run in assembly so that the misses -- nearly every live enemy --
 * never come back to C.  The C test still runs for each slot returned.
 *
 *   enemycycle == 0: |ex + mapoffset - sx| < 25 and |ey - sy - 12| < 29
 *   otherwise:       |ex + mapoffset - sx| < 13 and |ey - sy -  6| < 15
 *
 * |d| < k is tested as (d + k-1) < 2k-1 unsigned, in the 16-bit wrapping
 * arithmetic fcc uses for the C.  (They differ only at d = -32768, where C's
 * abs overflows; coordinates never come within 30,000 of it.)
 *
 * enemy and enemyAvail are in the program's data bank, which is the data
 * bank register while fcc code runs: fcc itself addresses both that way.
 * So X walks enemyAvail as a 16-bit address in that bank, 8 bits wide past
 * the empty slots; for a live one Y = &enemy[b], b * 138 made of shifts.
 * The field offsets are fcc's layout of struct JE_SingleEnemyType, checked
 * as JE_main starts. */
static void fgx_check_enemy_layout(void)
{
	const char *e = (const char *)&enemy[0];

	if ((const char *)&enemy[1] - e != 138 ||
	    (const char *)&enemy[0].ex - e != 2 ||
	    (const char *)&enemy[0].ey - e != 4 ||
	    (const char *)&enemy[0].enemycycle - e != 21 ||
	    (const char *)&enemy[0].mapoffset - e != 118 ||
	    (const char *)&enemy[0].linknum - e != 65 ||
	    (const char *)&enemy[0].armorleft - e != 14 ||
	    (const char *)&enemy[0].enemyground - e != 116 ||
	    (const char *)&enemy[0].exc - e != 6 ||
	    (const char *)&enemy[0].eyc - e != 7 ||
	    (const char *)&enemy[0].excc - e != 10 ||
	    (const char *)&enemy[0].eycc - e != 11 ||
	    (const char *)&enemy[0].exccw - e != 12 ||
	    (const char *)&enemy[0].eyccw - e != 13 ||
	    (const char *)&enemy[0].eshotwait[0] - e != 15 ||
	    (const char *)&enemy[0].ani - e != 22 ||
	    (const char *)&enemy[0].egr[0] - e != 24 ||
	    (const char *)&enemy[0].size - e != 64 ||
	    (const char *)&enemy[0].aniactive - e != 66 ||
	    (const char *)&enemy[0].animax - e != 67 ||
	    (const char *)&enemy[0].aniwhenfire - e != 68 ||
	    (const char *)&enemy[0].sprite2s - e != 70 ||
	    (const char *)&enemy[0].edamaged - e != 86 ||
	    (const char *)&enemy[0].exrev - e != 74 ||
	    (const char *)&enemy[0].eyrev - e != 75 ||
	    (const char *)&enemy[0].exccadd - e != 76 ||
	    (const char *)&enemy[0].eyccadd - e != 78 ||
	    (const char *)&enemy[0].exccwmax - e != 80 ||
	    (const char *)&enemy[0].eyccwmax - e != 81 ||
	    (const char *)&enemy[0].enemytype - e != 88 ||
	    (const char *)&enemy[0].animin - e != 90 ||
	    (const char *)&enemy[0].filter - e != 97 ||
	    (const char *)&enemy[0].fixedmovey - e != 100 ||
	    (const char *)&enemy[0].freq[0] - e != 102 ||
	    (const char *)&enemy[0].launchwait - e != 105 ||
	    (const char *)&enemy[0].launchfreq - e != 108 ||
	    (const char *)&enemy[0].xaccel - e != 109 ||
	    (const char *)&enemy[0].yaccel - e != 110 ||
	    (const char *)&enemy[0].tur[0] - e != 111 ||
	    (const char *)&enemy[0].scoreitem - e != 120 ||
	    (const char *)&enemy[0].iced - e != 124 ||
	    (const char *)&enemy[0].xminbounce - e != 126 ||
	    (const char *)&enemy[0].xmaxbounce - e != 128 ||
	    (const char *)&enemy[0].yminbounce - e != 130 ||
	    (const char *)&enemy[0].ymaxbounce - e != 132 ||
	    ((unsigned long)(const char *)enemy >> 16) != ((unsigned long)(const char *)enemyAvail >> 16))
	{
		fprintf(stderr, "tyrian: struct JE_SingleEnemyType is not laid out as fgx_next_hit_enemy expects\n");
		exit(1);
	}
}

/* The live enemies (enemyAvail 0) in slot order, for the hit scan: their
 * slots, ended by 100, and the address of each one's struct (in the data
 * bank, as above).  Rebuilt before each pass of the shot loop and whenever an
 * enemy has been made since (JE_makeEnemy sets fgx_live_dirty: a shot's kill
 * can spawn one, which the original scan would still reach).  An enemy that
 * dies is still listed until then; the scan checks enemyAvail itself. */
int fgx_live_b[101];
unsigned int fgx_live_y[100];
bool fgx_live_dirty = true;
static int fgx_live_pos;

void fgx_live_rebuild(void)
{
	/* In assembly: the loop over all 100 slots was 1.3% of a demo.  Four free
	 * ones, 1 each, are passed at once. */
	__asm(
	    "STZ _fcc_fpr5",           /* Y: 2 * the number listed */
	    "LDA #enemy",
	    "STA _fcc_fpr6",           /* &enemy[e], in the data bank */
	    "LDX #0",                  /* X: e */
	    "@lr_lp",
	    "LDA enemyAvail,X",
	    "AND enemyAvail+2,X",
	    "CMP #$0101",
	    "BEQ @lr_four",
	    "LDA enemyAvail,X",
	    "AND #$00FF",
	    "BNE @lr_skip",
	    "TXA",
	    "LDY _fcc_fpr5",
	    "STA fgx_live_b,Y",
	    "LDA _fcc_fpr6",
	    "STA fgx_live_y,Y",
	    "INY",
	    "INY",
	    "STY _fcc_fpr5",
	    "@lr_skip",
	    "LDA _fcc_fpr6",
	    "CLC",
	    "ADC #138",
	    "STA _fcc_fpr6",
	    "INX",
	    "CPX #100",
	    "BCC @lr_lp",
	    "BCS @lr_end",
	    "@lr_four",
	    "LDA _fcc_fpr6",
	    "CLC",
	    "ADC #552",
	    "STA _fcc_fpr6",
	    "INX",
	    "INX",
	    "INX",
	    "INX",
	    "CPX #100",                /* from past 96 it may read, not list, what follows */
	    "BCC @lr_lp",
	    "@lr_end",
	    "LDA #100",
	    "LDY _fcc_fpr5",
	    "STA fgx_live_b,Y"         /* the end */
	);
	fgx_live_dirty = false;
	fgx_live_pos = 0;
}

static JE_integer fgx_next_hit_enemy(JE_integer i, int sx, int sy)
{
	if (i >= 100)
		return 100;
	if (fgx_live_dirty)
		fgx_live_rebuild();
	if (i == 0)
		fgx_live_pos = 0;
	fgxd_p0 = (char *)enemyAvail;
	fgxd_w0 = i;
	fgxd_w1 = sx;
	fgxd_w2 = sy;
	fgxd_p1 = (char *)(unsigned long)(fgx_live_pos * 2);
	__asm(
	    "LDA fgxd_w1",
	    "STA _fcc_fpr2",           /* sx */
	    "LDA fgxd_w2",
	    "STA _fcc_fpr2+2",         /* sy */
	    "LDX fgxd_p1",            /* X: 2 * the list position */
	    "@fh_lp",
	    "LDA fgx_live_b,X",
	    "CMP fgxd_w0",
	    "BCC @fh_next",            /* below i (100 is not: it ends the list) */
	    "CMP #100",
	    "BCS @fh_none",
	    "STA _fcc_fpr4",           /* b */
	    "CLC",
	    "ADC fgxd_p0",
	    "TAY",
	    "LDA: 0,Y",                /* enemyAvail[b], still 0? */
	    "AND #$00FF",
	    "BNE @fh_next",
	    "LDY fgx_live_y,X",        /* Y: &enemy[b] */
	    "LDA 2,Y",                 /* ex */
	    "CLC",
	    "ADC 118,Y",               /* + mapoffset */
	    "SEC",
	    "SBC _fcc_fpr2",           /* - sx */
	    "STA _fcc_fpr3+2",         /* dx */
	    "LDA 21,Y",                /* enemycycle */
	    "AND #$00FF",
	    "BNE @fh_small",
	    "LDA _fcc_fpr3+2",
	    "CLC",
	    "ADC #24",
	    "CMP #49",
	    "BCS @fh_next",
	    "LDA 4,Y",                 /* ey */
	    "SEC",
	    "SBC _fcc_fpr2+2",
	    "CLC",
	    "ADC #16",                 /* -12 + 28 */
	    "CMP #57",
	    "BCC @fh_hit",
	    "BRA @fh_next",
	    "@fh_small",
	    "LDA _fcc_fpr3+2",
	    "CLC",
	    "ADC #12",
	    "CMP #25",
	    "BCS @fh_next",
	    "LDA 4,Y",
	    "SEC",
	    "SBC _fcc_fpr2+2",
	    "CLC",
	    "ADC #8",                  /* -6 + 14 */
	    "CMP #29",
	    "BCC @fh_hit",
	    "@fh_next",
	    "INX",
	    "INX",
	    "BRA @fh_lp",
	    "@fh_none",
	    "LDA #100",
	    "STA _fcc_fpr4",
	    "@fh_hit",
	    "STX fgxd_w1",            /* where the next call goes on from */
	    "LDA _fcc_fpr4",
	    "STA fgxd_w0"
	);
	fgx_live_pos = fgxd_w1 >> 1;
	return fgxd_w0;
}

/* What the loop over the linked parts of an enemy that is hit does, below, or
 * with ground false the boss bar's: every enemy in use whose linknum is link
 * is looked at, those on the ground get filter, and iced if it is not 0;
 * the bar gets the least armorleft, or 256.  Every hit looks at every slot
 * this way, and in C that was 3% of a tick with many shots.  X: the enemy, in
 * the data bank (as above); Y: its slot; four at a time. */
static unsigned int fgx_linked(JE_byte link, bool ground, JE_byte filter, JE_byte iced)
{
	fgxd_w0 = link;
	fgxd_w1 = filter | iced << 8;
	fgxd_w2 = ground;
	__asm(
	    "LDA #256",
	    "STA _fcc_fpr0",           /* the least armorleft */
	    "LDX #enemy",
	    "LDY #0",
	    "SEP #$20",
	    "MX %10",
	    "@nl_lp",
	    "LDA fgxd_w0",
	    "CMP |$0041,X",            /* linknum, 65; 138 bytes an enemy */
	    "BEQ @nl_0",
	    "CMP |$00CB,X",
	    "BEQ @nl_1",
	    "CMP |$0155,X",
	    "BEQ @nl_2",
	    "CMP |$01DF,X",
	    "BEQ @nl_3",
	    "REP #$20",
	    "MX %00",
	    "TXA",
	    "CLC",
	    "ADC #552",
	    "TAX",
	    "INY",
	    "INY",
	    "INY",
	    "INY",
	    "CPY #100",
	    "SEP #$20",
	    "MX %10",
	    "BCC @nl_lp",
	    "BCS @nl_out",
	    "@nl_3",
	    "REP #$21",                /* and the carry */
	    "MX %00",
	    "TXA",
	    "ADC #414",
	    "TAX",
	    "INY",
	    "INY",
	    "INY",
	    "BNE @nl_got",
	    "@nl_2",
	    "REP #$21",
	    "MX %00",
	    "TXA",
	    "ADC #276",
	    "TAX",
	    "INY",
	    "INY",
	    "BNE @nl_got",
	    "@nl_1",
	    "REP #$21",
	    "MX %00",
	    "TXA",
	    "ADC #138",
	    "TAX",
	    "INY",
	    "@nl_got",
	    "SEP #$20",
	    "MX %10",
	    "@nl_0",
	    "CPY #100",                /* up to three past the last are read */
	    "BCS @nl_out",
	    "LDA enemyAvail,Y",
	    "CMP #1",
	    "BEQ @nl_next",
	    "LDA fgxd_w2",
	    "BEQ @nl_bar",
	    "LDA |$0074,X",            /* enemyground */
	    "BEQ @nl_next",
	    "LDA fgxd_w1",
	    "STA |$0061,X",            /* filter */
	    "LDA fgxd_w1+1",
	    "BEQ @nl_next",
	    "STA |$007C,X",            /* iced */
	    "BNE @nl_next",
	    "@nl_bar",
	    "LDA |$000E,X",            /* armorleft */
	    "XBA",
	    "LDA _fcc_fpr0+1",
	    "BNE @nl_less",
	    "XBA",
	    "CMP _fcc_fpr0",
	    "BCS @nl_next",
	    "XBA",
	    "@nl_less",
	    "XBA",
	    "STA _fcc_fpr0",
	    "STZ _fcc_fpr0+1",
	    "@nl_next",
	    "REP #$21",
	    "MX %00",
	    "TXA",
	    "ADC #138",
	    "TAX",
	    "INY",
	    "CPY #100",
	    "SEP #$20",
	    "MX %10",
	    "BCS @nl_out",
	    "BRL @nl_lp",
	    "@nl_out",
	    "REP #$20",
	    "MX %00",
	    "LDA _fcc_fpr0",
	    "STA fgxd_w0"
	);
	return (unsigned int)fgxd_w0;
}

/* sprintf(s, "%.1f", t / 100.0f), which takes 57 ms in a tick of 28.  A 5 at
 * the end goes the way t / 100 went when it was made a float of 24 bits: up if
 * what is left of t * 2^n / 100 is over a half. */
static void fgx_countdown(char *s, unsigned t)
{
	unsigned k = t / 10, r = t % 10, d;
	unsigned long v;

	if (r == 5)
	{
		r = t % 100;
		for (v = t; v < 100UL << 23; v <<= 1)
			r = r >= 50 ? r * 2 - 100 : r * 2;
		k += r > 50 || (r == 0 && (k & 1));
	}
	else
		k += r > 5;
	for (d = 1000; d > 10 && k < d; d /= 10)
		;
	for (; d != 0; d /= 10)
	{
		if (d == 1)
			*s++ = '.';
		*s++ = '0' + k / d % 10;
	}
	*s = '\0';
}

/* What fgx_shot_run found; a shot that goes on looks further from there. */
static JE_integer fgx_first_hit(void)
{
	fgx_live_pos = 0;
#ifdef TYR_CARD
	return fgx_sr_b;
#else
	return 100;
#endif
}

/* Draw Explosions' update, in assembly (Phase 0 B.4), in one call: for each
 * explosion in use, in slot order, exactly the C below --
 *
 *   if (!fixedPosition) { sprite++; y += explodeMove; }
 *   else if (followPlayer) { x += explosionFollowAmountX; y += ...Y; }
 *   y += deltaY;
 *   if (y > 200 - 14) ttl = 0; else { draw; ttl--; }
 *
 * -- in 16-bit int arithmetic, the compare signed.  The slots to be drawn
 * go to FGX_EX_DRAW (their ttl already decremented: the draw does not read
 * it, and draws change no state, so drawing them after is the same); returns
 * how many.  One call, not one per explosion: the call was most of the cost.
 * The fields are at fcc's offsets
 * (ttl 0, x 2, y 4, sprite 6, followPlayer 8, fixedPosition 9, deltaY 10;
 * 12 bytes), checked on the first call. */
static int fgx_ex_args[3];


/* The kept slots' addresses in their bank, past the table (fgx_far.c). */
#define FGX_EX_DRAW ((Uint16 *)((char *)&explosions[0] + 2400))

static int fgx_explosion_update(void)
{
	static bool checked = false;

	if (!checked)
	{
		const char *e = (const char *)&explosions[0];

		if (sizeof(Explosion) != 12 || sizeof(explosions) != 2400 ||
		    (const char *)&explosions[0].ttl != e ||
		    (const char *)&explosions[0].x - e != 2 ||
		    (const char *)&explosions[0].y - e != 4 ||
		    (const char *)&explosions[0].sprite - e != 6 ||
		    (const char *)&explosions[0].followPlayer - e != 8 ||
		    (const char *)&explosions[0].fixedPosition - e != 9 ||
		    (const char *)&explosions[0].deltaY - e != 10 ||
		    sizeof(explosions[0].followPlayer) != 1 ||
		    sizeof(explosions[0].fixedPosition) != 1)
		{
			fprintf(stderr, "tyrian: Explosion is not laid out as fgx_explosion_update expects\n");
			exit(1);
		}
		checked = true;
	}
	fgx_ex_free = 0;
	fgx_ex_args[0] = explodeMove;
	fgx_ex_args[1] = explosionFollowAmountX;
	fgx_ex_args[2] = explosionFollowAmountY;
	fgxd_p0 = (char *)&explosions[0];
	fgxd_p1 = (char *)fgx_ex_args;
	/* DBR is the explosions' bank, X a slot's address in it.  The scan reads
	 * eight ttls at a time, up to seven slots past the end, so a hit is
	 * checked against the end.  _fcc_fpr2: explodeMove,
	 * explosionFollowAmountX; _fcc_fpr3: explosionFollowAmountY, the end;
	 * _fcc_fpr5: where the next one kept is noted.  y > 186 ends an
	 * explosion undrawn. */
	__asm(
	    "LDA fgxd_p1",
	    "STA _fcc_fpr1",
	    "LDA fgxd_p1+2",
	    "STA _fcc_fpr1+2",
	    "LDA [_fcc_fpr1]",
	    "STA _fcc_fpr2",
	    "LDY #2",
	    "LDA [_fcc_fpr1],Y",
	    "STA _fcc_fpr2+2",
	    "LDY #4",
	    "LDA [_fcc_fpr1],Y",
	    "STA _fcc_fpr3",
	    "LDA fgxd_p0",
	    "TAX",
	    "CLC",
	    "ADC #2400",
	    "STA _fcc_fpr3+2",
	    "STA _fcc_fpr5",
	    "SEP #$20",
	    "MX %10",
	    "PHB",
	    "LDA fgxd_p0+2",
	    "PHA",
	    "PLB",
	    "@xs_lp",
	    "LDA |$0000,X",
	    "BNE @xs_h0",
	    "LDA |$000C,X",
	    "BNE @xs_h1",
	    "LDA |$0018,X",
	    "BNE @xs_h2",
	    "LDA |$0024,X",
	    "BNE @xs_h3",
	    "LDA |$0030,X",
	    "BNE @xs_h4",
	    "LDA |$003C,X",
	    "BNE @xs_h5",
	    "LDA |$0048,X",
	    "BNE @xs_h6",
	    "LDA |$0054,X",
	    "BNE @xs_h7",
	    "REP #$20",
	    "MX %00",
	    "TXA",
	    "CLC",
	    "ADC #96",
	    "TAX",
	    "CPX _fcc_fpr3+2",
	    "SEP #$20",
	    "MX %10",
	    "BCC @xs_lp",
	    "BRL @xs_out",
	    "@xs_h0",
	    "LDA #0",
	    "BRA @xs_hit",
	    "@xs_h1",
	    "LDA #12",
	    "BRA @xs_hit",
	    "@xs_h2",
	    "LDA #24",
	    "BRA @xs_hit",
	    "@xs_h3",
	    "LDA #36",
	    "BRA @xs_hit",
	    "@xs_h4",
	    "LDA #48",
	    "BRA @xs_hit",
	    "@xs_h5",
	    "LDA #60",
	    "BRA @xs_hit",
	    "@xs_h6",
	    "LDA #72",
	    "BRA @xs_hit",
	    "@xs_h7",
	    "LDA #84",
	    "@xs_hit",
	    "REP #$20",
	    "MX %00",
	    "AND #$00FF",
	    "STA _fcc_fpr4",
	    "TXA",
	    "CLC",
	    "ADC _fcc_fpr4",
	    "TAX",
	    "CPX _fcc_fpr3+2",
	    "BCC *+5",
	    "BRL @xs_out",
	    "LDA |$0008,X",
	    "BIT #$FF00",
	    "BNE @xs_fixed",
	    "INC |$0006,X",
	    "LDA |$0004,X",
	    "CLC",
	    "ADC _fcc_fpr2",
	    "BRA @xs_dy",
	    "@xs_fixed",
	    "AND #$00FF",
	    "BEQ @xs_y",
	    "LDA |$0002,X",
	    "CLC",
	    "ADC _fcc_fpr2+2",
	    "STA |$0002,X",
	    "LDA |$0004,X",
	    "CLC",
	    "ADC _fcc_fpr3",
	    "BRA @xs_dy",
	    "@xs_y",
	    "LDA |$0004,X",
	    "@xs_dy",
	    "CLC",
	    "ADC |$000A,X",
	    "STA |$0004,X",
	    "SEC",
	    "SBC #187",
	    "BVC @xs_nv",
	    "EOR #$8000",
	    "@xs_nv",
	    "BMI @xs_keep",
	    "SEP #$20",
	    "MX %10",
	    "STZ |$0000,X",
	    "REP #$20",
	    "MX %00",
	    "BRA @xs_next",
	    "@xs_keep",
	    "SEP #$20",
	    "MX %10",
	    "DEC |$0000,X",
	    "REP #$20",
	    "MX %00",
	    "LDY _fcc_fpr5",
	    "TXA",
	    "STA |$0000,Y",
	    "INY",
	    "INY",
	    "STY _fcc_fpr5",
	    "@xs_next",
	    "TXA",
	    "CLC",
	    "ADC #12",
	    "TAX",
	    "CPX _fcc_fpr3+2",
	    "SEP #$20",
	    "MX %10",
	    "BCS @xs_out",
	    "BRL @xs_lp",
	    "@xs_out",
	    "REP #$20",
	    "MX %00",
	    "PLB",
	    "LDA _fcc_fpr5",
	    "SEC",
	    "SBC _fcc_fpr3+2",
	    "LSR",
	    "STA fgxd_w0"
	);
	return fgxd_w0;
}

#ifdef TYR_CARD
extern unsigned fgxc_max;  /* fgx_card.c's, and not in its header: one global more in game_menu.c crashes fcc */

/* The kept explosions from the k'th on, as card sprites, for as long as each
 * has its pattern on the card and the table has room (blit_sprite2's fast
 * path, fgx_card.c, without the call): the first it did not draw. */
static int fgx_explosion_blit(int k, int n)
{
	fgxd_p0 = (char *)FGX_EX_DRAW;
	fgxd_w0 = k * 2;
	fgxd_w1 = n * 2;
	fc_m = explosionTransparent ? FGX_AVERAGE << 8 : FGX_COVER << 8;
	__asm(
	    "LDA fgxc_tiles",
	    "STA _fcc_fpr0",
	    "LDA fgxc_tiles+2",
	    "STA _fcc_fpr0+2",
	    "LDA fgxc_p",
	    "DEC",
	    "STA _fcc_fpr1+2",
	    "LDA fgxc_slots",
	    "STA _fcc_fpr3",
	    "LDA fgxc_show",
	    "STA _fcc_fpr3+2",
	    "LDA fc_m",
	    "STA _fcc_fpr4",
	    "LDA fgxc_n",
	    "STA _fcc_fpr4+2",
	    "LDA fgxc_max",
	    "STA _fcc_fpr6",
	    "LDA fgxd_p0",
	    "CLC",
	    "ADC fgxd_w1",
	    "STA _fcc_fpr5+2",
	    "LDA fgxd_p0",
	    "CLC",
	    "ADC fgxd_w0",
	    "STA _fcc_fpr5",
	    "SEP #$20",
	    "MX %10",
	    "PHB",
	    "LDA fgxd_p0+2",
	    "PHA",
	    "PLB",
	    "REP #$20",
	    "MX %00",
	    "TSC",
	    "STA _fcc_fpr1",
	    "LDA _fcc_fpr1+2",
	    "TCS ; fccstk away",
	    "@xb_lp",
	    "LDY _fcc_fpr5",
	    "CPY _fcc_fpr5+2",
	    "BCS @xb_out",
	    "LDA _fcc_fpr4+2",
	    "CMP _fcc_fpr6",
	    "BCS @xb_out",
	    "LDX |$0000,Y",
	    "LDA |$0006,X",
	    "INC",
	    "ASL",
	    "CMP _fcc_fpr3",
	    "BCS @xb_out",
	    "ASL",
	    "TAY",
	    "LDA [_fcc_fpr0],Y",
	    "BEQ @xb_out",
	    "STA _fcc_fpr2",
	    "INC _fcc_fpr4+2",
	    "LDA _fcc_fpr4",
	    "BIT _fcc_fpr2",
	    "BPL *+5",
	    "ORA #$0010",
	    "PHA",
	    "LDA _fcc_fpr2",
	    "ORA _fcc_fpr3+2",
	    "PHA",
	    "LDA |$0004,X",
	    "CLC",
	    "ADC #80",
	    "PHA",
	    "LDA |$0002,X",
	    "CLC",
	    "ADC #136",
	    "PHA",
	    "INC _fcc_fpr5",
	    "INC _fcc_fpr5",
	    "BRA @xb_lp",
	    "@xb_out",
	    "TSC",
	    "INC",
	    "STA _fcc_fpr1+2",
	    "LDA _fcc_fpr1",
	    "TCS ; fccstk back",
	    "PLB",
	    "LDA _fcc_fpr1+2",
	    "STA fgxc_p",
	    "LDA _fcc_fpr4+2",
	    "STA fgxc_n",
	    "LDA _fcc_fpr5",
	    "SEC",
	    "SBC fgxd_p0",
	    "STA fgxd_w0"
	);
	return fgxd_w0 / 2;
}
#endif
#endif

void JE_main(void)
{
	char buffer[256];

	int lastEnemyOnScreen;

#ifdef __FGX__
	fgx_check_enemy_layout();
#endif

	/* NOTE: BEGIN MAIN PROGRAM HERE AFTER LOADING A GAME OR STARTING A NEW ONE */

	/* ----------- GAME ROUTINES ------------------------------------- */
	/* We need to jump to the beginning to make space for the routines */
	/* --------------------------------------------------------------- */
	goto start_level_first;

	/*------------------------------GAME LOOP-----------------------------------*/

	/* Startlevel is called after a previous level is over.  If the first level
	   is started for a gaming session, startlevelfirst is called instead and
	   this code is skipped.  The code here finishes the level and prepares for
	   the loadmap function. */

start_level:

	keyboardClearInput();
	mouseClearInput();

	mouseSetRelative(false);

	if (galagaMode)
		twoPlayerMode = false;

	free_sprite2s(&enemySpriteSheets[0]);
	free_sprite2s(&enemySpriteSheets[1]);
	free_sprite2s(&enemySpriteSheets[2]);
	free_sprite2s(&enemySpriteSheets[3]);

	/* Normal speed */
	if (fastPlay != 0)
	{
		smoothScroll = true;
		Uint16 speed = 0x4300;
		setFrameSpeed(speed);
	}

	if (playDemo)
	{
		endPlayDemo();

		stop_song();
		fade_black(10);
	}
	else if (recordDemo)
	{
		endRecordDemo();
	}

	difficultyLevel = oldDifficultyLevel;   /*Return difficulty to normal*/

	if (!playDemo)
	{
		if ((!all_players_dead() || normalBonusLevelCurrent || bonusLevelCurrent) && !playerEndLevel)
		{
			mainLevel = nextLevel;
			JE_endLevelAni();

			fade_song();
		}
		else
		{
			fade_song();
			fade_black(10);

			JE_loadGame(twoPlayerMode ? 22 : 11);
			if (doNotSaveBackup)
			{
				superTyrian = false;
				onePlayerAction = false;
				player[0].items.super_arcade_mode = SA_NONE;
			}
			if (bonusLevelCurrent && !playerEndLevel)
			{
				mainLevel = nextLevel;
			}
		}
	}
	doNotSaveBackup = false;

	if (playDemo)
		return;

start_level_first:

	set_volume(tyrMusicVolume, fxVolume);

	endLevel = false;
	reallyEndLevel = false;
	playerEndLevel = false;
	extraGame = false;

	doNotSaveBackup = false;
#if defined(__FGX__) && defined(TYR_CARD)
	fgx_card_level_over();
#endif
	JE_loadMap();

	if (mainLevel == 0)  // if quit itemscreen
		return;          // back to titlescreen

	if (!playDemo)
		mouseSetRelative(true);

	fade_song();

	for (uint i = 0; i < COUNTOF(player); ++i)
		player[i].is_alive = true;

	oldDifficultyLevel = difficultyLevel;
	if (episodeNum == EPISODE_AVAILABLE)
		difficultyLevel--;
	if (difficultyLevel < DIFFICULTY_EASY)
		difficultyLevel = DIFFICULTY_EASY;

	player[0].x = 100;
	player[0].y = 180;

	player[1].x = 190;
	player[1].y = 180;

	assert(COUNTOF(player->old_x) == COUNTOF(player->old_y));

	for (uint i = 0; i < COUNTOF(player); ++i)
	{
		for (uint j = 0; j < COUNTOF(player->old_x); ++j)
		{
			player[i].old_x[j] = player[i].x - (19 - j);
			player[i].old_y[j] = player[i].y - 18;
		}
		
		player[i].last_x_shot_move = player[i].x;
		player[i].last_y_shot_move = player[i].y;
	}
	
	JE_loadPic(VGAScreen, twoPlayerMode ? 6 : 3, false);

	JE_drawOptions();

	JE_outText(VGAScreen, 268, twoPlayerMode ? 76 : 118, levelName, 12, 4);

	JE_showVGA();
	JE_gammaCorrect(&colors, gammaCorrection);
	fade_palette(colors, 50, 0, 255);

	if (explosionSpriteSheet.data == NULL)
		JE_loadCompShapes(&explosionSpriteSheet, '6');

	/* MAPX will already be set correctly */
	mapY = 300 - 8;
	mapY2 = 600 - 8;
	mapY3 = 600 - 8;
	mapYPos = &megaData1.mainmap[mapY][0] - 1;
	mapY2Pos = &megaData2.mainmap[mapY2][0] - 1;
	mapY3Pos = &megaData3.mainmap[mapY3][0] - 1;
	mapXPos = 0;
	mapXOfs = 0;
	mapX2Pos = 0;
	mapX3Pos = 0;
	mapX3Ofs = 0;
	mapXbpPos = 0;
	mapX2bpPos = 0;
	mapX3bpPos = 0;

	map1YDelay = 1;
	map1YDelayMax = 1;
	map2YDelay = 1;
	map2YDelayMax = 1;

	musicFade = false;

	backPos = 0;
	backPos2 = 0;
	backPos3 = 0;
	power = 0;
	starfield_speed = 1;

	/* Setup player ship graphics */
	JE_getShipInfo();

	for (uint i = 0; i < COUNTOF(player); ++i)
	{
		player[i].x_velocity = 0;
		player[i].y_velocity = 0;

		player[i].invulnerable_ticks = 100;
	}

	/* Initialize Level Data and Debug Mode */
	levelEnd = 255;
	levelEndWarp = -4;
	levelEndFxWait = 0;
	warningCol = 120;
	warningColChange = 1;
	warningSoundDelay = 0;
	armorShipDelay = 50;

	bonusLevel = false;
	readyToEndLevel = false;
	firstGameOver = true;
	eventLoc = 1;
	curLoc = 0;
	backMove = 1;
	backMove2 = 2;
	backMove3 = 3;
	explodeMove = 2;
	enemiesActive = true;
	for (temp = 0; temp < 3; temp++)
	{
		button[temp] = false;
	}
	stopBackgrounds = false;
	stopBackgroundNum = 0;
	background3x1   = false;
	background3x1b  = false;
	background3over = 0;
	background2over = 1;
	topEnemyOver = false;
	skyEnemyOverAll = false;
	smallEnemyAdjust = false;
	starActive = true;
	enemyContinualDamage = false;
	levelEnemyFrequency = 96;
	quitRequested = false;

	for (unsigned int i = 0; i < COUNTOF(boss_bar); i++)
		boss_bar[i].link_num = 0;

	forceEvents = false;  /*Force events to continue if background movement = 0*/

	superEnemy254Jump = 0;   /*When Enemy with PL 254 dies*/

	/* Filter Status */
	filterActive = true;
	filterFade = true;
	filterFadeStart = false;
	levelFilter = -99;
	levelBrightness = -14;
	levelBrightnessChg = 1;

	background2notTransparent = false;

	uint old_weapon_bar[2] = { 0, 0 };  // only redrawn when they change

	/* Initially erase power bars */
	lastPower = power / 10;

	/* Initial Text */
	JE_drawTextWindow(miscText[20]);

	/* Setup Armor/Shield Data */
	shieldWait = 1;
	shieldT    = shields[player[0].items.shield].tpwr * 20;

	for (uint i = 0; i < COUNTOF(player); ++i)
	{
		player[i].shield     = shields[player[i].items.shield].mpwr;
		player[i].shield_max = player[i].shield * 2;
	}

	JE_drawShield();
	JE_drawArmor();

	for (uint i = 0; i < COUNTOF(player); ++i)
		player[i].superbombs = 0;

	/* Set cubes to 0 */
	cubeMax = 0;

	/* Secret Level Display */
	flash = 0;
	flashChange = 1;
	displayTime = 0;

	play_song(levelSong - 1);

	JE_drawPortConfigButtons();

	/* --- MAIN LOOP --- */

#ifdef WITH_NETWORK
	if (isNetworkGame)
	{
		JE_clearSpecialRequests();
		mt_srand(32402394);
	}
#endif

	initialize_starfield();

	JE_setNewGameSpeed();

	set_volume(tyrMusicVolume, fxVolume);

	/*Save backup game*/
	if (!playDemo && !doNotSaveBackup)
	{
		temp = twoPlayerMode ? 22 : 11;
		JE_saveGame(temp, "LAST LEVEL    ");
	}

	twoPlayerLinked = false;
	linkGunDirec = M_PI;

	for (uint i = 0; i < COUNTOF(player); ++i)
		calc_purple_balls_needed(&player[i]);

	damageRate = 2;  /*Normal Rate for Collision Damage*/

	chargeWait   = 5;
	chargeLevel  = 0;
	chargeMax    = 5;
	chargeGr     = 0;
	chargeGrWait = 3;

	portConfigChange = false;

	/*Destruction Ratio*/
	totalEnemy = 0;
	enemyKilled = 0;

	astralDuration = 0;

	superArcadePowerUp = 1;

	yourInGameMenuRequest = false;

	constantLastX = -1;

	for (uint i = 0; i < COUNTOF(player); ++i)
		player[i].exploding_ticks = 0;

	if (isNetworkGame)
	{
		JE_loadItemDat();
	}

	memset(enemyAvail,       1, sizeof(enemyAvail));
	for (uint i = 0; i < COUNTOF(enemyShotAvail); i++)
		enemyShotAvail[i] = 1;

	/*Initialize Shots*/
	memset(playerShotData,   0, sizeof(playerShotData));
	memset(shotAvail,        0, sizeof(shotAvail));
	memset(shotMultiPos,     0, sizeof(shotMultiPos));
	memset(shotRepeat,       1, sizeof(shotRepeat));

	memset(button,           0, sizeof(button));

	memset(globalFlags,      0, sizeof(globalFlags));

	memset(explosions,       0, sizeof(explosions));
#ifdef __FGX__
	fgx_ex_free = 0;
#endif
	memset(rep_explosions,   0, sizeof(rep_explosions));

	/* --- Clear Sound Queue --- */
	memset(soundQueue,       0, sizeof(soundQueue));
	soundQueue[3] = V_GOOD_LUCK;

	memset(enemySpriteSheetIds, 0, sizeof(enemySpriteSheetIds));
	memset(enemy,               0, sizeof(enemy));

	memset(SFCurrentCode,    0, sizeof(SFCurrentCode));
	memset(SFExecuted,       0, sizeof(SFExecuted));

	zinglonDuration = 0;
	specialWait = 0;
	nextSpecialWait = 0;
	optionAttachmentMove  = 0;    /*Launch the Attachments!*/
	optionAttachmentLinked = true;

	editShip1 = false;
	editShip2 = false;

	memset(smoothies, 0, sizeof(smoothies));

	levelTimer = false;
	randomExplosions = false;

	last_superpixel = 0;
	memset(superpixels, 0, sizeof(superpixels));

	returnActive = false;

	galagaShotFreq = 0;

	if (galagaMode)
	{
		difficultyLevel = DIFFICULTY_NORMAL;
	}
	galagaLife = 10000;

	JE_drawOptionLevel();

	// keeps map from scrolling past the top
	BKwrap1 = BKwrap1to = &megaData1.mainmap[1][0];
	BKwrap2 = BKwrap2to = &megaData2.mainmap[1][0];
	BKwrap3 = BKwrap3to = &megaData3.mainmap[1][0];

level_loop:

	//tempScreenSeg = game_screen; /* side-effect of game_screen */

	if (isNetworkGame)
	{
		smoothies[9-1] = false;
		smoothies[6-1] = false;
	}
	else
	{
		starShowVGASpecialCode = smoothies[9-1] + (smoothies[6-1] << 1);
	}

	/*Background Wrapping*/
	if (mapYPos <= BKwrap1)
		mapYPos = BKwrap1to;
	if (mapY2Pos <= BKwrap2)
		mapY2Pos = BKwrap2to;
	if (mapY3Pos <= BKwrap3)
		mapY3Pos = BKwrap3to;

	allPlayersGone = all_players_dead() &&
	                 ((*player[0].lives == 1 && player[0].exploding_ticks == 0) || (!onePlayerAction && !twoPlayerMode)) &&
	                 ((*player[1].lives == 1 && player[1].exploding_ticks == 0) || !twoPlayerMode);

	/*-----MUSIC FADE------*/
	if (musicFade)
	{
		if (tempVolume > 10)
		{
			tempVolume--;
			set_volume(tempVolume, fxVolume);
		}
		else
		{
			musicFade = false;
		}
	}

	if (!allPlayersGone && levelEnd > 0 && endLevel)
	{
		play_song(9);
		musicFade = false;
	}
	else if (!playing && firstGameOver)
	{
		play_song(levelSong - 1);
	}

	if (!endLevel) // draw HUD
	{
		VGAScreen = VGAScreenSeg; /* side-effect of game_screen */

		/*-----------------------Message Bar------------------------*/
		if (textErase > 0 && --textErase == 0)
			blit_sprite(VGAScreenSeg, 16, 189, OPTION_SHAPES, 36);  // in-game message area

		/*------------------------Shield Gen-------------------------*/
		if (galagaMode)
		{
			for (uint i = 0; i < COUNTOF(player); ++i)
				player[i].shield = 0;

			// spawned dragonwing died :(
			if (*player[1].lives == 0 || player[1].armor == 0)
				twoPlayerMode = false;

			if (player[0].cash >= (unsigned)galagaLife)
			{
				soundQueue[6] = S_EXPLOSION_11;
				soundQueue[7] = S_SOUL_OF_ZINGLON;

				if (*player[0].lives < 11)
					++(*player[0].lives);
				else
					player[0].cash += 1000;

				if (galagaLife == 10000)
					galagaLife = 20000;
				else
					galagaLife += 25000;
			}
		}
		else // not galagaMode
		{
			if (twoPlayerMode)
			{
				if (--shieldWait == 0)
				{
					shieldWait = 15;

					for (uint i = 0; i < COUNTOF(player); ++i)
					{
						if (player[i].shield < player[i].shield_max && player[i].is_alive)
							++player[i].shield;
					}

					JE_drawShield();
				}
			}
			else if (player[0].is_alive && player[0].shield < player[0].shield_max && power > shieldT)
			{
				if (--shieldWait == 0)
				{
					shieldWait = 15;

					power -= shieldT;

					++player[0].shield;
					if (player[1].shield < player[0].shield_max)
						++player[1].shield;

					JE_drawShield();
				}
			}
		}

		/*---------------------Weapon Display-------------------------*/
		for (uint i = 0; i < 2; ++i)
		{
			uint item_power = player[twoPlayerMode ? i : 0].items.weapon[i].power;

			if (old_weapon_bar[i] != item_power)
			{
				old_weapon_bar[i] = item_power;

				int x = twoPlayerMode ? 286 : 289,
				    y = (i == 0) ? (twoPlayerMode ? 6 : 17) : (twoPlayerMode ? 100 : 38);

				fill_rectangle_xy(VGAScreenSeg, x, y, x + 1 + 10 * 2, y + 2, 0);

				for (uint j = 1; j <= item_power; ++j)
				{
					JE_rectangle(VGAScreen, x, y, x + 1, y + 2, 115 + j); /* SEGa000 */
					x += 2;
				}
			}
		}

		/*------------------------Power Bar-------------------------*/
		if (twoPlayerMode || onePlayerAction)
		{
			power = 900;
		}
		else
		{
			power += powerAdd;
			if (power > 900)
				power = 900;

			temp = power / 10;

			if (temp != lastPower)
			{
				if (temp > lastPower)
					fill_rectangle_xy(VGAScreenSeg, 269, 113 - 11 - temp, 276, 114 - 11 - lastPower, 113 + temp / 7);
				else
					fill_rectangle_xy(VGAScreenSeg, 269, 113 - 11 - lastPower, 276, 114 - 11 - temp, 0);
				
				lastPower = temp;
			}
		}

		oldMapX3Ofs = mapX3Ofs;

		enemyOnScreen = 0;
	}

	/* use game_screen for all the generic drawing functions */
	VGAScreen = game_screen;

	/*---------------------------EVENTS-------------------------*/
	while (eventRec[eventLoc-1].eventtime <= curLoc && eventLoc <= maxEvent)
		JE_eventSystem();

	if (isNetworkGame && reallyEndLevel)
		goto start_level;

	/* SMOOTHIES! */
	JE_checkSmoothies();
	if (anySmoothies)
		VGAScreen = VGAScreen2;  // this makes things complicated, but we do it anyway :(

	/* --- BACKGROUNDS --- */
	/* --- BACKGROUND 1 --- */

	if (forceEvents && !backMove)
		curLoc++;

	if (map1YDelayMax > 1 && backMove < 2)
		backMove = (map1YDelay == 1) ? 1 : 0;

	/*Draw background*/
	if (astralDuration == 0)
		draw_background_1(VGAScreen);
	else
		JE_clr256(VGAScreen);

	/*Set Movement of background 1*/
	if (--map1YDelay == 0)
	{
		map1YDelay = map1YDelayMax;

		curLoc += backMove;

		backPos += backMove;

		if (backPos > 27)
		{
			backPos -= 28;
			mapY--;
			mapYPos -= 14;  /*Map Width*/
		}
	}

	if (starActive || astralDuration > 0)
		update_and_draw_starfield(VGAScreen, starfield_speed);

	if (processorType > 1 && smoothies[5-1])
	{
		iced_blur_filter(game_screen, VGAScreen);
		VGAScreen = game_screen;
	}

	/*-----------------------BACKGROUNDS------------------------*/
	/*-----------------------BACKGROUND 2------------------------*/
	if (background2over == 3)
	{
		draw_background_2(VGAScreen);
		background2 = true;
	}

	if (background2over == 0)
	{
		if (!(smoothies[2-1] && processorType < 4) && !(smoothies[1-1] && processorType == 3))
		{
			if (wild && !background2notTransparent)
				draw_background_2_blend(VGAScreen);
			else
				draw_background_2(VGAScreen);
		}
	}

	if (smoothies[0] && processorType > 2 && smoothie_data[0] == 0)
	{
		lava_filter(game_screen, VGAScreen);
		VGAScreen = game_screen;
	}
	if (smoothies[2-1] && processorType > 2)
	{
		water_filter(game_screen, VGAScreen);
		VGAScreen = game_screen;
	}

	/*-----------------------Ground Enemy------------------------*/
	lastEnemyOnScreen = enemyOnScreen;

	tempMapXOfs = mapXOfs;
	tempBackMove = backMove;
	JE_drawEnemy(50);
	JE_drawEnemy(100);

	if (enemyOnScreen == 0 || enemyOnScreen == lastEnemyOnScreen)
	{
		if (stopBackgroundNum == 1)
			stopBackgroundNum = 9;
	}

	if (smoothies[0] && processorType > 2 && smoothie_data[0] > 0)
	{
		lava_filter(game_screen, VGAScreen);
		VGAScreen = game_screen;
	}

	if (superWild)
	{
		neat += 3;
		JE_darkenBackground(neat);
	}

	/*-----------------------BACKGROUNDS------------------------*/
	/*-----------------------BACKGROUND 2------------------------*/
	if (!(smoothies[2-1] && processorType < 4) &&
	    !(smoothies[1-1] && processorType == 3))
	{
		if (background2over == 1)
		{
			if (wild && !background2notTransparent)
				draw_background_2_blend(VGAScreen);
			else
				draw_background_2(VGAScreen);
		}
	}

	if (superWild)
	{
		neat++;
		JE_darkenBackground(neat);
	}

	if (background3over == 2)
		draw_background_3(VGAScreen);

	/* New Enemy */
	if (enemiesActive && mt_rand() % 100 > levelEnemyFrequency)
	{
		tempW = levelEnemy[mt_rand() % levelEnemyMax];
		if (tempW == 2)
			soundQueue[3] = S_WEAPON_7;
		b = JE_newEnemy(0, tempW, 0);
	}

	if (processorType > 1 && smoothies[3-1])
	{
		iced_blur_filter(game_screen, VGAScreen);
		VGAScreen = game_screen;
	}
	if (processorType > 1 && smoothies[4-1])
	{
		blur_filter(game_screen, VGAScreen);
		VGAScreen = game_screen;
	}

	/* Draw Sky Enemy */
	if (!skyEnemyOverAll)
	{
		lastEnemyOnScreen = enemyOnScreen;

		tempMapXOfs = mapX2Ofs;
		tempBackMove = 0;
		JE_drawEnemy(25);

		if (enemyOnScreen == lastEnemyOnScreen)
		{
			if (stopBackgroundNum == 2)
				stopBackgroundNum = 9;
		}
	}

	if (background3over == 0)
		draw_background_3(VGAScreen);

	/* Draw Top Enemy */
	if (!topEnemyOver)
	{
		tempMapXOfs = (background3x1 == 0) ? oldMapX3Ofs : mapXOfs;
		tempBackMove = backMove3;
		JE_drawEnemy(75);
	}

	/* Player Shot Images */
	TRACE(trace_ev("STAGE pshots"));
#ifdef __FGX__
	fgx_live_dirty = true;  /* enemies have come and gone since the last pass */
#ifdef TYR_CARD
	const bool fgx_run = fgx_shot_run_begin();
#endif
#endif
	for (int z = 0; z < MAX_PWEAPON; z++)
	{
#ifdef __FGX__
		int fgx_how = 0;
#ifdef TYR_CARD
		/* The ordinary shots, up to one that hits or is not ordinary. */
		if (fgx_run && z < MAX_PWEAPON - 1)
			z = fgx_shot_run(z, &fgx_how);
		if (fgx_how == 0)
#endif
		{
			FGX_SCAN(sp, z, shotAvail, MAX_PWEAPON, "BNE @sp_o");
		}
		if (z >= MAX_PWEAPON)
			break;
#endif
#ifdef __FGX__
		if (fgx_how == 2 || shotAvail[z] != 0)  /* 2: this tick may have been its last */
#else
		if (shotAvail[z] != 0)
#endif
		{
			bool is_special = false;
			int tempShotX = 0, tempShotY = 0;
			JE_byte chain;
			JE_byte playerNum;
			JE_word tempX2, tempY2;
			JE_integer damage;
			
#ifdef __FGX__
			/* An ordinary shot moves in assembly; its outputs come back in
			 * globals, not through ten pointers (Phase 0 B.4). */
			const int fgx_r = fgx_how == 2 ? 1 : fgx_player_shot_step(z);
			if (fgx_r == 0)
				goto draw_player_shot_loop_end;
			if (fgx_r == 1)
			{
				is_special = fgx_ps_special;
				tempShotX = fgx_ps_x;
				tempShotY = fgx_ps_y;
				damage = fgx_ps_damage;
				temp2 = fgx_ps_filter;
				chain = fgx_ps_chain;
				playerNum = fgx_ps_pnum;
				if (is_special)
				{
					tempX2 = fgx_ps_rw;
					tempY2 = fgx_ps_rh;
				}
			}
			else
#endif
			if (!player_shot_move_and_draw(z, &is_special, &tempShotX, &tempShotY, &damage, &temp2, &chain, &playerNum, &tempX2, &tempY2))
			{
				goto draw_player_shot_loop_end;
			}

#ifdef __FGX__
			/* The same slots in the same order, but the empty ones are
			 * skipped in assembly, and for a plain shot so are the live
			 * enemies it misses, for which the body below does nothing
			 * (Phase 0 B.4: this loop was the hottest code). */
			const bool fgx_plain = z != MAX_PWEAPON - 1 && !is_special;
			for (b = fgx_how == 2 ? fgx_first_hit() : fgx_plain ? fgx_next_hit_enemy(0, tempShotX, tempShotY) : fgx_next_live_enemy(0);
			     b < 100;
			     b = fgx_plain ? fgx_next_hit_enemy(b + 1, tempShotX, tempShotY) : fgx_next_live_enemy(b + 1))
#else
			for (b = 0; b < 100; b++)
#endif
			{
				if (enemyAvail[b] == 0)
				{
					bool collided;

					if (z == MAX_PWEAPON - 1)
					{
						temp = 25 - abs(zinglonDuration - 25);
						collided = abs(enemy[b].ex + enemy[b].mapoffset - (player[0].x + 7)) < temp;
						temp2 = 9;
						chain = 0;
						damage = 10;
					}
					else if (is_special)
					{
						collided = ((enemy[b].enemycycle == 0) &&
						            (abs(enemy[b].ex + enemy[b].mapoffset - tempShotX - tempX2) < (25 + tempX2)) &&
						            (abs(enemy[b].ey - tempShotY - 12 - tempY2)                 < (29 + tempY2))) ||
						           ((enemy[b].enemycycle > 0) &&
						            (abs(enemy[b].ex + enemy[b].mapoffset - tempShotX - tempX2) < (13 + tempX2)) &&
						            (abs(enemy[b].ey - tempShotY - 6 - tempY2)                  < (15 + tempY2)));
					}
					else
					{
						collided = ((enemy[b].enemycycle == 0) &&
						            (abs(enemy[b].ex + enemy[b].mapoffset - tempShotX) < 25) && (abs(enemy[b].ey - tempShotY - 12) < 29)) ||
						           ((enemy[b].enemycycle > 0) &&
						            (abs(enemy[b].ex + enemy[b].mapoffset - tempShotX) < 13) && (abs(enemy[b].ey - tempShotY - 6) < 15));
					}

					if (collided)
					{
						if (chain > 0)
						{
							shotMultiPos[SHOT_MISC] = 0;
#if defined(__FGX__) && defined(TYR_CARD)
							fgx_sr_list = true;
#endif
							b = player_shot_create(0, SHOT_MISC, tempShotX, tempShotY, player[0].mouseX, player[0].mouseY, chain, playerNum);
							shotAvail[z] = 0;
							goto draw_player_shot_loop_end;
						}

						infiniteShot = false;

						if (damage == 99)
						{
							damage = 0;
							doIced = 40;
							enemy[b].iced = 40;
						}
						else
						{
							doIced = 0;
							if (damage >= 250)
							{
								damage = damage - 250;
								infiniteShot = true;
							}
						}

						int armorleft = enemy[b].armorleft;

						temp = enemy[b].linknum;
						if (temp == 0)
							temp = 255;

						if (enemy[b].armorleft < 255)
						{
							for (unsigned int i = 0; i < COUNTOF(boss_bar); i++)
								if (temp == boss_bar[i].link_num)
									boss_bar[i].color = 6;

							if (enemy[b].enemyground)
								enemy[b].filter = temp2;

#ifdef __FGX__
							fgx_linked(temp, true, temp2, doIced);
#else
							for (unsigned int e = 0; e < COUNTOF(enemy); e++)
							{
								if (enemy[e].linknum == temp &&
								    enemyAvail[e] != 1 &&
								    enemy[e].enemyground != 0)
								{
									if (doIced)
										enemy[e].iced = doIced;
									enemy[e].filter = temp2;
								}
							}
#endif
						}

						if (armorleft > damage)
						{
							if (z != MAX_PWEAPON - 1)
							{
								if (enemy[b].armorleft != 255)
								{
									enemy[b].armorleft -= damage;
									JE_setupExplosion(tempShotX, tempShotY, 0, 0, false, false);
								}
								else
								{
									JE_doSP(tempShotX + 6, tempShotY + 6, damage / 2 + 3, damage / 4 + 2, temp2);
								}
							}

							soundQueue[5] = S_ENEMY_HIT;

							if ((armorleft - damage <= enemy[b].edlevel) &&
							    ((!enemy[b].edamaged) ^ (enemy[b].edani < 0)))
							{
#if defined(__FGX__) && defined(TYR_CARD)
								fgx_sr_boxes = true;
#endif
								for (temp3 = 0; temp3 < 100; temp3++)
								{
									if (enemyAvail[temp3] != 1)
									{
										int linknum = enemy[temp3].linknum;
										if (
										     (temp3 == b) ||
										     (
										       (temp != 255) &&
										       (
										         ((enemy[temp3].edlevel > 0) && (linknum == temp)) ||
										         (
										           (enemyContinualDamage && (temp - 100 == linknum)) ||
										           ((linknum > 40) && (linknum / 20 == temp / 20) && (linknum <= temp))
										         )
										       )
										     )
										   )
										{
											enemy[temp3].enemycycle = 1;

											enemy[temp3].edamaged = !enemy[temp3].edamaged;

											if (enemy[temp3].edani != 0)
											{
												enemy[temp3].ani = abs(enemy[temp3].edani);
												enemy[temp3].aniactive = 1;
												enemy[temp3].animax = 0;
												enemy[temp3].animin = enemy[temp3].edgr;
												enemy[temp3].enemycycle = enemy[temp3].animin - 1;

											}
											else if (enemy[temp3].edgr > 0)
											{
												enemy[temp3].egr[1-1] = enemy[temp3].edgr;
												enemy[temp3].ani = 1;
												enemy[temp3].aniactive = 0;
												enemy[temp3].animax = 0;
												enemy[temp3].animin = 1;
											}
											else
											{
												enemyAvail[temp3] = 1;
												enemyKilled++;
											}

											enemy[temp3].aniwhenfire = 0;

											if (enemy[temp3].armorleft > (unsigned char)enemy[temp3].edlevel)
												enemy[temp3].armorleft = enemy[temp3].edlevel;

											JE_integer tempX = enemy[temp3].ex + enemy[temp3].mapoffset;
											JE_integer tempY = enemy[temp3].ey;

											if (enemyDat[enemy[temp3].enemytype].esize != 1)
												JE_setupExplosion(tempX, tempY - 6, 0, 1, false, false);
											else
												JE_setupExplosionLarge(enemy[temp3].enemyground, enemy[temp3].explonum / 2, tempX, tempY);
										}
									}
								}
							}
						}
						else
						{

#if defined(__FGX__) && defined(TYR_CARD)
							fgx_sr_boxes = true;
#endif
							if ((temp == 254) && (superEnemy254Jump > 0))
								JE_eventJump(superEnemy254Jump);

							for (temp2 = 0; temp2 < 100; temp2++)
							{
								if (enemyAvail[temp2] != 1)
								{
									temp3 = enemy[temp2].linknum;
									if ((temp2 == b) || (temp == 254) ||
									    ((temp != 255) && ((temp == temp3) || (temp - 100 == temp3) ||
									                       ((temp3 > 40) && (temp3 / 20 == temp / 20) && (temp3 <= temp)))))
									{

										int enemy_screen_x = enemy[temp2].ex + enemy[temp2].mapoffset;

										if (enemy[temp2].special)
										{
											assert((unsigned int) enemy[temp2].flagnum-1 < COUNTOF(globalFlags));
											globalFlags[enemy[temp2].flagnum-1] = enemy[temp2].setto;
										}

										if ((enemy[temp2].enemydie > 0) &&
										    !((superArcadeMode != SA_NONE) &&
										      (enemyDat[enemy[temp2].enemydie].value == 30000)))
										{
											int temp_b = b;
											tempW = enemy[temp2].enemydie;
											int enemy_offset = temp2 - (temp2 % 25);
											if (enemyDat[tempW].value > 30000)
											{
												enemy_offset = 0;
											}
											b = JE_newEnemy(enemy_offset, tempW, 0);
											if (b != 0)
											{
												if ((superArcadeMode != SA_NONE) && (enemy[b-1].evalue > 30000))
												{
													superArcadePowerUp++;
													if (superArcadePowerUp > 5)
														superArcadePowerUp = 1;
													enemy[b-1].egr[1-1] = 5 + superArcadePowerUp * 2;
													enemy[b-1].evalue = 30000 + superArcadePowerUp;
												}

												if (enemy[b-1].evalue != 0)
													enemy[b-1].scoreitem = true;
												else
													enemy[b-1].scoreitem = false;

												enemy[b-1].ex = enemy[temp2].ex;
												enemy[b-1].ey = enemy[temp2].ey;
											}
											b = temp_b;
										}

										if ((enemy[temp2].evalue > 0) && (enemy[temp2].evalue < 10000))
										{
											if (enemy[temp2].evalue == 1)
											{
												cubeMax++;
											}
											else
											{
												// in galaga mode player 2 is sidekick, so give cash to player 1
												player[galagaMode ? 0 : playerNum - 1].cash += enemy[temp2].evalue;
											}
										}

										if ((enemy[temp2].edlevel == -1) && (temp == temp3))
										{
											enemy[temp2].edlevel = 0;
											enemyAvail[temp2] = 2;
											enemy[temp2].egr[1-1] = enemy[temp2].edgr;
											enemy[temp2].ani = 1;
											enemy[temp2].aniactive = 0;
											enemy[temp2].animax = 0;
											enemy[temp2].animin = 1;
											enemy[temp2].edamaged = true;
											enemy[temp2].enemycycle = 1;
										}
										else
										{
											enemyAvail[temp2] = 1;
											enemyKilled++;
										}

										if (enemyDat[enemy[temp2].enemytype].esize == 1)
										{
											JE_setupExplosionLarge(enemy[temp2].enemyground, enemy[temp2].explonum, enemy_screen_x, enemy[temp2].ey);
											soundQueue[6] = S_EXPLOSION_9;
										}
										else
										{
											JE_setupExplosion(enemy_screen_x, enemy[temp2].ey, 0, 1, false, false);
											soundQueue[6] = S_EXPLOSION_8;
										}
									}
								}
							}
						}

						if (infiniteShot)
						{
							damage += 250;
						}
						else if (z != MAX_PWEAPON - 1)
						{
							if (damage <= armorleft)
							{
								shotAvail[z] = 0;
								goto draw_player_shot_loop_end;
							}
							else
							{
								playerShotData[z].shotDmg -= armorleft;
							}
						}
					}
				}
			}

draw_player_shot_loop_end:
			;
		}
	}

	/* Player movement indicators for shots that track your ship */
	for (uint i = 0; i < COUNTOF(player); ++i)
	{
		player[i].last_x_shot_move = player[i].x;
		player[i].last_y_shot_move = player[i].y;
	}
	
	/*=================================*/
	/*=======Collisions Detection======*/
	/*=================================*/
	
	for (uint i = 0; i < (twoPlayerMode ? 2 : 1); ++i)
		if (player[i].is_alive && !endLevel)
			JE_playerCollide(&player[i], i + 1);
	
	TRACE(trace_ev("STAGE player"));
	if (firstGameOver)
		JE_mainGamePlayerFunctions();      /*--------PLAYER DRAW+MOVEMENT---------*/
	TRACE(trace_ev("STAGE eshots"));

	if (!endLevel)
	{    /*MAIN DRAWING IS STOPPED STARTING HERE*/

		/* Draw Enemy Shots */
		for (int z = 0; z < ENEMY_SHOT_MAX; z++)
		{
#ifdef __FGX__
			FGX_SCAN(se, z, enemyShotAvail, ENEMY_SHOT_MAX, "BEQ @se_o");
			if (z >= ENEMY_SHOT_MAX)
				break;
#endif
			if (enemyShotAvail[z] == 0)
			{
				/* One pointer for the shot: fcc rebuilt &enemyShot[z], a far
				 * array, for every field (Phase 0 B.4). */
				EnemyShotType *const es = &enemyShot[z];

				es->sxm += es->sxc;
				es->sx += es->sxm;

				if (es->tx != 0)
				{
					if (es->sx > player[0].x)
					{
						if (es->sxm > -es->tx)
							es->sxm--;
					}
					else
					{
						if (es->sxm < es->tx)
							es->sxm++;
					}
				}

				es->sym += es->syc;
				es->sy += es->sym;

				if (es->ty != 0)
				{
					if (es->sy > player[0].y)
					{
						if (es->sym > -es->ty)
							es->sym--;
					}
					else
					{
						if (es->sym < es->ty)
							es->sym++;
					}
				}

				if (es->duration-- == 0 || es->sy > 190 || es->sy <= -14 || es->sx > 275 || es->sx <= 0)
				{
					enemyShotAvail[z] = true;
				}
				else  // check if shot collided with player
				{
					for (uint i = 0; i < (twoPlayerMode ? 2 : 1); ++i)
					{
						if (player[i].is_alive &&
						    es->sx > player[i].x - (signed)player[i].shot_hit_area_x &&
						    es->sx < player[i].x + (signed)player[i].shot_hit_area_x &&
						    es->sy > player[i].y - (signed)player[i].shot_hit_area_y &&
						    es->sy < player[i].y + (signed)player[i].shot_hit_area_y)
						{
							JE_integer tempX = es->sx;
							JE_integer tempY = es->sy;
							temp = es->sdmg;

							enemyShotAvail[z] = true;

							JE_setupExplosion(tempX, tempY, 0, 0, false, false);

							if (player[i].invulnerable_ticks == 0)
							{
								if ((temp = JE_playerDamage(temp, &player[i])) > 0)
								{
									player[i].x_velocity += (es->sxm * temp) / 2;
									player[i].y_velocity += (es->sym * temp) / 2;
								}
							}

							break;
						}
					}

					if (enemyShotAvail[z] == false)
					{
						if (es->animax != 0)
						{
							if (++es->animate >= es->animax)
								es->animate = 0;
						}

						if (es->sgr >= 500)
							blit_sprite2(VGAScreen, es->sx, es->sy, spriteSheet12, es->sgr + es->animate - 500);
						else
							blit_sprite2(VGAScreen, es->sx, es->sy, spriteSheet8, es->sgr + es->animate);
					}
				}

			}
		}
	}

	if (background3over == 1)
		draw_background_3(VGAScreen);

	/* Draw Top Enemy */
	if (topEnemyOver)
	{
		tempMapXOfs = (background3x1 == 0) ? oldMapX3Ofs : oldMapXOfs;
		tempBackMove = backMove3;
		JE_drawEnemy(75);
	}

	/* Draw Sky Enemy */
	if (skyEnemyOverAll)
	{
		lastEnemyOnScreen = enemyOnScreen;

		tempMapXOfs = mapX2Ofs;
		tempBackMove = 0;
		JE_drawEnemy(25);

		if (enemyOnScreen == lastEnemyOnScreen)
		{
			if (stopBackgroundNum == 2)
				stopBackgroundNum = 9;
		}
	}

	/*-------------------------- Sequenced Explosions -------------------------*/
	enemyStillExploding = false;
	for (int i = 0; i < MAX_REPEATING_EXPLOSIONS; i++)
	{
		if (rep_explosions[i].ttl != 0)
		{
			enemyStillExploding = true;

			if (rep_explosions[i].delay > 0)
			{
				rep_explosions[i].delay--;
				continue;
			}

			rep_explosions[i].y += backMove2 + 1;
			JE_integer tempX = rep_explosions[i].x + (mt_rand() % 24) - 12;
			JE_integer tempY = rep_explosions[i].y + (mt_rand() % 27) - 24;

			if (rep_explosions[i].big)
			{
				JE_setupExplosionLarge(false, 2, tempX, tempY);

				if (rep_explosions[i].ttl == 1 || mt_rand() % 5 == 1)
					soundQueue[7] = S_EXPLOSION_11;
				else
					soundQueue[6] = S_EXPLOSION_9;

				rep_explosions[i].delay = 4 + (mt_rand() % 3);
			}
			else
			{
				JE_setupExplosion(tempX, tempY, 0, 1, false, false);

				soundQueue[5] = S_EXPLOSION_4;

				rep_explosions[i].delay = 3;
			}

			rep_explosions[i].ttl--;
		}
	}

	/*---------------------------- Draw Explosions ----------------------------*/
#ifdef __FGX__
	/* The update is fgx_explosion_update's, all slots in one call; what is
	 * left is the draw, of the slots it kept, in slot order. */
	const int fgx_n = fgx_explosion_update();
	for (int k = 0; k < fgx_n; k++)
	{
#ifdef TYR_CARD
		if (fgx_card_on && VGAScreen == game_screen)
		{
			if (fgxc_data == explosionSpriteSheet.data)
				k = fgx_explosion_blit(k, fgx_n);
			if (k < fgx_n && fgxc_n >= fgxc_max)
			{
				fgx_card_full(fgx_n - k);
				break;
			}
			if (k >= fgx_n)
				break;
		}
#endif
		const Explosion *const ex = (const Explosion *)((const char *)&explosions[0] + (FGX_EX_DRAW[k] - (Uint16)(unsigned long)&explosions[0]));

		if (explosionTransparent)
			blit_sprite2_blend(VGAScreen, ex->x, ex->y, explosionSpriteSheet, ex->sprite + 1);
		else
			blit_sprite2(VGAScreen, ex->x, ex->y, explosionSpriteSheet, ex->sprite + 1);
	}
#else
	for (int j = 0; j < MAX_EXPLOSIONS; j++)
	{
		if (explosions[j].ttl != 0)
		{
			if (!explosions[j].fixedPosition)
			{
				explosions[j].sprite++;
				explosions[j].y += explodeMove;
			}
			else if (explosions[j].followPlayer)
			{
				explosions[j].x += explosionFollowAmountX;
				explosions[j].y += explosionFollowAmountY;
			}
			explosions[j].y += explosions[j].deltaY;

			if (explosions[j].y > 200 - 14)
			{
				explosions[j].ttl = 0;
			}
			else
			{
				if (explosionTransparent)
					blit_sprite2_blend(VGAScreen, explosions[j].x, explosions[j].y, explosionSpriteSheet, explosions[j].sprite + 1);
				else
					blit_sprite2(VGAScreen, explosions[j].x, explosions[j].y, explosionSpriteSheet, explosions[j].sprite + 1);

				explosions[j].ttl--;
			}
		}
	}
#endif

	if (!portConfigChange)
		portConfigDone = true;

	/*-----------------------BACKGROUNDS------------------------*/
	/*-----------------------BACKGROUND 2------------------------*/
	if (!(smoothies[2-1] && processorType < 4) &&
	    !(smoothies[1-1] && processorType == 3))
	{
		if (background2over == 2)
		{
			if (wild && !background2notTransparent)
				draw_background_2_blend(VGAScreen);
			else
				draw_background_2(VGAScreen);
		}
	}

	/*-------------------------Warning---------------------------*/
	if ((player[0].is_alive && player[0].armor < 6) ||
	    (twoPlayerMode && !galagaMode && player[1].is_alive && player[1].armor < 6))
	{
		int armor_amount = (player[0].is_alive && player[0].armor < 6) ? player[0].armor : player[1].armor;

		if (armorShipDelay > 0)
		{
			armorShipDelay--;
		}
		else
		{
			tempW = 560;
			b = JE_newEnemy(50, tempW, 0);
			if (b > 0)
			{
				enemy[b-1].enemydie = 560 + (mt_rand() % 3) + 1;
				enemy[b-1].eyc -= backMove3;
				enemy[b-1].armorleft = 4;
			}
			armorShipDelay = 500;
		}

		if ((player[0].is_alive && player[0].armor < 6 && (!isNetworkGame || thisPlayerNum == 1)) ||
		    (twoPlayerMode && player[1].is_alive && player[1].armor < 6 && (!isNetworkGame || thisPlayerNum == 2)))
		{

			tempW = armor_amount * 4 + 8;
			if (warningSoundDelay > tempW)
				warningSoundDelay = tempW;

			if (warningSoundDelay > 1)
			{
				warningSoundDelay--;
			}
			else
			{
				soundQueue[7] = S_WARNING;
				warningSoundDelay = tempW;
			}

			warningCol += warningColChange;
			if (warningCol > 113 + (14 - (armor_amount * 2)))
			{
				warningColChange = -warningColChange;
				warningCol = 113 + (14 - (armor_amount * 2));
			}
			else if (warningCol < 113)
			{
				warningColChange = -warningColChange;
			}
			fill_rectangle_xy(VGAScreen, 24, 181, 138, 183, warningCol);
			fill_rectangle_xy(VGAScreen, 175, 181, 287, 183, warningCol);
			fill_rectangle_xy(VGAScreen, 24, 0, 287, 3, warningCol);

			JE_outText(VGAScreen, 140, 178, "WARNING", 7, (warningCol % 16) / 2);

		}
	}

	/*------- Random Explosions --------*/
	if (randomExplosions && mt_rand() % 10 == 1)
	{
		// Not in the call: compilers differ in which argument they work out first.
		const int explosionX = mt_rand() % 280;
		const int explosionY = mt_rand() % 180;
		JE_setupExplosionLarge(false, 20, explosionX, explosionY);
	}

	/*=================================*/
	/*=======The Sound Routine=========*/
	/*=================================*/
	if (firstGameOver)
	{
		temp = 0;
		for (temp2 = 0; temp2 < COUNTOF(soundQueue); temp2++)
		{
			if (soundQueue[temp2] != S_NONE)
			{
				temp = soundQueue[temp2];
				if (temp2 == 3)
					temp3 = fxPlayVol;
				else if (temp == 15)
					temp3 = fxPlayVol / 4;
				else   /*Lightning*/
					temp3 = fxPlayVol / 2;

				TRACE(trace_ev("SFX %d ch %d", temp, temp2));
				multiSamplePlay(soundSamples[temp-1], soundSampleCount[temp-1], temp2, temp3);

				soundQueue[temp2] = S_NONE;
			}
		}
	}

	if (returnActive && enemyOnScreen == 0)
	{
		JE_eventJump(65535);
		returnActive = false;
	}

	/*-------      DEbug      ---------*/
	debugTime = SDL_GetTicks();

	if (debug)
	{
		for (size_t i = 0; i < 9; i++)
		{
			tempStr[i] = '0' + smoothies[i];
		}
		tempStr[9] = '\0';
		sprintf(buffer, "SM = %s", tempStr);
		JE_outText(VGAScreen, 30, 70, buffer, 4, 0);

		sprintf(buffer, "Memory left = %d", -1);
		JE_outText(VGAScreen, 30, 80, buffer, 4, 0);
		sprintf(buffer, "Enemies onscreen = %d", enemyOnScreen);
		JE_outText(VGAScreen, 30, 90, buffer, 6, 0);

		debugHist += debugTime - lastDebugTime;
		debugHistCount++;
		sprintf(tempStr, "%2.3f", debugHistCount / (debugHist * 1e-3f));
		sprintf(buffer, "X:%d Y:%-5d  %s FPS  %d %d %d %d", (mapX - 1) * 12 + player[0].x, curLoc, tempStr, player[0].x_velocity, player[0].y_velocity, player[0].x, player[0].y);
		JE_outText(VGAScreen, 45, 175, buffer, 15, 3);
		lastDebugTime = debugTime;
	}

	if (displayTime > 0)
	{
		displayTime--;
		JE_outTextAndDarken(VGAScreen, 90, 10, miscText[59], 15, (JE_byte)flash - 8, FONT_SHAPES);
		flash += flashChange;
		if (flash > 4 || flash == 0)
			flashChange = -flashChange;
	}

	/*--------  Level Timer    ---------*/
	if (levelTimer && levelTimerCountdown > 0)
	{
		levelTimerCountdown--;
		if (levelTimerCountdown == 0)
			JE_eventJump(levelTimerJumpTo);

		if (levelTimerCountdown > 200)
		{
			if (levelTimerCountdown % 100 == 0)
				soundQueue[7] = S_WARNING;

			if (levelTimerCountdown % 10 == 0)
				soundQueue[6] = S_CLICK;
		}
		else if (levelTimerCountdown % 20 == 0)
		{
			soundQueue[7] = S_WARNING;
		}

		JE_textShade (VGAScreen, 140, 6, miscText[66], 7, (levelTimerCountdown % 20) / 3, FULL_SHADE);
#ifdef __FGX__
		fgx_countdown(buffer, levelTimerCountdown);
#else
		sprintf(buffer, "%.1f", levelTimerCountdown / 100.0f);
#endif
		JE_dString (VGAScreen, 100, 2, buffer, SMALL_FONT_SHAPES);
	}

	/*GAME OVER*/
	if (!constantPlay && !constantDie)
	{
		if (allPlayersGone)
		{
			if (player[0].exploding_ticks > 0 || player[1].exploding_ticks > 0)
			{
				if (galagaMode)
					player[1].exploding_ticks = 0;

				musicFade = true;
			}
			else
			{
				if (playDemo || normalBonusLevelCurrent || bonusLevelCurrent)
					reallyEndLevel = true;
				else
					JE_dString(VGAScreen, 120, 60, miscText[21], FONT_SHAPES); // game over

				if (firstGameOver)
				{
					if (!playDemo)
					{
						play_song(SONG_GAMEOVER);
						set_volume(tyrMusicVolume, fxVolume);
					}
					firstGameOver = false;
				}

				if (!playDemo)
				{
					push_joysticks_as_keyboard();

					if (hasInput(INPUT_NO_MOTION))
						reallyEndLevel = true;
				}

				if (isNetworkGame)
					reallyEndLevel = true;
			}
		}
	}

	if (playDemo) // input stops demo
	{
		push_joysticks_as_keyboard();

		if (hasInput(INPUT_NO_MOTION))
		{
			reallyEndLevel = true;

			stoppedDemo = true;
		}
	}
	else // input handling for pausing, menu, cheats
	{
		// Ensure gameplay input does not affect pause or menu.
		mouseClearInput();

		if (keyboardHasInput())
		{
			// Pause, menu, and cheats are triggered on keysactive, so this is fine.
			keyboardClearInput();

			skipStarShowVGA = false;
			JE_mainKeyboardInput();
			if (skipStarShowVGA)
				goto level_loop;
		}

#ifdef NDEBUG
		if (pause_pressed || !windowHasFocus)
#else
		if (pause_pressed)
#endif
		{
			pause_pressed = false;

			if (isNetworkGame)
				pauseRequest = true;
			else
#if defined(__FGX__) && defined(TYR_CARD)
				pause_waits = true;  // until the tick's sprites are all there
#else
				JE_pauseGame();
#endif
		}

		if (ingamemenu_pressed)
		{
			ingamemenu_pressed = false;

			if (isNetworkGame)
			{
				inGameMenuRequest = true;
			}
			else
			{
				yourInGameMenuRequest = true;
				JE_doInGameSetup();
				skipStarShowVGA = true;
			}
		}
	}

	/*Network Update*/
#ifdef WITH_NETWORK
	if (isNetworkGame)
	{
		if (!reallyEndLevel)
		{
			Uint16 requests = (pauseRequest == true) |
			                  (inGameMenuRequest == true) << 1 |
			                  (skipLevelRequest == true) << 2 |
			                  (nortShipRequest == true) << 3;
			SDLNet_Write16(requests,        &packet_state_out[0]->data[14]);

			SDLNet_Write16(difficultyLevel, &packet_state_out[0]->data[16]);
			SDLNet_Write16(player[0].x,     &packet_state_out[0]->data[18]);
			SDLNet_Write16(player[1].x,     &packet_state_out[0]->data[20]);
			SDLNet_Write16(player[0].y,     &packet_state_out[0]->data[22]);
			SDLNet_Write16(player[1].y,     &packet_state_out[0]->data[24]);
			SDLNet_Write16(curLoc,          &packet_state_out[0]->data[26]);

			TRACE_CTL(trace_from());
			network_state_send();
			TRACE_CTL(trace_to(1));

			TRACE_CTL(trace_from());
			const bool state_in = network_state_update();
			TRACE_CTL(trace_to(2));
			if (state_in)
			{
				assert(SDLNet_Read16(&packet_state_in[0]->data[26]) == SDLNet_Read16(&packet_state_out[network_delay]->data[26]));

				requests = SDLNet_Read16(&packet_state_in[0]->data[14]) ^ SDLNet_Read16(&packet_state_out[network_delay]->data[14]);
				if (requests & 1)
				{
#if defined(__FGX__) && defined(TYR_CARD)
					pause_waits = true;  // until the tick's sprites are all there
#else
					JE_pauseGame();
#endif
				}
				if (requests & 2)
				{
					yourInGameMenuRequest = SDLNet_Read16(&packet_state_out[network_delay]->data[14]) & 2;
					JE_doInGameSetup();
					yourInGameMenuRequest = false;
					if (haltGame)
						reallyEndLevel = true;
				}
				if (requests & 4)
				{
					levelTimer = true;
					levelTimerCountdown = 0;
					endLevel = true;
					levelEnd = 40;
				}
				if (requests & 8) // nortship
				{
					player[0].items.ship = 12;                     // Nort Ship
					player[0].items.special = 13;                  // Astral Zone
					player[0].items.weapon[FRONT_WEAPON].id = 36;  // NortShip Super Pulse
					player[0].items.weapon[REAR_WEAPON].id = 37;   // NortShip Spreader
					shipGr = 1;
				}

				for (int i = 0; i < 2; i++)
				{
					if (SDLNet_Read16(&packet_state_in[0]->data[18 + i * 2]) != SDLNet_Read16(&packet_state_out[network_delay]->data[18 + i * 2]) || SDLNet_Read16(&packet_state_in[0]->data[20 + i * 2]) != SDLNet_Read16(&packet_state_out[network_delay]->data[20 + i * 2]))
					{
						char temp[64];
						sprintf(temp, "Player %d is unsynchronized!", i + 1);

						JE_textShade(game_screen, 40, 110 + i * 10, temp, 9, 2, FULL_SHADE);
					}
				}
			}
		}

		JE_clearSpecialRequests();
	}
#endif

	/** Test **/
	JE_drawSP();

	/*Filtration*/
	if (filterActive)
	{
		JE_filterScreen(levelFilter, levelBrightness);
	}

	TRACE(trace_ev("STAGE hud"));
	draw_boss_bar();

	JE_inGameDisplays();

#if defined(__FGX__) && defined(TYR_CARD)
	if (pause_waits)
	{
		pause_waits = false;
		JE_pauseGame();
	}
#endif

	VGAScreen = VGAScreenSeg; /* side-effect of game_screen */

	if (!playerEndLevel && !skipStarShowVGA)
	{
#if defined(__FGX__) && defined(TYR_CARD)
		fgx_card_tick();  /* Phase 0 C: the tick's sprites to the card */
#endif
		TRACE_CTL(trace_frame(1));
		if (starShowVGASpecialCode == 1)
		{
			showFlipped(VGAScreenSeg, game_screen);
		}
		else if (starShowVGASpecialCode == 2 && processorType >= 2)
		{
			showHeadlight(VGAScreenSeg, game_screen, player[0].x, player[0].y);
		}
		else
		{
			showNormal(VGAScreenSeg, game_screen);
		}

		// Scale the screen before the delay so that it can be presented
		// immediately after it.
		scale_and_render_screen(VGAScreen);

		if (smoothScroll != 0 /*&& thisPlayerNum != 2*/)
		{
			TRACE_CTL(trace_from());
			delayUntilElapsed();
			TRACE_CTL(trace_to(0));

#if defined(__FGX__) && defined(TYR_CARD)
			if (fgx_card_late)
				setFrameCountLate(frameCountMax);
			else
#endif
			setFrameCount(frameCountMax);
		}

		present_screen();
	}

	quitRequested = false;
	skipStarShowVGA = false;

	/*Start backgrounds if no enemies on screen
	  End level if number of enemies left to kill equals 0.*/
	if (stopBackgroundNum == 9 && backMove == 0 && !enemyStillExploding)
	{
		backMove = 1;
		backMove2 = 2;
		backMove3 = 3;
		explodeMove = 2;
		stopBackgroundNum = 0;
		stopBackgrounds = false;
		if (waitToEndLevel)
		{
			endLevel = true;
			levelEnd = 40;
		}
		if (allPlayersGone)
		{
			reallyEndLevel = true;
		}
	}

	if (!endLevel && enemyOnScreen == 0)
	{
		if (readyToEndLevel && !enemyStillExploding)
		{
			if (levelTimerCountdown > 0)
			{
				levelTimer = false;
			}
			readyToEndLevel = false;
			endLevel = true;
			levelEnd = 40;
			if (allPlayersGone)
			{
				reallyEndLevel = true;
			}
		}
		if (stopBackgrounds)
		{
			stopBackgrounds = false;
			backMove = 1;
			backMove2 = 2;
			backMove3 = 3;
			explodeMove = 2;
		}
	}

	/*Other Network Functions*/
	JE_handleChat();

	handleSdlEvents();

	if (reallyEndLevel)
	{
		goto start_level;
	}
	goto level_loop;
}

static void readEpisodeString(File *file, char *dst, size_t size)
{
	readEncryptedString(file, dst, size);

	if (file->error)
	{
		logFatal("Failed to read from file '%s': %s", episodeFilename, fileGetError(file));
		exit(EXIT_FAILURE);
	}
}

/* --- Load Level/Map Data --- */
void JE_loadMap(void)
{
	JE_DanCShape shape;

	JE_word x, y;
	JE_integer yy;
	JE_word mapSh[3][128]; /* [1..3, 0..127] */
	JE_byte *ref[3][128]; /* [1..3, 0..127] */
	char s[256];

#ifdef __FGX__
	/* FGX: these two are fgx/port/fgx_far.c's, the stack being small */
#define mapBuf (*fgx_mapBuf_p)
#define pic_buffer (*fgx_picbuf_p)
#else
	JE_byte mapBuf[15 * 600]; /* [1..15 * 600] */
#endif
	JE_word bufLoc;

	char buffer[256];
	int i;
#ifndef __FGX__
	Uint8 pic_buffer[320*200]; /* screen buffer, 8-bit specific */
#endif
	Uint8 *vga, *pic, *vga2; /* screen pointer, 8-bit specific */

	lastCubeMax = cubeMax;

	/*Defaults*/
	songBuy = DEFAULT_SONG_BUY;  /*Item Screen default song*/

	/* Load LEVELS.DAT - Section = MAINLEVEL */
	saveLevel = mainLevel;

new_game:
	galagaMode  = false;
	useLastBank = false;
	extraGame   = false;
	haltGame = false;

	gameLoaded = false;

	if (!playDemo)
	{
		do
		{
			File episodeFile = dataFileOpen(episodeFilename, "rb");
			if (episodeFile.error)
			{
				logFatal("Failed to open file '%s': %s", episodeFilename, fileGetError(&episodeFile));
				exit(EXIT_FAILURE);
			}

			jumpSection = false;
			loadLevelOk = false;

			/* Seek Section # Mainlevel */
			for (uint i = 0; i < mainLevel; )
			{
				readEpisodeString(&episodeFile, s, sizeof s);

				if (s[0] == '*')
				{
					s[0] = ' ';
					i++;
				}
			}

			ESCPressed = false;

			do
			{
				if (gameLoaded)
				{
					fileClose(&episodeFile);

					if (mainLevel == 0)  // if quit itemscreen
						return;          // back to title screen
					else
						goto new_game;
				}

				memset(s, 0, sizeof s);

				readEpisodeString(&episodeFile, s, sizeof s);

				if (s[0] == ']')
				{
					switch (s[1])
					{
					case 'A':  // Show animation.
						playAnim("tyrend.anm", 0, 7);
						break;

					case 'G':  // Set next level choices.
						mapOrigin = atoi(s + 4);
						mapPNum   = atoi(s + 7);
						for (i = 0; i < mapPNum; i++)
						{
							mapPlanet[i] = atoi(s + 1 + (i + 1) * 8);
							mapSection[i] = atoi(s + 4 + (i + 1) * 8);
						}
						break;

					case '?':  // Set data cubes.
						temp = atoi(s + 4);
						if (temp > COUNTOF(cubeList))
							temp = COUNTOF(cubeList);
						for (i = 0; i < temp; i++)
							cubeList[i] = atoi(s + 3 + (i + 1) * 4);
						if (cubeMax > temp)
							cubeMax = temp;
						break;

					case '!':  // Set number of data cubes acquired.
						cubeMax = atoi(s + 4);    /*Auto set CubeMax*/
						if (cubeMax > COUNTOF(cubeList))
							cubeMax = COUNTOF(cubeList);
						break;

					case '+':  // Increase number of data cubes acquired.
						temp = atoi(s + 4);
						cubeMax += temp;
						if (cubeMax > COUNTOF(cubeList))
							cubeMax = COUNTOF(cubeList);
						break;

					case 'g':  // Enable GALAGA mode.  (Used for bonus games.)
						galagaMode = true;

						player[1].items = player[0].items;
						player[1].items.weapon[REAR_WEAPON].id = 15;  // Vulcan Cannon
						for (uint i = 0; i < COUNTOF(player[1].items.sidekick); ++i)
							player[1].items.sidekick[i] = 0;          // None
						break;

					case 'x':  // Enable bonus game.
						extraGame = true;
						break;

					case 'e':  // Enable ENGAGE mode.  (Used for bonus games.)
						doNotSaveBackup = true;
						constantDie = false;
						onePlayerAction = true;
						superTyrian = true;
						twoPlayerMode = false;

						player[0].cash = 0;

						player[0].items.ship = 13;                     // The Stalker 21.126
						player[0].items.weapon[FRONT_WEAPON].id = 39;  // Atomic RailGun
						player[0].items.weapon[REAR_WEAPON].id = 0;    // None
						for (uint i = 0; i < COUNTOF(player[0].items.sidekick); ++i)
							player[0].items.sidekick[i] = 0;           // None
						player[0].items.generator = 2;                 // Advanced MR-12
						player[0].items.shield = 4;                    // Advanced Integrity Field
						player[0].items.special = 0;                   // None

						player[0].items.weapon[FRONT_WEAPON].power = 3;
						player[0].items.weapon[REAR_WEAPON].power = 1;
						break;

					case 'J':  // Jump to section.
						temp = atoi(s + 3);
						mainLevel = temp;
						jumpSection = true;
						break;

					case '2':  // Jump to section in two-player or one-player arcade.
						temp = atoi(s + 3);
						if (twoPlayerMode || onePlayerAction)
						{
							mainLevel = temp;
							jumpSection = true;
						}
						break;

					case 'w':  // Jump to section if player has Stalker 21.126.
						temp = atoi(s + 3);   /*Allowed to go to Time War?*/
						if (player[0].items.ship == 13)
						{
							mainLevel = temp;
							jumpSection = true;
						}
						break;

					case 't':  // Jump to section if level timer expired.
						temp = atoi(s + 3);
						if (levelTimer && levelTimerCountdown == 0)
						{
							mainLevel = temp;
							jumpSection = true;
						}
						break;

					case 'l':  // Jump to section if player died.
						temp = atoi(s + 3);
						if (!all_players_alive())
						{
							mainLevel = temp;
							jumpSection = true;
						}
						break;

					case 's':  // Set section that will be stored in saved game to current section.
						saveLevel = mainLevel;
						break; /*store savepoint*/

					case 'b':  // Explicit auto-save.  (Used before bonus games.)
						if (twoPlayerMode)
							temp = 22;
						else
							temp = 11;
						JE_saveGame(11, "LAST LEVEL    ");
						break;

					case 'i':  // Set menu music track.
						temp = atoi(s + 3);
						songBuy = temp - 1;
						break;

					case 'I':  // Menu.
						/*Load Items Available Information*/
						memset(&itemAvail, 0, sizeof(itemAvail));

						for (int i = 0; i < 9; ++i)
						{
							readEpisodeString(&episodeFile, s, sizeof s);

							char buf[256];
							strncpy(buf, (strlen(s) > 8) ? s + 8 : "", sizeof(buf));

							int j = 0, temp;
							while (str_pop_int(buf, &temp))
								itemAvail[i][j++] = temp;
							itemAvailMax[i] = j;
						}

						JE_itemScreen();
						break;

					case 'L':  // Play level.
						nextLevel = atoi(s + 9);
						SDL_strlcpy(levelName, s + 13, 10);
						levelSong = atoi(s + 22);
						if (nextLevel == 0)
						{
							nextLevel = mainLevel + 1;
						}
						lvlFileNum = atoi(s + 25);
						loadLevelOk = true;
						bonusLevelCurrent = (strlen(s) > 28) & (s[28] == '$');
						normalBonusLevelCurrent = (strlen(s) > 27) & (s[27] == '$');
						gameJustLoaded = false;
						break;

					case '@':  // Toggle text color bank.
						useLastBank = !useLastBank;
						break;

					case 'Q':  // End of episode.
						ESCPressed = false;
						temp = secretHint + (mt_rand() % 3) * 3;

						if (twoPlayerMode)
						{
							for (uint i = 0; i < 2; ++i)
								snprintf(levelWarningText[i], sizeof(*levelWarningText), "%s %lu", miscText[40 + i], player[i].cash);
							strcpy(levelWarningText[2], "");
							levelWarningLines = 3;
						}
						else
						{
							sprintf(levelWarningText[0], "%s %lu", miscText[37], JE_totalScore(&player[0]));
							strcpy(levelWarningText[1], "");
							levelWarningLines = 2;
						}

						// Skip to hint.
						for (int i = 0; i < temp - 1; ++i)
						{
							while (true)
							{
								readEpisodeString(&episodeFile, s, sizeof s);

								if (s[0] == '#')
									break;
							}
						}

						// Read hint.
						while (true)
						{
							readEpisodeString(&episodeFile, s, sizeof s);

							if (s[0] == '#')
								break;

							if (levelWarningLines >= COUNTOF(levelWarningText))
							{
								logWarn("Hint has too many lines.");
								continue;
							}

							SDL_strlcpy(levelWarningText[levelWarningLines], s, sizeof *levelWarningText);
							levelWarningLines++;
						}

						frameCountMax = 4;
						if (!constantPlay)
							JE_displayText();

						fade_black(15);

						JE_nextEpisode();

						if (jumpBackToEpisode1 && !twoPlayerMode)
						{
							JE_loadPic(VGAScreen, 1, false); // huh?
							JE_clr256(VGAScreen);

							if (superTyrian)
							{
								// if completed Zinglon's Revenge, show SuperTyrian and Destruct codes
								// if completed SuperTyrian, show Nort-Ship Z code
								superArcadeMode = (initialDifficulty == DIFFICULTY_ZINGLON) ? 8 : 1;
							}

							if (superArcadeMode < SA_ENGAGE)
							{
								if (SANextShip[superArcadeMode] == SA_ENGAGE)
								{
									sprintf(buffer, "%s %s", miscTextB[4], pName[0]);
									JE_dString(VGAScreen, JE_fontCenter(buffer, FONT_SHAPES), 100, buffer, FONT_SHAPES);

									sprintf(buffer, "Or play... %s", specialName[7]);
									JE_dString(VGAScreen, 80, 180, buffer, SMALL_FONT_SHAPES);
								}
								else
								{
									JE_dString(VGAScreen, JE_fontCenter(superShips[0], FONT_SHAPES), 30, superShips[0], FONT_SHAPES);
									JE_dString(VGAScreen, JE_fontCenter(superShips[SANextShip[superArcadeMode]], SMALL_FONT_SHAPES), 100, superShips[SANextShip[superArcadeMode]], SMALL_FONT_SHAPES);
								}

								if (SANextShip[superArcadeMode] < SA_NORTSHIPZ)
									blit_sprite2x2(VGAScreen, 148, 70, spriteSheet9, ships[SAShip[SANextShip[superArcadeMode]-1]].shipgraphic);
								else if (SANextShip[superArcadeMode] == SA_NORTSHIPZ)
									trentWin = true;

								sprintf(buffer, "Type %s at Title", specialName[SANextShip[superArcadeMode]-1]);
								JE_dString(VGAScreen, JE_fontCenter(buffer, SMALL_FONT_SHAPES), 160, buffer, SMALL_FONT_SHAPES);
								JE_showVGA();

								fade_palette(colors, 50, 0, 255);

								if (!constantPlay)
									waitUntilGetInput();
							}

							jumpSection = true;

							if (isNetworkGame)
								JE_readTextSync();

							if (superTyrian)
							{
								fade_black(10);

								// back to titlescreen
								mainLevel = 0;
								return;
							}
						}
						break;

					case 'P':  // Show picture or clear and set palette.
						if (!constantPlay)
						{
							JE_word tempX = atoi(s + 3);
							if (tempX > 900)
							{
								memcpy(colors, palettes[pcxpal[tempX-1 - 900]], sizeof(colors));
								JE_clr256(VGAScreen);
								JE_showVGA();
								fade_palette(colors, 1, 0, 255);
							}
							else
							{
								if (tempX == 0)
									JE_loadPCX("tshp2.pcx");
								else
									JE_loadPic(VGAScreen, tempX, false);

								JE_showVGA();
								fade_palette(colors, 10, 0, 255);
							}
						}
						break;

					case 'U':  // Pan up to picture.
						if (!constantPlay)
						{
							memcpy(VGAScreen2->pixels, VGAScreen->pixels, VGAScreen2->pitch * VGAScreen2->h);

							JE_word tempX = atoi(s + 3);
							JE_loadPic(VGAScreen, tempX, false);
							memcpy(pic_buffer, VGAScreen->pixels, sizeof(pic_buffer));
#if defined(__FGX__) && defined(TYR_CARD)
							if (fgx_card_slide_start(pic_buffer))
							{
								for (int z = 0; z <= 199 && !ESCPressed; z++)
								{
									setFrameCount(1);
									fgx_card_slide('U', z);
									if (waitUntilGetInputOrElapsed())
										break;
								}
								fgx_card_slide_end();
								break;
							}
#endif

							for (int z = 0; z <= 199; z++)
							{
								if (ESCPressed)
									break;

								vga = VGAScreen->pixels;
								vga2 = VGAScreen2->pixels;
								pic = pic_buffer + (199 - z) * 320;

								setFrameCount(1);

								for (y = 0; y <= 199; y++)
								{
									if (y <= z)
									{
										memcpy(vga, pic, 320);
										pic += 320;
									}
									else
									{
										memcpy(vga, vga2, VGAScreen->pitch);
										vga2 += VGAScreen->pitch;
									}
									vga += VGAScreen->pitch;
								}

								JE_showVGA();

								if (waitUntilGetInputOrElapsed())
									break;
							}

							memcpy(VGAScreen->pixels, pic_buffer, sizeof(pic_buffer));
						}
						break;

					case 'V':  // Slide picture up.
						if (!constantPlay)
						{
							memcpy(VGAScreen2->pixels, VGAScreen->pixels, VGAScreen2->pitch * VGAScreen2->h);

							JE_word tempX = atoi(s + 3);
							JE_loadPic(VGAScreen, tempX, false);
							memcpy(pic_buffer, VGAScreen->pixels, sizeof(pic_buffer));
#if defined(__FGX__) && defined(TYR_CARD)
							if (fgx_card_slide_start(pic_buffer))
							{
								for (int z = 0; z <= 199 && !ESCPressed; z++)
								{
									setFrameCount(1);
									fgx_card_slide('V', z);
									if (waitUntilGetInputOrElapsed())
										break;
								}
								fgx_card_slide_end();
								break;
							}
#endif

							for (int z = 0; z <= 199; z++)
							{
								if (ESCPressed)
									break;

								vga = VGAScreen->pixels;
								vga2 = VGAScreen2->pixels;
								pic = pic_buffer;

								setFrameCount(1);

								for (y = 0; y < 199; y++)
								{
									if (y <= 199 - z)
									{
										memcpy(vga, vga2, VGAScreen->pitch);
										vga2 += VGAScreen->pitch;
									}
									else
									{
										memcpy(vga, pic, 320);
										pic += 320;
									}
									vga += VGAScreen->pitch;
								}

								JE_showVGA();

								if (waitUntilGetInputOrElapsed())
									break;
							}

							memcpy(VGAScreen->pixels, pic_buffer, sizeof(pic_buffer));
						}
						break;

					case 'R':  // Pan right to picture.
						if (!constantPlay)
						{
							memcpy(VGAScreen2->pixels, VGAScreen->pixels, VGAScreen2->pitch * VGAScreen2->h);

							JE_word tempX = atoi(s + 3);
							JE_loadPic(VGAScreen, tempX, false);
							memcpy(pic_buffer, VGAScreen->pixels, sizeof(pic_buffer));
#if defined(__FGX__) && defined(TYR_CARD)
							if (fgx_card_slide_start(pic_buffer))
							{
								for (int z = 0; z <= 318 && !ESCPressed; z++)
								{
									setFrameCount(1);
									fgx_card_slide('R', z);
									if (waitUntilGetInputOrElapsed())
										break;
								}
								fgx_card_slide_end();
								break;
							}
#endif

							for (int z = 0; z <= 318; z++)
							{
								if (ESCPressed)
									break;

								vga = VGAScreen->pixels;
								vga2 = VGAScreen2->pixels;
								pic = pic_buffer;

								setFrameCount(1);

								for (y = 0; y < 200; y++)
								{
									memcpy(vga, vga2 + z, 319 - z);
									vga += 320 - z;
									vga2 += VGAScreen2->pitch;
									memcpy(vga, pic, z + 1);
									vga += z;
									pic += 320;
								}

								JE_showVGA();

								if (waitUntilGetInputOrElapsed())
									break;
							}

							memcpy(VGAScreen->pixels, pic_buffer, sizeof(pic_buffer));
						}
						break;

					case 'C':  // Fade to black, clear, and reset palette.
						if (!isNetworkGame)
						{
							fade_black(10);
						}
						JE_clr256(VGAScreen);
						JE_showVGA();
						memcpy(colors, palettes[7], sizeof(colors));
						set_palette(colors, 0, 255);
						break;

					case 'B':  // Fade to black.
						if (!isNetworkGame)
						{
							fade_black(10);
						}
						break;

					case 'F':  // Flash and clear.
						if (!isNetworkGame)
						{
							fade_white(100);
							fade_black(30);
						}
						JE_clr256(VGAScreen);
						JE_showVGA();
						break;

					case 'W':  // Show text, optionally with warning flashers and sirens.
						if (!constantPlay)
						{
							if (!ESCPressed)
							{
								warningCol = 14 * 16 + 5;
								warningColChange = 1;
								warningSoundDelay = 0;
								levelWarningDisplay = (s[2] == 'y');
								levelWarningLines = 0;
								frameCountMax = atoi(s + 4);
								setFrameCount2(6);
								warningRed = frameCountMax / 10;
								frameCountMax = frameCountMax % 10;

								// Read text.
								while (true)
								{
									readEpisodeString(&episodeFile, s, sizeof s);

									if (s[0] == '#')
										break;

									if (levelWarningLines >= COUNTOF(levelWarningText))
									{
										logWarn("Text has too many lines.");
										continue;
									}

									SDL_strlcpy(levelWarningText[levelWarningLines], s, sizeof *levelWarningText);
									levelWarningLines++;
								}

								JE_displayText();
							}
						}
						break;

					case 'H':  // Jump to section if difficulty is less than hard.
						if (initialDifficulty < DIFFICULTY_HARD)
						{
							mainLevel = atoi(s + 4);
							jumpSection = true;
						}
						break;

					case 'h':  // Skip next line of script if difficulty is hard or higher.
						if (initialDifficulty > DIFFICULTY_NORMAL)
						{
							readEpisodeString(&episodeFile, s, sizeof s);
						}
						break;

					case 'S':  // (Not used.)
						if (isNetworkGame)
						{
							JE_readTextSync();
						}
						break;

					case 'n':  // End of scene.
						ESCPressed = false;
						break;

					case 'M':  // Play music track.
						temp = atoi(s + 3);
						play_song(temp - 1);
						break;
					}
				}

			} while (!(loadLevelOk || jumpSection));

			fileClose(&episodeFile);

		} while (!loadLevelOk);
	}

	if (playDemo)
	{
		beginPlayDemo();
	}
	else
	{
		fade_black(50);

		if (recordDemo)
			beginRecordDemo();
	}

	File levelFile = dataFileOpen(levelFilename, "rb");
	if (levelFile.error)
	{
		logFatal("Failed to open file '%s': %s", levelFilename, fileGetError(&levelFile));
		exit(EXIT_FAILURE);
	}

	fileSetPosition(&levelFile, lvlPos[(lvlFileNum-1) * 2]);

	JE_char char_mapFile;
	JE_char char_shapeFile;
	char_mapFile   = fileReadChar(&levelFile);
	char_shapeFile = fileReadChar(&levelFile);
	mapX           = fileReadU16(&levelFile);
	mapX2          = fileReadU16(&levelFile);
	mapX3          = fileReadU16(&levelFile);
	(void)char_mapFile;

	levelEnemyMax = fileReadU16(&levelFile);
	fileReadU16Array(&levelFile, levelEnemy, levelEnemyMax);

	maxEvent = fileReadU16(&levelFile);
	if (maxEvent >= COUNTOF(eventRec))
	{
		logFatal("Level has too many events.");
		exit(EXIT_FAILURE);
	}
	for (x = 0; x < maxEvent; x++)
	{
		eventRec[x].eventtime = fileReadU16(&levelFile);
		eventRec[x].eventtype = fileReadU8(&levelFile);
		eventRec[x].eventdat  = fileReadS16(&levelFile);
		eventRec[x].eventdat2 = fileReadS16(&levelFile);
		eventRec[x].eventdat3 = fileReadS8(&levelFile);
		eventRec[x].eventdat5 = fileReadS8(&levelFile);
		eventRec[x].eventdat6 = fileReadS8(&levelFile);
		eventRec[x].eventdat4 = fileReadU8(&levelFile);
	}
	eventRec[x].eventtime = 65500;  /*Not needed but just in case*/

	/*debuginfo('Level loaded.');*/

	/*debuginfo('Loading Map');*/

	/* MAP SHAPE LOOKUP TABLE - Each map is directly after level */
	for (size_t i = 0; i < COUNTOF(mapSh); ++i)
		fileReadU16BEArray(&levelFile, mapSh[i], COUNTOF(mapSh[i]));

#if defined(__FGX__) && defined(TYR_CARD)
	if (fgx_card_cells(char_shapeFile, mapSh, ref))
		goto have_shapes;
#endif

	/* Read Shapes.DAT */
	char shapesFilename[13];
	snprintf(shapesFilename, sizeof shapesFilename, "shapes%c.dat", tolower(char_shapeFile));

	File shapesFile = dataFileOpen(shapesFilename, "rb");
	if (shapesFile.error)
	{
		logFatal("Failed to open file '%s': %s", shapesFilename, fileGetError(&shapesFile));
		exit(EXIT_FAILURE);
	}

	Uint8 shapeUsed[601] = { 0 };  // most are not
	for (size_t i = 0; i < COUNTOF(mapSh); ++i)
		for (int x = 0; x <= 71; ++x)
			if (mapSh[i][x] <= 600)
				shapeUsed[mapSh[i][x]] = 1;

	for (int z = 0; z < 600; z++)
	{
		bool shapeBlank = fileReadBool(&shapesFile);
		if (shapeBlank)
			memset(shape, 0, sizeof shape);
		else
			fileReadExactly(&shapesFile, shape, sizeof shape);

		if (!shapeUsed[z+1])
			continue;

		/* Match 1 */
		for (int x = 0; x <= 71; ++x)
		{
			if (mapSh[0][x] == z+1)
			{
				memcpy(megaData1.shapes[x].sh, shape, sizeof(JE_DanCShape));

				ref[0][x] = megaData1.shapes[x].sh;
			}
		}

		/* Match 2 */
		for (int x = 0; x <= 71; ++x)
		{
			if (mapSh[1][x] == z+1)
			{
				if (x != 71 && !shapeBlank)
				{
					memcpy(megaData2.shapes[x].sh, shape, sizeof(JE_DanCShape));

					y = 1;
					for (yy = 0; yy < (24 * 28) >> 1; yy++)
						if (shape[yy] == 0)
							y = 0;

					megaData2.shapes[x].fill = y;
					ref[1][x] = megaData2.shapes[x].sh;
				}
				else
				{
					ref[1][x] = NULL;
				}
			}
		}

		/*Match 3*/
		for (int x = 0; x <= 71; ++x)
		{
			if (mapSh[2][x] == z+1)
			{
				if (x < 70 && !shapeBlank)
				{
					memcpy(megaData3.shapes[x].sh, shape, sizeof(JE_DanCShape));

					y = 1;
					for (yy = 0; yy < (24 * 28) >> 1; yy++)
						if (shape[yy] == 0)
							y = 0;

					megaData3.shapes[x].fill = y;
					ref[2][x] = megaData3.shapes[x].sh;
				}
				else
				{
					ref[2][x] = NULL;
				}
			}
		}
	}

	if (shapesFile.error)
	{
		logFatal("Failed to read from file '%s': %s", shapesFilename, fileGetError(&shapesFile));
		exit(EXIT_FAILURE);
	}

	fileClose(&shapesFile);

#if defined(__FGX__) && defined(TYR_CARD)
have_shapes:
#endif
	fileReadU8Array(&levelFile, mapBuf, 14 * 300);
	bufLoc = 0;              /* MAP NUMBER 1 */
	for (y = 0; y < 300; y++)
	{
		for (x = 0; x < 14; x++)
		{
			megaData1.mainmap[y][x] = ref[0][mapBuf[bufLoc]];
			bufLoc++;
		}
	}
#if defined(__FGX__) && defined(TYR_CARD)
	fgx_card_map(0, mapBuf, 14, 300, ref[0]);
#endif

	fileReadU8Array(&levelFile, mapBuf, 14 * 600);
	bufLoc = 0;              /* MAP NUMBER 2 */
	for (y = 0; y < 600; y++)
	{
		for (x = 0; x < 14; x++)
		{
			megaData2.mainmap[y][x] = ref[1][mapBuf[bufLoc]];
			bufLoc++;
		}
	}
#if defined(__FGX__) && defined(TYR_CARD)
	fgx_card_map(1, mapBuf, 14, 600, ref[1]);
#endif

	fileReadU8Array(&levelFile, mapBuf, 15 * 600);
	bufLoc = 0;              /* MAP NUMBER 3 */
	for (y = 0; y < 600; y++)
	{
		for (x = 0; x < 15; x++)
		{
			megaData3.mainmap[y][x] = ref[2][mapBuf[bufLoc]];
			bufLoc++;
		}
	}
#if defined(__FGX__) && defined(TYR_CARD)
	fgx_card_map(2, mapBuf, 15, 600, ref[2]);
#endif

	if (levelFile.error)
	{
		logFatal("Failed to read from file '%s': %s", levelFilename, fileGetError(&levelFile));
		exit(EXIT_FAILURE);
	}

	fileClose(&levelFile);

	/* Note: The map data is automatically calculated with the correct mapsh
	value and then the pointer is calculated using the formula (MAPSH-1)*168.
	Then, we'll automatically add S2Ofs to get the exact offset location into
	the shape table! This makes it VERY FAST! */

#if defined(__FGX__) && defined(TYR_CARD)
	fgx_card_level();
#endif
	TRACE(trace_dump_level());
	/*debuginfo('Map file done.');*/
	/* End of find loop for LEVEL??.DAT */
}
#ifdef __FGX__
#undef mapBuf
#undef pic_buffer
#endif

#ifdef WITH_NETWORK
void networkStartScreen(void)
{
	JE_loadPic(VGAScreen, 2, false);
	memcpy(VGAScreen2->pixels, VGAScreen->pixels, VGAScreen2->pitch * VGAScreen2->h);
	JE_dString(VGAScreen, JE_fontCenter("Waiting for other player.", SMALL_FONT_SHAPES), 140, "Waiting for other player.", SMALL_FONT_SHAPES);
	JE_showVGA();
	fade_palette(colors, 10, 0, 255);

	network_connect();

	twoPlayerMode = true;
	if (thisPlayerNum == 1)
	{
		fade_black(10);

		if (episodeSelect() && difficultySelect())
		{
			initialDifficulty = difficultyLevel;

			difficultyLevel++;  /*Make it one step harder for 2-player mode!*/

			network_prepare(PACKET_DETAILS);
			SDLNet_Write16(episodeNum, &packet_out_temp->data[4]);
			SDLNet_Write16(difficultyLevel, &packet_out_temp->data[6]);
			network_send(8);  // PACKET_DETAILS
		}
		else
		{
			network_prepare(PACKET_QUIT);
			network_send(4);  // PACKET QUIT

			network_tyrian_halt(0, true);
		}
	}
	else
	{
		memcpy(VGAScreen->pixels, VGAScreen2->pixels, VGAScreen->pitch * VGAScreen->h);
		JE_dString(VGAScreen, JE_fontCenter(networkText[4 - 1], SMALL_FONT_SHAPES), 140, networkText[4 - 1], SMALL_FONT_SHAPES);
		JE_showVGA();

		// until opponent sends details packet
		while (true)
		{
			setFrameCount(1);

			if (packet_in[0] && SDLNet_Read16(&packet_in[0]->data[0]) == PACKET_DETAILS)
				break;

			network_update();

			waitUntilElapsed();
		}

		JE_initEpisode(SDLNet_Read16(&packet_in[0]->data[4]));
		difficultyLevel = SDLNet_Read16(&packet_in[0]->data[6]);
		initialDifficulty = difficultyLevel - 1;
		fade_black(10);

		network_update();
	}

	for (uint i = 0; i < COUNTOF(player); ++i)
		player[i].cash = 0;

	player[0].items.ship = 11;  // Silver Ship

	while (!network_is_sync())
	{
		setFrameCount(1);

		waitUntilElapsed();
	}
}
#endif /* WITH_NETWORK */

bool titleScreen(void)
{
	enum MenuItemIndex
	{
		MENU_ITEM_NEW_GAME = 0,
		MENU_ITEM_LOAD_GAME,
		MENU_ITEM_HIGH_SCORES,
		MENU_ITEM_INSTRUCTIONS,
		MENU_ITEM_SETUP,
		MENU_ITEM_DEMO,
		MENU_ITEM_QUIT,
	};

	SDL_strlcpy(menuText[4], "Setup", sizeof menuText[4]);  // override "Ordering Info"

	if (shopSpriteSheet.data == NULL)
		JE_loadCompShapes(&shopSpriteSheet, '1');  // need mouse pointer sprites

#if defined(__FGX__) && defined(TYR_CARD)
	// The card doesn't show the title screen: go straight to the demo.
	if (trace_autodemo)
	{
		playDemo = true;
		return true;
	}
#endif

	bool restart = true;

	size_t selectedIndex = MENU_ITEM_NEW_GAME;
	size_t specialNameProgress[SA_ENGAGE] = { 0 };

	const int xCenter = VGAScreen->w / 2;
	const int yMenuItems = 104;
	const int hMenuItem = 13;
	int wMenuItem[COUNTOF(menuText)] = { 0 };

	for (; ; )
	{
		setFrameCount(1);

		if (restart)
		{
			play_song(SONG_TITLE);

			JE_loadPic(VGAScreen, 4, false);

			drawFontHvShadow(VGAScreen, 2, 192, opentyrian_version, FONT_SMALL, 15, 0, false, 1);

			if (moveTyrianLogoUp)
			{
				memcpy(VGAScreen2->pixels, VGAScreen->pixels, VGAScreen2->pitch * VGAScreen2->h);

#if defined(__FGX__) && defined(TYR_CARD)
				const bool cardMovesLogo = fgx_card_float_start(11, PLANET_SHAPES, 146);
#endif

				blit_sprite(VGAScreenSeg, 11, 62, PLANET_SHAPES, 146); // tyrian logo

				fade_palette(colors, 10, 0, 255 - 16);

#if defined(__FGX__) && defined(TYR_CARD)
				if (cardMovesLogo)
				{
					for (int y = 60; y >= 4; y -= 2)
					{
						setFrameCount(2);

						fgx_card_float(y, 2);

						waitUntilElapsed();
					}

					memcpy(VGAScreen->pixels, VGAScreen2->pixels, VGAScreen->pitch * VGAScreen->h);
					blit_sprite(VGAScreenSeg, 11, 4, PLANET_SHAPES, 146); // tyrian logo
					fgx_card_float_end();
				}
				else
#endif
				for (int y = 60; y >= 4; y -= 2)
				{
					setFrameCount(2);

					memcpy(VGAScreen->pixels, VGAScreen2->pixels, VGAScreen->pitch * VGAScreen->h);

					blit_sprite(VGAScreenSeg, 11, y, PLANET_SHAPES, 146); // tyrian logo

					JE_showVGA();

					waitUntilElapsed();
				}

				moveTyrianLogoUp = false;
			}
			else
			{
				blit_sprite(VGAScreenSeg, 11, 4, PLANET_SHAPES, 146); // tyrian logo

				fade_palette(colors, 10, 0, 255 - 16);
			}

			// Draw menu items.
			for (size_t i = 0; i < COUNTOF(menuText); ++i)
			{
				const char *const text = menuText[i];

				wMenuItem[i] = JE_textWidth(text, FONT_NORMAL);
				const int x = xCenter - wMenuItem[i] / 2;
				const int y = yMenuItems + hMenuItem * i;

				drawFontHv(VGAScreen, x - 1, y - 1, menuText[i], FONT_NORMAL, 15, -10);
				drawFontHv(VGAScreen, x + 1, y + 1, menuText[i], FONT_NORMAL, 15, -10);
				drawFontHv(VGAScreen, x + 1, y - 1, menuText[i], FONT_NORMAL, 15, -10);
				drawFontHv(VGAScreen, x - 1, y + 1, menuText[i], FONT_NORMAL, 15, -10);
				drawFontHv(VGAScreen, x,     y,     menuText[i], FONT_NORMAL, 15, -3);
			}

			memcpy(VGAScreen2->pixels, VGAScreen->pixels, VGAScreen2->pitch * VGAScreen2->h);

			mouseCursor = MOUSE_POINTER_NORMAL;

			// Fade in menu items.
			fade_palette(colors, 20, 255 - 16 + 1, 255);

			restart = false;
		}

		memcpy(VGAScreen->pixels, VGAScreen2->pixels, VGAScreen->pitch * VGAScreen->h);

		// Highlight selected menu item.
		drawFontHvAligned(VGAScreen, VGAScreen->w / 2, yMenuItems + hMenuItem * selectedIndex, menuText[selectedIndex], FONT_NORMAL, ALIGN_CENTER, 15, -1);

		JE_mouseStartFilter(0xF0);
		JE_showVGA();
		JE_mouseReplace();

		const Uint32 idleStartTick = SDL_GetTicks();

		while (true)
		{
			// Play demo after idle for 30 seconds.
			if (SDL_GetTicks() - idleStartTick > 30000 TRACE_OR_AUTODEMO)
			{
				fade_black(15);

				playDemo = true;
				return true;
			}

			waitUntilElapsed();

			if (hasInput(INPUT_ANY))
				break;

			setFrameCount(1);
		}

		// Handle interaction.

		bool action = false;
		bool done = false;

		MouseInput mouseInput;
		KeyboardInput keyboardInput;

		if (mouseGetInput(INPUT_ANY, &mouseInput))
		{
			// Find menu item that was hovered or clicked.
			for (size_t i = 0; i < COUNTOF(menuText); ++i)
			{
				const int xMenuItem = xCenter - wMenuItem[i] / 2;
				if (mouseInput.x >= xMenuItem && mouseInput.x < xMenuItem + wMenuItem[i])
				{
					const int yMenuItem = yMenuItems + hMenuItem * i;
					if (mouseInput.y >= yMenuItem && mouseInput.y < yMenuItem + hMenuItem)
					{
						if (selectedIndex != i)
						{
							JE_playSampleNum(S_CURSOR);

							selectedIndex = i;
						}

						if (mouseInput.button == SDL_BUTTON_LEFT &&
						    mouseInput.x >= xMenuItem && mouseInput.x < xMenuItem + wMenuItem[i] &&
						    mouseInput.y >= yMenuItem && mouseInput.y < yMenuItem + hMenuItem)
						{
							action = true;
						}

						break;
					}
				}
			}

			if (mouseInput.button == SDL_BUTTON_RIGHT)
			{
				JE_playSampleNum(S_SPRING);

				done = true;
			}
		}
		else if (keyboardGetInput(&keyboardInput))
		{
			switch (keyboardInput.scancode)
			{
			case SDL_SCANCODE_UP:
			{
				JE_playSampleNum(S_CURSOR);

				selectedIndex = selectedIndex == 0
					? COUNTOF(menuText) - 1
					: selectedIndex - 1;
				break;
			}
			case SDL_SCANCODE_DOWN:
			{
				JE_playSampleNum(S_CURSOR);

				selectedIndex = selectedIndex == COUNTOF(menuText) - 1
					? 0
					: selectedIndex + 1;
				break;
			}
			case SDL_SCANCODE_SPACE:
			case SDL_SCANCODE_RETURN:
			{
				action = true;
				break;
			}
			case SDL_SCANCODE_ESCAPE:
			{
				JE_playSampleNum(S_SPRING);

				done = true;
			}
			default:
				break;
			}

			SDL_Keycode sym = keyboardInput.sym;
			// Convert key code (which is Unicode where possible) to uppercase ASCII.
			char ch = sym >= 0 && sym < 0x80
				? toupper((char)sym)
				: '\0';

			for (size_t i = 0; i < SA_ENGAGE; i++)
			{
				if (specialNameProgress[i] >= COUNTOF(specialName[i]) - 1 ||
				    ch != specialName[i][specialNameProgress[i]])
				{
					specialNameProgress[i] = 0;
					continue;
				}

				specialNameProgress[i]++;

				if (specialName[i][specialNameProgress[i]] == '\0')
				{
					if (i + 1 == SA_DESTRUCT)
					{
						fade_black(10);

						loadDestruct = true;
						return true;
					}
					else if (i + 1 == SA_ENGAGE)
					{
						JE_playSampleNum(V_DATA_CUBE);

						JE_whoa();
						set_colors((SDL_Color) { 0, 0, 0 }, 0, 255);

						newSuperTyrianGame();
						return true;
					}
					else
					{
						fade_black(10);

						if (newSuperArcadeGame(i))
							return true;

						restart = true;
					}
				}
			}
		}

		if (action)
		{
			JE_playSampleNum(S_SELECT);

			switch (selectedIndex)
			{
			case MENU_ITEM_NEW_GAME:
			{
				fade_black(15);

				if (newGame())
					return true;

				restart = true;
				break;
			}
			case MENU_ITEM_LOAD_GAME:
			{
				fade_black(15);

				if (JE_loadScreen())
					return true;

				restart = true;
				break;
			}
			case MENU_ITEM_HIGH_SCORES:
			{
				fade_black(15);

				JE_highScoreScreen();

				restart = true;
				break;
			}
			case MENU_ITEM_INSTRUCTIONS:
			{
				fade_black(15);

				JE_helpSystem(1);

				restart = true;
				break;
			}
			case MENU_ITEM_SETUP:
			{
				fade_black(15);

				setupMenu();

				restart = true;
				break;
			}
			case MENU_ITEM_DEMO:
			{
				fade_black(15);

				playDemo = true;
				return true;
			}
			case MENU_ITEM_QUIT:
			{
				fade_black(15);

				return false;
			}
			default:
				break;
			}
		}

		if (done)
		{
			fade_black(15);

			return false;
		}
	}
}

bool newGame(void)
{
	if (gameplaySelect())
	{
		if (episodeSelect() && difficultySelect())
			gameLoaded = true;

		initialDifficulty = difficultyLevel;

		if (onePlayerAction)
		{
			player[0].cash = 0;

			player[0].items.ship = 8;  // Stalker
		}
		else if (twoPlayerMode)
		{
			for (uint i = 0; i < COUNTOF(player); ++i)
				player[i].cash = 0;

			player[0].items.ship = 11;  // Silver Ship

			difficultyLevel++;  // Make it one step harder for 2-player mode!

			inputDevice[0] = 1;
			inputDevice[1] = 2;
		}
		else if (richMode)
		{
			player[0].cash = 1000000;
		}
		else if (gameLoaded)
		{
			// allows player to smuggle arcade/super-arcade ships into full game

			const ulong initial_cash[] = { 10000, 15000, 20000, 30000 };

			assert(episodeNum >= 1 && episodeNum <= EPISODE_AVAILABLE);
			player[0].cash = initial_cash[episodeNum - 1];
		}
	}

	return gameLoaded;
}

bool newSuperArcadeGame(unsigned int i)
{
	player[0].items.ship = SAShip[i];

	if (episodeSelect() && difficultySelect())
	{
		/* Start special mode! */
		JE_loadPic(VGAScreen, 1, false);
		JE_clr256(VGAScreen);
		JE_dString(VGAScreen, JE_fontCenter(superShips[0], FONT_SHAPES), 30, superShips[0], FONT_SHAPES);
		JE_dString(VGAScreen, JE_fontCenter(superShips[i + 1], SMALL_FONT_SHAPES), 100, superShips[i + 1], SMALL_FONT_SHAPES);
		tempW = ships[player[0].items.ship].shipgraphic;
		if (tempW != 1)
			blit_sprite2x2(VGAScreen, 148, 70, spriteSheet9, tempW);

		JE_showVGA();
		fade_palette(colors, 50, 0, 255);

		waitUntilGetInput();

		twoPlayerMode = false;
		onePlayerAction = true;
		superArcadeMode = i + 1;
		gameLoaded = true;
		initialDifficulty = ++difficultyLevel;

		player[0].cash = 0;

		player[0].items.weapon[FRONT_WEAPON].id = SAWeapon[i][0];
		player[0].items.special = SASpecialWeapon[i];
		if (superArcadeMode == SA_NORTSHIPZ)
		{
			for (uint i = 0; i < COUNTOF(player[0].items.sidekick); ++i)
				player[0].items.sidekick[i] = 24;  // Companion Ship Quicksilver
		}

		fade_black(10);
	}

	return gameLoaded;
}

void newSuperTyrianGame(void)
{
	/* SuperTyrian */

	initialDifficulty = keysactive[SDL_SCANCODE_SCROLLLOCK] ? DIFFICULTY_SUICIDE : DIFFICULTY_ZINGLON;

	JE_clr256(VGAScreen);
	JE_outText(VGAScreen, 10, 10, "Cheat codes have been disabled.", 15, 4);
	if (initialDifficulty == DIFFICULTY_ZINGLON)
		JE_outText(VGAScreen, 10, 20, "Difficulty level has been set to Lord of Game.", 15, 4);
	else
		JE_outText(VGAScreen, 10, 20, "Difficulty level has been set to Suicide.", 15, 4);
	JE_outText(VGAScreen, 10, 30, "It is imperative that you discover the special codes.", 15, 4);
	if (initialDifficulty == DIFFICULTY_ZINGLON)
		JE_outText(VGAScreen, 10, 40, "(Next time, for an easier challenge hold down SCROLL LOCK.)", 15, 4);
	JE_outText(VGAScreen, 10, 60, "Prepare to play...", 15, 4);

	char buf[10 + 1 + 15 + 1];
	snprintf(buf, sizeof(buf), "%s %s", miscTextB[4], pName[0]);
	JE_dString(VGAScreen, JE_fontCenter(buf, FONT_SHAPES), 110, buf, FONT_SHAPES);

	play_song(16);
	JE_playSampleNum(V_DANGER);

	JE_showVGA();
	fade_palette(colors, 10, 0, 255);

	while (true)
	{
		waitUntilHasInput(INPUT_NO_MOTION);

		KeyboardInput keyboardInput;
		if ((keyboardGetInput(&keyboardInput) &&
		     keyboardInput.scancode != SDL_SCANCODE_SCROLLLOCK) ||
		    mouseGetInput(INPUT_NO_MOTION, NULL))
		{
			break;
		}
	}

	JE_initEpisode(1);
	constantDie = false;
	superTyrian = true;
	onePlayerAction = true;
	gameLoaded = true;
	difficultyLevel = initialDifficulty;

	player[0].cash = 0;

	player[0].items.ship = 13;                     // The Stalker 21.126
	player[0].items.weapon[FRONT_WEAPON].id = 39;  // Atomic RailGun

	fade_black(10);
}

void intro_logos(void)
{
	moveTyrianLogoUp = true;

	SDL_FillRect(VGAScreen, NULL, 0);

	fade_white(25);

	JE_loadPic(VGAScreen, 10, false);
	JE_showVGA();

	fade_palette(colors, 25, 0, 255);

	setFrameCount(200);
	waitUntilGetInputOrElapsed();

	fade_black(10);

	JE_loadPic(VGAScreen, 12, false);
	JE_showVGA();

	fade_palette(colors, 10, 0, 255);

	setFrameCount(200);
	waitUntilGetInputOrElapsed();

	fade_black(10);
}

void JE_readTextSync(void)
{
	// this function seems to be unnecessary
}

void JE_displayText(void)
{
	/* Display Warning Text */
	JE_word tempY = 55;
	if (warningRed)
	{
		tempY = 2;
	}
	for (temp = 0; temp < levelWarningLines; temp++)
	{
		if (!ESCPressed)
		{
			JE_outCharGlow(10, tempY, levelWarningText[temp]);

			if (haltGame)
			{
				JE_tyrianHalt(5);
			}

			tempY += 10;
		}
	}

	bool slow;
	if (frameCountMax != 0)
	{
		frameCountMax = 6;
		slow = true;
	}
	else
	{
		slow = false;
	}
	tempW = 184;
	if (warningRed)
		tempW = 7 * 16 + 6;

	JE_outCharGlow(JE_fontCenter(miscText[4], TINY_FONT), tempW, miscText[4]);

	while (true)
	{
		setFrameCount(1);

		if (levelWarningDisplay)
			JE_updateWarning(VGAScreen);

		if (waitUntilGetInputOrElapsed())
			break;

		if ((frameCountMax == 0 && slow) || ESCPressed)
			break;
	}

	levelWarningDisplay = false;
}

Sint16 JE_newEnemy(int enemyOffset, Uint16 eDatI, Sint16 uniqueShapeTableI)
{
	for (int i = enemyOffset; i < enemyOffset + 25; ++i)
	{
		if (enemyAvail[i] == 1)
		{
			enemyAvail[i] = JE_makeEnemy(&enemy[i], eDatI, uniqueShapeTableI);
			return i + 1;
		}
	}
	
	return 0;
}

uint JE_makeEnemy(struct JE_SingleEnemyType *enemy, Uint16 eDatI, Sint16 uniqueShapeTableI)
{
#ifdef __FGX__
	fgx_live_dirty = true;  /* the hit scan's list of live enemies */
#endif
	uint avail;

	JE_byte shapeTableI;

	if (superArcadeMode != SA_NONE && eDatI == 534)
		eDatI = 533;

	if (uniqueShapeTableI > 0)
	{
		shapeTableI = uniqueShapeTableI;
	}
	else
	{
		shapeTableI = enemyDat[eDatI].shapebank;
	}

	Sprite2_array *sprite2s = NULL;
	if (shapeTableI == 21)
	{
		sprite2s = &spriteSheet11;  // Coins&Gems
	}
	else if (shapeTableI == 26)
	{
		sprite2s = &spriteSheet10;  // Two-Player Stuff
	}
	else
	{
		for (size_t i = 0; i < COUNTOF(enemySpriteSheetIds); ++i)
			if (shapeTableI == enemySpriteSheetIds[i])
				sprite2s = &enemySpriteSheets[i];
	}
	
	if (sprite2s != NULL)
		enemy->sprite2s = sprite2s;
	else
		// Use shape table value from previous enemy that occupied the enemy slot. (Ex. APPROACH.)
		logWarn("Ignoring sprite from unloaded shape table %d.", shapeTableI);

	if (enemy->sprite2s == NULL)
		logWarn("Enemy sprite is missing.");

	enemy->enemydatofs = &enemyDat[eDatI];

	enemy->mapoffset = 0;

	for (uint i = 0; i < 3; ++i)
	{
		enemy->eshotmultipos[i] = 0;
	}

	enemy->enemyground = (enemyDat[eDatI].explosiontype & 1) == 0;
	enemy->explonum = enemyDat[eDatI].explosiontype >> 1;

	enemy->launchfreq = enemyDat[eDatI].elaunchfreq;
	enemy->launchwait = enemyDat[eDatI].elaunchfreq;
	enemy->launchtype = enemyDat[eDatI].elaunchtype % 1000;
	enemy->launchspecial = enemyDat[eDatI].elaunchtype / 1000;

	enemy->xaccel = enemyDat[eDatI].xaccel;
	enemy->yaccel = enemyDat[eDatI].yaccel;

	enemy->xminbounce = -10000;
	enemy->xmaxbounce = 10000;
	enemy->yminbounce = -10000;
	enemy->ymaxbounce = 10000;
	/*Far enough away to be impossible to reach*/

	for (uint i = 0; i < 3; ++i)
	{
		enemy->tur[i] = enemyDat[eDatI].tur[i];
	}

	enemy->ani = enemyDat[eDatI].ani;
	enemy->animin = 1;

	switch (enemyDat[eDatI].animate)
	{
	case 0:
		enemy->enemycycle = 1;
		enemy->aniactive = 0;
		enemy->animax = 0;
		enemy->aniwhenfire = 0;
		break;
	case 1:
		enemy->enemycycle = 0;
		enemy->aniactive = 1;
		enemy->animax = 0;
		enemy->aniwhenfire = 0;
		break;
	case 2:
		enemy->enemycycle = 1;
		enemy->aniactive = 2;
		enemy->animax = enemy->ani;
		enemy->aniwhenfire = 2;
		break;
	}

	if (enemyDat[eDatI].startxc != 0)
		enemy->ex = enemyDat[eDatI].startx + (mt_rand() % (enemyDat[eDatI].startxc * 2)) - enemyDat[eDatI].startxc + 1;
	else
		enemy->ex = enemyDat[eDatI].startx + 1;

	if (enemyDat[eDatI].startyc != 0)
		enemy->ey = enemyDat[eDatI].starty + (mt_rand() % (enemyDat[eDatI].startyc * 2)) - enemyDat[eDatI].startyc + 1;
	else
		enemy->ey = enemyDat[eDatI].starty + 1;

	enemy->exc = enemyDat[eDatI].xmove;
	enemy->eyc = enemyDat[eDatI].ymove;
	enemy->excc = enemyDat[eDatI].xcaccel;
	enemy->eycc = enemyDat[eDatI].ycaccel;
	enemy->exccw = abs(enemy->excc);
	enemy->exccwmax = enemy->exccw;
	enemy->eyccw = abs(enemy->eycc);
	enemy->eyccwmax = enemy->eyccw;
	enemy->exccadd = (enemy->excc > 0) ? 1 : -1;
	enemy->eyccadd = (enemy->eycc > 0) ? 1 : -1;
	enemy->special = false;
	enemy->iced = 0;

	if (enemyDat[eDatI].xrev == 0)
		enemy->exrev = 100;
	else if (enemyDat[eDatI].xrev == -99)
		enemy->exrev = 0;
	else
		enemy->exrev = enemyDat[eDatI].xrev;

	if (enemyDat[eDatI].yrev == 0)
		enemy->eyrev = 100;
	else if (enemyDat[eDatI].yrev == -99)
		enemy->eyrev = 0;
	else
		enemy->eyrev = enemyDat[eDatI].yrev;

	enemy->exca = (enemy->xaccel > 0) ? 1 : -1;
	enemy->eyca = (enemy->yaccel > 0) ? 1 : -1;

	enemy->enemytype = eDatI;

	for (uint i = 0; i < 3; ++i)
	{
		if (enemy->tur[i] == 252)
			enemy->eshotwait[i] = 1;
		else if (enemy->tur[i] > 0)
			enemy->eshotwait[i] = 20;
		else
			enemy->eshotwait[i] = 255;
	}
	for (uint i = 0; i < 20; ++i)
		enemy->egr[i] = enemyDat[eDatI].egraphic[i];
	enemy->size = enemyDat[eDatI].esize;
	enemy->linknum = 0;
	enemy->edamaged = enemyDat[eDatI].dani < 0;
	enemy->enemydie = enemyDat[eDatI].eenemydie;

	enemy->freq[1-1] = enemyDat[eDatI].freq[1-1];
	enemy->freq[2-1] = enemyDat[eDatI].freq[2-1];
	enemy->freq[3-1] = enemyDat[eDatI].freq[3-1];

	enemy->edani   = enemyDat[eDatI].dani;
	enemy->edgr    = enemyDat[eDatI].dgr;
	enemy->edlevel = enemyDat[eDatI].dlevel;

	enemy->fixedmovey = 0;

	enemy->filter = 0x00;

	int tempValue = 0;
	if (enemyDat[eDatI].value > 1 && enemyDat[eDatI].value < 10000)
	{
		switch (difficultyLevel)
		{
		case -1:
		case DIFFICULTY_WIMP:
			tempValue = enemyDat[eDatI].value * 0.75f;
			break;
		case DIFFICULTY_EASY:
		case DIFFICULTY_NORMAL:
			tempValue = enemyDat[eDatI].value;
			break;
		case DIFFICULTY_HARD:
			tempValue = enemyDat[eDatI].value * 1.125f;
			break;
		case DIFFICULTY_IMPOSSIBLE:
			tempValue = enemyDat[eDatI].value * 1.5f;
			break;
		case DIFFICULTY_INSANITY:
			tempValue = enemyDat[eDatI].value * 2;
			break;
		case DIFFICULTY_SUICIDE:
			tempValue = enemyDat[eDatI].value * 2.5f;
			break;
		case DIFFICULTY_MANIACAL:
		case DIFFICULTY_ZINGLON:
			tempValue = enemyDat[eDatI].value * 4;
			break;
		case DIFFICULTY_NORTANEOUS:
		case DIFFICULTY_10:
			tempValue = enemyDat[eDatI].value * 8;
			break;
		}
		if (tempValue > 10000)
			tempValue = 10000;
		enemy->evalue = tempValue;
	}
	else
	{
		enemy->evalue = enemyDat[eDatI].value;
	}

	int tempArmor = 1;
	if (enemyDat[eDatI].armor > 0)
	{
		if (enemyDat[eDatI].armor != 255)
		{
			switch (difficultyLevel)
			{
			case -1:
			case DIFFICULTY_WIMP:
				tempArmor = enemyDat[eDatI].armor * 0.5f + 1;
				break;
			case DIFFICULTY_EASY:
				tempArmor = enemyDat[eDatI].armor * 0.75f + 1;
				break;
			case DIFFICULTY_NORMAL:
				tempArmor = enemyDat[eDatI].armor;
				break;
			case DIFFICULTY_HARD:
				tempArmor = enemyDat[eDatI].armor * 1.2f;
				break;
			case DIFFICULTY_IMPOSSIBLE:
				tempArmor = enemyDat[eDatI].armor * 1.5f;
				break;
			case DIFFICULTY_INSANITY:
				tempArmor = enemyDat[eDatI].armor * 1.8f;
				break;
			case DIFFICULTY_SUICIDE:
				tempArmor = enemyDat[eDatI].armor * 2;
				break;
			case DIFFICULTY_MANIACAL:
				tempArmor = enemyDat[eDatI].armor * 3;
				break;
			case DIFFICULTY_ZINGLON:
				tempArmor = enemyDat[eDatI].armor * 4;
				break;
			case DIFFICULTY_NORTANEOUS:
			case DIFFICULTY_10:
				tempArmor = enemyDat[eDatI].armor * 8;
				break;
			}

			if (tempArmor > 254)
			{
				tempArmor = 254;
			}
		}
		else
		{
			tempArmor = 255;
		}

		enemy->armorleft = tempArmor;

		avail = 0;
		enemy->scoreitem = false;
	}
	else
	{
		avail = 2;
		enemy->armorleft = 255;
		if (enemy->evalue != 0)
			enemy->scoreitem = true;
	}

	if (!enemy->scoreitem)
	{
		totalEnemy++;  /*Destruction ratio*/
	}

	/* indicates what to set ENEMYAVAIL to */
	return avail;
}

void JE_createNewEventEnemy(JE_byte enemyTypeOfs, JE_word enemyOffset, Sint16 uniqueShapeTableI)
{
	int i;

	b = 0;

	for (i = enemyOffset; i < enemyOffset + 25; i++)
	{
		if (enemyAvail[i] == 1)
		{
			b = i + 1;
			break;
		}
	}

	if (b == 0)
		return;

	tempW = eventRec[eventLoc-1].eventdat + enemyTypeOfs;

	enemyAvail[b-1] = JE_makeEnemy(&enemy[b-1], tempW, uniqueShapeTableI);

	if (eventRec[eventLoc-1].eventdat2 != -99)
	{
		switch (enemyOffset)
		{
		case 0:
			enemy[b-1].ex = eventRec[eventLoc-1].eventdat2 - (mapX - 1) * 24;
			enemy[b-1].ey -= backMove2;
			break;
		case 25:
		case 75:
			enemy[b-1].ex = eventRec[eventLoc-1].eventdat2 - (mapX - 1) * 24 - 12;
			enemy[b-1].ey -= backMove;
			break;
		case 50:
			if (background3x1)
				enemy[b-1].ex = eventRec[eventLoc-1].eventdat2 - (mapX - 1) * 24 - 12;
			else
				enemy[b-1].ex = eventRec[eventLoc-1].eventdat2 - mapX3 * 24 - 24 * 2 + 6;
			enemy[b-1].ey -= backMove3;

			if (background3x1b)
				enemy[b-1].ex -= 6;
			break;
		}
		enemy[b-1].ey = -28;
		if (background3x1b && enemyOffset == 50)
			enemy[b-1].ey += 4;
	}

	if (smallEnemyAdjust && enemy[b-1].size == 0)
	{
		enemy[b-1].ex -= 10;
		enemy[b-1].ey -= 7;
	}

	enemy[b-1].ey += eventRec[eventLoc-1].eventdat5;
	enemy[b-1].eyc += eventRec[eventLoc-1].eventdat3;
	enemy[b-1].linknum = eventRec[eventLoc-1].eventdat4;
	enemy[b-1].fixedmovey = eventRec[eventLoc-1].eventdat6;
}

void JE_eventJump(JE_word jump)
{
	JE_word tempW;

	if (jump == 65535)
	{
		curLoc = returnLoc;
	}
	else
	{
		returnLoc = curLoc + 1;
		curLoc = jump;
	}
	tempW = 0;
	do
	{
		tempW++;
	} while (!(eventRec[tempW-1].eventtime >= curLoc));
	eventLoc = tempW - 1;
}

bool JE_searchFor/*enemy*/(JE_byte PLType, JE_byte* out_index)
{
	int found_id = -1;

	for (int i = 0; i < 100; i++)
	{
		if (enemyAvail[i] == 0 && enemy[i].linknum == PLType)
		{
			found_id = i;
			if (galagaMode)
				enemy[i].evalue += enemy[i].evalue;
		}
	}

	if (found_id != -1)
	{
		if (out_index)
			*out_index = found_id;
		return true;
	}
	else
	{
		return false;
	}
}

void JE_eventSystem(void)
{
	switch (eventRec[eventLoc-1].eventtype)
	{
	case 1:
		starfield_speed = eventRec[eventLoc-1].eventdat;
		break;

	case 2:
		map1YDelay = 1;
		map1YDelayMax = 1;
		map2YDelay = 1;
		map2YDelayMax = 1;

		backMove = eventRec[eventLoc-1].eventdat;
		backMove2 = eventRec[eventLoc-1].eventdat2;

		if (backMove2 > 0)
			explodeMove = backMove2;
		else
			explodeMove = backMove;

		backMove3 = eventRec[eventLoc-1].eventdat3;

		if (backMove > 0)
			stopBackgroundNum = 0;
		break;

	case 3:
		backMove = 1;
		map1YDelay = 3;
		map1YDelayMax = 3;
		backMove2 = 1;
		map2YDelay = 2;
		map2YDelayMax = 2;
		backMove3 = 1;
		break;

	case 4:
		stopBackgrounds = true;
		switch (eventRec[eventLoc-1].eventdat)
		{
		case 0:
		case 1:
			stopBackgroundNum = 1;
			break;
		case 2:
			stopBackgroundNum = 2;
			break;
		case 3:
			stopBackgroundNum = 3;
			break;
		}
		break;

	case 5:  // load enemy shape banks
		{
			const Uint8 newEnemyShapeTables[] =
			{
				eventRec[eventLoc-1].eventdat > 0 ? eventRec[eventLoc-1].eventdat : 0,
				eventRec[eventLoc-1].eventdat2 > 0 ? eventRec[eventLoc-1].eventdat2 : 0,
				eventRec[eventLoc-1].eventdat3 > 0 ? eventRec[eventLoc-1].eventdat3 : 0,
				eventRec[eventLoc-1].eventdat4 > 0 ? eventRec[eventLoc-1].eventdat4 : 0,
			};
			
			for (unsigned int i = 0; i < COUNTOF(newEnemyShapeTables); ++i)
			{
				if (enemySpriteSheetIds[i] != newEnemyShapeTables[i])
				{
					if (newEnemyShapeTables[i] > 0)
					{
						assert(newEnemyShapeTables[i] <= COUNTOF(shapeFile));
						JE_loadCompShapes(&enemySpriteSheets[i], shapeFile[newEnemyShapeTables[i] - 1]);
					}
					else
						free_sprite2s(&enemySpriteSheets[i]);

					enemySpriteSheetIds[i] = newEnemyShapeTables[i];
				}
			}
		}
		break;

	case 6: /* Ground Enemy */
		JE_createNewEventEnemy(0, 25, 0);
		break;

	case 7: /* Top Enemy */
		JE_createNewEventEnemy(0, 50, 0);
		break;

	case 8:
		starActive = false;
		break;

	case 9:
		starActive = true;
		break;

	case 10: /* Ground Enemy 2 */
		JE_createNewEventEnemy(0, 75, 0);
		break;

	case 11:
		if (allPlayersGone || eventRec[eventLoc-1].eventdat == 1)
		{
			reallyEndLevel = true;
		}
		else if (!endLevel)
		{
			readyToEndLevel = false;
			endLevel = true;
			levelEnd = 40;
		}
		break;

	case 12: /* Custom 4x4 Ground Enemy */
		{
			uint temp = 0;
			switch (eventRec[eventLoc-1].eventdat6)
			{
			case 0:
			case 1:
				temp = 25;
				break;
			case 2:
				temp = 0;
				break;
			case 3:
				temp = 50;
				break;
			case 4:
				temp = 75;
				break;
			}
			eventRec[eventLoc-1].eventdat6 = 0;   /* We use EVENTDAT6 for the background */
			JE_createNewEventEnemy(0, temp, 0);
			JE_createNewEventEnemy(1, temp, 0);
			if (b > 0)
				enemy[b-1].ex += 24;
			JE_createNewEventEnemy(2, temp, 0);
			if (b > 0)
				enemy[b-1].ey -= 28;
			JE_createNewEventEnemy(3, temp, 0);
			if (b > 0)
			{
				enemy[b-1].ex += 24;
				enemy[b-1].ey -= 28;
			}
			break;
		}
	case 13:
		enemiesActive = false;
		break;

	case 14:
		enemiesActive = true;
		break;

	case 15: /* Sky Enemy */
		JE_createNewEventEnemy(0, 0, 0);
		break;

	case 16:  // Window Text
	{
		Sint16 id = eventRec[eventLoc-1].eventdat;
		if (id < 1 || id > 9)
		{
			logWarn("Event %05d %d has invalid window text ID %d.", eventRec[eventLoc-1].eventtime, eventRec[eventLoc-1].eventtype, id);
			break;
		}
		JE_drawTextWindow(outputs[id-1]);
		soundQueue[3] = windowTextSamples[id-1];
		break;
	}

	case 17: /* Ground Bottom */
		JE_createNewEventEnemy(0, 25, 0);
		if (b > 0)
			enemy[b-1].ey = 190 + eventRec[eventLoc-1].eventdat5;
		break;

	case 18: /* Sky Enemy on Bottom */
		JE_createNewEventEnemy(0, 0, 0);
		if (b > 0)
			enemy[b-1].ey = 190 + eventRec[eventLoc-1].eventdat5;
		break;

	case 19: /* Enemy Global Move */
	{
		int initial_i = 0, max_i = 0;
		bool all_enemies = false;

		if (eventRec[eventLoc-1].eventdat3 > 79 && eventRec[eventLoc-1].eventdat3 < 90)
		{
			initial_i = 0;
			max_i = 100;
			all_enemies = false;
			eventRec[eventLoc-1].eventdat4 = newPL[eventRec[eventLoc-1].eventdat3 - 80];
		}
		else
		{
			switch (eventRec[eventLoc-1].eventdat3)
			{
			case 0:
				initial_i = 0;
				max_i = 100;
				all_enemies = false;
				break;
			case 2:
				initial_i = 0;
				max_i = 25;
				all_enemies = true;
				break;
			case 1:
				initial_i = 25;
				max_i = 50;
				all_enemies = true;
				break;
			case 3:
				initial_i = 50;
				max_i = 75;
				all_enemies = true;
				break;
			case 99:
				initial_i = 0;
				max_i = 100;
				all_enemies = true;
				break;
			}
		}

		for (int i = initial_i; i < max_i; i++)
		{
			if (all_enemies || enemy[i].linknum == eventRec[eventLoc-1].eventdat4)
			{
				if (eventRec[eventLoc-1].eventdat != -99)
					enemy[i].exc = eventRec[eventLoc-1].eventdat;

				if (eventRec[eventLoc-1].eventdat2 != -99)
					enemy[i].eyc = eventRec[eventLoc-1].eventdat2;

				if (eventRec[eventLoc-1].eventdat6 != 0)
					enemy[i].fixedmovey = eventRec[eventLoc-1].eventdat6;

				if (eventRec[eventLoc-1].eventdat6 == -99)
					enemy[i].fixedmovey = 0;

				if (eventRec[eventLoc-1].eventdat5 > 0)
					enemy[i].enemycycle = eventRec[eventLoc-1].eventdat5;
			}
		}
		break;
	}

	case 20: /* Enemy Global Accel */
		if (eventRec[eventLoc-1].eventdat3 > 79 && eventRec[eventLoc-1].eventdat3 < 90)
			eventRec[eventLoc-1].eventdat4 = newPL[eventRec[eventLoc-1].eventdat3 - 80];

		for (temp = 0; temp < 100; temp++)
		{
			if (enemyAvail[temp] != 1 &&
			    (enemy[temp].linknum == eventRec[eventLoc-1].eventdat4 || eventRec[eventLoc-1].eventdat4 == 0))
			{
				if (eventRec[eventLoc-1].eventdat != -99)
				{
					enemy[temp].excc = eventRec[eventLoc-1].eventdat;
					enemy[temp].exccw = abs(eventRec[eventLoc-1].eventdat);
					enemy[temp].exccwmax = abs(eventRec[eventLoc-1].eventdat);
					if (eventRec[eventLoc-1].eventdat > 0)
						enemy[temp].exccadd = 1;
					else
						enemy[temp].exccadd = -1;
				}

				if (eventRec[eventLoc-1].eventdat2 != -99)
				{
					enemy[temp].eycc = eventRec[eventLoc-1].eventdat2;
					enemy[temp].eyccw = abs(eventRec[eventLoc-1].eventdat2);
					enemy[temp].eyccwmax = abs(eventRec[eventLoc-1].eventdat2);
					if (eventRec[eventLoc-1].eventdat2 > 0)
						enemy[temp].eyccadd = 1;
					else
						enemy[temp].eyccadd = -1;
				}

				if (eventRec[eventLoc-1].eventdat5 > 0)
				{
					enemy[temp].enemycycle = eventRec[eventLoc-1].eventdat5;
				}
				if (eventRec[eventLoc-1].eventdat6 > 0)
				{
					enemy[temp].ani = eventRec[eventLoc-1].eventdat6;
					enemy[temp].animin = eventRec[eventLoc-1].eventdat5;
					enemy[temp].animax = 0;
					enemy[temp].aniactive = 1;
				}
			}
		}
		break;

	case 21:
		background3over = 1;
		break;

	case 22:
		background3over = 0;
		break;

	case 23: /* Sky Enemy on Bottom */
		JE_createNewEventEnemy(0, 50, 0);
		if (b > 0)
			enemy[b-1].ey = 180 + eventRec[eventLoc-1].eventdat5;
		break;

	case 24: /* Enemy Global Animate */
		for (temp = 0; temp < 100; temp++)
		{
			if (enemy[temp].linknum == eventRec[eventLoc-1].eventdat4)
			{
				enemy[temp].aniactive = 1;
				enemy[temp].aniwhenfire = 0;
				if (eventRec[eventLoc-1].eventdat2 > 0)
				{
					enemy[temp].enemycycle = eventRec[eventLoc-1].eventdat2;
					enemy[temp].animin = enemy[temp].enemycycle;
				}
				else
				{
					enemy[temp].enemycycle = 0;
				}

				if (eventRec[eventLoc-1].eventdat > 0)
					enemy[temp].ani = eventRec[eventLoc-1].eventdat;

				if (eventRec[eventLoc-1].eventdat3 == 1)
				{
					enemy[temp].animax = enemy[temp].ani;
				}
				else if (eventRec[eventLoc-1].eventdat3 == 2)
				{
					enemy[temp].aniactive = 2;
					enemy[temp].animax = enemy[temp].ani;
					enemy[temp].aniwhenfire = 2;
				}
			}
		}
		break;

	case 25: /* Enemy Global Damage change */
		for (temp = 0; temp < 100; temp++)
		{
			if (eventRec[eventLoc-1].eventdat4 == 0 || enemy[temp].linknum == eventRec[eventLoc-1].eventdat4)
			{
				if (galagaMode)
					enemy[temp].armorleft = roundf(eventRec[eventLoc-1].eventdat * (difficultyLevel / 2));
				else
					enemy[temp].armorleft = eventRec[eventLoc-1].eventdat;
			}
		}
		break;

	case 26:
		smallEnemyAdjust = eventRec[eventLoc-1].eventdat;
		break;

	case 27: /* Enemy Global AccelRev */
		if (eventRec[eventLoc-1].eventdat3 > 79 && eventRec[eventLoc-1].eventdat3 < 90)
			eventRec[eventLoc-1].eventdat4 = newPL[eventRec[eventLoc-1].eventdat3 - 80];

		for (temp = 0; temp < 100; temp++)
		{
			if (eventRec[eventLoc-1].eventdat4 == 0 || enemy[temp].linknum == eventRec[eventLoc-1].eventdat4)
			{
				if (eventRec[eventLoc-1].eventdat != -99)
					enemy[temp].exrev = eventRec[eventLoc-1].eventdat;
				if (eventRec[eventLoc-1].eventdat2 != -99)
					enemy[temp].eyrev = eventRec[eventLoc-1].eventdat2;
				if (eventRec[eventLoc-1].eventdat3 != 0 && eventRec[eventLoc-1].eventdat3 < 17)
					enemy[temp].filter = eventRec[eventLoc-1].eventdat3;
			}
		}
		break;

	case 28:
		topEnemyOver = false;
		break;

	case 29:
		topEnemyOver = true;
		break;

	case 30:
		map1YDelay = 1;
		map1YDelayMax = 1;
		map2YDelay = 1;
		map2YDelayMax = 1;

		backMove = eventRec[eventLoc-1].eventdat;
		backMove2 = eventRec[eventLoc-1].eventdat2;
		explodeMove = backMove2;
		backMove3 = eventRec[eventLoc-1].eventdat3;
		break;

	case 31: /* Enemy Fire Override */
		for (temp = 0; temp < 100; temp++)
		{
			if (eventRec[eventLoc-1].eventdat4 == 99 || enemy[temp].linknum == eventRec[eventLoc-1].eventdat4)
			{
				enemy[temp].freq[1-1] = eventRec[eventLoc-1].eventdat ;
				enemy[temp].freq[2-1] = eventRec[eventLoc-1].eventdat2;
				enemy[temp].freq[3-1] = eventRec[eventLoc-1].eventdat3;
				for (temp2 = 0; temp2 < 3; temp2++)
				{
					enemy[temp].eshotwait[temp2] = 1;
				}
				if (enemy[temp].launchtype > 0)
				{
					enemy[temp].launchfreq = eventRec[eventLoc-1].eventdat5;
					enemy[temp].launchwait = 1;
				}
			}
		}
		break;

	case 32:  // create enemy
		JE_createNewEventEnemy(0, 50, 0);
		if (b > 0)
			enemy[b-1].ey = 190;
		break;

	case 33: /* Enemy From other Enemies */
		if (!((eventRec[eventLoc-1].eventdat == 512 || eventRec[eventLoc-1].eventdat == 513) && (twoPlayerMode || onePlayerAction || superTyrian)))
		{
			if (superArcadeMode != SA_NONE)
			{
				if (eventRec[eventLoc-1].eventdat == 534)
					eventRec[eventLoc-1].eventdat = 827;
			}
			else if (!superTyrian)
			{
				const Uint8 lives = *player[0].lives;

				if (eventRec[eventLoc-1].eventdat == 533 && (lives == 11 || (mt_rand() % 15) < lives))
				{
					// enemy will drop random special weapon
					eventRec[eventLoc-1].eventdat = 829 + (mt_rand() % 6);
				}
			}
			if (eventRec[eventLoc-1].eventdat == 534 && superTyrian)
				eventRec[eventLoc-1].eventdat = 828 + superTyrianSpecials[mt_rand() % 4];

			for (temp = 0; temp < 100; temp++)
			{
				if (enemy[temp].linknum == eventRec[eventLoc-1].eventdat4)
					enemy[temp].enemydie = eventRec[eventLoc-1].eventdat;
			}
		}
		break;

	case 34: /* Start Music Fade */
		if (firstGameOver)
		{
			musicFade = true;
			tempVolume = tyrMusicVolume;
		}
		break;

	case 35: /* Play new song */
		if (firstGameOver)
		{
			play_song(eventRec[eventLoc-1].eventdat - 1);
			set_volume(tyrMusicVolume, fxVolume);
		}
		musicFade = false;
		break;

	case 36:
		readyToEndLevel = true;
		break;

	case 37:
		levelEnemyFrequency = eventRec[eventLoc-1].eventdat;
		break;

	case 38:
		curLoc = eventRec[eventLoc-1].eventdat;
		int new_event_loc = 1;
		for (tempW = 0; tempW < maxEvent; tempW++)
		{
			if (eventRec[tempW].eventtime <= curLoc)
				new_event_loc = tempW+1 - 1;
		}
		eventLoc = new_event_loc;
		break;

	case 39: /* Enemy Global Linknum Change */
		for (temp = 0; temp < 100; temp++)
		{
			if (enemy[temp].linknum == eventRec[eventLoc-1].eventdat)
				enemy[temp].linknum = eventRec[eventLoc-1].eventdat2;
		}
		break;

	case 40: /* Enemy Continual Damage */
		enemyContinualDamage = true;
		break;

	case 41:
		if (eventRec[eventLoc-1].eventdat == 0)
		{
			memset(enemyAvail, 1, sizeof(enemyAvail));
		}
		else
		{
			for (x = 0; x <= 24; x++)
				enemyAvail[x] = 1;
		}
		break;

	case 42:
		background3over = 2;
		break;

	case 43:
		background2over = eventRec[eventLoc-1].eventdat;
		break;

	case 44:
		filterActive       = (eventRec[eventLoc-1].eventdat > 0);
		filterFade         = (eventRec[eventLoc-1].eventdat == 2);
		levelFilter        = eventRec[eventLoc-1].eventdat2;
		levelBrightness    = eventRec[eventLoc-1].eventdat3;
		levelFilterNew     = eventRec[eventLoc-1].eventdat4;
		levelBrightnessChg = eventRec[eventLoc-1].eventdat5;
		filterFadeStart    = (eventRec[eventLoc-1].eventdat6 == 0);
		break;

	case 45: /* arcade-only enemy from other enemies */
		if (!superTyrian)
		{
			const Uint8 lives = *player[0].lives;

			if (eventRec[eventLoc-1].eventdat == 533 && (lives == 11 || (mt_rand() % 15) < lives))
			{
				eventRec[eventLoc-1].eventdat = 829 + (mt_rand() % 6);
			}
			if (twoPlayerMode || onePlayerAction)
			{
				for (temp = 0; temp < 100; temp++)
				{
					if (enemy[temp].linknum == eventRec[eventLoc-1].eventdat4)
						enemy[temp].enemydie = eventRec[eventLoc-1].eventdat;
				}
			}
		}
		break;

	case 46:  // change difficulty
		if (eventRec[eventLoc-1].eventdat3 != 0)
			damageRate = eventRec[eventLoc-1].eventdat3;

		if (eventRec[eventLoc-1].eventdat2 == 0 || twoPlayerMode || onePlayerAction)
		{
			difficultyLevel += eventRec[eventLoc-1].eventdat;
			if (difficultyLevel < DIFFICULTY_EASY)
				difficultyLevel = DIFFICULTY_EASY;
			if (difficultyLevel > DIFFICULTY_10)
				difficultyLevel = DIFFICULTY_10;
		}
		break;

	case 47: /* Enemy Global AccelRev */
		for (temp = 0; temp < 100; temp++)
		{
			if (eventRec[eventLoc-1].eventdat4 == 0 || enemy[temp].linknum == eventRec[eventLoc-1].eventdat4)
				enemy[temp].armorleft = eventRec[eventLoc-1].eventdat;
		}
		break;

	case 48: /* Background 2 Cannot be Transparent */
		background2notTransparent = true;
		break;

	case 49:
	case 50:
	case 51:
	case 52:
		tempDat2 = eventRec[eventLoc-1].eventdat;
		eventRec[eventLoc-1].eventdat = 0;
		tempDat = eventRec[eventLoc-1].eventdat3;
		eventRec[eventLoc-1].eventdat3 = 0;
		tempDat3 = eventRec[eventLoc-1].eventdat6;
		eventRec[eventLoc-1].eventdat6 = 0;
		enemyDat[0].armor = tempDat3;
		enemyDat[0].egraphic[1-1] = tempDat2;
		switch (eventRec[eventLoc-1].eventtype - 48)
		{
		case 1:
			temp = 25;
			break;
		case 2:
			temp = 0;
			break;
		case 3:
			temp = 50;
			break;
		case 4:
			temp = 75;
			break;
		}
		JE_createNewEventEnemy(0, temp, tempDat);
		eventRec[eventLoc-1].eventdat = tempDat2;
		eventRec[eventLoc-1].eventdat3 = tempDat;
		eventRec[eventLoc-1].eventdat6 = tempDat3;
		break;

	case 53:
		forceEvents = (eventRec[eventLoc-1].eventdat != 99);
		break;

	case 54:
		JE_eventJump(eventRec[eventLoc-1].eventdat);
		break;

	case 55: /* Enemy Global AccelRev */
		if (eventRec[eventLoc-1].eventdat3 > 79 && eventRec[eventLoc-1].eventdat3 < 90)
			eventRec[eventLoc-1].eventdat4 = newPL[eventRec[eventLoc-1].eventdat3 - 80];

		for (temp = 0; temp < 100; temp++)
		{
			if (eventRec[eventLoc-1].eventdat4 == 0 || enemy[temp].linknum == eventRec[eventLoc-1].eventdat4)
			{
				if (eventRec[eventLoc-1].eventdat != -99)
					enemy[temp].xaccel = eventRec[eventLoc-1].eventdat;
				if (eventRec[eventLoc-1].eventdat2 != -99)
					enemy[temp].yaccel = eventRec[eventLoc-1].eventdat2;
			}
		}
		break;

	case 56: /* Ground2 Bottom */
		JE_createNewEventEnemy(0, 75, 0);
		if (b > 0)
			enemy[b-1].ey = 190;
		break;

	case 57:
		superEnemy254Jump = eventRec[eventLoc-1].eventdat;
		break;

	case 60: /*Assign Special Enemy*/
		for (temp = 0; temp < 100; temp++)
		{
			if (enemy[temp].linknum == eventRec[eventLoc-1].eventdat4)
			{
				enemy[temp].special = true;
				enemy[temp].flagnum = eventRec[eventLoc-1].eventdat;
				enemy[temp].setto  = (eventRec[eventLoc-1].eventdat2 == 1);
			}
		}
		break;

	case 61:  // if specific flag set to specific value, skip events
		if (globalFlags[eventRec[eventLoc-1].eventdat-1] == eventRec[eventLoc-1].eventdat2)
			eventLoc += eventRec[eventLoc-1].eventdat3;
		break;

	case 62: /*Play sound effect*/
		soundQueue[3] = eventRec[eventLoc-1].eventdat;
		break;

	case 63:  // skip events if not in 2-player mode
		if (!twoPlayerMode && !onePlayerAction)
			eventLoc += eventRec[eventLoc-1].eventdat;
		break;

	case 64:
		if (!(eventRec[eventLoc-1].eventdat == 6 && twoPlayerMode && difficultyLevel > DIFFICULTY_NORMAL))
		{
			smoothies[eventRec[eventLoc-1].eventdat-1] = eventRec[eventLoc-1].eventdat2;
			temp = eventRec[eventLoc-1].eventdat;
			if (temp == 5)
				temp = 3;
			smoothie_data[temp-1] = eventRec[eventLoc-1].eventdat3;
		}
		break;

	case 65:
		background3x1 = (eventRec[eventLoc-1].eventdat == 0);
		break;

	case 66: /*If not on this difficulty level or higher then...*/
		if (initialDifficulty <= eventRec[eventLoc-1].eventdat)
			eventLoc += eventRec[eventLoc-1].eventdat2;
		break;

	case 67:
		levelTimer = (eventRec[eventLoc-1].eventdat == 1);
		levelTimerCountdown = eventRec[eventLoc-1].eventdat3 * 100;
		levelTimerJumpTo   = eventRec[eventLoc-1].eventdat2;
		break;

	case 68:
		randomExplosions = (eventRec[eventLoc-1].eventdat == 1);
		break;

	case 69:
		for (uint i = 0; i < COUNTOF(player); ++i)
			player[i].invulnerable_ticks = eventRec[eventLoc-1].eventdat;
		break;

	case 70:
		if (eventRec[eventLoc-1].eventdat2 == 0)
		{  /*1-10*/
			bool found = false;

			for (temp = 1; temp <= 19; temp++)
				found = found || JE_searchFor(temp, NULL);

			if (!found)
				JE_eventJump(eventRec[eventLoc-1].eventdat);
		}
		else if (!JE_searchFor(eventRec[eventLoc-1].eventdat2, NULL) &&
		         (eventRec[eventLoc-1].eventdat3 == 0 || !JE_searchFor(eventRec[eventLoc-1].eventdat3, NULL)) &&
		         (eventRec[eventLoc-1].eventdat4 == 0 || !JE_searchFor(eventRec[eventLoc-1].eventdat4, NULL)))
		{
			JE_eventJump(eventRec[eventLoc-1].eventdat);
		}
		break;

	case 71:
		if (((((intptr_t)mapYPos - (intptr_t)&megaData1.mainmap) / sizeof(JE_byte *)) * 2) <= (unsigned)eventRec[eventLoc-1].eventdat2)
			JE_eventJump(eventRec[eventLoc-1].eventdat);
		break;

	case 72:
		background3x1b = (eventRec[eventLoc-1].eventdat == 1);
		break;

	case 73:
		skyEnemyOverAll = (eventRec[eventLoc-1].eventdat == 1);
		break;

	case 74: /* Enemy Global BounceParams */
		for (temp = 0; temp < 100; temp++)
		{
			if (eventRec[eventLoc-1].eventdat4 == 0 || enemy[temp].linknum == eventRec[eventLoc-1].eventdat4)
			{
				if (eventRec[eventLoc-1].eventdat5 != -99)
					enemy[temp].xminbounce = eventRec[eventLoc-1].eventdat5;

				if (eventRec[eventLoc-1].eventdat6 != -99)
					enemy[temp].yminbounce = eventRec[eventLoc-1].eventdat6;

				if (eventRec[eventLoc-1].eventdat != -99)
					enemy[temp].xmaxbounce = eventRec[eventLoc-1].eventdat;

				if (eventRec[eventLoc-1].eventdat2 != -99)
					enemy[temp].ymaxbounce = eventRec[eventLoc-1].eventdat2;
			}
		}
		break;

	case 75:;
		bool temp_no_clue = false; // TODO: figure out what this is doing

		for (temp = 0; temp < 100; temp++)
		{
			if (enemyAvail[temp] == 0 &&
			    enemy[temp].eyc == 0 &&
			    enemy[temp].linknum >= eventRec[eventLoc-1].eventdat &&
			    enemy[temp].linknum <= eventRec[eventLoc-1].eventdat2)
			{
				temp_no_clue = true;
			}
		}

		if (temp_no_clue)
		{
			JE_byte enemy_i;
			do
			{
				temp = (mt_rand() % (eventRec[eventLoc-1].eventdat2 + 1 - eventRec[eventLoc-1].eventdat)) + eventRec[eventLoc-1].eventdat;
			} while (!(JE_searchFor(temp, &enemy_i) && enemy[enemy_i].eyc == 0));

			newPL[eventRec[eventLoc-1].eventdat3 - 80] = temp;
		}
		else
		{
			newPL[eventRec[eventLoc-1].eventdat3 - 80] = 255;
			if (eventRec[eventLoc-1].eventdat4 > 0)
			{ /*Skip*/
				curLoc = eventRec[eventLoc-1 + eventRec[eventLoc-1].eventdat4].eventtime - 1;
				eventLoc += eventRec[eventLoc-1].eventdat4 - 1;
			}
		}

		break;

	case 76:
		returnActive = true;
		break;

	case 77:
		mapYPos = &megaData1.mainmap[0][0];
		mapYPos += eventRec[eventLoc-1].eventdat / 2;
		if (eventRec[eventLoc-1].eventdat2 > 0)
		{
			mapY2Pos = &megaData2.mainmap[0][0];
			mapY2Pos += eventRec[eventLoc-1].eventdat2 / 2;
		}
		else
		{
			mapY2Pos = &megaData2.mainmap[0][0];
			mapY2Pos += eventRec[eventLoc-1].eventdat / 2;
		}
		break;

	case 78:
		if (galagaShotFreq < 10)
			galagaShotFreq++;
		break;

	case 79:
		boss_bar[0].link_num = eventRec[eventLoc-1].eventdat;
		boss_bar[1].link_num = eventRec[eventLoc-1].eventdat2;
		break;

	case 80:  // skip events if in 2-player mode
		if (twoPlayerMode)
			eventLoc += eventRec[eventLoc-1].eventdat;
		break;

	case 81: /*WRAP2*/
		BKwrap2   = &megaData2.mainmap[0][0];
		BKwrap2   += eventRec[eventLoc-1].eventdat / 2;
		BKwrap2to = &megaData2.mainmap[0][0];
		BKwrap2to += eventRec[eventLoc-1].eventdat2 / 2;
		break;

	case 82: /*Give SPECIAL WEAPON*/
		player[0].items.special = eventRec[eventLoc-1].eventdat;
		shotMultiPos[SHOT_SPECIAL] = 0;
		shotRepeat[SHOT_SPECIAL] = 0;
		shotMultiPos[SHOT_SPECIAL2] = 0;
		shotRepeat[SHOT_SPECIAL2] = 0;
		break;

	default:
		logWarn("Event %05d %d has invalid type.", eventRec[eventLoc-1].eventtime, eventRec[eventLoc-1].eventtype);
		break;
	}

	eventLoc++;
}

void JE_whoa(void)
{
	unsigned int i, j, color, offset;
	unsigned int screenSize, topBorder, bottomBorder;
	Uint8 * TempScreen1, * TempScreen2, * TempScreenSwap;

	/* 'whoa' gets us that nifty screen fade used when you type in
	 * 'engage'.  We need two temporary screen buffers (char arrays can
	 * work too, but these screens already exist) for our effect.
	 * This could probably be a lot more efficient (there's probably a
	 * way to get vgascreen as one of the temp buffers), but it's only called
	 * once so don't worry about it. */

	TempScreen1  = game_screen->pixels;
	TempScreen2  = VGAScreen2->pixels;

	screenSize   = VGAScreenSeg->h * VGAScreenSeg->pitch;
	topBorder    = VGAScreenSeg->pitch * 4; /* Seems an arbitrary number of lines */
	bottomBorder = VGAScreenSeg->pitch * 7;

	/* Okay, one disadvantage to using other screens as temp buffers: they
	 * need to be the right size.  I doubt they'll ever be anything but 320x200,
	 * but just in case, these asserts will clue in whoever stumbles across
	 * the problem.  You can fix it with the stack or malloc. */
	assert((unsigned)VGAScreen2->h  * VGAScreen2->pitch >= screenSize &&
	       (unsigned)game_screen->h * game_screen->pitch >= screenSize);

	/* Clear the top and bottom borders.  We don't want to process
	 * them and we don't want to draw them. */
#if defined(__FGX__) && defined(TYR_CARD)
	FGX_TOUCH(VGAScreenSeg, 0, 0, 320, 200);
	FGX_TOUCH(VGAScreen2, 0, 0, 320, 200);
#endif
	memset((Uint8 *)VGAScreenSeg->pixels, 0, topBorder);
	memset((Uint8 *)VGAScreenSeg->pixels + screenSize - bottomBorder, 0, bottomBorder);

	/* Copy our test subject to one of the temporary buffers.  Blank the other */
	memset(TempScreen1, 0, screenSize);
	memcpy(TempScreen2, VGAScreenSeg->pixels, VGAScreenSeg->h * VGAScreenSeg->pitch);

	for (unsigned int loops = 300; loops > 0; --loops)
	{
		setFrameCount(1);

		/* This gets us our 'whoa' effect with pixel bleeding magic.
		 * I'm willing to bet the guy who originally wrote the asm was goofing
		 * around on acid and thought this looked good enough to use. */
		for (i = screenSize - bottomBorder, j = topBorder / 2; i > 0; i--, j++)
		{
			offset = j + i/8192 - 4;
			color = (TempScreen2[offset                    ] * 12 +
			         TempScreen1[offset-VGAScreenSeg->pitch]      +
			         TempScreen1[offset-1                  ]      +
			         TempScreen1[offset+1                  ]      +
			         TempScreen1[offset+VGAScreenSeg->pitch]) / 16;

			TempScreen1[j] = color;
		}

		/* Now copy that mess to the buffer. */
		memcpy((Uint8 *)VGAScreenSeg->pixels + topBorder, TempScreen1 + topBorder, screenSize - bottomBorder);

		JE_showVGA();

		waitUntilElapsed();

		KeyboardInput keyboardInput;
		if ((keyboardGetInput(&keyboardInput) &&
		     keyboardInput.scancode != SDL_SCANCODE_SCROLLLOCK) ||
		    mouseGetInput(INPUT_NO_MOTION, NULL))
		{
			break;
		}

		/* Flip the buffer. */
		TempScreenSwap = TempScreen1;
		TempScreen1    = TempScreen2;
		TempScreen2    = TempScreenSwap;
	}

	levelWarningLines = 4;
}

static void JE_barX(JE_word x1, JE_word y1, JE_word x2, JE_word y2, JE_byte col)
{
#if defined(__FGX__) && defined(TYR_CARD)
	if (fgx_card_bar(VGAScreen, x1, y1, x2 - x1 + 1, y2 - y1 + 1, col, col == 115))
		return;
#endif
	fill_rectangle_xy(VGAScreen, x1, y1,     x2, y1,     col + 1);
	fill_rectangle_xy(VGAScreen, x1, y1 + 1, x2, y2 - 1, col    );
	fill_rectangle_xy(VGAScreen, x1, y2,     x2, y2,     col - 1);
}

void draw_boss_bar(void)
{
	for (unsigned int b = 0; b < COUNTOF(boss_bar); b++)
	{
		if (boss_bar[b].link_num == 0)
			continue;

		unsigned int armor = 256;  // higher than armor max

#ifdef __FGX__
		armor = fgx_linked(boss_bar[b].link_num, false, 0, 0);
#else
		for (unsigned int e = 0; e < COUNTOF(enemy); e++)  // find most damaged
		{
			if (enemyAvail[e] != 1 && enemy[e].linknum == boss_bar[b].link_num)
				if (enemy[e].armorleft < armor)
					armor = enemy[e].armorleft;
		}
#endif

		if (armor > 255 || armor == 0)  // boss dead?
			boss_bar[b].link_num = 0;
		else
			boss_bar[b].armor = (armor == 255) ? 254 : armor;  // 255 would make the bar too long
	}

	unsigned int bars = (boss_bar[0].link_num != 0 ? 1 : 0)
	                  + (boss_bar[1].link_num != 0 ? 1 : 0);

	// if only one bar left, make it the first one
	if (bars == 1 && boss_bar[0].link_num == 0)
	{
		memcpy(&boss_bar[0], &boss_bar[1], sizeof(boss_bar_t));
		boss_bar[1].link_num = 0;
	}

	for (unsigned int b = 0; b < bars; b++)
	{
		unsigned int x = (bars == 2)
		               ? ((b == 0) ? 125 : 185)
		               : ((levelTimer) ? 250 : 155);  // level timer and boss bar would overlap

		JE_barX(x - 25, 7, x + 25, 12, 115);
		JE_barX(x - (boss_bar[b].armor / 10), 7, x + (boss_bar[b].armor + 5) / 10, 12, 118 + boss_bar[b].color);

		if (boss_bar[b].color > 0)
			boss_bar[b].color--;
	}
}
