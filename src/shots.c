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
#include "shots.h"

#include "episodes.h"
#include "player.h"
#include "sprite.h"
#include "video.h"
#include "varz.h"

#if defined(__FGX__) && defined(TYR_CARD)
#include "fgx_card.h"
#endif

#include <math.h>

// I'm pretty sure the last extra entry is never used.
PlayerShotDataType playerShotData[MAX_PWEAPON + 1]; /* [1..MaxPWeapon+1] */
JE_byte shotAvail[MAX_PWEAPON]; /* [1..MaxPWeapon] */   /*0:Avail 1-255:Duration left*/

void simulate_player_shots(void)
{
	/* Player Shot Images */
	for (int z = 0; z < MAX_PWEAPON; z++)
	{
		if (shotAvail[z] != 0)
		{
			shotAvail[z]--;
			if (z != MAX_PWEAPON - 1)
			{
				PlayerShotDataType* shot = &playerShotData[z];

				shot->shotXM += shot->shotXC;

				if (shot->shotXM <= 100)
					shot->shotX += shot->shotXM;

				shot->shotYM += shot->shotYC;
				shot->shotY += shot->shotYM;

				if (shot->shotYM > 100)
				{
					shot->shotY -= 120;
					shot->shotY += player[0].delta_y_shot_move;
				}

				if (shot->shotComplicated != 0)
				{
					shot->shotDevX += shot->shotDirX;
					shot->shotX += shot->shotDevX;

					if (abs(shot->shotDevX) == shot->shotCirSizeX)
						shot->shotDirX = -shot->shotDirX;

					shot->shotDevY += shot->shotDirY;
					shot->shotY += shot->shotDevY;

					if (abs(shot->shotDevY) == shot->shotCirSizeY)
						shot->shotDirY = -shot->shotDirY;
					/*Double Speed Circle Shots - add a second copy of above loop*/
				}

				int tempShotX = shot->shotX;
				int tempShotY = shot->shotY;

				if (shot->shotX < 0 || shot->shotX > 140 ||
				    shot->shotY < 0 || shot->shotY > 170)
				{
					shotAvail[z] = 0;
					goto draw_player_shot_loop_end;
				}

/*				if (shot->shotTrail != 255)
				{
					if (shot->shotTrail == 98)
					{
						JE_setupExplosion(shot->shotX - shot->shotXM, shot->shotY - shot->shotYM, shot->shotTrail);
					}
					else
					{
						JE_setupExplosion(shot->shotX, shot->shotY, shot->shotTrail);
					}
				}*/

				JE_word anim_frame = shot->shotGr + shot->shotAni;
				if (++shot->shotAni == shot->shotAniMax)
					shot->shotAni = 0;

				if (anim_frame < 60000)
				{
					if (anim_frame > 1000)
						anim_frame = anim_frame % 1000;
					if (anim_frame > 500)
						blit_sprite2(VGAScreen, tempShotX+1, tempShotY, spriteSheet12, anim_frame - 500);
					else
						blit_sprite2(VGAScreen, tempShotX+1, tempShotY, spriteSheet8, anim_frame);
				}
			}

draw_player_shot_loop_end:
			;
		}
	}
}

static const JE_word linkMultiGr[17] /* [0..16] */ =
	{77,221,183,301,1,282,164,202,58,201,163,281,39,300,182,220,77};
static const JE_word linkSonicGr[17] /* [0..16] */ =
	{85,242,131,303,47,284,150,223,66,224,149,283,9,302,130,243,85};
static const JE_word linkMult2Gr[17] /* [0..16] */ =
	{78,299,295,297,2,278,276,280,59,279,275,277,40,296,294,298,78};

/* roundf(direction * (16 / (2 * M_PI))), in double only next to a half, where a
 * float's could be the other (tried with every float to 10): on FGX a double's
 * operation is 1 to 2 ms. */
static int direction_of_16(JE_real direction)
{
	const JE_real sixteenths = direction * 2.5464791f;

	if (fabsf(sixteenths - floorf(sixteenths) - 0.5f) < 0.001f)
		return roundf(direction * (16 / (2 * M_PI)));
	return roundf(sixteenths);
}

#ifdef __FGX__
LinkGun *link_guns;
#else
static LinkGun link_guns[LINK_GUNS];
#endif

/* The gun turns by steps from the same four directions, so it comes to the same
 * ones again and again, but for their last bits; and a sine is 2 ms on FGX. */
const LinkGun *link_gun(JE_real direction)
{
	static const JE_real apart[3] = { 0.2f, -0.2f, 0 };
	union { JE_real f; Uint32 u; } bits;

	bits.f = direction;
	LinkGun *const gun = &link_guns[(unsigned int)(bits.u ^ (bits.u >> 8) ^ (bits.u >> 16)) & (LINK_GUNS - 1)];
	if (!gun->known || gun->direction != direction)
	{
		gun->known = 1;
		gun->direction = direction;
		for (uint i = 0; i < 3; ++i)
		{
			gun->sine = sinf(direction + apart[i]);
			gun->cosine = cosf(direction + apart[i]);
			gun->markerX[i] = 1 + (int)roundf(gun->sine * 26);
			gun->markerY[i] = (int)roundf(gun->cosine * 26);
		}
		gun->muzzleX = 1 + (int)roundf(gun->sine * 20);
		gun->muzzleY = (int)roundf(gun->cosine * 20);
		gun->sixteenths = direction_of_16(direction);
	}
	return gun;
}

void player_shot_set_direction(JE_integer shot_id, uint weapon_id, JE_real direction)
{
	PlayerShotDataType* shot = &playerShotData[shot_id];

	const LinkGun *const gun = link_gun(direction);

	shot->shotXM = -roundf(gun->sine * shot->shotYM);
	shot->shotYM = -roundf(gun->cosine * shot->shotYM);

	// Some weapons have sprites for each direction, use those.
	int rounded_dir;

	switch (weapon_id)
	{
	case 27:
	case 32:
	case 10:
		rounded_dir = gun->sixteenths;
		shot->shotGr = linkMultiGr[rounded_dir];
		break;
	case 28:
	case 33:
	case 11:
		rounded_dir = gun->sixteenths;
		shot->shotGr = linkSonicGr[rounded_dir];
		break;
	case 30:
	case 35:
	case 14:
		// More than pi / 2 and less than 3 pi / 2, as floats.
		if (direction >= 1.5707964f && direction < 4.712389f)
		{
			shot->shotYC = 1;
		}
		break;
	case 38:
	case 22:
		rounded_dir = gun->sixteenths;
		shot->shotGr = linkMult2Gr[rounded_dir];
		break;
	}
}

bool player_shot_move_and_draw(
		int shot_id, bool* out_is_special,
		int* out_shotx, int* out_shoty,
		JE_integer* out_shot_damage, JE_byte* out_blast_filter,
		JE_byte* out_chain, JE_byte* out_playerNum,
		JE_word* out_special_radiusw, JE_word* out_special_radiush)
{
	PlayerShotDataType* shot = &playerShotData[shot_id];

	shotAvail[shot_id]--;
	if (shot_id != MAX_PWEAPON - 1)
	{
		shot->shotXM += shot->shotXC;
		shot->shotX += shot->shotXM;
		JE_integer tmp_shotXM = shot->shotXM;

		if (shot->shotXM > 100)
		{
			if (shot->shotXM == 101)
			{
				shot->shotX -= 101;
				shot->shotX += player[shot->playerNumber-1].delta_x_shot_move;
				shot->shotY += player[shot->playerNumber-1].delta_y_shot_move;
			}
			else
			{
				shot->shotX -= 120;
				shot->shotX += player[shot->playerNumber-1].delta_x_shot_move;
			}
		}

		shot->shotYM += shot->shotYC;
		shot->shotY += shot->shotYM;

		if (shot->shotYM > 100)
		{
			shot->shotY -= 120;
			shot->shotY += player[shot->playerNumber-1].delta_y_shot_move;
		}

		if (shot->shotComplicated != 0)
		{
			shot->shotDevX += shot->shotDirX;
			shot->shotX += shot->shotDevX;

			if (abs(shot->shotDevX) == shot->shotCirSizeX)
				shot->shotDirX = -shot->shotDirX;

			shot->shotDevY += shot->shotDirY;
			shot->shotY += shot->shotDevY;

			if (abs(shot->shotDevY) == shot->shotCirSizeY)
				shot->shotDirY = -shot->shotDirY;

			/*Double Speed Circle Shots - add a second copy of above loop*/
		}

		*out_shotx = shot->shotX;
		*out_shoty = shot->shotY;

		if (shot->shotX < -34 || shot->shotX > 290 ||
			shot->shotY < -15 || shot->shotY > 190)
		{
			shotAvail[shot_id] = 0;
			return false;
		}

		if (shot->shotTrail != 255)
		{
			if (shot->shotTrail == 98)
				JE_setupExplosion(shot->shotX - shot->shotXM, shot->shotY - shot->shotYM, 0, shot->shotTrail, false, false);
			else
				JE_setupExplosion(shot->shotX, shot->shotY, 0, shot->shotTrail, false, false);
		}

		if (shot->aimAtEnemy != 0)
		{
			if (--shot->aimDelay == 0)
			{
				shot->aimDelay = shot->aimDelayMax;

				if (enemyAvail[shot->aimAtEnemy - 1] != 1)
				{
					if (shot->shotX < enemy[shot->aimAtEnemy - 1].ex)
						shot->shotXM++;
					else
						shot->shotXM--;

					if (shot->shotY < enemy[shot->aimAtEnemy - 1].ey)
						shot->shotYM++;
					else
						shot->shotYM--;
				}
				else
				{
					if (shot->shotXM > 0)
						shot->shotXM++;
					else
						shot->shotXM--;
				}
			}
		}

		JE_word sprite_frame = shot->shotGr + shot->shotAni;
		if (++shot->shotAni == shot->shotAniMax)
			shot->shotAni = 0;

		*out_shot_damage = shot->shotDmg;
		*out_blast_filter = shot->shotBlastFilter;
		*out_chain = shot->chainReaction;
		*out_playerNum = shot->playerNumber;

		*out_is_special = sprite_frame > 60000;

		if (*out_is_special)
		{
			blit_sprite_blend(VGAScreen, *out_shotx+1, *out_shoty, OPTION_SHAPES, sprite_frame - 60001);

			*out_special_radiusw = sprite(OPTION_SHAPES, sprite_frame - 60001)->width / 2;
			*out_special_radiush = sprite(OPTION_SHAPES, sprite_frame - 60001)->height / 2;
		}
		else
		{
			if (sprite_frame > 1000)
			{
				JE_doSP(*out_shotx+1 + 6, *out_shoty + 6, 5, 3, (sprite_frame / 1000) << 4);
				sprite_frame = sprite_frame % 1000;
			}
			if (sprite_frame > 500)
			{
				if (background2 && *out_shoty + shadowYDist < 190 && tmp_shotXM < 100)
					blit_sprite2_darken(VGAScreen, *out_shotx+1, *out_shoty + shadowYDist, spriteSheet12, sprite_frame - 500);
				blit_sprite2(VGAScreen, *out_shotx+1, *out_shoty, spriteSheet12, sprite_frame - 500);
			}
			else
			{
				if (background2 && *out_shoty + shadowYDist < 190 && tmp_shotXM < 100)
					blit_sprite2_darken(VGAScreen, *out_shotx+1, *out_shoty + shadowYDist, spriteSheet8, sprite_frame);
				blit_sprite2(VGAScreen, *out_shotx+1, *out_shoty, spriteSheet8, sprite_frame);
			}
		}
	}

	return true;
}

#ifdef __FGX__
/* player_shot_move_and_draw for an ordinary shot, its move in assembly
 * (Phase 0 B.4, the shot-path experiment).  fgx_player_shot_step(z):
 *   2  not one this does (the Zinglon, or a player number not 1 or 2): call
 *      player_shot_move_and_draw, nothing done yet;
 *   0  the shot left the screen (shotAvail cleared), as the C returns false;
 *   1  moved, and drawn as the C draws it, its outputs in fgx_ps_*.
 * The assembly does what the C does from `shotAvail[shot_id]--' to the
 * sprite frame, in the same 16-bit arithmetic, except two calls and a rare
 * branch, which it leaves to C after it: the trail's JE_setupExplosion (its
 * arguments taken where the C takes them, before the aim can move shotXM),
 * and the aim's correction when aimDelay runs out (only shotXM/shotYM and
 * aimDelay, which nothing after reads but the next tick).  playerShotData is
 * far: _fcc_fpr0 points at the shot, [dp],Y reads it; the field offsets are
 * fcc's layout, checked on the first call. */
extern char *fgxd_p0;
extern int fgxd_w0;

int fgx_ps_x, fgx_ps_y;
JE_integer fgx_ps_damage;
JE_byte fgx_ps_filter, fgx_ps_chain, fgx_ps_pnum;
bool fgx_ps_special;
JE_word fgx_ps_rw, fgx_ps_rh;

int fgx_so[8];     /* x, y, tmp_shotXM, sprite_frame, trail?, tx, ty, aim? */
int fgx_sa[4];     /* player 1 dx, dy, player 2 dx, dy (delta_*_shot_move) */

static void fgx_shot_check_layout(void)
{
	const PlayerShotDataType *p = &playerShotData[0];
	const char *e = (const char *)p;

	if (sizeof(PlayerShotDataType) != 42 ||
	    (const char *)&p->shotY - e != 2 || (const char *)&p->shotXM - e != 4 ||
	    (const char *)&p->shotYM - e != 6 || (const char *)&p->shotXC - e != 8 ||
	    (const char *)&p->shotYC - e != 10 || (const char *)&p->shotComplicated - e != 12 ||
	    (const char *)&p->shotDevX - e != 14 || (const char *)&p->shotDirX - e != 16 ||
	    (const char *)&p->shotDevY - e != 18 || (const char *)&p->shotDirY - e != 20 ||
	    (const char *)&p->shotCirSizeX - e != 22 || (const char *)&p->shotCirSizeY - e != 24 ||
	    (const char *)&p->shotTrail - e != 26 || (const char *)&p->shotGr - e != 28 ||
	    (const char *)&p->shotAni - e != 30 || (const char *)&p->shotAniMax - e != 32 ||
	    (const char *)&p->playerNumber - e != 37 || (const char *)&p->aimAtEnemy - e != 38 ||
	    (const char *)&p->aimDelay - e != 39 || sizeof(p->shotComplicated) != 1)
	{
		fprintf(stderr, "tyrian: PlayerShotDataType is not laid out as fgx_player_shot_step expects\n");
		exit(1);
	}
}

int fgx_player_shot_step(int shot_id)
{
	static bool checked = false;
	PlayerShotDataType *const shot = &playerShotData[shot_id];

	if (!checked)
	{
		fgx_shot_check_layout();
		checked = true;
	}
	if (shot_id == MAX_PWEAPON - 1 || shot->playerNumber < 1 || shot->playerNumber > 2)
		return 2;
	fgx_sa[0] = player[0].delta_x_shot_move;
	fgx_sa[1] = player[0].delta_y_shot_move;
	fgx_sa[2] = player[1].delta_x_shot_move;
	fgx_sa[3] = player[1].delta_y_shot_move;
	fgxd_p0 = (char *)shot;
	fgxd_w0 = shot_id;
	__asm(
	    "LDA fgxd_p0",
	    "STA _fcc_fpr0",
	    "LDA fgxd_p0+2",
	    "STA _fcc_fpr0+2",
	    "LDX fgxd_w0",
	    "SEP #$20",
	    "MX %10",
	    "DEC shotAvail,X",         /* shotAvail[shot_id]-- */
	    "REP #$20",
	    "MX %00",
	    "LDY #37",
	    "LDA [_fcc_fpr0],Y",
	    "AND #$00FF",              /* playerNumber, 1 or 2 */
	    "DEC",
	    "ASL",
	    "ASL",
	    "TAX",
	    "LDA fgx_sa,X",
	    "STA _fcc_fpr1",           /* the player's delta_x_shot_move */
	    "LDA fgx_sa+2,X",
	    "STA _fcc_fpr1+2",         /* delta_y_shot_move */
	    /* shotXM += shotXC; shotX += shotXM; tmp_shotXM = shotXM */
	    "LDY #4",
	    "LDA [_fcc_fpr0],Y",
	    "LDY #8",
	    "CLC",
	    "ADC [_fcc_fpr0],Y",
	    "LDY #4",
	    "STA [_fcc_fpr0],Y",
	    "STA fgx_so+4",
	    "CLC",
	    "ADC [_fcc_fpr0]",
	    "STA [_fcc_fpr0]",
	    /* if (shotXM > 100): 101 -> X += -101 + dx, Y += dy; else X += -120 + dx */
	    "LDA fgx_so+4",
	    "SEC",
	    "SBC #101",
	    "BVC @ps_v1",
	    "EOR #$8000",
	    "@ps_v1",
	    "BMI @ps_xdone",
	    "LDA fgx_so+4",
	    "CMP #101",
	    "BNE @ps_x120",
	    "LDA [_fcc_fpr0]",
	    "SEC",
	    "SBC #101",
	    "CLC",
	    "ADC _fcc_fpr1",
	    "STA [_fcc_fpr0]",
	    "LDY #2",
	    "LDA [_fcc_fpr0],Y",
	    "CLC",
	    "ADC _fcc_fpr1+2",
	    "STA [_fcc_fpr0],Y",
	    "BRA @ps_xdone",
	    "@ps_x120",
	    "LDA [_fcc_fpr0]",
	    "SEC",
	    "SBC #120",
	    "CLC",
	    "ADC _fcc_fpr1",
	    "STA [_fcc_fpr0]",
	    "@ps_xdone",
	    /* shotYM += shotYC; shotY += shotYM; if (shotYM > 100) Y += -120 + dy */
	    "LDY #6",
	    "LDA [_fcc_fpr0],Y",
	    "LDY #10",
	    "CLC",
	    "ADC [_fcc_fpr0],Y",
	    "LDY #6",
	    "STA [_fcc_fpr0],Y",
	    "STA _fcc_fpr2",
	    "LDY #2",
	    "CLC",
	    "ADC [_fcc_fpr0],Y",
	    "STA [_fcc_fpr0],Y",
	    "LDA _fcc_fpr2",
	    "SEC",
	    "SBC #101",
	    "BVC @ps_v2",
	    "EOR #$8000",
	    "@ps_v2",
	    "BMI @ps_ydone",
	    "LDA [_fcc_fpr0],Y",
	    "SEC",
	    "SBC #120",
	    "CLC",
	    "ADC _fcc_fpr1+2",
	    "STA [_fcc_fpr0],Y",
	    "@ps_ydone",
	    /* the circle: DevX += DirX; X += DevX; |DevX| == CirSizeX: DirX = -DirX; Y alike */
	    "LDY #12",
	    "LDA [_fcc_fpr0],Y",
	    "AND #$00FF",
	    "BNE @ps_comp",
	    "BRL @ps_cdone",
	    "@ps_comp",
	    "LDY #14",
	    "LDA [_fcc_fpr0],Y",
	    "LDY #16",
	    "CLC",
	    "ADC [_fcc_fpr0],Y",
	    "LDY #14",
	    "STA [_fcc_fpr0],Y",
	    "STA _fcc_fpr2",
	    "CLC",
	    "ADC [_fcc_fpr0]",
	    "STA [_fcc_fpr0]",
	    "LDA _fcc_fpr2",
	    "BPL @ps_ax",
	    "EOR #$FFFF",
	    "INC",
	    "@ps_ax",
	    "LDY #22",
	    "CMP [_fcc_fpr0],Y",
	    "BNE @ps_nx",
	    "LDY #16",
	    "LDA #0",
	    "SEC",
	    "SBC [_fcc_fpr0],Y",
	    "STA [_fcc_fpr0],Y",
	    "@ps_nx",
	    "LDY #18",
	    "LDA [_fcc_fpr0],Y",
	    "LDY #20",
	    "CLC",
	    "ADC [_fcc_fpr0],Y",
	    "LDY #18",
	    "STA [_fcc_fpr0],Y",
	    "STA _fcc_fpr2",
	    "LDY #2",
	    "CLC",
	    "ADC [_fcc_fpr0],Y",
	    "STA [_fcc_fpr0],Y",
	    "LDA _fcc_fpr2",
	    "BPL @ps_ay",
	    "EOR #$FFFF",
	    "INC",
	    "@ps_ay",
	    "LDY #24",
	    "CMP [_fcc_fpr0],Y",
	    "BNE @ps_cdone",
	    "LDY #20",
	    "LDA #0",
	    "SEC",
	    "SBC [_fcc_fpr0],Y",
	    "STA [_fcc_fpr0],Y",
	    "@ps_cdone",
	    /* out: x, y; off screen (x < -34 || x > 290 || y < -15 || y > 190): gone */
	    "LDA [_fcc_fpr0]",
	    "STA fgx_so",
	    "SEC",
	    "SBC #$FFDE",               /* -34 */
	    "BVC @ps_b1",
	    "EOR #$8000",
	    "@ps_b1",
	    "BMI @ps_gone",
	    "LDA #290",
	    "SEC",
	    "SBC fgx_so",
	    "BVC @ps_b2",
	    "EOR #$8000",
	    "@ps_b2",
	    "BMI @ps_gone",
	    "LDY #2",
	    "LDA [_fcc_fpr0],Y",
	    "STA fgx_so+2",
	    "SEC",
	    "SBC #$FFF1",               /* -15 */
	    "BVC @ps_b3",
	    "EOR #$8000",
	    "@ps_b3",
	    "BMI @ps_gone",
	    "LDA #190",
	    "SEC",
	    "SBC fgx_so+2",
	    "BVC @ps_b4",
	    "EOR #$8000",
	    "@ps_b4",
	    "BPL @ps_on",
	    "@ps_gone",
	    "LDX fgxd_w0",
	    "SEP #$20",
	    "MX %10",
	    "STZ shotAvail,X",         /* shotAvail[shot_id] = 0 */
	    "REP #$20",
	    "MX %00",
	    "STZ fgxd_w0",
	    "BRL @ps_out",
	    "@ps_on",
	    /* the trail: its position now (98: less the move) */
	    "STZ fgx_so+8",
	    "LDY #26",
	    "LDA [_fcc_fpr0],Y",
	    "AND #$00FF",
	    "CMP #255",
	    "BEQ @ps_nt",
	    "INC fgx_so+8",
	    "CMP #98",
	    "BNE @ps_tp",
	    "LDA fgx_so",
	    "SEC",
	    "LDY #4",
	    "SBC [_fcc_fpr0],Y",
	    "STA fgx_so+10",
	    "LDA fgx_so+2",
	    "SEC",
	    "LDY #6",
	    "SBC [_fcc_fpr0],Y",
	    "STA fgx_so+12",
	    "BRA @ps_nt",
	    "@ps_tp",
	    "LDA fgx_so",
	    "STA fgx_so+10",
	    "LDA fgx_so+2",
	    "STA fgx_so+12",
	    "@ps_nt",
	    /* the aim: --aimDelay, C does the rest when it reaches 0 */
	    "STZ fgx_so+14",
	    "LDY #38",
	    "LDA [_fcc_fpr0],Y",
	    "AND #$00FF",
	    "BEQ @ps_na",
	    "LDY #39",
	    "SEP #$20",
	    "MX %10",
	    "LDA [_fcc_fpr0],Y",
	    "DEC",
	    "STA [_fcc_fpr0],Y",
	    "REP #$20",
	    "MX %00",
	    "AND #$00FF",
	    "BNE @ps_na",
	    "INC fgx_so+14",
	    "@ps_na",
	    /* sprite_frame = shotGr + shotAni; if (++shotAni == shotAniMax) shotAni = 0 */
	    "LDY #28",
	    "LDA [_fcc_fpr0],Y",
	    "LDY #30",
	    "CLC",
	    "ADC [_fcc_fpr0],Y",
	    "STA fgx_so+6",
	    "LDA [_fcc_fpr0],Y",
	    "INC",
	    "LDY #32",
	    "CMP [_fcc_fpr0],Y",
	    "BNE @ps_an",
	    "LDA #0",
	    "@ps_an",
	    "LDY #30",
	    "STA [_fcc_fpr0],Y",
	    "LDA #1",
	    "STA fgxd_w0",
	    "@ps_out"
	);
	if (fgxd_w0 == 0)
		return 0;

	fgx_ps_x = fgx_so[0];
	fgx_ps_y = fgx_so[1];
	const JE_integer tmp_shotXM = fgx_so[2];

	if (fgx_so[4])
		JE_setupExplosion(fgx_so[5], fgx_so[6], 0, shot->shotTrail, false, false);

	if (fgx_so[7])
	{
		shot->aimDelay = shot->aimDelayMax;

		if (enemyAvail[shot->aimAtEnemy - 1] != 1)
		{
			if (shot->shotX < enemy[shot->aimAtEnemy - 1].ex)
				shot->shotXM++;
			else
				shot->shotXM--;

			if (shot->shotY < enemy[shot->aimAtEnemy - 1].ey)
				shot->shotYM++;
			else
				shot->shotYM--;
		}
		else
		{
			if (shot->shotXM > 0)
				shot->shotXM++;
			else
				shot->shotXM--;
		}
	}

	JE_word sprite_frame = fgx_so[3];

	fgx_ps_damage = shot->shotDmg;
	fgx_ps_filter = shot->shotBlastFilter;
	fgx_ps_chain = shot->chainReaction;
	fgx_ps_pnum = shot->playerNumber;

	fgx_ps_special = sprite_frame > 60000;

	if (fgx_ps_special)
	{
		blit_sprite_blend(VGAScreen, fgx_ps_x+1, fgx_ps_y, OPTION_SHAPES, sprite_frame - 60001);

		fgx_ps_rw = sprite(OPTION_SHAPES, sprite_frame - 60001)->width / 2;
		fgx_ps_rh = sprite(OPTION_SHAPES, sprite_frame - 60001)->height / 2;
	}
	else
	{
		if (sprite_frame > 1000)
		{
			JE_doSP(fgx_ps_x+1 + 6, fgx_ps_y + 6, 5, 3, (sprite_frame / 1000) << 4);
			sprite_frame = sprite_frame % 1000;
		}
		if (sprite_frame > 500)
		{
			if (background2 && fgx_ps_y + shadowYDist < 190 && tmp_shotXM < 100)
				blit_sprite2_darken(VGAScreen, fgx_ps_x+1, fgx_ps_y + shadowYDist, spriteSheet12, sprite_frame - 500);
			blit_sprite2(VGAScreen, fgx_ps_x+1, fgx_ps_y, spriteSheet12, sprite_frame - 500);
		}
		else
		{
			if (background2 && fgx_ps_y + shadowYDist < 190 && tmp_shotXM < 100)
				blit_sprite2_darken(VGAScreen, fgx_ps_x+1, fgx_ps_y + shadowYDist, spriteSheet8, sprite_frame);
			blit_sprite2(VGAScreen, fgx_ps_x+1, fgx_ps_y, spriteSheet8, sprite_frame);
		}
	}
	return 1;
}

#ifdef TYR_CARD
/* The ordinary shots, moved, drawn and tried against the enemies in one loop
 * (a tick with 40 shots spent a third of its time on them, most of it on
 * getting from one shot to the next).  A shot is ordinary when it does not
 * aim, its sprite is a plain one that is on the card already, and the table
 * has room; the others go through fgx_player_shot_step(), one at a time.
 *
 * All of it is in the bank playerShotData is in, which is the data bank
 * while the loop runs.  Past the shots (fgx_far.c leaves the room) lie:
 *   +LIST   the shots in use, from the z asked for: z, address; ends in 0, 0
 *   +HEAD   0 the y shadows end at (0: there are none); 2 where the next trail goes;
 *           4 each player's delta_x_shot_move, delta_y_shot_move
 *   +HEAD+16  a box for each live enemy: x, width, y, height, slot.  A shot at
 *           (sx, sy) hits when x - sx < width and y - sy < height, unsigned;
 *           a last one that anything hits, slot 100
 *   +TRAIL  the trails left, to be made explosions by C: x, y, kind.  Nothing
 *           here looks at explosions, so they can wait for the loop's end. */
#define FGX_SR_LIST  3444        /* sizeof(playerShotData): 82 * 42 */
#define FGX_SR_HEAD  (FGX_SR_LIST + 4 * MAX_PWEAPON + 4)
#define FGX_SR_TRAIL (FGX_SR_HEAD + 16 + 10 * 101)
#if FGX_SR_TRAIL + 6 * MAX_PWEAPON > 3444 + FGX_SHOT_ROOM
#error "FGX_SHOT_ROOM (shots.h) is too small"
#endif

extern int fgx_live_b[101];
extern unsigned int fgx_live_y[100];
extern bool fgx_live_dirty;
void fgx_live_rebuild(void);

bool fgx_sr_list = true;    /* the list of shots is out of date */
bool fgx_sr_boxes = true;   /* the enemies' boxes are */
int fgx_sr_b;               /* the enemy hit */
Uint16 *fgx_sr_tiles[2];    /* not static: the assembly names these */
unsigned fgx_sr_slots;
int fgx_sr_pos;          /* the next shot of the list */
extern char *fgxd_p1;
extern int fgxd_w1, fgxd_w2;

/* Once a tick, before the first shot: false if this tick has to be drawn
 * another way. */
bool fgx_shot_run_begin(void)
{
	int *const head = (int *)((char *)&playerShotData[0] + FGX_SR_HEAD);
	unsigned n8, n12;

	if (!fgx_card_on || VGAScreen != game_screen)
		return false;
	fgx_sr_tiles[0] = fgx_card_sheet(spriteSheet8, &n8);
	fgx_sr_tiles[1] = fgx_card_sheet(spriteSheet12, &n12);
	if (fgx_sr_tiles[0] == NULL || fgx_sr_tiles[1] == NULL)
		return false;
	fgx_sr_slots = n8 < n12 ? n8 : n12;
	head[0] = background2 ? 190 : 0;
	head[2] = player[0].delta_x_shot_move;
	head[3] = player[0].delta_y_shot_move;
	head[4] = player[1].delta_x_shot_move;
	head[5] = player[1].delta_y_shot_move;
	fgx_sr_list = fgx_sr_boxes = true;
	return true;
}

/* The shots in use from z on, but for the last slot (the zinglon's). */
static void fgx_sr_make_list(int z)
{
	fgxd_p0 = (char *)&playerShotData[0];
	fgxd_w0 = z;
	__asm(
	    "LDA fgxd_p0",
	    "STA _fcc_fpr0",
	    "LDA fgxd_p0+2",
	    "STA _fcc_fpr0+2",
	    "LDY #3444",
	    "LDX fgxd_w0",
	    "SEP #$20",
	    "MX %10",
	    "@sl_lp",
	    "CPX #80",
	    "BCS @sl_end",
	    "LDA shotAvail,X",
	    "BNE @sl_one",
	    "LDA shotAvail+1,X",
	    "BNE @sl_1",
	    "LDA shotAvail+2,X",
	    "BNE @sl_2",
	    "LDA shotAvail+3,X",
	    "BNE @sl_3",
	    "INX",
	    "INX",
	    "INX",
	    "INX",
	    "BNE @sl_lp",
	    "@sl_3",
	    "INX",
	    "@sl_2",
	    "INX",
	    "@sl_1",
	    "INX",
	    "CPX #80",
	    "BCS @sl_end",
	    "@sl_one",
	    "REP #$20",
	    "MX %00",
	    "TXA",
	    "STA [_fcc_fpr0],Y",
	    "INY",
	    "INY",
	    "STA _fcc_fpr1",
	    "ASL",                     /* z * 42 = ((z * 4 + z) * 4 + z) * 2 */
	    "ASL",
	    "ADC _fcc_fpr1",
	    "ASL",
	    "ASL",
	    "ADC _fcc_fpr1",
	    "ASL",
	    "ADC _fcc_fpr0",
	    "STA [_fcc_fpr0],Y",
	    "INY",
	    "INY",
	    "INX",
	    "SEP #$20",
	    "MX %10",
	    "BNE @sl_lp",
	    "@sl_end",
	    "REP #$20",
	    "MX %00",
	    "LDA #0",
	    "STA [_fcc_fpr0],Y",
	    "INY",
	    "INY",
	    "STA [_fcc_fpr0],Y"
	);
	fgx_sr_pos = (int)(unsigned)(unsigned long)fgxd_p0 + FGX_SR_LIST;
	fgx_sr_list = false;
}

/* The live enemies' boxes: fgx_next_hit_enemy's test (tyrian2.c, which also
 * checks the layout of enemy) with all but the shot's place worked out. */
static void fgx_sr_make_boxes(void)
{
	if (fgx_live_dirty)
		fgx_live_rebuild();
	fgxd_p0 = (char *)&playerShotData[0] + FGX_SR_HEAD + 16;
	__asm(
	    "LDA fgxd_p0",
	    "STA _fcc_fpr0",
	    "LDA fgxd_p0+2",
	    "STA _fcc_fpr0+2",
	    "LDY #0",
	    "STZ _fcc_fpr1",
	    "@sb_lp",
	    "LDX _fcc_fpr1",
	    "INC _fcc_fpr1",
	    "INC _fcc_fpr1",
	    "LDA fgx_live_b,X",
	    "CMP #100",
	    "BCS @sb_end",
	    "STA _fcc_fpr2",
	    "LDA fgx_live_y,X",
	    "STA _fcc_fpr2+2",
	    "LDX _fcc_fpr2",
	    "LDA enemyAvail,X",
	    "AND #$00FF",
	    "BNE @sb_lp",
	    "LDX _fcc_fpr2+2",
	    "LDA |$0002,X",            /* ex */
	    "CLC",
	    "ADC |$0076,X",            /* + mapoffset */
	    "STA _fcc_fpr3",
	    "LDA |$0015,X",            /* enemycycle */
	    "AND #$00FF",
	    "BNE @sb_small",
	    "LDA _fcc_fpr3",
	    "CLC",
	    "ADC #24",
	    "STA [_fcc_fpr0],Y",
	    "INY",
	    "INY",
	    "LDA #49",
	    "STA [_fcc_fpr0],Y",
	    "INY",
	    "INY",
	    "LDA |$0004,X",            /* ey */
	    "CLC",
	    "ADC #16",                 /* -12 + 28 */
	    "STA [_fcc_fpr0],Y",
	    "INY",
	    "INY",
	    "LDA #57",
	    "BNE @sb_put",
	    "@sb_small",
	    "LDA _fcc_fpr3",
	    "CLC",
	    "ADC #12",
	    "STA [_fcc_fpr0],Y",
	    "INY",
	    "INY",
	    "LDA #25",
	    "STA [_fcc_fpr0],Y",
	    "INY",
	    "INY",
	    "LDA |$0004,X",
	    "CLC",
	    "ADC #8",                  /* -6 + 14 */
	    "STA [_fcc_fpr0],Y",
	    "INY",
	    "INY",
	    "LDA #29",
	    "@sb_put",
	    "STA [_fcc_fpr0],Y",
	    "INY",
	    "INY",
	    "LDA _fcc_fpr2",
	    "STA [_fcc_fpr0],Y",
	    "INY",
	    "INY",
	    "BNE @sb_lp",
	    "@sb_end",
	    "LDA #$4000",              /* less any place on the screen: in reach */
	    "STA [_fcc_fpr0],Y",
	    "INY",
	    "INY",
	    "LDA #$FFFF",
	    "STA [_fcc_fpr0],Y",
	    "INY",
	    "INY",
	    "LDA #$4000",
	    "STA [_fcc_fpr0],Y",
	    "INY",
	    "INY",
	    "LDA #$FFFF",
	    "STA [_fcc_fpr0],Y",
	    "INY",
	    "INY",
	    "LDA #100",
	    "STA [_fcc_fpr0],Y"
	);
	fgx_sr_boxes = false;
}

/* The shots from z on, until one needs the caller: returns its slot, which
 * may be the last one, never looked at.  *how: 0, there are no more; 1, it is
 * not an ordinary shot, and nothing of it has been done; 2, it has been moved
 * and drawn, and hits enemy fgx_sr_b (its values are in fgx_ps_*). */
int fgx_shot_run(int z, int *how)
{
	char *const base = (char *)&playerShotData[0];
	int *const head = (int *)(base + FGX_SR_HEAD);
	const int *t;

	if (fgx_sr_list)
		fgx_sr_make_list(z);
	if (fgx_sr_boxes)
		fgx_sr_make_boxes();
	head[1] = (int)(unsigned)(unsigned long)base + FGX_SR_TRAIL;
	fgxd_p0 = (char *)shotAvail;
	fgxd_p1 = (char *)head;
	/* The stack pointer is in the card's table (fgx_card.h).
	 * _fcc_fpr0, 1: the tiles of spriteSheet8 and 12; 2: where it was;
	 * 3: shotAvail; 4: entries in the table, the show bits; 5: the place in
	 * the list, HEAD; 6: the shot's move, then its place; 7: slots of the
	 * smaller sheet, the tile.  X: the shot.  Short jumps are
	 * conditional ones that are always taken: past a BRA stack_check.py stops
	 * counting, and would miss the PLB. */
	__asm(
	    "LDA fgx_sr_tiles",
	    "STA _fcc_fpr0",
	    "LDA fgx_sr_tiles+2",
	    "STA _fcc_fpr0+2",
	    "LDA fgx_sr_tiles+4",
	    "STA _fcc_fpr1",
	    "LDA fgx_sr_tiles+6",
	    "STA _fcc_fpr1+2",
	    "LDA fgxc_p",
	    "DEC",
	    "STA _fcc_fpr2+2",
	    "LDA fgxd_p0",
	    "STA _fcc_fpr3",
	    "LDA fgxd_p0+2",
	    "STA _fcc_fpr3+2",
	    "LDA fgxc_n",
	    "STA _fcc_fpr4",
	    "LDA fgxc_show",
	    "STA _fcc_fpr4+2",
	    "LDA fgx_sr_pos",
	    "STA _fcc_fpr5",
	    "LDA fgxd_p1",
	    "STA _fcc_fpr5+2",
	    "LDA fgx_sr_slots",
	    "STA _fcc_fpr7",
	    "SEP #$20",
	    "MX %10",
	    "PHB",
	    "LDA fgxd_p1+2",
	    "PHA",
	    "PLB",
	    "REP #$20",
	    "MX %00",
	    "TSC",
	    "STA _fcc_fpr2",
	    "LDA _fcc_fpr2+2",
	    "TCS ; fccstk away",
	    "@sr_lp",
	    "LDY _fcc_fpr5",
	    "LDX |$0002,Y",
	    "BNE @sr_one",
	    "LDY #0",
	    "BRL @sr_out",
	    "@sr_bail",
	    "LDY #1",
	    "BRL @sr_out",
	    /* is it an ordinary one?  Nothing is changed until that is known. */
	    "@sr_one",
	    "LDA |$0025,X",            /* playerNumber */
	    "AND #$00FF",
	    "DEC",
	    "CMP #2",
	    "BCS @sr_bail",
	    "LDA |$0026,X",            /* aimAtEnemy | aimDelay << 8 */
	    "BIT #$00FF",
	    "BEQ @sr_noaim",
	    "AND #$FF00",
	    "CMP #$0100",              /* it turns to its enemy this tick */
	    "BEQ @sr_bail",
	    "@sr_noaim",
	    "LDA _fcc_fpr4",
	    "CMP #255",
	    "BCS @sr_bail",
	    "LDA |$001C,X",            /* shotGr + shotAni */
	    "CLC",
	    "ADC |$001E,X",
	    "BEQ @sr_bail",
	    "CMP #501",
	    "BCS @sr_s12",
	    "ASL",
	    "CMP _fcc_fpr7",
	    "BCS @sr_bail",
	    "ASL",
	    "TAY",
	    "LDA [_fcc_fpr0],Y",
	    "BNE @sr_tile",
	    "BEQ @sr_bail",
	    "@sr_s12",
	    "CMP #1001",
	    "BCS @sr_bail",
	    "SBC #499",                /* carry clear: less 500 */
	    "ASL",
	    "CMP _fcc_fpr7",
	    "BCS @sr_bail",
	    "ASL",
	    "TAY",
	    "LDA [_fcc_fpr1],Y",
	    "BEQ @sr_bail",
	    "@sr_tile",
	    "STA _fcc_fpr7+2",
	    /* shotAvail[z]-- */
	    "LDY _fcc_fpr5",
	    "LDA |$0000,Y",
	    "TAY",
	    "SEP #$20",
	    "MX %10",
	    "LDA [_fcc_fpr3],Y",
	    "DEC",
	    "STA [_fcc_fpr3],Y",
	    "REP #$20",
	    "MX %00",
	    /* shotXM += shotXC; shotX += shotXM; past 100 it follows its player */
	    "LDA |$0004,X",
	    "CLC",
	    "ADC |$0008,X",
	    "STA |$0004,X",
	    "BMI @sr_x",
	    "CMP #101",
	    "BCS @sr_xf",
	    "@sr_x",
	    "CLC",
	    "ADC |$0000,X",
	    "STA |$0000,X",
	    "@sr_y",
	    "LDA |$0006,X",
	    "CLC",
	    "ADC |$000A,X",
	    "STA |$0006,X",
	    "BMI @sr_y1",
	    "CMP #101",
	    "BCS @sr_yf",
	    "@sr_y1",
	    "CLC",
	    "ADC |$0002,X",
	    "STA |$0002,X",
	    "LDY #1",
	    "BNE @sr_circ",
	    /* 101: X += dx, Y += dy; more: X += shotXM - 120 + dx */
	    "@sr_xf",
	    "BNE @sr_x120",
	    "LDA |$0025,X",
	    "AND #$00FF",
	    "DEC",
	    "ASL",
	    "ASL",
	    "ADC _fcc_fpr5+2",
	    "TAY",
	    "LDA |$0000,X",
	    "CLC",
	    "ADC |$0004,Y",
	    "STA |$0000,X",
	    "LDA |$0002,X",
	    "CLC",
	    "ADC |$0006,Y",
	    "STA |$0002,X",
	    "LDY #1",
	    "BNE @sr_y",
	    "@sr_x120",
	    "LDA |$0025,X",
	    "AND #$00FF",
	    "DEC",
	    "ASL",
	    "ASL",
	    "ADC _fcc_fpr5+2",
	    "TAY",
	    "LDA |$0004,X",
	    "SEC",
	    "SBC #120",
	    "CLC",
	    "ADC |$0004,Y",
	    "CLC",
	    "ADC |$0000,X",
	    "STA |$0000,X",
	    "LDY #1",
	    "BNE @sr_y",
	    "@sr_yf",
	    "LDA |$0025,X",
	    "AND #$00FF",
	    "DEC",
	    "ASL",
	    "ASL",
	    "ADC _fcc_fpr5+2",
	    "TAY",
	    "LDA |$0006,X",
	    "SEC",
	    "SBC #120",
	    "CLC",
	    "ADC |$0006,Y",
	    "CLC",
	    "ADC |$0002,X",
	    "STA |$0002,X",
	    /* the circle: Dev += Dir, the place += Dev; |Dev| == CirSize turns Dir */
	    "@sr_circ",
	    "LDA |$000C,X",
	    "AND #$00FF",
	    "BEQ @sr_place",
	    "LDA |$000E,X",
	    "CLC",
	    "ADC |$0010,X",
	    "STA |$000E,X",
	    "TAY",
	    "CLC",
	    "ADC |$0000,X",
	    "STA |$0000,X",
	    "TYA",
	    "BPL @sr_cx",
	    "EOR #$FFFF",
	    "INC",
	    "@sr_cx",
	    "CMP |$0016,X",
	    "BNE @sr_cy0",
	    "LDA #0",
	    "SEC",
	    "SBC |$0010,X",
	    "STA |$0010,X",
	    "@sr_cy0",
	    "LDA |$0012,X",
	    "CLC",
	    "ADC |$0014,X",
	    "STA |$0012,X",
	    "TAY",
	    "CLC",
	    "ADC |$0002,X",
	    "STA |$0002,X",
	    "TYA",
	    "BPL @sr_cy",
	    "EOR #$FFFF",
	    "INC",
	    "@sr_cy",
	    "CMP |$0018,X",
	    "BNE @sr_place",
	    "LDA #0",
	    "SEC",
	    "SBC |$0014,X",
	    "STA |$0014,X",
	    /* x < -34 || x > 290 || y < -15 || y > 190: gone */
	    "@sr_place",
	    "LDA |$0000,X",
	    "STA _fcc_fpr6",
	    "CLC",
	    "ADC #34",
	    "CMP #325",
	    "BCS @sr_gone",
	    "LDA |$0002,X",
	    "STA _fcc_fpr6+2",
	    "CLC",
	    "ADC #15",
	    "CMP #206",
	    "BCC @sr_on",
	    "@sr_gone",
	    "LDY _fcc_fpr5",
	    "LDA |$0000,Y",
	    "TAY",
	    "SEP #$20",
	    "MX %10",
	    "LDA #0",
	    "STA [_fcc_fpr3],Y",
	    "REP #$20",
	    "MX %00",
	    "BRL @sr_next",
	    /* a trail: noted at its place (98: less the move) */
	    "@sr_on",
	    "LDA |$001A,X",
	    "AND #$00FF",
	    "CMP #255",
	    "BEQ @sr_ani",
	    "LDY _fcc_fpr5+2",
	    "LDA |$0002,Y",
	    "TAY",
	    "LDA |$001A,X",
	    "AND #$00FF",
	    "STA |$0004,Y",
	    "CMP #98",
	    "BEQ @sr_t98",
	    "LDA _fcc_fpr6",
	    "STA |$0000,Y",
	    "LDA _fcc_fpr6+2",
	    "STA |$0002,Y",
	    "LDA #1",
	    "BNE @sr_tq",
	    "@sr_t98",
	    "LDA _fcc_fpr6",
	    "SEC",
	    "SBC |$0004,X",
	    "STA |$0000,Y",
	    "LDA _fcc_fpr6+2",
	    "SEC",
	    "SBC |$0006,X",
	    "STA |$0002,Y",
	    "@sr_tq",
	    "TYA",
	    "CLC",
	    "ADC #6",
	    "LDY _fcc_fpr5+2",
	    "STA |$0002,Y",
	    /* if (aimAtEnemy) aimDelay--; */
	    "@sr_ani",
	    "LDA |$0026,X",
	    "BIT #$00FF",
	    "BEQ @sr_na",
	    "SEC",
	    "SBC #$0100",
	    "STA |$0026,X",
	    "@sr_na",
	    /* if (++shotAni == shotAniMax) shotAni = 0 */
	    "LDA |$001E,X",
	    "INC",
	    "CMP |$0020,X",
	    "BNE @sr_an",
	    "LDA #0",
	    "@sr_an",
	    "STA |$001E,X",
	    /* the shadow, y + 10, if that is from 0 to 189 (shadowYDist is
	     * unsigned, so the C's compare is too) and shotXM < 100; then the
	     * shot, at x + 1.  Both have the entry below as their first. */
	    "LDA |$0004,X",
	    "BMI @sr_sh",
	    "CMP #100",
	    "BCS @sr_nosh",
	    "@sr_sh",
	    "LDY _fcc_fpr5+2",
	    "LDA _fcc_fpr6+2",
	    "CLC",
	    "ADC #10",
	    "CMP |$0000,Y",
	    "BCS @sr_nosh",
	    "INC _fcc_fpr4",
	    "INC _fcc_fpr4",
	    "LDA #0",
	    "BIT _fcc_fpr7+2",
	    "BPL *+5",
	    "LDA #$0010",
	    "TAY",
	    "ORA #$0100",
	    "PHA",
	    "LDA _fcc_fpr7+2",
	    "ORA _fcc_fpr4+2",
	    "TAX",
	    "PHA",
	    "LDA _fcc_fpr6+2",
	    "CLC",
	    "ADC #90",
	    "PHA",
	    "LDA _fcc_fpr6",
	    "CLC",
	    "ADC #137",
	    "PHA",
	    "PHY",
	    "PHX",
	    "LDA _fcc_fpr6+2",
	    "CLC",
	    "ADC #80",
	    "PHA",
	    "LDA _fcc_fpr6",
	    "CLC",
	    "ADC #137",
	    "PHA",
	    "BNE @sr_hit",             /* always: x is -34 or more */
	    "@sr_nosh",
	    "INC _fcc_fpr4",
	    "LDA #0",
	    "BIT _fcc_fpr7+2",
	    "BPL *+5",
	    "LDA #$0010",
	    "PHA",
	    "LDA _fcc_fpr7+2",
	    "ORA _fcc_fpr4+2",
	    "PHA",
	    "LDA _fcc_fpr6+2",
	    "CLC",
	    "ADC #80",
	    "PHA",
	    "LDA _fcc_fpr6",
	    "CLC",
	    "ADC #137",
	    "PHA",
	    /* the enemies, four at a time */
	    "@sr_hit",
	    "LDY _fcc_fpr5+2",
	    "@sr_b",
	    "LDA |$0010,Y",
	    "SEC",
	    "SBC _fcc_fpr6",
	    "CMP |$0012,Y",
	    "BCC @sr_by",
	    "LDA |$001A,Y",
	    "SEC",
	    "SBC _fcc_fpr6",
	    "CMP |$001C,Y",
	    "BCC @sr_b1",
	    "LDA |$0024,Y",
	    "SEC",
	    "SBC _fcc_fpr6",
	    "CMP |$0026,Y",
	    "BCC @sr_b2",
	    "LDA |$002E,Y",
	    "SEC",
	    "SBC _fcc_fpr6",
	    "CMP |$0030,Y",
	    "BCC @sr_b3",
	    "TYA",
	    "CLC",
	    "ADC #40",
	    "TAY",
	    "BNE @sr_b",
	    "@sr_b1",
	    "TYA",
	    "ADC #10",                 /* carry clear */
	    "TAY",
	    "BNE @sr_by",
	    "@sr_b2",
	    "TYA",
	    "ADC #20",
	    "TAY",
	    "BNE @sr_by",
	    "@sr_b3",
	    "TYA",
	    "ADC #30",
	    "TAY",
	    "@sr_by",
	    "LDA |$0014,Y",
	    "SEC",
	    "SBC _fcc_fpr6+2",
	    "CMP |$0016,Y",
	    "BCC @sr_got",
	    "TYA",
	    "ADC #9",                  /* carry set */
	    "TAY",
	    "BNE @sr_b",
	    "@sr_got",
	    "LDA |$0018,Y",
	    "CMP #100",
	    "BCS @sr_next",
	    "STA _fcc_fpr6",
	    "LDY #2",
	    "BNE @sr_out",
	    "@sr_next",
	    "LDA _fcc_fpr5",
	    "CLC",
	    "ADC #4",
	    "STA _fcc_fpr5",
	    "BRL @sr_lp",
	    /* Y: how; the shot is the list's at _fcc_fpr5 */
	    "@sr_out",
	    "TSC",
	    "INC",
	    "STA _fcc_fpr2+2",
	    "LDA _fcc_fpr2",
	    "TCS ; fccstk back",
	    "LDX _fcc_fpr5",
	    "LDA |$0000,X",
	    "PLB",
	    "STA fgxd_w0",
	    "STY fgxd_w1",
	    "LDA _fcc_fpr6",
	    "STA fgxd_w2",
	    "TXA",
	    "STA fgx_sr_pos",
	    "LDA _fcc_fpr2+2",
	    "STA fgxc_p",
	    "LDA _fcc_fpr4",
	    "STA fgxc_n"
	);
	z = fgxd_w0;
	*how = fgxd_w1;
	fgx_sr_b = fgxd_w2;
	fgx_sr_pos += 4;            /* the caller finishes this one */

	{
		const int *const end = (const int *)(base + (head[1] - (int)(unsigned)(unsigned long)base));

		for (t = (const int *)(base + FGX_SR_TRAIL); t != end; t += 3)
			JE_setupExplosion(t[0], t[1], 0, t[2], false, false);
	}

	if (*how == 0)
		return MAX_PWEAPON - 1;
	if (*how == 2)
	{
		const PlayerShotDataType *const shot = &playerShotData[z];

		fgx_ps_x = shot->shotX;
		fgx_ps_y = shot->shotY;
		fgx_ps_damage = shot->shotDmg;
		fgx_ps_filter = shot->shotBlastFilter;
		fgx_ps_chain = shot->chainReaction;
		fgx_ps_pnum = shot->playerNumber;
		fgx_ps_special = false;
	}
	return z;
}
#endif
#endif

JE_integer player_shot_create(JE_word portNum, uint bay_i, JE_word PX, JE_word PY, JE_word mouseX, JE_word mouseY, JE_word wpNum, JE_byte playerNum)  // FKA Varz.initPlayerShot
{
	static const JE_byte soundChannel[11] /* [1..11] */ = {0, 2, 4, 4, 2, 2, 5, 5, 1, 4, 1};

	// Bounds check
	if (portNum > PORT_NUM || wpNum <= 0 || wpNum > WEAP_NUM)
		return MAX_PWEAPON;

	const JE_WeaponType* weapon = &weapons[wpNum];

	if (power < weaponPort[portNum].poweruse)
		return MAX_PWEAPON;
	power -= weaponPort[portNum].poweruse;

	if (weapon->sound > 0)
		soundQueue[soundChannel[bay_i]] = weapon->sound;

	int shot_id = MAX_PWEAPON;
	/*Rot*/
	for (int multi_i = 1; multi_i <= weapon->multi; multi_i++)
	{
#ifdef __FGX__
		/* in assembly, and from the one before: none is free below it */
		fgxd_w0 = multi_i == 1 ? 0 : shot_id;
		__asm("LDX fgxd_w0", "SEP #$20", "MX %10",
		    "@pc_l", "LDA shotAvail,X", "BEQ @pc_o",
		    "INX", "CPX #81", "BCC @pc_l",     /* MAX_PWEAPON */
		    "@pc_o", "REP #$20", "MX %00", "STX fgxd_w0");
		shot_id = fgxd_w0;
#else
		for (shot_id = 0; shot_id < MAX_PWEAPON; shot_id++)
			if (shotAvail[shot_id] == 0)
				break;
#endif
		if (shot_id == MAX_PWEAPON)
			return MAX_PWEAPON;

		if (shotMultiPos[bay_i] == weapon->max || shotMultiPos[bay_i] > 8)
			shotMultiPos[bay_i] = 1;
		else
			shotMultiPos[bay_i]++;

		PlayerShotDataType* shot = &playerShotData[shot_id];
		shot->chainReaction = 0;

		shot->playerNumber = playerNum;

		shot->shotAni = 0;

		shot->shotComplicated = weapon->circlesize != 0;

		if (weapon->circlesize == 0)
		{
			shot->shotDevX = 0;
			shot->shotDirX = 0;
			shot->shotDevY = 0;
			shot->shotDirY = 0;
			shot->shotCirSizeX = 0;
			shot->shotCirSizeY = 0;
		}
		else
		{
			JE_byte circsize = weapon->circlesize;

			if (circsize > 19)
			{
				JE_byte circsize_mod20 = circsize % 20;
				shot->shotCirSizeX = circsize_mod20;
				shot->shotDevX = circsize_mod20 >> 1;

				circsize = circsize / 20;
				shot->shotCirSizeY = circsize;
				shot->shotDevY = circsize >> 1;
			}
			else
			{
				shot->shotCirSizeX = circsize;
				shot->shotCirSizeY = circsize;
				shot->shotDevX = circsize >> 1;
				shot->shotDevY = circsize >> 1;
			}
			shot->shotDirX = 1;
			shot->shotDirY = -1;
		}

		shot->shotTrail = weapon->trail;

		if (weapon->attack[shotMultiPos[bay_i]-1] > 99 && weapon->attack[shotMultiPos[bay_i]-1] < 250)
		{
			shot->chainReaction = weapon->attack[shotMultiPos[bay_i]-1] - 100;
			shot->shotDmg = 1;
		}
		else
		{
			shot->shotDmg = weapon->attack[shotMultiPos[bay_i]-1];
		}

		shot->shotBlastFilter = weapon->shipblastfilter;

		JE_integer tmp_by = weapon->by[shotMultiPos[bay_i]-1];

		/*Note: Only front selection used for player shots...*/

		shot->shotX = PX + weapon->bx[shotMultiPos[bay_i]-1];

		shot->shotY = PY + tmp_by;
		shot->shotYC = -weapon->acceleration;
		shot->shotXC = weapon->accelerationx;

		shot->shotXM = weapon->sx[shotMultiPos[bay_i]-1];

		// Not sure what this field does exactly.
		JE_byte del = weapon->del[shotMultiPos[bay_i]-1];

		if (del == 121)
		{
			shot->shotTrail = 0;
			del = 255;
		}

		shot->shotGr = weapon->sg[shotMultiPos[bay_i]-1];
		if (shot->shotGr == 0)
			shotAvail[shot_id] = 0;
		else
			shotAvail[shot_id] = del;

		if (del > 100 && del < 120)
			shot->shotAniMax = (del - 100 + 1);
		else
			shot->shotAniMax = weapon->weapani + 1;

		if (del == 99 || del == 98)
		{
			tmp_by = PX - mouseX;
			if (tmp_by < -5)
				tmp_by = -5;
			else if (tmp_by > 5)
				tmp_by = 5;
			shot->shotXM += tmp_by;
		}

		if (del == 99 || del == 100)
		{
			tmp_by = PY - mouseY - weapon->sy[shotMultiPos[bay_i]-1];
			if (tmp_by < -4)
				tmp_by = -4;
			else if (tmp_by > 4)
				tmp_by = 4;
			shot->shotYM = tmp_by;
		}
		else if (weapon->sy[shotMultiPos[bay_i]-1] == 98)
		{
			shot->shotYM = 0;
			shot->shotYC = -1;
		}
		else if (weapon->sy[shotMultiPos[bay_i]-1] > 100)
		{
			shot->shotYM = weapon->sy[shotMultiPos[bay_i]-1];
			shot->shotY -= player[shot->playerNumber-1].delta_y_shot_move;
		}
		else
		{
			shot->shotYM = -weapon->sy[shotMultiPos[bay_i]-1];
		}

		if (weapon->sx[shotMultiPos[bay_i]-1] > 100)
		{
			shot->shotXM = weapon->sx[shotMultiPos[bay_i]-1];
			shot->shotX -= player[shot->playerNumber-1].delta_x_shot_move;
			if (shot->shotXM == 101)
				shot->shotY -= player[shot->playerNumber-1].delta_y_shot_move;
		}

		if (weapon->aim > 5)  /*Guided Shot*/
		{
			uint best_dist = 65000;
			JE_byte closest_enemy = 0;
			/*Find Closest Enemy*/
			for (x = 0; x < 100; x++)
			{
				if (enemyAvail[x] != 1 && !enemy[x].scoreitem)
				{
					y = abs(enemy[x].ex - shot->shotX) + abs(enemy[x].ey - shot->shotY);
					if (y < best_dist)
					{
						best_dist = y;
						closest_enemy = x + 1;
					}
				}
			}
			shot->aimAtEnemy = closest_enemy;
			shot->aimDelay = 5;
			shot->aimDelayMax = weapon->aim - 5;
		}
		else
		{
			shot->aimAtEnemy = 0;
		}

		shotRepeat[bay_i] = weapon->shotrepeat;
	}

	return shot_id;
}
