/* mksnd: Tyrian's sound effects and voices for the Ensoniq.
 *
 * A sound is played from the DOC's memory, where it must start at a multiple of
 * a power of two no shorter than it is: so it is resampled to fit one, if that
 * is not too low a rate for it.  A longer one is sent while it plays, and pays
 * for its rate in the 65816's time.  Samples become unsigned; 0 is the end.
 *
 *	mksnd tyrian.snd voices.snd voicesc.snd out.dat
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define SCAN (7159090.0 / 8 / 33) /* the DOC with 31 oscillators on */
#define RATE 11025.0
#define STREAM 8300.0

static double lost(const signed char *x, int n, double r) /* how much of it is above r of its band */
{
	double t = 0, h = 0;
	int k, i, N = 512, a;
	for (a = 0; a + N <= n; a += N)
		for (k = 1; k < N / 2; k++) {
			double c = 0, s = 0;
			for (i = 0; i < N; i++) {
				double w = x[a + i] * (.5 - .5 * cos(2 * M_PI * i / N));
				c += w * cos(2 * M_PI * k * i / N);
				s += w * sin(2 * M_PI * k * i / N);
			}
			c = c * c + s * s;
			t += c;
			if (k > N / 2 * r)
				h += c;
		}
	return t > 0 ? h / t : 0;
}

int main(int ac, char **av)
{
	static struct {
		unsigned at;
		unsigned short pages, freq, size, frames, rate, no;
	} dir[64];
	static unsigned char out[1 << 20];
	int no = 0, nd = 0, f, i, j;
	int base = 8 + 64 * 16;
	for (f = 1; f <= 3; f++) {
		FILE *g = fopen(av[f], "rb");
		static unsigned char d[1 << 20];
		int L = fread(d, 1, sizeof d, g), n = d[0] | d[1] << 8;
		fclose(g);
		for (i = 0; i < n; i++) {
			int a = *(int *)(d + 2 + 4 * i), b = i + 1 < n ? *(int *)(d + 6 + 4 * i) : L,
			    len = b - a - (f > 1 ? 100 : 0), sz = 3;
			const signed char *x = (signed char *)d + a;
			double r = 1, e = 0;
			while (len > 1 && abs(x[len - 1]) < 2)
				len--; /* silence at the end */
			/* at the best rate that fits 8, 16 or 32 pages, if that is not
			 * too low; or else at STREAM */
			static const struct {
				int pages;
				double floor;
			} fit[] = {{8, 6300}, {16, 6300}, {32, 7300}};
			for (j = 0; j < 3; j++) {
				r = (fit[j].pages * 256 - 12.) / len;
				if (r > 1)
					r = 1;
				if (r * RATE >= fit[j].floor && (r == 1 || j == 2 || lost(x, len, r) < .025))
					break;
			}
			if (j == 3)
				r = STREAM / RATE;
			if (r < 1)
				e = lost(x, len, r);
			int m = (int)(len * r), pg = (m + 8 + 255) / 256;
			double S = 1 / r;
			for (j = 0; j < pg * 256; j++) {
				double v = 0;
				if (j >= m) {
					out[no + j] = 0;
					continue;
				}
				if (r == 1)
					v = x[j];
				else {
					double c = (j + .5) * S - .5, wt = 0;
					int k;
					for (k = (int)(c - 8 * S); k <= c + 8 * S; k++) {
						double z = (k - c) / S,
						       w = fabs(z) < 1e-6 ? 1 : sin(M_PI * z) / (M_PI * z);
						w *= .5 + .5 * cos(M_PI * (k - c) / (8 * S));
						if (k >= 0 && k < len)
							v += w * x[k];
						wt += w;
					}
					v /= wt;
				}
				int s = (int)floor(v + 128.5);
				out[no + j] = s < 1 ? 1 : s > 255 ? 255 : s;
			}
			if (pg > 32)
				sz = 0;
			else
				while (256 << sz < pg * 256)
					sz++; /* a slot of 8, 16 or 32 */
			double rate = RATE * r;
			dir[nd].at = base + no;
			dir[nd].pages = pg;
			dir[nd].size = sz * 9;
			dir[nd].freq = (int)(rate / SCAN * 512 + .5);
			dir[nd].frames = (int)(m / rate * 60 + 2);
			dir[nd].rate = (int)ceil(dir[nd].freq / 512. * SCAN / 59.92);
			printf("%2d len %5d rate %5.0f (%.1f%% lost) pages %3d of %3d freq %d\n", nd + 1, len,
			       rate, r < 1 ? 100 * e : 0., pg, 1 << sz, dir[nd].freq);
			no += pg * 256;
			nd++;
		}
	}
	FILE *o = fopen(av[4], "wb");
	fwrite("TyS1", 1, 4, o);
	fputc(nd, o);
	fputc(0, o);
	fputc(0, o);
	fputc(0, o);
	fwrite(dir, 16, 64, o);
	fwrite(out, 1, no, o);
	fclose(o);
	printf("%d bytes\n", base + no);
	return 0;
}
