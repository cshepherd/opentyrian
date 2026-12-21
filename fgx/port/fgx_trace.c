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

long ticks();

int trace_depth = 0;
int trace_autodemo = 1;

#define NREC 30720U                /* 2 bytes each: one 60 KB block */
static Uint16 *rec;               /* bit 15: in-game; 0..14: lines since last */
static unsigned nrec, nlost;
static long last;
static unsigned long frameno;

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

/* Lines since the start of the IIgs frame that ticks() counts. */
static long lclock(void)
{
	long t, t2;
	int v, p;

	do {
		t = ticks();
		v = vline();
		t2 = ticks();
	} while (t != t2);
	p = v - tick_line;
	if (p < 0)
		p += 262;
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

static void state_open(void)
{
	const char *s = getenv("TYR_STATE");
	if (s)
		sf = fopen(s, "w");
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
	const char *d = getenv("TYR_DEMO");
	if (d)
		trace_autodemo = atoi(d);
	rec = malloc((unsigned long)NREC * sizeof *rec);
	calibrate();
	last = lclock();
	printf("tyrian: demo %d, line clock calibrated at %d\n", trace_autodemo, tick_line);
}

long fgx_lclock(void) { return lclock(); }

#ifdef TYR_CARD
/* Phase 0 C: what each in-game tick sent the card, to /root/tyr_card.txt:
 * register-file bytes, tile bytes, descriptors, tiles uploaded, and the
 * lines spent sending the table and uploading tiles, and the lines and tiles
 * of the uploads made ahead of need at the tick's end (in the tick's time). */
#include "fgx_card.h"
#define CARD_TICKS 7200U
/* One array a column: fcc indexes within a pointer's bank, so no block may
 * pass 64 KB or cross into the next bank. */
static Uint16 *cardlog, *cardcol[7];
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
unsigned long fgx_card_lines;

static void card_tick(void)
{
	if (cardlog == NULL)
	{
		unsigned k;

		cardlog = (Uint16 *)cardcol;
		for (k = 0; k < 7; k++)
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
		ncard++;
	}
	fgx_card_regbytes = fgx_card_tilebytes = 0;
	fgx_card_uploads = 0;
	fgx_card_lines = 0;
	fgx_card_pflines = fgx_card_pftiles = 0;
}

static void card_write(void)
{
	FILE *f = fopen("/root/tyr_card.txt", "w");
	unsigned i;

	if (f == NULL || cardlog == NULL)
		return;
	for (i = 0; i < ncard; i++)
		fprintf(f, "%u %u %u %u %u %u %u\n", CL(i, 0), CL(i, 1), CL(i, 2), CL(i, 3), CL(i, 4), CL(i, 5), CL(i, 6));
	fclose(f);
}
#endif

void trace_frame(int ingame)
{
	long now = lclock();
	long d = now - last;

	if (ingame)
		state_tick_log();
#ifdef TYR_CARD
	if (ingame)
		card_tick();
#endif

	last = now;
	++frameno;
	if (d > 0x7FFF)
		d = 0x7FFF;
	if (rec != NULL && nrec < NREC)
		rec[nrec++] = (Uint16)((ingame ? 0x8000U : 0) | (unsigned)d);
	else
		++nlost;
}

#ifdef FGX_SECT
/* SCRATCH (Phase 0 B.4 diagnosis): per-tick time split by phase of the game
 * loop, 8 phases of up to 255 lines each, to /root/tyr_sect.txt. */
#define NSECT 8
#define SECT_TICKS 7200U
static unsigned char *sect;
static unsigned nsect_ticks;
static unsigned sect_acc[NSECT];
static long sect_last;

void fgx_sect(int k)
{
	long now = lclock();

	if (sect == NULL)
		sect = malloc((unsigned long)SECT_TICKS * NSECT);
	sect_acc[k] += (unsigned)(now - sect_last);
	sect_last = now;
	if (k == NSECT - 1) {
		int i;
		if (sect != NULL && nsect_ticks < SECT_TICKS)
		{
			for (i = 0; i < NSECT; i++)
				sect[(unsigned long)nsect_ticks * NSECT + i] = sect_acc[i] > 255 ? 255 : sect_acc[i];
			nsect_ticks++;
		}
		for (i = 0; i < NSECT; i++)
			sect_acc[i] = 0;
	}
}

static void sect_write(void)
{
	FILE *f = fopen("/root/tyr_sect.txt", "w");
	unsigned t;
	int i;

	if (f == NULL || sect == NULL)
		return;
	for (t = 0; t < nsect_ticks; t++) {
		for (i = 0; i < NSECT; i++)
			fprintf(f, "%u%c", sect[(unsigned long)t * NSECT + i], i == NSECT - 1 ? '\n' : ' ');
	}
	fclose(f);
}
#endif

int trace_demo_number(void) { return trace_autodemo; }

void trace_demo_ended(void)
{
	state_close();
	FILE *f;
	unsigned i, ticks_n = 0;
	unsigned long sum = 0, tick_lines = 0, worst = 0;
	int open_tick = 0;

	if (!trace_autodemo)
		return;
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
#ifdef FGX_SECT
	sect_write();
#endif
#ifdef TYR_CARD
	card_write();
	fgx_card_close();
#endif
	printf("tyrian: demo %d ended: %lu markers (%u lost), %u in-game ticks, "
	    "mean %lu lines, worst %lu lines (1 line = 63.7 us)\n",
	    trace_autodemo, frameno, nlost, ticks_n,
	    ticks_n ? sum / ticks_n : 0UL, worst);
	exit(0);
}
