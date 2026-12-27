/* fgx Phase 0 instrumentation: logs every draw, palette and sound operation with a
   marker per presented frame.  Enabled by TYR_TRACE=path; TYR_DEMO=n plays demo n.
   Compiled only with -DTYR_TRACE. */
#ifdef TYR_TRACE
#include "trace.h"
#include "sprite.h"
#include "varz.h"
#include "backgrnd.h"
#include "video.h"
#include "palette.h"
#include "editship.h"
#include "episodes.h"
#include "opentyr.h"
#include "config.h"
#include "player.h"
#include "shots.h"
#include "mainint.h"
#include "varz.h"
#include <string.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

int trace_depth = 0;
int trace_autodemo = 0;
static FILE *tf;
static unsigned long frameno;
static unsigned long vclock;      /* virtual ms */
static unsigned getticks_calls;
static int sheetgen[16];

#undef SDL_GetTicks
#undef SDL_Delay
Uint32 SDL_GetTicks(void);
void SDL_Delay(Uint32 ms);

Uint32 trace_GetTicks(void)
{
	if (trace_pilot())
		return SDL_GetTicks();
	if (++getticks_calls % 256 == 0)  /* let pure polling loops make progress */
		++vclock;
	return (Uint32)vclock;
}

void trace_Delay(Uint32 ms)
{
	if (trace_pilot())
	{
		SDL_Delay(ms);
		return;
	}
	vclock += ms ? ms : 1;
}

/* TYR_STATE=path: a line of core game state per in-game tick, the same in
 * the desktop trace build and the FGX build, so the two can be compared tick
 * by tick (Phase 0 B.3: "Compare selected state values ... at identical
 * ticks").  tick x y armor shield cash, then the live player shots and
 * enemies: count and position sums. */
static FILE *sf;
static unsigned long state_tick;
static bool state_shots;          /* TYR_SHOTS: each shot of a two-player game, too */

static void state_open(void)
{
	const char *s = getenv("TYR_STATE");
	if (s)
		sf = fopen(s, "w");
	state_shots = getenv("TYR_SHOTS") != NULL;
}

static void state_tick_log(void)
{
	if (sf)
	{
		int i, ns = 0, ne = 0;
		long sx = 0, sy = 0, ex = 0, ey = 0;
		for (i = 0; i < MAX_PWEAPON; i++)
			if (shotAvail[i])
			{
				ns++;
				sx += playerShotData[i].shotX;
				sy += playerShotData[i].shotY;
			}
		for (i = 0; i < 100; i++)
			if (enemyAvail[i] != 1)
			{
				ne++;
				ex += enemy[i].ex;
				ey += enemy[i].ey;
			}
		unsigned long sph = 0;  /* superpixels, each field as 16 bits (unsigned int differs in width) */
		for (i = 0; i < MAX_SUPERPIXELS; i++)
		{
			sph = (sph * 31 + (superpixels[i].x & 0xFFFFu)) & 0xFFFFFFFFUL;
			sph = (sph * 31 + (superpixels[i].y & 0xFFFFu)) & 0xFFFFFFFFUL;
			sph = (sph * 31 + (superpixels[i].z & 0xFFFFu)) & 0xFFFFFFFFUL;
			sph = (sph * 31 + ((unsigned)superpixels[i].delta_x & 0xFFFFu)) & 0xFFFFFFFFUL;
			sph = (sph * 31 + ((unsigned)superpixels[i].delta_y & 0xFFFFu)) & 0xFFFFFFFFUL;
		}
		unsigned long exh = 0;  /* explosions, each field as 16 bits */
		for (i = 0; i < MAX_EXPLOSIONS; i++)
		{
			exh = (exh * 31 + explosions[i].ttl) & 0xFFFFFFFFUL;
			exh = (exh * 31 + ((unsigned)explosions[i].x & 0xFFFFu)) & 0xFFFFFFFFUL;
			exh = (exh * 31 + ((unsigned)explosions[i].y & 0xFFFFu)) & 0xFFFFFFFFUL;
			exh = (exh * 31 + ((unsigned)explosions[i].sprite & 0xFFFFu)) & 0xFFFFFFFFUL;
			exh = (exh * 31 + ((unsigned)explosions[i].deltaY & 0xFFFFu)) & 0xFFFFFFFFUL;
			exh = (exh * 31 + (explosions[i].followPlayer ? 1u : 0u) + (explosions[i].fixedPosition ? 2u : 0u)) & 0xFFFFFFFFUL;
		}
		unsigned long sth = 0;  /* starfield positions */
		for (i = 0; i < MAX_STARS; i++)
			sth = (sth * 31 + starfield_stars[i].position) & 0xFFFFFFFFUL;
		fprintf(sf, "%lu %d %d %u %u %lu S%d %ld %ld E%d %ld %ld P%u R%u,%u M%u,%u B%d X%08lx Y%08lx Z%08lx\n", state_tick,
		        player[0].x, player[0].y,
		        (unsigned)player[0].armor, (unsigned)player[0].shield,
		        (unsigned long)player[0].cash, ns, sx, sy, ne, ex, ey,
		        (unsigned)power, (unsigned)shotRepeat[0], (unsigned)shotRepeat[1],
		        (unsigned)shotMultiPos[0], (unsigned)shotMultiPos[1], (int)button[0], sph, exh, sth);
		if (twoPlayerMode)
			fprintf(sf, " 2 %d %d %u %u %lu %u\n", player[1].x, player[1].y, (unsigned)player[1].armor, (unsigned)player[1].shield, (unsigned long)player[1].cash, (unsigned)difficultyLevel);
		if (twoPlayerMode && state_shots)
		{
			fprintf(sf, "  w %u/%u %u/%u l%d %ld b%d%d%d%d %d%d%d%d\n", (unsigned)player[0].items.weapon[0].id, (unsigned)player[0].items.weapon[0].power,
			        (unsigned)player[1].items.weapon[1].id, (unsigned)player[1].items.weapon[1].power, (int)twoPlayerLinked, (long)(linkGunDirec * 10000),
			        (int)button[0], (int)button[1], (int)button[2], (int)button[3], (int)shotRepeat[2], (int)shotRepeat[3], (int)shotRepeat[4], (int)shotRepeat[5]);
			for (i = 0; i < MAX_PWEAPON; i++)
				if (shotAvail[i])
				{
					const PlayerShotDataType *sh = &playerShotData[i];
					fprintf(sf, "  s%d a%u x%d y%d xm%d ym%d xc%d yc%d cx%d dx%d dy%d g%u p%d t%d\n", i,
					        (unsigned)shotAvail[i], sh->shotX, sh->shotY, sh->shotXM, sh->shotYM,
					        sh->shotXC, sh->shotYC, (int)sh->shotComplicated, sh->shotDevX, sh->shotDevY,
					        (unsigned)sh->shotGr, (int)sh->playerNumber, (int)sh->aimAtEnemy);
				}
		}
		if (state_tick >= 790 && state_tick < 812)
		{
			union { float f; unsigned long u; } rot;
			rot.f = optionSatelliteRotate;
			fprintf(sf, "  k st%d,%d x%d,%d y%d,%d am%d al%d rot%08lx px%d py%d\n",
			        (int)player[0].sidekick[0].style, (int)player[0].sidekick[1].style,
			        (int)player[0].sidekick[0].x, (int)player[0].sidekick[1].x,
			        (int)player[0].sidekick[0].y, (int)player[0].sidekick[1].y,
			        (int)optionAttachmentMove, (int)optionAttachmentLinked, rot.u,
			        (int)player[0].x, (int)player[0].y);
		}
		if (state_tick >= 790 && state_tick < 812)
			for (i = 0; i < MAX_PWEAPON; i++)
				if (shotAvail[i])
				{
					const PlayerShotDataType *sh = &playerShotData[i];
					fprintf(sf, "  s%d a%u x%d y%d xm%d ym%d xc%d yc%d cx%d dx%d dy%d g%u\n", i,
					        (unsigned)shotAvail[i], sh->shotX, sh->shotY, sh->shotXM, sh->shotYM,
					        sh->shotXC, sh->shotYC, (int)sh->shotComplicated, sh->shotDevX, sh->shotDevY,
					        (unsigned)sh->shotGr);
				}
	}
	state_tick++;
}

static void state_close(void)
{
	if (sf)
		fclose(sf);
	sf = NULL;
}

void trace_init(void)
{
	state_open();
	const char *p = getenv("TYR_TRACE");
	const char *d = getenv("TYR_DEMO");
	if (d)
		trace_autodemo = atoi(d);
	if (p)
	{
		tf = fopen(p, "w");
		if (tf)
			setvbuf(tf, NULL, _IOFBF, 1 << 20);
	}
}

int trace_demo_number(void) { return trace_autodemo; }

void trace_demo_ended(void)
{
	state_close();
	if (trace_autodemo)
	{
		trace_ev("END demo %d frames %lu", trace_autodemo, frameno);
		if (tf)
			fclose(tf);
		exit(0);
	}
}

static char surf(SDL_Surface *s)
{
	if (s == game_screen) return 'g';
	if (s == VGAScreenSeg) return 's';
	if (s == VGAScreen2) return '2';
	return 'o';
}

static int sheetid(const void *data)
{
	if (data == NULL) return -1;
	if (data == shopSpriteSheet.data) return 0;
	if (data == explosionSpriteSheet.data) return 1;
	for (int i = 0; i < 4; i++)
		if (data == enemySpriteSheets[i].data) return 2 + i;
	if (data == destructSpriteSheet.data) return 6;
	if (data == spriteSheet8.data) return 8;
	if (data == spriteSheet9.data) return 9;
	if (data == spriteSheet10.data) return 10;
	if (data == spriteSheet11.data) return 11;
	if (data == spriteSheet12.data) return 12;
	if (data == extraShapes.data) return 13;
	return 15;
}

void trace_sheet_loaded(const void *data, char which)
{
	int id = sheetid(data);
	if (id >= 0)
		sheetgen[id]++;
	trace_ev("LOAD sheet %d gen %d file %c", id, id >= 0 ? sheetgen[id] : 0, which);
}

/* TYR_FRAMES=path: every in-game tick's 320x200 picture, as showNormal is
 * about to make it, after its 256 RGB colours. */
static void dump_picture(void)
{
	static FILE *pf;
	static int asked;
	if (!asked)
	{
		const char *p = getenv("TYR_FRAMES");
		asked = 1;
		if (p)
			pf = fopen(p, "wb");
	}
	if (!pf)
		return;
	for (int i = 0; i < 256; i++)
	{
		Uint8 c[3];
		SDL_GetRGB(rgb_palette[i], main_window_tex_format, &c[0], &c[1], &c[2]);
		fwrite(c, 1, 3, pf);
	}
	/* as it is about to be shown */
	const bool special = starShowVGASpecialCode != 0;
	if (starShowVGASpecialCode == 1)
		showFlipped(VGAScreenSeg, game_screen);
	else if (special)
		showHeadlight(VGAScreenSeg, game_screen, player[0].x, player[0].y);
	for (int y = 0; y < 200; y++)
	{
		const Uint8 *seg = (Uint8 *)VGAScreenSeg->pixels + y * VGAScreenSeg->pitch;
		const Uint8 *play = special ? seg : (Uint8 *)game_screen->pixels + y * game_screen->pitch + 24;
		if (y < 184)
		{
			fwrite(play, 1, 264, pf);
			fwrite(seg + 264, 1, 56, pf);
		}
		else
			fwrite(seg, 1, 320, pf);
	}
	fflush(pf);
}

/* of each two bytes, low one first */
static unsigned picture_sum(const Uint8 *p)
{
	unsigned h = 0, i;

	for (i = 0; i < 64000; i += 2)
	{
		h = (h << 1 | h >> 15) & 0xFFFF;
		h = (h + (p[i] | p[i + 1] << 8)) & 0xFFFF;
	}
	return h;
}

/* TYR_KEYS=keys: play the game by a script, on the virtual clock: every 60th
 * time that events are asked for and there is none, the next key: U D L R,
 * E(nter), X (escape), or a space or small letter itself.  TYR_PICS=path: each
 * whole picture shown that is not the one before, by its number and a sum of
 * its pixels, and TYR_PIC=n: the n'th's pixels, to path.bin.  The desktop trace
 * build and the FGX build have to give the same. */
static const char *script;
int trace_fading;
static FILE *picf;
static unsigned polls;

int trace_key(void)
{
	static int asked;
	int c;

	if (!asked)
	{
		script = getenv("TYR_KEYS");
		asked = 1;
	}
	if (trace_fading)    /* what is typed then is thrown away */
		polls = 0;
	if (script == NULL || ++polls % 60 != 0)
		return 0;
	if (*script == '\0')
	{
		trace_pics_end();
		exit(0);
	}
	c = *script++;
	if (picf != NULL)
		fprintf(picf, "key %c %u %lu\n", c, polls, (unsigned long)vclock);
	switch (c)
	{
	case 'U': return SDL_SCANCODE_UP;
	case 'D': return SDL_SCANCODE_DOWN;
	case 'L': return SDL_SCANCODE_LEFT;
	case 'R': return SDL_SCANCODE_RIGHT;
	case 'E': return SDL_SCANCODE_RETURN;
	case 'X': return SDL_SCANCODE_ESCAPE;
	case ' ': return SDL_SCANCODE_SPACE;
	}
	return SDL_SCANCODE_A + (c - 'a');
}

static unsigned npics, lastsum;

void trace_pics_end(void)
{
	if (picf != NULL)
		fclose(picf);
	picf = NULL;
}

static void trace_pic(void)
{
	static int asked, which;
	static const char *name;
	unsigned sum;

	if (!asked)
	{
		name = getenv("TYR_PICS");
		asked = 1;
		if (name != NULL)
			picf = fopen(name, "w");
		which = getenv("TYR_PIC") != NULL ? atoi(getenv("TYR_PIC")) : -1;
	}
	if (picf == NULL)
		return;
	sum = picture_sum((const Uint8 *)VGAScreenSeg->pixels);
	if (npics != 0 && sum == lastsum)
		return;
	lastsum = sum;
	if ((int)npics == which)
	{
		char path[64];
		FILE *f;

		strcpy(path, name);
		strcat(path, ".bin");
		f = fopen(path, "wb");
		if (f != NULL)
		{
			int y;

			for (y = 0; y < 200; y++)
				fwrite((Uint8 *)VGAScreenSeg->pixels + (unsigned)y * 320, 1, 320, f);
			fclose(f);
		}
	}
	if (getenv("TYR_PICALL") != NULL)   /* all of them, each after its colours */
	{
		static FILE *all;

		if (all == NULL)
			all = fopen(getenv("TYR_PICALL"), "wb");
		for (int i = 0; all != NULL && i < 256; i++)
		{
			Uint8 c[3];

			SDL_GetRGB(rgb_palette[i], main_window_tex_format, &c[0], &c[1], &c[2]);
			fwrite(c, 1, 3, all);
		}
		for (int y = 0; all != NULL && y < 200; y++)
			fwrite((Uint8 *)VGAScreenSeg->pixels + y * VGAScreenSeg->pitch, 1, 320, all);
	}
	fprintf(picf, "%u %04x %u %lu\n", npics++, sum, polls, vclock);
	fflush(picf);
}

#undef SDL_PollEvent
int SDL_PollEvent(SDL_Event *e);

int trace_PollEvent(SDL_Event *e)
{
	static int up, over;

	if (trace_pilot())
	{
		bool down;

		memset(e, 0, sizeof(*e));
		e->key.keysym.scancode = trace_pilot_key(&down);
		e->type = down ? SDL_KEYDOWN : SDL_KEYUP;
		return e->key.keysym.scancode != 0;
	}
	if (getenv("TYR_KEYS") == NULL)
		return SDL_PollEvent(e);
	memset(e, 0, sizeof(*e));
	if (up)
	{
		e->type = SDL_KEYUP;
		e->key.keysym.scancode = up;
		up = 0;
		over = 1;
		return 1;
	}
	if (over)     /* the round of a key ends without another being asked for */
	{
		over = 0;
		return 0;
	}
	up = trace_key();
	if (up == 0)
		return 0;
	e->type = SDL_KEYDOWN;
	e->key.keysym.scancode = up;
	e->key.keysym.sym = up >= SDL_SCANCODE_A && up <= SDL_SCANCODE_Z ? 'a' + (up - SDL_SCANCODE_A) : 0;
	return 1;
}

void trace_frame(int ingame)
{
	if (!ingame)
		trace_pic();
	if (ingame)
	{
		state_tick_log();
		dump_picture();
		if (trace_pilot_tick())
		{
			state_close();
			exit(0);
		}
	}
	if (tf)
		fprintf(tf, "F %lu %d %lu\n", frameno, ingame, vclock);
	frameno++;
}

void trace_spr(const char *kind, SDL_Surface *s, int table, unsigned idx, int x, int y, int w, int h, int mod)
{
	if (tf && trace_depth == 0)
		fprintf(tf, "S %s %c T%d.0 %u %d %d %d %d %d\n", kind, surf(s), table, idx, x, y, w, h, mod);
}

void trace_spr2(const char *kind, SDL_Surface *s, const void *data, unsigned idx, int x, int y, int w, int h, int mod)
{
	if (tf && trace_depth == 0)
	{
		int id = sheetid(data);
		fprintf(tf, "S %s %c P%d.%d %u %d %d %d %d %d\n", kind, surf(s), id, id >= 0 ? sheetgen[id] : 0, idx, x, y, w, h, mod);
	}
}

void trace_ev(const char *fmt, ...)
{
	if (!tf)
		return;
	va_list ap;
	va_start(ap, fmt);
	fputs("E ", tf);
	vfprintf(tf, fmt, ap);
	fputc('\n', tf);
	va_end(ap);
}

/* At level load: each layer's map as tile numbers (255 = none) and its tiles' pixels. */
void trace_dump_level(void)
{
	const char *dir = getenv("TYR_LEVELDIR");
	static int n;
	if (!dir)
		return;
	char path[512];
	snprintf(path, sizeof path, "%s/level%02d_ep%d_%.10s.bin", dir, n++, episodeNum, levelName);
	for (char *c = path + strlen(dir) + 1; *c; c++)
		if (*c == ' ' || *c == '/') *c = '_';
	FILE *f = fopen(path, "wb");
	if (!f)
		return;
	/* layer 1: 300x14, 72 tiles; layer 2: 600x14, 71; layer 3: 600x15, 70 */
	for (int y = 0; y < 300; y++)
		for (int x = 0; x < 14; x++)
		{
			Uint8 *p = megaData1.mainmap[y][x]; int t = 255;
			for (int k = 0; k < 72; k++) if (p == megaData1.shapes[k].sh) { t = k; break; }
			fputc(t, f);
		}
	for (int k = 0; k < 72; k++) fwrite(megaData1.shapes[k].sh, 1, 24 * 28, f);
	for (int y = 0; y < 600; y++)
		for (int x = 0; x < 14; x++)
		{
			Uint8 *p = megaData2.mainmap[y][x]; int t = 255;
			for (int k = 0; k < 71; k++) if (p == megaData2.shapes[k].sh) { t = k; break; }
			fputc(t, f);
		}
	for (int k = 0; k < 71; k++) fwrite(megaData2.shapes[k].sh, 1, 24 * 28, f);
	for (int y = 0; y < 600; y++)
		for (int x = 0; x < 15; x++)
		{
			Uint8 *p = megaData3.mainmap[y][x]; int t = 255;
			for (int k = 0; k < 70; k++) if (p == megaData3.shapes[k].sh) { t = k; break; }
			fputc(t, f);
		}
	for (int k = 0; k < 70; k++) fwrite(megaData3.shapes[k].sh, 1, 24 * 28, f);
	fclose(f);
	trace_ev("LEVEL %s ep %d", path, episodeNum);
}
#else
typedef int trace_c_unused;
#endif
