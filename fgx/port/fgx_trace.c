/* FGX: trace.h for the FGX build -- demo control and frame timing.
 *
 * The build defines TYR_TIMING, which compiles the trace build's control
 * hooks (TRACE_CTL) and not its draw log, and this file stands in for
 * src/trace.c: every frame marker (trace_frame) is timed on the IIgs's scanline clock -- the vertical
 * counter's 262 lines of 63.7 us per frame plus the kernel's ticks(), a clock
 * independent of the CPU's speed (the method of src/userland/gxbench).
 *
 * A marker's flag says whether it was the game loop's (1) or JE_showVGA's
 * (0), as in the desktop trace: an in-game tick is the time from one 1 to the
 * next.  The times stay in memory (a bank of their own, so the data bank and
 * the frame timing are left alone) and go to /root/tyr_frames.txt when the
 * demo ends.  TYR_DEMO=n picks the demo (default 1). */
#include "video.h"
#include "trace.h"
#include "SDL.h"
#include "player.h"
#include "shots.h"
#include "mainint.h"
#include "config.h"
#include "varz.h"
#include "backgrnd.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

long ticks();

int trace_depth = 0;
int trace_autodemo = 0;          /* TYR_DEMO; 0: the game */

#define NREC 30720U                /* 2 bytes each: one 60 KB block */
static Uint16 *rec;               /* bit 15: in-game; 0..14: lines since last */
static unsigned nrec, nlost;
static long last;
static unsigned long frameno, frameno_ingame;

/* ---- the scanline clock (gxbench.c) ---- */

int vc_v, vc_h, tick_line;

static int vline(void)
{
	/* The two halves come from two reads: read the high one on both
	 * sides of the low one and go again if it moved. */
	__asm("SEP #$20", "@ty_vl", "LDAL $E0C02E", "STA vc_v", "LDAL $E0C02F",
	    "STA vc_h", "LDAL $E0C02E", "CMP vc_v", "BNE @ty_vl", "REP #$20");
	return (((vc_v & 0xFF) << 1) | ((vc_h >> 7) & 1)) - 0xFA;
}

/* Lines since the tick.  Its interrupt comes in the middle of the line the
 * vertical counter calls $1C0, and is over in a later one: so one that reads
 * $1C0 is before it, and one that reads $1C1 after. */
int fgx_tick_lines(void)
{
	int p = vline() - (0x1C1 - 0xFA);

	return p < 0 ? p + 262 : p;
}

bool fgx_tick_on(void);          /* fgx_loudness.c's own count of ticks() */
long fgx_frames(void);

/* Lines since the start of the IIgs frame that ticks() counts. */
static long lclock(void)
{
	long t;
	int p, p2;

	if (fgx_tick_on()) {
		do {
			t = fgx_frames();
			p = fgx_tick_lines();
		} while (t != fgx_frames());
		return t * 262 + p;
	}
	/* ticks() moves at tick_line: if the line has not passed it between the
	 * two readings, t is the frame of both.  It may be a line or two early, so
	 * not just before it either. */
	do {
		p = vline() - tick_line;
		if (p < 0)
			p += 262;
		t = ticks();
		p2 = vline() - tick_line;
		if (p2 < 0)
			p2 += 262;
	} while (p2 < p || p2 > 257);
	return t * 262 + p;
}

/* Find the line at which ticks() moves. */
static void calibrate(void)
{
	long t;
	int v, n, hist[262];

	for (n = 0; n < 262; n++)
		hist[n] = 0;
	for (n = 0; n < 8; n++) {
		t = ticks();
		while (ticks() == t)
			;
		v = vline();
		hist[v < 0 ? 0 : v > 261 ? 261 : v]++;
	}
	v = 0;
	for (n = 0; n < 262; n++)
		if (hist[n] > hist[v])
			v = n;
	tick_line = v;
}

/* ---- trace.h ---- */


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
#ifdef TYR_CARD
		fgx_card_stars_sync();
#endif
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

static const char *demos;          /* TYR_DEMO=n, or several, one after another in one run */

void trace_init(void)
{
	state_open();
	demos = getenv("TYR_DEMO");
	if (demos)
		trace_autodemo = *demos++ - '0';
	rec = malloc((unsigned long)NREC * sizeof *rec);
	calibrate();
	last = lclock();
	printf("tyrian: demo %d, line clock calibrated at %d\n", trace_autodemo, tick_line);
}

long fgx_lclock(void) { return lclock(); }
int fgx_line(void) { return vline(); }
void fgx_keys_say(void);           /* fgx_loudness.c */

#ifdef TYR_CARD
/* Phase 0 C: what each in-game tick sent the card, to /root/tyr_card.txt:
 * register-file bytes, tile bytes, descriptors, tiles uploaded, and the
 * lines spent sending the table and uploading tiles, and the lines and tiles
 * of the uploads made ahead of need at the tick's end (in the tick's time);
 * then the lines waited for the tick's time, and in a network game those that
 * sending took and those until the other player's move was there. */
#include "fgx_card.h"
#define CARD_TICKS 7200U
/* One array a column: fcc indexes within a pointer's bank, so no block may
 * pass 64 KB or cross into the next bank. */
static Uint16 *cardlog, *cardcol[10];
#define CL(t, k) cardcol[k][t]

static Uint16 *in_one_bank(unsigned long n)
{
	Uint16 *p = malloc(n);

	if (p != NULL && ((unsigned long)p >> 16) != (((unsigned long)p + n - 1) >> 16))
		p = malloc(n);     /* the first stays taken: the next lies past it */
	if (p != NULL && ((unsigned long)p >> 16) != (((unsigned long)p + n - 1) >> 16))
		p = NULL;
	return p;
}
static unsigned ncard;
static unsigned span[3];
static long span_from;

/* The time from trace_from() to trace_to(k) is k's. */
void trace_from(void) { span_from = lclock(); }
void trace_to(int k) { span[k] += (unsigned)(lclock() - span_from); }
unsigned long fgx_card_lines;

static void card_tick(void)
{
	if (cardlog == NULL)
	{
		unsigned k;

		cardlog = (Uint16 *)cardcol;
		for (k = 0; k < 10; k++)
			if ((cardcol[k] = in_one_bank((unsigned long)CARD_TICKS * sizeof(Uint16))) == NULL)
				cardlog = NULL;
		if (cardlog == NULL)
			fprintf(stderr, "tyrian: no room for the card log\n");
	}
	if (cardlog != NULL && ncard < CARD_TICKS) {
		CL(ncard, 0) = fgx_card_regbytes > 0xFFFF ? 0xFFFF : (Uint16)fgx_card_regbytes;
		CL(ncard, 1) = fgx_card_tilebytes > 0xFFFF ? 0xFFFF : (Uint16)fgx_card_tilebytes;
		CL(ncard, 2) = fgx_card_ndesc;
		CL(ncard, 3) = fgx_card_uploads;
		CL(ncard, 4) = fgx_card_lines > 0xFFFF ? 0xFFFF : (Uint16)fgx_card_lines;
		CL(ncard, 5) = fgx_card_pflines;
		CL(ncard, 6) = fgx_card_pftiles;
		CL(ncard, 7) = (Uint16)span[0];
		CL(ncard, 8) = (Uint16)span[1];
		CL(ncard, 9) = (Uint16)span[2];
		ncard++;
	}
	fgx_card_regbytes = fgx_card_tilebytes = 0;
	fgx_card_uploads = 0;
	fgx_card_lines = 0;
	fgx_card_pflines = fgx_card_pftiles = 0;
	span[0] = span[1] = span[2] = 0;
}

static void card_write(void)
{
	FILE *f = fopen("/root/tyr_card.txt", "w");
	unsigned i;

	if (f == NULL || cardlog == NULL)
		return;
	for (i = 0; i < ncard; i++)
		fprintf(f, "%u %u %u %u %u %u %u %u %u %u\n", CL(i, 0), CL(i, 1), CL(i, 2), CL(i, 3), CL(i, 4), CL(i, 5), CL(i, 6), CL(i, 7), CL(i, 8), CL(i, 9));
	fclose(f);
}
#endif

/* ---- TYR_PROF=1: where the CPU is, 60 times a second ----
 *
 * The IIgs takes a VBL interrupt every frame.  From the first in-game tick to
 * the demo's end the firmware's interrupt vector ($E10010, which FGX's kernel
 * has patched with its own JML) goes through a stub that notes the address
 * interrupted and jumps on to where the vector went.  A demo does not wait
 * for the blank, so the samples fall anywhere in a tick.  What runs with
 * interrupts off is charged to where it turns them on again.
 *
 * /root/tyr_prof.bin, 16-bit little-endian words: the count n, the IIgs frames
 * it took (low, high), 0, then n offsets, then n banks (in the low byte).
 * fgx/harness/hwprof.py reads it.
 *
 * The program must put the vector back before it exits: ^C is ignored
 * meanwhile, and a kill -9 leaves the machine to be restarted. */
#include <signal.h>
#define PROF_ROOM 0xFFF0U          /* bytes: a bank of its own from malloc */
extern char *fgxd_p0;
extern int fgxd_w0, fgxd_w1;
static Uint8 *prof_stub, *prof_pc, *prof_bank;
#define prof_old0 (((int *)prof_stub)[28])  /* the vector's four bytes */
#define prof_old1 (((int *)prof_stub)[29])
#define prof_t0   (((long *)prof_stub)[15])
static bool prof_on;

static Uint8 *prof_long(Uint8 *q, int op, const Uint8 *at)
{
	unsigned long a = (unsigned long)at;

	*q++ = op;
	*q++ = (Uint8)a;
	*q++ = (Uint8)(a >> 8);
	*q++ = (Uint8)(a >> 16);
	return q;
}

static void prof_vector(int w0, int w1)
{
	fgxd_w0 = w0;
	fgxd_w1 = w1;
	__asm("PHP", "SEI", "LDA fgxd_w0", "STAL $E10010", "LDA fgxd_w1", "STAL $E10012", "PLP");
}

static void prof_start(void)
{
	Uint8 *q, *skip;
	unsigned long a;

	prof_stub = malloc(64);            /* 0: the index, 2: its end, 4: code */
	prof_pc = malloc(PROF_ROOM);
	prof_bank = malloc(PROF_ROOM);
	if (prof_stub == NULL || prof_pc == NULL || prof_bank == NULL)
		return;
	memset(prof_stub, 0, 64);
	prof_stub[2] = PROF_ROOM & 0xFF;
	prof_stub[3] = PROF_ROOM >> 8;
	__asm("LDAL $E10010", "STA fgxd_w0", "LDAL $E10012", "STA fgxd_w1");
	prof_old0 = fgxd_w0;
	prof_old1 = fgxd_w1;
	/* No immediate operands: the widths on entry are not known.  The
	 * firmware's V flag goes through untouched (the kernel tells BRK by it). */
	q = prof_stub + 4;
	*q++ = 0x08;                       /* PHP */
	*q++ = 0xC2; *q++ = 0x30;          /* REP #$30 */
	*q++ = 0x48; *q++ = 0xDA;          /* PHA; PHX */
	q = prof_long(q, 0xAF, prof_stub);     /* LDAL index */
	q = prof_long(q, 0xCF, prof_stub + 2); /* CMPL end */
	*q++ = 0xB0; skip = q++;           /* BCS skip */
	*q++ = 0xAA; *q++ = 0x1A; *q++ = 0x1A; /* TAX; INC; INC */
	q = prof_long(q, 0x8F, prof_stub);     /* STAL index */
	*q++ = 0xA3; *q++ = 7;             /* LDA 7,S: the PC */
	q = prof_long(q, 0x9F, prof_pc);       /* STAL prof_pc,X */
	*q++ = 0xA3; *q++ = 9;             /* LDA 9,S: its bank */
	q = prof_long(q, 0x9F, prof_bank);     /* STAL prof_bank,X */
	*skip = (Uint8)(q - skip - 1);
	*q++ = 0xFA; *q++ = 0x68; *q++ = 0x28; /* PLX; PLA; PLP */
	*q++ = (Uint8)prof_old0;           /* JML, as the vector had it */
	*q++ = (Uint8)((unsigned)prof_old0 >> 8);
	*q++ = (Uint8)prof_old1;
	*q++ = (Uint8)((unsigned)prof_old1 >> 8);
	signal(SIGINT, SIG_IGN);
	a = (unsigned long)(prof_stub + 4);
	prof_t0 = ticks();
	prof_vector((int)(((unsigned)a << 8) | 0x5C), (int)(unsigned)(a >> 8));
	prof_on = true;
}

static void prof_stop(void)
{
	Uint16 head[4];
	long t;
	unsigned n;
	FILE *f;

	if (!prof_on)
		return;
	prof_vector(prof_old0, prof_old1);
	prof_on = false;
	t = ticks() - prof_t0;
	n = *(Uint16 *)prof_stub;
	head[0] = n / 2;
	head[1] = (Uint16)t;
	head[2] = (Uint16)(t >> 16);
	head[3] = 0;
	f = fopen("/root/tyr_prof.bin", "wb");
	if (f == NULL)
		return;
	fwrite(head, 2, 4, f);
	fwrite(prof_pc, 2, n / 2, f);
	fwrite(prof_bank, 2, n / 2, f);
	fclose(f);
}

/* As src/trace.c's: each two bytes, low one first. */
extern char *fgxd_p0;
extern int fgxd_w0;
static unsigned picture_sum(const Uint8 *p)
{
	fgxd_p0 = (char *)p;
	__asm("LDX fgxd_p0", "STZ _fcc_fpr0", "LDY #32000",
	    "PHB", "SEP #$20", "MX %10", "LDA fgxd_p0+2", "PHA", "PLB", "REP #$20", "MX %00",
	    "@ps_l", "LDA _fcc_fpr0", "ASL", "ADC #0", "CLC", "ADC |$0000,X", "STA _fcc_fpr0",
	    "INX", "INX", "DEY", "BNE @ps_l",
	    "PLB", "LDA _fcc_fpr0", "STA fgxd_w0");
	return (unsigned)fgxd_w0;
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
		fprintf(picf, "key %c %u %lu\n", c, polls, (unsigned long)SDL_GetTicks());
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
	fprintf(picf, "%u %04x %u %lu\n", npics++, sum, polls, (unsigned long)SDL_GetTicks());
	fflush(picf);
}


bool trace_virtual(void)
{
	static int is = -1;

	if (is < 0)
		is = (trace_autodemo != 0 || getenv("TYR_KEYS") != NULL) && getenv("TYR_REAL") == NULL;
	return is;
}

static void measured(void);        /* writes what was measured, and exits */

/* What took over two seconds, the program's start and the levels' loading. */
#define NLONG 8
static unsigned longs[NLONG], nlong;

void trace_frame(int ingame)
{
	if (!ingame)
		trace_pic();
	long now = lclock();
	long d = now - last;

	if (ingame && frameno_ingame++ == 0 && getenv("TYR_PROF"))
		prof_start();
	if (ingame)
		state_tick_log();
#ifdef TYR_CARD
	if (ingame)
		card_tick();
#endif

	last = now;
	++frameno;
	if (d > 0x7FFF)
	{
		if (nlong < NLONG)
			longs[nlong++] = (unsigned)(d / 1570);    /* tenths of a second */
		d = 0x7FFF;
	}
	if (rec != NULL && nrec < NREC)
		rec[nrec++] = (Uint16)((ingame ? 0x8000U : 0) | (unsigned)d);
	else
		++nlost;
	if (ingame && trace_pilot_tick())
		measured();
}


int trace_demo_number(void) { return trace_autodemo; }

void trace_demo_ended(void)
{
	if (trace_autodemo && *demos != '\0')
	{
		trace_autodemo = *demos++ - '0';
		return;
	}
	if (trace_autodemo)
		measured();
	prof_stop();
	state_close();
}

static void measured(void)
{
	prof_stop();
	state_close();
	FILE *f;
	unsigned i, ticks_n = 0;
	unsigned long sum = 0, tick_lines = 0, worst = 0;
	int open_tick = 0;

	f = fopen("/root/tyr_frames.txt", "w");
	for (i = 0; i < nrec; i++) {
		unsigned flag = rec[i] >> 15, lines = rec[i] & 0x7FFF;
		if (f != NULL)
			fprintf(f, "%u %u\n", flag, lines);
		/* an in-game tick runs from one in-game marker to the next */
		if (open_tick)
			tick_lines += lines;
		if (flag) {
			if (open_tick) {
				++ticks_n;
				sum += tick_lines;
				if (tick_lines > worst)
					worst = tick_lines;
			}
			open_tick = 1;
			tick_lines = 0;
		}
	}
	if (f != NULL)
		fclose(f);
#ifdef TYR_CARD
	card_write();
	fgx_card_close();
#endif
	printf("tyrian: loading took");
	for (i = 0; i < nlong; i++)
		printf(" %u.%u", longs[i] / 10, longs[i] % 10);
	printf(" s\n");
	printf("tyrian: demo %d ended: %lu markers (%u lost), %u in-game ticks, "
	    "mean %lu lines, worst %lu lines (1 line = 63.7 us)\n",
	    trace_autodemo, frameno, nlost, ticks_n,
	    ticks_n ? sum / ticks_n : 0UL, worst);
	exit(0);
}

/* TYR_TIMES=1: when the program ends, however it was played, /root/tyr_frames.txt
 * and tyr_card.txt as a demo leaves them, and how many frames a second play had.
 * Frames of play that follow each other count: not the first after a menu, and
 * not a pause, which is anything over a second.  From fgx_card_close(), which is
 * on every way out; what a signal takes then leaves nothing to flush stdout. */
#define LINES_S 15700U             /* the scanline clock's, a second */
#define SECOND 35                  /* frames, at the game's full speed */
void trace_ended(void)
{
	FILE *f;
	unsigned i, d, run = 0, n = 0;
	unsigned long sum = 0, window = 0, slowest = 0;
	int before = 0, ingame;

	if (getenv("TYR_TIMES") == NULL)
		return;
	f = fopen("/root/tyr_frames.txt", "w");
	for (i = 0; i < nrec; i++)
	{
		ingame = rec[i] >> 15;
		d = rec[i] & 0x7FFF;
		if (f != NULL)
			fprintf(f, "%d %u\n", ingame, d);
		if (ingame && before && d < LINES_S)
		{
			++n;
			sum += d;
			window += d;
			if (++run > SECOND)
				window -= rec[i - SECOND] & 0x7FFF;
			if (run >= SECOND && window > slowest)
				slowest = window;
		}
		else
		{
			run = 0;
			window = 0;
		}
		before = ingame;
	}
	if (f != NULL)
		fclose(f);
#ifdef TYR_CARD
	card_write();
#endif
	if (slowest == 0)
		printf("tyrian: too little play to time\n");
	else
	{
		sum = n * 78500UL / (sum / 2);     /* tenths of a frame a second */
		slowest = SECOND * 157000UL / slowest;
		printf("tyrian: %u frames of play (%u marks not kept), %lu.%lu a second, "
		    "%lu.%lu in the slowest second\n",
		    n, nlost, sum / 10, sum % 10, slowest / 10, slowest % 10);
#ifdef TYR_CARD
		if (fgx_card_late)
			printf("tyrian: %u pictures of play left out\n", fgx_card_skipped);
		fgx_keys_say();
#endif
	}
	fflush(stdout);
}
