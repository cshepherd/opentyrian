/* mkmus: Tyrian's music for the Ensoniq.
 *
 * Tyrian's songs drive an AdLib (OPL2): nine voices of two operators.  While
 * its modulator's level stands still a voice is a periodic wave, so a song can
 * be played from wavetables: this plays each song on OpenTyrian's OPL
 * emulator, notes 60 times a second what each voice sounds like, makes the
 * waves the song needs (a cycle in 256 bytes; noises are longer), and writes
 * for each voice when its wave, volume and pitch change.
 *
 *	mkmus music.mus out.dat [-w dir [-t seconds]] [-s song] [-k pages]
 *
 * -w also writes what each song is on the AdLib and on the DOC, to listen to.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
int audioSampleRate = 49716;
#include "opl.c"
#include "lds_play.c"

#define SPF 830             /* OPL samples a frame */
#define FPS (49716.0 / SPF) /* 59.90; the IIgs's vertical blanking is 59.92 */
#define UPS 69.5            /* Loudness updates a second (loudness.c) */
#define OPLHZ 49716.0
#define SCAN (7159090.0 / 8 / 33) /* the DOC with 31 oscillators on */
#define MAXF 40000
#define NH 100 /* harmonics kept */
#define LONG 1024
#define BANDS 24

typedef struct {
	unsigned char kon, wm, wc, mm, mc, fb, con, vib;
	float lm, lc, f0;
} St;
static St fr[MAXF][9];
static float vibd[9][MAXF]; /* how deep the chip's vibrato goes */
static int nf, npass, passat[4], ended;
static const int mult2[16] = {1, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 20, 24, 24, 30, 30};
static int gcd(int a, int b) { return b ? gcd(b, a % b) : a; }

/* ---- the player, a row at a time and effects at their own rate ---- */

static void row(unsigned char *kon)
{
	int vbreak = 0, chan, i;
	for (chan = 0; chan < 9; chan++) {
		Channel *c = &channel[chan];
		if (c->packwait) {
			c->packwait--;
			continue;
		}
		Uint16 patnum = positions[posplay * 9 + chan].patnum;
		Uint8 transpose = positions[posplay * 9 + chan].transpose;
		Uint16 comword = patterns[patnum + c->packpos];
		Uint8 comhi = comword >> 8, comlo = comword & 0xff;
		if (comword) {
			if (comhi == 0x80)
				c->packwait = comlo;
			else if (comhi >= 0x80)
				switch (comhi) {
				case 0xff:
					c->volcar = (((c->volcar & 0x3f) * comlo) >> 6) & 0x3f;
					if (fmchip[0xc0 + chan] & 1)
						c->volmod = (((c->volmod & 0x3f) * comlo) >> 6) & 0x3f;
					break;
				case 0xfe:
					tempo = comword & 0x3f;
					break;
				case 0xfd:
					c->nextvol = comlo;
					break;
				case 0xfc:
					playing = false;
					break;
				case 0xfb:
					c->keycount = 1;
					break;
				case 0xfa:
					vbreak = 1;
					jumppos = (posplay + 1) & maxpos;
					break;
				case 0xf9:
					vbreak = 1;
					jumppos = comlo & maxpos;
					jumping = 1;
					if (jumppos < posplay)
						songlooped = true;
					break;
				case 0xf8:
					c->lasttune = 0;
					break;
				case 0xf7:
					c->vibwait = 0;
					c->vibspeed = (comlo >> 4) + 2;
					c->vibrate = (comlo & 15) + 1;
					break;
				case 0xf6:
					c->glideto = comlo;
					break;
				case 0xf5:
					c->finetune = comlo;
					break;
				case 0xf4:
					if (!hardfade) {
						allvolume = mainvolume = comlo;
						fadeonoff = 0;
					}
					break;
				case 0xf3:
					if (!hardfade)
						fadeonoff = comlo;
					break;
				case 0xf2:
					c->trmstay = comlo;
					break;
				default:
					if (comhi < 0xa0)
						c->glideto = comhi & 0x1f;
					break;
				}
			else {
				Sint8 transp = transpose & 127;
				Uint8 sound;
				Uint16 high;
				if (transpose & 64)
					transp |= 128;
				if (transpose & 128) {
					sound = (comlo + transp) & maxsound;
					high = comhi << 4;
				} else {
					sound = comlo & maxsound;
					high = (comhi + transp) << 4;
				}
				if (!chandelay[chan]) {
					if (!c->glideto)
						kon[chan] = 1;
					lds_playsound(sound, chan, high);
				} else {
					c->chancheat.chandelay = chandelay[chan];
					c->chancheat.sound = sound;
					c->chancheat.high = high;
				}
			}
		}
		c->packpos++;
	}
	pattplay++;
	if (vbreak || pattplay >= pattlen) {
		pattplay = 0;
		for (i = 0; i < 9; i++)
			channel[i].packpos = channel[i].packwait = 0;
		posplay = vbreak ? jumppos : (posplay + 1) & maxpos;
	}
}

static void setf(int chan, unsigned t)
{
	Uint16 f = frequency[t % (12 * 16)], o = t / (12 * 16) - 1;
	lds_setregs(0xa0 + chan, f & 0xff);
	lds_setregs_adv(0xb0 + chan, 0x20, ((o << 2) + (f >> 8)) & 0xdf);
}

/* lds_update's fading, channel delays and effects.  `first': not a second
 * update in one frame; arpeggios step once a frame, evenly. */
static void effects(unsigned char *kon, int first)
{
	int chan, i;
	Uint16 arpreg, tune, wibc, tremc;
	Uint8 level, regnum;
	if (fadeonoff) {
		if (fadeonoff <= 128) {
			if (allvolume > fadeonoff || allvolume == 0)
				allvolume -= fadeonoff;
			else {
				allvolume = 1;
				fadeonoff = 0;
				if (hardfade) {
					playing = false;
					hardfade = 0;
					for (i = 0; i < 9; i++)
						channel[i].keycount = 1;
				}
			}
		} else if ((Uint8)(allvolume + (0x100 - fadeonoff)) <= mainvolume)
			allvolume += 0x100 - fadeonoff;
		else {
			allvolume = mainvolume;
			fadeonoff = 0;
		}
	}
	for (chan = 0; chan < 9; chan++) {
		Channel *c = &channel[chan];
		if (c->chancheat.chandelay && !--c->chancheat.chandelay) {
			if (!c->glideto)
				kon[chan] = 1;
			lds_playsound(c->chancheat.sound, chan, c->chancheat.high);
		}
	}
	for (chan = 0; chan < 9; chan++) {
		Channel *c = &channel[chan];
		regnum = op_table[chan];
		if (c->keycount > 0) {
			if (c->keycount == 1)
				lds_setregs_adv(0xb0 + chan, 0xdf, 0);
			c->keycount--;
		}
		if (c->arp_size == 0)
			arpreg = 0;
		else {
			arpreg = c->arp_tab[c->arp_pos] << 4;
			if (arpreg == 0x800) {
				if (c->arp_pos > 0)
					c->arp_tab[0] = c->arp_tab[c->arp_pos - 1];
				c->arp_size = 1;
				c->arp_pos = 0;
				arpreg = c->arp_tab[0] << 4;
			}
			if (first) {
				if (c->arp_count == c->arp_speed) {
					c->arp_pos++;
					if (c->arp_pos >= c->arp_size)
						c->arp_pos = 0;
					c->arp_count = 0;
				} else
					c->arp_count++;
			}
		}
		if (c->lasttune && c->lasttune != c->gototune) {
			if (c->lasttune > c->gototune) {
				if (c->lasttune - c->gototune < c->portspeed)
					c->lasttune = c->gototune;
				else
					c->lasttune -= c->portspeed;
			} else {
				if (c->gototune - c->lasttune < c->portspeed)
					c->lasttune = c->gototune;
				else
					c->lasttune += c->portspeed;
			}
			if (arpreg >= 0x800)
				arpreg = c->lasttune - (arpreg ^ 0xff0) - 16;
			else
				arpreg += c->lasttune;
			setf(chan, arpreg);
		} else if (!c->vibwait && c->vibrate) {
			wibc = vibtab[c->vibcount & 0x3f] * c->vibrate;
			tune =
			    (c->vibcount & 0x40) == 0 ? c->lasttune + (wibc >> 8) : c->lasttune - (wibc >> 8);
			if (arpreg >= 0x800)
				tune = tune - (arpreg ^ 0xff0) - 16;
			else
				tune += arpreg;
			setf(chan, tune);
			c->vibcount += c->vibspeed;
		} else {
			if (c->vibwait)
				c->vibwait--;
			if (c->arp_size != 0) {
				if (arpreg >= 0x800)
					tune = c->lasttune - (arpreg ^ 0xff0) - 16;
				else
					tune = c->lasttune + arpreg;
				setf(chan, tune);
			}
		}
#define TREM(wait, rate, count, speed, vol, reg, am)                                                         \
	if (!c->wait) {                                                                                      \
		if (c->rate) {                                                                               \
			tremc = tremtab[c->count & 0x7f] * c->rate;                                          \
			level = (tremc >> 8) <= (c->vol & 0x3f) ? (c->vol & 0x3f) - (tremc >> 8) : 0;        \
			lds_setregs_adv(reg + regnum, 0xc0, (am ? (level * allvolume) >> 8 : level) ^ 0x3f); \
			c->count += c->speed;                                                                \
		} else                                                                                       \
			lds_setregs_adv(reg + regnum, 0xc0,                                                  \
			                ((am ? ((c->vol & 0x3f) * allvolume) >> 8 : c->vol) ^ 0x3f) & 0x3f); \
	} else {                                                                                             \
		c->wait--;                                                                                   \
		if (am)                                                                                      \
			lds_setregs_adv(reg + regnum, 0xc0,                                                  \
			                ((((c->vol & 0x3f) * allvolume) >> 8) ^ 0x3f) & 0x3f);               \
	}
		TREM(trmwait, trmrate, trmcount, trmspeed, volmod, 0x40,
		     (allvolume != 0 && (fmchip[0xc0 + chan] & 1)))
		TREM(trcwait, trcrate, trccount, trcspeed, volcar, 0x43, (allvolume != 0))
	}
}

static unsigned char *mus;
static int pos[64], songs;

/* When each row of two times through the song is, in updates; and then how
 * many frames an update is, so that the rows fall evenly on frames. */
static double rowu[200000], rown[200000]; /* rown: notes that start there */
static int nrow;
static double choose_pace(int s, double *jitter, double *pace)
{
	int pass = 0, i;
	double u = 0, best = 1e9, bs = FPS / UPS;
	unsigned char kon[9];
	lds_load(mus + pos[s], pos[s + 1] - pos[s]);
	for (nrow = 0; nrow < 199999 && pass < 1 && playing;) {
		int pp = posplay;
		memset(kon, 0, 9);
		rowu[nrow] = u;
		songlooped = false;
		row(kon);
		u += tempo + 1;
		rown[nrow] = 0;
		for (i = 0; i < 9; i++)
			rown[nrow] += kon[i];
		nrow++;
		if (songlooped || posplay < pp)
			pass++;
	}
	for (int tot = u * FPS / UPS * .955; tot < u * FPS / UPS * 1.046; tot++) {
		/* the loop is a whole number of frames */
		double k = tot / u, e = 0, wt = 1e-9;
		for (i = 0; i < nrow; i++) {
			double x = rowu[i] * k;
			x -= floor(x + .5);
			e += x * x * rown[i];
			wt += rown[i];
		}
		e = sqrt(e / wt) * 1000 / FPS;
		double c = e + 60 * fabs(k * UPS / FPS - 1);
		if (c < best)
			best = c, bs = k, *jitter = e, *pace = k * UPS / FPS;
	}
	return bs;
}

static void sim(int s, double k, float *ref, long *reflen)
{
	static short buf[1024];
	double urow = 0;
	long rl = 0;
	int endc = -1, frow = 0, nrowu = 1, nrowf = 1, done = 0;
	lds_load(mus + pos[s], pos[s + 1] - pos[s]);
	nf = npass = 0;
	ended = 0;
	while (nf < MAXF) {
		unsigned char kon[9] = {0};
		int c, first = 1;
		if (playing && (int)floor(urow * k + .5) == nf) {
			int pp = posplay;
			songlooped = false;
			row(kon);
			urow += tempo + 1;
			frow = nf;
			done = 0;
			nrowu = tempo + 1;
			nrowf = (int)floor(urow * k + .5) - nf;
			if (songlooped || posplay < pp) {
				passat[npass++] = (int)floor(urow * k + .5);
				if (npass == 3)
					break;
			}
		}
		/* the row's updates, spread over its frames */
		int want = playing ? ((nf - frow + 1) * nrowu + nrowf / 2) / nrowf : done + 1, n = SPF;
		while (done < want) {
			effects(kon, first);
			first = 0;
			done++;
		}
		for (c = 0; c < 9; c++) {
			op[c].tremolo = op[c + 9].tremolo =
			    false; /* 1 dB; and the envelopes' clocks start with the note */
			if (kon[c])
				op[c].cur_env_step = op[c + 9].cur_env_step = 0,
				op[c].generator_pos = op[c + 9].generator_pos = 0,
				op[c].step_skip_pos_a = op[c + 9].step_skip_pos_a = 1;
		}
		double e[9] = {0}, em[9] = {0}, ec[9] = {0};
		int b, i, m = 0;
		for (c = 0; c < 9; c++) {
			St *q = &fr[nf][c];
			int r = modulatorbase[c];
			q->kon = kon[c];
			q->wm = wave_sel[r];
			q->wc = wave_sel[r + 3];
			q->mm = adlibreg[0x20 + r] & 15;
			q->mc = adlibreg[0x23 + r] & 15;
			q->fb = (adlibreg[0xc0 + c] >> 1) & 7;
			q->con = adlibreg[0xc0 + c] & 1;
			q->vib = (adlibreg[0x23 + r] >> 6) & 1;
			int fn = adlibreg[0xa0 + c] | (adlibreg[0xb0 + c] & 3) << 8,
			    bl = (adlibreg[0xb0 + c] >> 2) & 7;
			q->f0 = fn * pow(2, bl - 20) * INTFREQU;
			vibd[c][nf] = (fn >> 7) * .0014;
		}
		for (; n > 0; n -= b, m++) {
			b = n < 48 ? n : 48;
			adlib_getsample(buf, b);
			if (ref)
				for (i = 0; i < b; i++)
					ref[rl++] = buf[i];
			for (c = 0; c < 9; c++) {
				double lc = op[c + 9].op_state == OF_TYPE_OFF
				                ? 0
				                : op[c + 9].step_amp * op[c + 9].vol * 16384,
				       lm = op[c].op_state == OF_TYPE_OFF
				                ? 0
				                : op[c].step_amp * op[c].vol * 16384;
				double w = lc * lc + 1e-12 + (fr[nf][c].con ? lm * lm : 0);
				e[c] += w;
				em[c] += w * lm;
				ec[c] += lc * lc;
			}
		}
		for (c = 0; c < 9; c++) {
			fr[nf][c].lc = sqrt(ec[c] / m);
			fr[nf][c].lm = em[c] / e[c];
		}
		nf++;
		if (!playing) {
			if (endc < 0)
				endc = nf;
			if (nf > endc + 90) {
				ended = 1;
				break;
			}
		}
	}
	if (reflen)
		*reflen = rl;
}

/* ---- waves ---- */

typedef struct {
	int cfg[6], lv, rl, n, len, cyc; /* what it was made from */
	float lm, rlc, w, fw;
	float mag[NH + 1], band[BANDS], *snip, rms, noise;
	int cl;
} Wv;
static Wv wv[8000];
static int nw;
static short *wtab(int w) { return &wavtable[waveform[w]]; }

static void render(Wv *v)
{
	int wm = v->cfg[0], wc = v->cfg[1], mm = v->cfg[2], mc = v->cfg[3], fb = v->cfg[4], con = v->cfg[5];
	int n = v->n, NC = 16, W = 24, i, c, h, k = 0;
	static double out[1 << 16];
	double inc = 1024.0 / n, pm = wavestart[wm], pc = wavestart[wc];
	long c0 = 0, c1 = 0;
	int mf = fb ? 1 << (fb + 8) : 0;
	if (v->len > 256) {
		NC = v->cyc > 16 ? v->cyc : 16;
	}
	while (n * NC > 65535)
		NC /= 2;
	for (i = 0; i < n * (NC + W); i++) {
		long idx = (long)floor(pm) + (((c0 + c1) * mf / 2) >> 16);
		double o;
		c1 = c0;
		c0 = (long)(v->lm * 4096 * wtab(wm)[idx & wavemask[wm]] / 16384.);
		if (con)
			o = v->rlc * wtab(wc)[(long)pc & wavemask[wc]] / 16384. * 4096 + c0;
		else
			o = 4096 * wtab(wc)[((long)pc + c0) & wavemask[wc]] / 16384.;
		if (i >= n * W)
			out[k++] = o;
		pm += inc * mm;
		pc += inc * mc;
		if (pm >= 1 << 20)
			pm -= 1 << 20;
		if (pc >= 1 << 20)
			pc -= 1 << 20;
	}
	double dc = 0, e = 0, eh = 0;
	static double av[4096];
	for (i = 0; i < k; i++)
		dc += out[i];
	dc /= k;
	for (i = 0; i < k; i++) {
		out[i] -= dc;
		e += out[i] * out[i];
	}
	e /= k;
	for (i = 0; i < n; i++) {
		av[i] = 0;
		for (c = 0; c < NC; c++)
			av[i] += out[c * n + i];
		av[i] /= NC;
		eh += av[i] * av[i];
	}
	eh /= n;
	v->rms = sqrt(e) / 4096;
	v->noise = e > 0 ? 1 - eh / e : 0;
	for (h = 1; h <= NH; h++) {
		double a = 0, b = 0;
		if (h < n / 2)
			for (i = 0; i < n; i++) {
				a += av[i] * cos(2 * M_PI * h * i / n);
				b += av[i] * sin(2 * M_PI * h * i / n);
			}
		v->mag[h] = sqrt(a * a + b * b) * 2 / n / 4096;
	}
	if (v->len > 256) { /* the wave itself, `cyc' cycles in len bytes; its ends are blended */
		v->snip = malloc(v->len * sizeof(float));
		int cy = v->cyc;
		double r = (double)n * cy / v->len;
		for (i = 0; i < v->len; i++) {
			double a = 0;
			int j0 = (int)(i * r), j1 = (int)((i + 1) * r), j;
			if (j1 <= j0)
				j1 = j0 + 1;
			for (j = j0; j < j1; j++)
				a += out[j % k];
			a /= j1 - j0;
			v->snip[i] = a / 4096;
		}
		/* loudness by band, for comparing */
		double t = 0;
		for (h = 0; h < BANDS; h++)
			v->band[h] = 0;
		for (h = 1; h < v->len / 2; h++) {
			double a = 0, b = 0;
			for (i = 0; i < v->len; i++) {
				a += v->snip[i] * cos(2 * M_PI * h * i / v->len);
				b += v->snip[i] * sin(2 * M_PI * h * i / v->len);
			}
			int q = (int)(log2(h) * BANDS / 9.0);
			v->band[q] += a * a + b * b;
		}
		for (h = 0; h < BANDS; h++) {
			v->band[h] = pow(v->band[h], .35);
			t += v->band[h] * v->band[h];
		}
		for (h = 0; h < BANDS; h++)
			v->band[h] /= sqrt(t) + 1e-9;
	}
}

static int find(const int *cfg, double lm, double lc, double f, int len)
{
	int c[6], lv = lm < .003 ? 99 : (int)floor(-20 * log10(lm) + .5), rl = 0, n = 1024, cyc = 1, i;
	memcpy(c, cfg, sizeof c);
	if (lv >= 40)
		c[4] = 0;
	if (c[4]) {
		double fb = 30 * pow(2, floor(log2(f / 30) * 2 + .5) / 2);
		n = (int)(OPLHZ / fb + .5);
		if (n < 16)
			n = 16;
		if (n > 2048)
			n = 2048;
	}
	if (len > 256) {
		cyc = 1;
		while (cyc < 32 && len * f / cyc > 30000)
			cyc *= 2;
		if (!c[4])
			n = 512;
	}
	if (c[5]) {
		rl = (int)floor(20 * log10((lc + 1e-5) / (lm + 1e-5)) / 2 + .5);
		if (rl > 20)
			rl = 20;
		if (rl < -20)
			rl = -20;
		if (!c[4])
			lv = 0;
	}
	for (i = 0; i < nw; i++)
		if (wv[i].lv == lv && wv[i].rl == rl && wv[i].n == n && wv[i].len == len &&
		    wv[i].cyc == cyc && !memcmp(wv[i].cfg, c, sizeof c))
			return i;
	Wv *v = &wv[nw];
	if (v->snip)
		free(v->snip);
	memset(v, 0, sizeof *v);
	memcpy(v->cfg, c, sizeof c);
	v->lv = lv;
	v->rl = rl;
	v->n = n;
	v->len = len;
	v->cyc = cyc;
	v->lm = lv == 99 ? (c[5] ? .001 : 0) : pow(10, -lv / 20.);
	v->rlc = c[5] ? v->lm * pow(10, rl / 10.) : 1;
	render(v);
	return nw++;
}

/* ---- one song ---- */

typedef struct {
	short wv;
	unsigned char kon, vol, page;
	unsigned short freq;
	float amp, f;
} Fr;
static Fr ff[MAXF][9];
#define POW .7
static unsigned char doc[65536];
static struct {
	int len, page;
	float mag[NH + 1], *snip, rms, w, band[BANDS];
} cl[256];
static int ncl, nlong, npages; /* npages: with page 0 */
static double phase_of(int h) { return M_PI * h * (h - 1) / 32.; }

static void table(int k)
{
	static double t[LONG];
	int i, h, L = cl[k].len;
	double m = 0, dc = 0, e = 0;
	unsigned char *d = doc + cl[k].page * 256;
	if (L == 256) {
		for (i = 0; i < L; i++) {
			t[i] = 0;
			for (h = 1; h <= NH; h++)
				if (cl[k].mag[h] > 1e-5)
					t[i] += cl[k].mag[h] * sin(2 * M_PI * h * i / L + phase_of(h));
		}
	} else {
		int x = 48;
		for (i = 0; i < L; i++)
			t[i] = cl[k].snip[i];
		for (i = 0; i < x; i++) {
			double a = (i + .5) / x;
			t[i] = t[i] * a + cl[k].snip[(L - 1 - i)] * (1 - a);
		}
	}
	for (i = 0; i < L; i++)
		dc += t[i];
	dc /= L;
	for (i = 0; i < L; i++)
		if (fabs(t[i] - dc) > m)
			m = fabs(t[i] - dc);
	for (i = 0; i < L; i++) {
		int v = (int)floor(128 + (t[i] - dc) / m * 126 + .5);
		d[i] = v;
		e += (v - 128.) * (v - 128.);
	}
	cl[k].rms = sqrt(e / L) / 127;
}

static double cluster(int pages, int npl)
{
	memset(doc, 0, sizeof doc);
	/* features */
	static float ft[8000][NH + 1];
	int i, h, k, it;
	double tw = 0, err = 0;
	int S0 = 0;
	for (i = 0; i < nw; i++) {
		double t = 0;
		if (wv[i].len > 256)
			continue;
		for (h = 1; h <= NH; h++) {
			ft[i][h] = pow(wv[i].mag[h], POW);
			t += ft[i][h] * ft[i][h];
		}
		t = sqrt(t) + 1e-9;
		for (h = 1; h <= NH; h++)
			ft[i][h] /= t;
	}
	static float ce[256][NH + 1];
	ncl = 0;
	static double d[8000];
	for (i = 0; i < nw; i++)
		d[i] = 1;
	for (int pass = 0; pass < 2; pass++) {
		int len = pass ? 256 : LONG, room = pass ? pages : npl, base = ncl, D = pass ? NH + 1 : BANDS;
#define F(i) (pass ? ft[i] : wv[i].band)
		for (k = 0; k < room; k++) { /* the one worst served next */
			int b = -1;
			double bd = 1e-7;
			for (i = 0; i < nw; i++)
				if (wv[i].len == len && wv[i].w * d[i] > bd)
					bd = wv[i].w * d[i], b = i;
			if (b < 0)
				break;
			memcpy(ce[ncl], F(b), D * sizeof(float));
			ncl++;
			for (i = 0; i < nw; i++)
				if (wv[i].len == len) {
					double c = 0;
					for (h = 0; h < D; h++)
						c += F(i)[h] * ce[ncl - 1][h];
					if (1 - c < d[i])
						d[i] = 1 - c < 0 ? 0 : 1 - c;
				}
		}
		for (it = 0; it < 30; it++) {
			for (i = 0; i < nw; i++)
				if (wv[i].len == len) {
					double bc = -2;
					for (k = base; k < ncl; k++) {
						double c = 0;
						for (h = 0; h < D; h++)
							c += F(i)[h] * ce[k][h];
						if (c > bc)
							bc = c, wv[i].cl = k;
					}
					d[i] = 1 - bc;
				}
			if (it == 29)
				break;
			for (k = base; k < ncl; k++) {
				static double m[NH + 1];
				double t = 0;
				memset(m, 0, sizeof m);
				for (i = 0; i < nw; i++)
					if (wv[i].len == len && wv[i].cl == k)
						for (h = 0; h < D; h++)
							m[h] += wv[i].w * F(i)[h];
				for (h = 0; h < D; h++)
					t += m[h] * m[h];
				if (t > 0)
					for (h = 0; h < D; h++)
						ce[k][h] = m[h] / sqrt(t);
			}
		}
		for (i = 0; i < nw; i++)
			if (wv[i].len == len)
				tw += wv[i].w, err += wv[i].w * d[i];
		for (k = base; k < ncl; k++) {
			cl[k].len = len;
			cl[k].w = 0;
			int b = -1;
			double bd = 9;
			for (i = 0; i < nw; i++)
				if (wv[i].len == len && wv[i].cl == k) {
					cl[k].w += wv[i].w;
					if (d[i] - wv[i].w * 1e-6 < bd)
						bd = d[i] - wv[i].w * 1e-6, b = i;
				}
			if (pass)
				for (h = 1; h <= NH; h++)
					cl[k].mag[h] = pow(ce[k][h], 1 / POW);
			else
				cl[k].snip = b >= 0 ? wv[b].snip : NULL;
		}
	}
	/* page 0 is FGX's bell; long ones start at multiples of 4 */
	nlong = 0;
	for (i = 0; i < ncl; i++)
		if (cl[i].len > 256)
			cl[i].page = 4 + 4 * nlong++;
	for (i = 0, S0 = 1; i < ncl; i++)
		if (cl[i].len == 256) {
			if (nlong && S0 == 4)
				S0 = 4 + 4 * nlong;
			cl[i].page = S0++;
		}
	if (nlong && S0 <= 4)
		S0 = 4 + 4 * nlong;
	npages = S0;
	for (k = 0; k < ncl; k++)
		if (cl[k].len == 256 || cl[k].snip)
			table(k);
	return err / tw;
}

static double gain = 100; /* the volume of one operator at full level */

static void wavput(const char *name, const float *x, long n, int hz, double g)
{
	FILE *f = fopen(name, "wb");
	int h[11] = {0x46464952, 36 + n * 2, 0x45564157, 0x20746d66, 16,   0x10001,
	             hz,         hz * 2,     0x100002,   0x61746164, n * 2};
	long i;
	fwrite(h, 4, 11, f);
	for (i = 0; i < n; i++) {
		double v = x[i] * g;
		short s = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
		fwrite(&s, 2, 1, f);
	}
	fclose(f);
}

/* ---- the player's data ----
 *
 * An envelope: steps of { volume, frames until the next (0: stays) | $80 if a
 * wave's page follows }.  A track: records of { frames until the next, flags }
 * and what the flags say: 1, a pitch (word); 2, an envelope to start (word).
 */
typedef struct {
	unsigned short d;
	unsigned char v, w;
} Step;
typedef struct {
	Step *s;
	int n;
	int uses, at, host;
} Env;
static Env *envs;
static int nenv;
static int LL, PP, NN; /* repeats from LL, PP long, NN = LL + PP */
static Fr *FT(int t, int c) { return &ff[t < NN || !PP ? t : LL + (t - NN) % PP][c]; }

static int prefix(const Env *a, const Env *b) /* a's steps begin b? */
{
	int i;
	if (a->n > b->n)
		return 0;
	for (i = 0; i < a->n; i++) {
		if (a->s[i].v != b->s[i].v || a->s[i].w != b->s[i].w)
			return 0;
		if (i < a->n - 1 ? a->s[i].d != b->s[i].d || i == b->n - 1
		                 : i < b->n - 1 && a->s[i].d > b->s[i].d)
			return 0;
	}
	return 1;
}
static int ecmp(const void *x, const void *y)
{
	const Env *a = &envs[*(int *)x], *b = &envs[*(int *)y];
	return b->n - a->n;
}

static int vq(double v) /* a volume, to about a third of a dB */
{
	static int tab[256], n;
	int i;
	if (!n)
		for (i = 1; i <= 255;) {
			tab[n++] = i;
			int j = (int)(i * 1.045 + .5);
			i = j > i ? j : i + 1;
		}
	if (v < .7)
		return 0;
	for (i = 0; i < n - 1 && fabs(tab[i + 1] - v) < fabs(tab[i] - v); i++)
		;
	return tab[i];
}

static int same(Fr *a, Fr *b)
{
	if (a->kon != b->kon)
		return 0;
	if (a->vol < 3 && b->vol < 3)
		return 1;
	if (abs(a->vol - b->vol) > 2 + a->vol / 12)
		return 0;
	return fabs(a->freq - (double)b->freq) <= 1 + a->freq * .002;
}

#define BASE 0x700 /* where in its bank the player has it */
static unsigned char dat0[1 << 20], *dat = dat0 - BASE;
static int ndat;
static void b1(int v) { dat[ndat++] = v; }
static void b2(int v)
{
	b1(v & 255);
	b1(v >> 8 & 255);
}

static int tsize[9], nnotes, nev, maxw;
static int encode(int N, int T1)
{
	int c, t, i, j, tot = 0;
	nenv = 0;
	nnotes = 0;
	nev = 0;
	if (!envs)
		envs = calloc(60000, sizeof *envs);
	if (npass >= 2) {
		PP = passat[1] - passat[0];
		T1 = passat[0];
		for (t = T1 - 1; t >= 0; t--) {
			for (c = 0; c < 9; c++)
				if (!same(&ff[t][c], &ff[t + PP][c]))
					break;
			if (c < 9) {
				Fr *a = &ff[t][c], *b = &ff[t + PP][c];
				printf(
				    "   differs at %d voice %d: kon %d %d vol %d %d freq %d %d page %d %d\n",
				    t, c, a->kon, b->kon, a->vol, b->vol, a->freq, b->freq, a->page, b->page);
				break;
			}
		}
		LL = t + 1;
		NN = LL + PP;
	} else {
		PP = 0;
		LL = NN = N;
	}
	static int nstart[9][20000], nenvi[9][20000], nn[9];
	for (c = 0; c < 9; c++) {
		nn[c] = 0;
		static Step st[MAXF];
		for (t = 0; t < NN; t = j) {
			int n = 0;
			for (j = t + 1; j < NN && !ff[j][c].kon; j++)
				;
			int e = j;
			if (PP && j == NN)
				while (!FT(e, c)->kon && e < NN + PP)
					e++;
			int lw = 0, lv = -1, tl = t;
			for (i = t; i < e; i++) {
				Fr *q = FT(i, c);
				int v = q->vol, w = v ? q->page : lw;
				if (!v)
					w = lw;
				if (v != lv || w != lw) {
					if (n)
						st[n - 1].d = i - tl;
					st[n].v = v;
					st[n].w = w;
					n++;
					tl = i;
					lv = v;
					lw = w;
				}
			}

			i = n;
			Env *E = &envs[nenv];
			free(E->s);
			E->n = n;
			E->s = malloc(n * sizeof *st);
			st[n - 1].d = e - tl;
			memcpy(E->s, st, n * sizeof *st);
			E->host = -1;
			E->uses = 1;
			nstart[c][nn[c]] = t;
			nenvi[c][nn[c]++] = nenv++;
			nnotes++;
		}
	}
	/* envelopes that begin like a longer one are that one */
	int *o = malloc(nenv * sizeof *o);
	for (i = 0; i < nenv; i++)
		o[i] = i;
	qsort(o, nenv, sizeof *o, ecmp);
	int kept = 0, *kp = malloc(nenv * sizeof *kp);
	ndat = BASE;
	/* the tracks, then an envelope and a pitch that do nothing, and two ends */
	for (i = 0; i < 9; i++)
		b2(0);
	int e0 = ndat + 4;
	b2(e0);
	b2(e0 + 2);
	b1(0);
	b1(0);
	b1(0);
	b2(1000);
	int tend = ndat;
	b1(0);
	b1(1);
	b2(0xffff);
	int tnone = ndat;
	b1(0);
	b1(3);
	for (i = 0; i < nenv; i++) {
		Env *a = &envs[o[i]];
		for (j = 0; j < kept; j++)
			if (prefix(a, &envs[kp[j]])) {
				a->host = kp[j];
				envs[kp[j]].uses++;
				break;
			}
		if (a->host < 0)
			kp[kept++] = o[i];
	}
	for (i = 0; i < kept; i++) {
		Env *a = &envs[kp[i]];
		a->at = ndat;
		int lw = 0;
		for (j = 0; j < a->n; j++) {
			int d = j < a->n - 1 ? a->s[j].d : 0, w = a->s[j].w != lw;
			lw = a->s[j].w;
			do {
				int x = d > 127 ? 127 : d;
				b1(a->s[j].v);
				b1(x | (w ? 0x80 : 0));
				if (w)
					b1(lw);
				w = 0;
				d -= x;
				nev++;
			} while (d);
		}
	}
	int es = ndat - BASE;
	/* pitches: what a note's is, frame by frame; the longest first, and a
	 * shorter one that goes the same way is the same */
	typedef struct {
		unsigned short *v;
		int n, at, i0, q;
	} Pi;
	static Pi *pk;
	if (!pk)
		pk = calloc(60000, sizeof *pk);
	int npk = 0, np = 0;
	static struct {
		int c, k, n;
	} nt[60000];
	static int npit[9][20000];
	for (c = 0; c < 9; c++)
		for (i = 0; i < nn[c]; i++) {
			int e = i + 1 < nn[c] ? nstart[c][i + 1] : NN;
			if (PP && e == NN)
				while (e < NN + PP && !FT(e, c)->kon)
					e++;
			nt[np].c = c;
			nt[np].k = i;
			nt[np++].n = e - nstart[c][i];
		}
	for (i = 1; i < np; i++) {
		__typeof__(nt[0]) x = nt[i];
		for (j = i; j > 0 && nt[j - 1].n < x.n; j--)
			nt[j] = nt[j - 1];
		nt[j] = x;
	}
	int ps0 = ndat;
	for (i = 0; i < np; i++) {
		static unsigned short v[MAXF * 2];
		int n = nt[i].n, x, q, i0;
		c = nt[i].c;
		for (t = 0; t < n; t++) {
			Fr *z = FT(nstart[c][nt[i].k] + t, c);
			v[t] = z->vol ? z->freq : 0;
		}
		for (t = 0; t < n && !v[t]; t++)
			;
		x = t < n ? v[t] : 0;
		if (!x) {
			npit[c][nt[i].k] = -1;
			continue;
		}
		while (n > 1 && !v[n - 1])
			n--;
		/* the AdLib's own vibrato, a cycle of 9.9 frames: where the note is
		 * long enough to hear it, and from its start, so that notes agree */
		{
			St *q0 = &fr[nstart[c][nt[i].k]][c];
			double dep = vibd[c][nstart[c][nt[i].k]];
			int cst = q0->vib && n >= 24;
			for (t = 0; t < n && cst; t++)
				if (v[t] && v[t] != x)
					cst = 0;
			if (cst && dep > .003) {
				static const double w[10] = {0, .4, .8, .8, .4, 0, -.4, -.8, -.8, -.4};
				for (t = 0; t < n; t++)
					if (v[t])
						v[t] = (int)(x * (1 + dep * 1.2 * w[t % 10]) + .5);
			}
		}
		for (j = 0; j < npk; j++) {
			Pi *p = &pk[j];
			for (t = 0; t < n; t++) {
				int w = t < p->n ? p->v[t]
				        : p->q   ? p->v[p->i0 + (t - p->i0) % p->q]
				                 : p->v[p->n - 1];
				if (v[t] && abs(v[t] - w) > v[t] / 1500)
					break;
			}
			if (t == n)
				break;
		}
		if (j == npk) {
			Pi *p = &pk[npk++];
			for (t = 0; t < n; t++) {
				if (v[t])
					x = v[t];
				else
					v[t] = x;
			}
			free(p->v);
			p->v = malloc(n * 2);
			memcpy(p->v, v, n * 2);
			p->n = n;
			p->at = ndat;
			p->q = p->i0 = 0;
			/* does it come round? */
			int best = 0;
			for (q = 2; q <= 200 && q < n * 2 / 3; q++) {
				for (i0 = n - 1; i0 >= q && v[i0] == v[i0 - q]; i0--)
					;
				i0 = i0 + 1 - q;
				if (i0 + q * 3 / 2 < n && n - i0 - q > best) {
					int cst = 1;
					for (t = i0; t < n; t++)
						if (v[t] != v[i0])
							cst = 0;
					if (cst)
						continue;
					best = n - i0 - q;
					p->i0 = i0;
					p->q = q;
				}
			}
			int end = p->q ? p->i0 + p->q : n, lat = 0;
			for (t = 0; t < end; t = x) {
				for (x = t + 1;
				     x < end && v[x] == v[t] && x - t < 255 && !(p->q && x == p->i0); x++)
					;
				if (p->q && t == p->i0)
					lat = ndat;
				int hold = !p->q;
				if (hold) {
					int z;
					for (z = t; z < n && v[z] == v[t]; z++)
						;
					hold = z == n;
				}
				if (hold) {
					b1(0);
					b2(v[t]);
					break;
				}
				b1(x - t);
				b2(v[t]);
			}
			if (p->q) {
				b1(0);
				b2(0);
				b2(lat);
			}
		}
		npit[c][nt[i].k] = j;
	}
	int ps = ndat - ps0, ncall = 0;
	/* tracks: notes of { frames, envelope, pitch }, and
	 * { 0, 1, where to go on } or { 0, 2, how many notes, where they are } */
	int trk[9], lp[9];
	for (c = 0; c < 9; c++) {
		static struct {
			unsigned char d;
			unsigned short e, p;
			int at, lit;
		} tk[60000];
		int n = 0, k, lk = -1;
		trk[c] = ndat;
		lp[c] = -1;
		if (nn[c] == 1 && envs[nenvi[c][0]].n == 1 && envs[nenvi[c][0]].s[0].v == 0) {
			tsize[c] = 0;
			trk[c] = tnone;
			continue;
		}
		for (k = 0; k < nn[c]; k++) {
			int e = k + 1 < nn[c] ? nstart[c][k + 1] : NN, fresh = 1, d;
			i = nenvi[c][k];
			for (t = nstart[c][k]; t < e; t += d) {
				d = e - t > 127 ? 127 : e - t;
				if (t < LL && t + d > LL)
					d = LL - t;
				if (t == LL)
					lk = n;
				tk[n].d = d;
				tk[n].e =
				    fresh ? envs[i].host >= 0 ? envs[envs[i].host].at : envs[i].at : 0xffff;
				tk[n].p = fresh ? npit[c][k] >= 0 ? pk[npit[c][k]].at : 0xfffe : 0xffff;
				tk[n].lit = 0;
				fresh = 0;
				n++;
			}
		}
#define TEQ(a, b) (tk[a].d == tk[b].d && tk[a].e == tk[b].e && tk[a].p == tk[b].p)
		for (i = 0; i < n;) {
			int bl = 0, bj = 0;
			if (i == lk)
				lp[c] = ndat;
			for (j = 0; j < i; j++) {
				if (!tk[j].lit)
					continue;
				int l = 0;
				while (i + l < n && j + l < i && l < 255 && tk[j + l].lit &&
				       (!l || i + l != lk) && (!l || tk[j + l].at == tk[j + l - 1].at + 5) &&
				       TEQ(i + l, j + l))
					l++;
				if (l > bl)
					bl = l, bj = j;
			}
			if (bl >= 2) {
				b1(0);
				b1(2);
				b1(bl);
				b2(tk[bj].at);
				i += bl;
				ncall++;
			} else {
				tk[i].lit = 1;
				tk[i].at = ndat;
				b1(tk[i].d);
				b2(tk[i].e);
				b2(tk[i].p);
				i++;
			}
		}
		b1(0);
		b1(1);
		b2(lp[c]);
		tsize[c] = ndat - trk[c];
	}
	free(o);
	free(kp);
	printf("   L %d P %d stored %d  notes %d envelopes %d of %d bytes (%d steps) pitches %d of %d bytes, "
	       "tracks",
	       LL, PP, NN, nnotes, kept, es, nev, npk, ps);
	for (c = 0; c < 9; c++)
		printf(" %d", tsize[c]);
	for (c = 0; c < 9; c++)
		dat[BASE + 2 * c] = trk[c] & 255, dat[BASE + 2 * c + 1] = trk[c] >> 8;
	printf("  = %d (%d calls)\n", ndat - BASE, ncall);
	if (ndat > 0xfff0) {
		fprintf(stderr, "too long\n");
		exit(1);
	}
	return ndat - BASE;
}

typedef struct {
	unsigned char kon, vol, page;
	unsigned short freq, len;
} Pl;
static Pl pl[MAXF][9];

/* the player, as fgx_loudness.c's assembly does it: does what it plays agree
 * with what was meant?  Twice round, for a song that repeats. */
static void check(int s)
{
	double ne = 0, np = 0, nn = 0, nw = 0;
	const unsigned char *m = dat;
	int c, f, bad = 0, end = PP ? NN + PP : NN;
	struct {
		int tw, tp, cn, rp, ew, ep, pw, pp, vol, page, fr;
	} v[9];
#define W(a) (m[a] | m[(a) + 1] << 8)
	for (c = 0; c < 9; c++) {
		memset(&v[c], 0, sizeof v[c]);
		v[c].tw = v[c].ew = v[c].pw = 1;
		v[c].tp = W(BASE + 2 * c);
		v[c].ep = W(BASE + 18);
		v[c].pp = W(BASE + 20);
	}
	for (f = 0; f < end; f++)
		for (c = 0; c < 9; c++) {
			int started = 0;
			v[c].tw = (v[c].tw - 1) & 255;
			while (!v[c].tw) {
				int y = v[c].tp, d = m[y];
				if (!d) {
					if (m[y + 1] == 1 && W(y + 2) != 0xffff) {
						v[c].tp = W(y + 2);
						continue;
					}
					if (m[y + 1] == 2) {
						v[c].cn = m[y + 2];
						v[c].rp = y + 5;
						v[c].tp = W(y + 3);
						continue;
					}
					break;
				}
				v[c].tw = d & 127;
				nn++;
				if (W(y + 1) != 0xffff) {
					nw += 6;
					started = 1;
					v[c].ep = W(y + 1);
					v[c].ew = 1;
					if (W(y + 3) != 0xfffe)
						v[c].pp = W(y + 3), v[c].pw = 1;
				}
				v[c].tp += 5;
				if (v[c].cn && !--v[c].cn)
					v[c].tp = v[c].rp;
			}
			v[c].ew = (v[c].ew - 1) & 255;
			if (!v[c].ew)
				ne++, nw += m[v[c].ep + 1] & 128 ? 6 : 3;
			if (!v[c].ew) {
				int y = v[c].ep;
				v[c].vol = m[y];
				if (m[y + 1] & 128)
					v[c].page = m[y + 2];
				v[c].ew = m[y + 1] & 127;
				if (v[c].ew)
					v[c].ep += m[y + 1] & 128 ? 3 : 2;
			}
			v[c].pw = (v[c].pw - 1) & 255;
			if (!v[c].pw)
				np++, nw += 6;
			if (!v[c].pw) {
				while (!m[v[c].pp] && !W(v[c].pp + 1))
					v[c].pp = W(v[c].pp + 3);
				v[c].fr = W(v[c].pp + 1);
				v[c].pw = m[v[c].pp];
				if (v[c].pw)
					v[c].pp += 3;
			}
			if (f < MAXF) {
				Pl *z = &pl[f][c];
				z->kon = started;
				z->vol = v[c].vol;
				z->page = v[c].page;
				z->freq = v[c].fr;
				z->len = v[c].page >= 4 && v[c].page < 4 + 4 * nlong ? LONG : 256;
			}
			Fr *q = FT(f, c);
			if (v[c].vol != q->vol ||
			    q->vol && (v[c].page != q->page || abs(v[c].fr - q->freq) > 1 + q->freq / 80)) {
				if (!bad++)
					printf("   WRONG at %d voice %d: vol %d %d page %d %d freq %d %d\n",
					       f, c, v[c].vol, q->vol, v[c].page, q->page, v[c].fr, q->freq);
			}
		}
	if (bad)
		printf("   %d wrong\n", bad);
	printf("   a frame: %.2f notes, %.2f envelope steps, %.2f pitch steps, %.0f accesses\n", nn / end,
	       ne / end, np / end, nw / end);
}

/* what the DOC makes of that */
static long docplay(float *out, int frames)
{
	double acc = 0;
	long n = 0;
	unsigned a[9] = {0};
	int c, f, i;
	for (f = 0; f < frames; f++) {
		int m;
		acc += SCAN / FPS;
		m = (int)acc;
		acc -= m;
		for (i = 0; i < m; i++) {
			int s = 0;
			for (c = 0; c < 9; c++) {
				Pl *q = &pl[f][c];
				if (q->kon && !i)
					a[c] = 0;
				s += (doc[(q->page & (q->len == LONG ? ~3 : ~0)) * 256 +
				          (a[c] >> (q->len == LONG ? 8 : 10) & (q->len - 1))] -
				      128) *
				     q->vol;
				a[c] += q->freq;
			}
			out[n++] = s;
		}
	}
	return n;
}

int main(int ac, char **av)
{
	FILE *f = fopen(av[1], "rb");
	long L;
	int s, only = -1, pages = 39, secs = 60, i, c;
	const char *wd = NULL;
	for (i = 3; i < ac; i++) {
		if (!strcmp(av[i], "-w"))
			wd = av[++i];
		else if (!strcmp(av[i], "-s"))
			only = atoi(av[++i]);
		else if (!strcmp(av[i], "-k"))
			pages = atoi(av[++i]);
		else if (!strcmp(av[i], "-t"))
			secs = atoi(av[++i]);
	}
	fseek(f, 0, SEEK_END);
	L = ftell(f);
	rewind(f);
	mus = malloc(L);
	fread(mus, 1, L, f);
	fclose(f);
	songs = mus[0] | mus[1] << 8;
	for (i = 0; i < songs; i++)
		pos[i] = *(int *)(mus + 2 + 4 * i);
	pos[songs] = L;
	static float ref[16 << 20], out[16 << 20];
	FILE *of = fopen(av[2], "wb");
	static struct {
		unsigned at;
		unsigned short pages, len, longs, ends;
	} dir[64];
	long wat = 8 + 512 + 12 * songs;
	fseek(of, wat, SEEK_SET);
	for (s = 0; s < songs; s++) {
		if (only >= 0 && s != only)
			continue;
		double jit = 0, pace = 1, k = choose_pace(s, &jit, &pace);
		long rl = 0;
		sim(s, k, wd ? ref : NULL, &rl);
		nw = 0;
		int N = npass >= 2 ? passat[1] : nf;
		double tw = 0, lw = 0;
		for (c = 0; c < 9; c++)
			for (i = 0; i < N;) {
				int j = i + 1, t, m = 0, len = 256;
				while (j < N && !fr[j][c].kon)
					j++;
				/* a note: is there any modulation, is it a noise */
				for (t = i; t < j; t++) {
					St *q = &fr[t][c];
					if ((q->con ? q->lm + q->lc : q->lc) > 1 / 300. &&
					    (q->lm > .003 || q->con))
						m = 1;
				}
				for (int tryl = 0; tryl < 2; tryl++) {
					double nn = 0, nt = 1e-9;
					for (t = i; t < j; t++) {
						St *q = &fr[t][c];
						Fr *z = &ff[t][c];
						memset(z, 0, sizeof *z);
						z->kon = q->kon;
						z->wv = -1;
						double a = q->con ? q->lc + q->lm : q->lc;
						if (a < 1 / 300.)
							continue;
						int mm = mult2[q->mm], mc = mult2[q->mc],
						    g = m ? gcd(mm, mc) : mc,
						    cfg[6] = {m ? q->wm : 0, q->wc,         m ? mm / g : 1,
						              mc / g,        m ? q->fb : 0, q->con};
						double fu = q->f0 * g / 2;
						int w = find(cfg, m ? q->lm : 0, q->lc, fu, len);
						Wv *v = &wv[w];
						z->wv = w;
						z->f = fu / v->cyc;
						z->amp = (q->con ? (q->lc / v->rlc) : q->lc) * v->rms;
						if (q->con && v->rlc < v->lm)
							z->amp = q->lm / v->lm * v->rms;
						nn += z->amp * v->noise;
						nt += z->amp;
					}
					if (nn / nt < .12 || len > 256)
						break;
					len = LONG;
				}
				for (t = i; t < j; t++)
					if (ff[t][c].wv >= 0) {
						wv[ff[t][c].wv].w += ff[t][c].amp;
						tw += ff[t][c].amp;
						if (len > 256)
							lw += ff[t][c].amp;
					}
				i = j;
			}
		int ns = 0, nl = 0;
		for (i = 0; i < nw; i++)
			if (wv[i].w > 0) {
				if (wv[i].len > 256)
					nl++;
				else
					ns++;
			}
		int npl = !nl ? 0 : lw / tw > .1 ? 4 : lw / tw > .03 ? 3 : 2;
		double e = 1;
		int kk;
		for (kk = 12; kk <= pages - 4 * npl; kk += 3)
			if ((e = cluster(kk, npl)) < .0015)
				break;
		if (kk > pages - 4 * npl)
			e = cluster(pages - 4 * npl, npl);
		int mv = 0;
		double mf = 0;
		for (i = 0; i < N; i++)
			for (c = 0; c < 9; c++) {
				Fr *z = &ff[i][c];
				if (z->wv < 0)
					continue;
				int kk = wv[z->wv].cl;
				double v = z->amp / cl[kk].rms * gain;
				int vi = (int)(v + .5);
				if (vi > mv)
					mv = vi;
				if (vi > 255)
					vi = 255;
				z->vol = vq(vi > 254 ? 255 : v);
				z->page = cl[kk].page;
				double fd = z->f * 256 * 1024 / SCAN;
				if (fd > mf)
					mf = fd;
				z->freq = fd > 65535 ? 65535 : fd + .5;
			}
		printf("%2d %-6s frames %5d tempo %.4f jitter %.1f ms  waves %3d+%-2d long share %.3f -> %3d "
		       "pages, err %.4f  top vol %3d freq %5.0f\n",
		       s, ended ? "ends" : "loops", N, pace, jit, ns, nl, lw / tw, npages, e, mv, mf);
		dir[s].len = encode(N, 0);
		check(s);
		dir[s].pages = npages;
		dir[s].longs = nlong;
		dir[s].ends = ended;
		dir[s].at = wat;
		fwrite(doc + 256, 256, npages - 1, of);
		fwrite(dat0, 1, dir[s].len, of);
		wat += 256 * (npages - 1) + dir[s].len;
		fflush(stdout);
		if (wd) {
			char nm[300];
			long n = docplay(out, N < secs * 60 ? N : secs * 60);
			long rn = (long)(n / SCAN * OPLHZ);
			sprintf(nm, "%s/s%02d_opl.wav", wd, s);
			wavput(nm, ref, rn < rl ? rn : rl, 49716, 2);
			sprintf(nm, "%s/s%02d_doc.wav", wd, s);
			wavput(nm, out, n, (int)(SCAN + .5), 2 * 4096 / (127 * gain));
		}
	}
	rewind(of);
	fwrite("TyM1", 1, 4, of);
	fputc(songs, of);
	fputc(0, of);
	fputc(0, of);
	fputc(0, of);
	/* the game's volumes, 0 to 255 over 30 dB (loudness.c), in 256ths of the usual one's */
	for (i = 0; i < 256; i++) {
		int v = i ? (int)(256 * pow(10, (i - 223) * 30 / (20. * 255)) + .5) : 0;
		fputc(v & 255, of);
		fputc(v >> 8, of);
	}
	fwrite(dir, 12, songs, of);
	fclose(of);
	printf("%ld bytes\n", wat);
	return 0;
}
