/* place MODEL SECONDS SEED OUT [ORDER]: anneal where each unit goes, by the
   misses of a 32 KB direct-mapped cache over the recorded ticks. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <time.h>
#define NS 7
typedef struct { int32_t b; uint32_t off; uint16_t ln, k; } run;
typedef struct { uint32_t seg, addr, size; char name[52]; } unit;
static uint32_t nu, ns, nr, start[NS], rt[NS], segsz[NS]; static unit *u; static run *r; static int *caller;
static int *list[NS], cnt[NS]; static uint32_t base[4096]; static int bankof[4096]; static uint32_t tail[NS], used[NS], cap[NS];
static uint64_t rng; static uint32_t rnd(uint32_t n) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return (uint32_t)((rng >> 11) % n); }
static void addr(int s) { uint32_t a = start[s]; for (int i = 0; i < cnt[s]; i++) { int x = list[s][i]; base[x] = a + ((uint32_t)s << 16) + 0x700000; bankof[x] = s; a += u[x].size; } used[s] = a; tail[s] = a + ((uint32_t)s << 16) + 0x700000; }
static int step = 1; static uint32_t *win; static int nw;
static uint32_t missc, missd;
static long cost(int from) {
	static __thread uint32_t tag[32768]; long m = 0, md = 0;
	for (int w = from; w < nw; w += step) {
		memset(tag, 0, sizeof tag);
		for (uint32_t i = win[w] + 1; i < win[w + 1]; i++) {
			const run *p = r + i; uint32_t a;
			if (p->b >= 0) a = base[p->b] + p->off;
			else if (p->b == -1) a = p->off;
			else a = tail[bankof[caller[i]]] + p->off;
			uint32_t e = a + p->ln;
			if (p->k == 2) for (; a < e; a++) tag[a & 32767] = (a >> 15) + 1;
			else for (; a < e; a++) { uint32_t t = (a >> 15) + 1, *g = tag + (a & 32767); if (*g != t) { if (*g) { if (p->k) md++; else m++; } *g = t; } }
		}
	}
	missc = m; missd = md; return m + md;
}
static void save(const char *f) { FILE *o = fopen(f, "w"); for (int s = 0; s < NS; s++) { fprintf(o, "bank %d\n", s); for (int i = 0; i < cnt[s]; i++) fprintf(o, "%s\n", u[list[s][i]].name); } fclose(o); }
int main(int c, char **v) {
	FILE *f = fopen(v[1], "rb"); uint32_t h[4]; fread(h, 4, 4, f); nu = h[0]; ns = h[1]; nr = h[2];
	for (int s = 0; s < NS; s++) { uint32_t q[3]; fread(q, 4, 3, f); start[s] = q[0]; rt[s] = q[1]; segsz[s] = q[2]; }
	u = malloc(nu * sizeof *u); fread(u, sizeof *u, nu, f); r = malloc(nr * sizeof *r); fread(r, sizeof *r, nr, f); fclose(f);
	caller = malloc(nr * sizeof(int)); win = malloc(4096 * 4); int last = 0;
	for (uint32_t i = 0; i < nr; i++) { if (r[i].b == -9) win[nw++] = i; if (r[i].b >= 0) last = r[i].b; caller[i] = last; } win[nw] = nr;
	for (int s = 0; s < NS; s++) list[s] = malloc(nu * sizeof(int));
	for (uint32_t i = 0; i < nu; i++) list[u[i].seg][cnt[u[i].seg]++] = i;
	if (c > 5) { memset(cnt, 0, sizeof cnt); char w[80]; int s = 0; FILE *g = fopen(v[5], "r"); while (fscanf(g, "%79s", w) == 1) { if (!strcmp(w, "bank")) { fscanf(g, "%d", &s); continue; } for (uint32_t i = 0; i < nu; i++) if (!strcmp(u[i].name, w)) { list[s][cnt[s]++] = i; break; } } fclose(g); }
	for (int s = 0; s < NS; s++) { addr(s); cap[s] = 65536 - (segsz[s] - rt[s]) - 700; if (s == NS - 1) cap[s] -= 6500; if (used[s] > cap[s]) cap[s] = used[s]; }
	long acc = 0; for (uint32_t i = 0; i < nr; i++) if (r[i].b != -9) acc += r[i].ln;
	step = 1; long full0 = cost(0); fprintf(stderr, "%d windows, %ld bytes; start: %ld misses (%u code %u data), %.2f%%; tails", nw, acc, full0, missc, missd, 100.0 * full0 / acc);
	for (int s = 0; s < NS; s++) fprintf(stderr, " %u", segsz[s] - rt[s]); fprintf(stderr, "\n");
	double secs = atof(v[2]); if (secs <= 0) return 0;
	rng = 88172645463325252ull + 7919ull * atoi(v[3]); for (int i = 0; i < 50; i++) rnd(2);
	/* how much of the trace runs in each unit: moves favour busy ones */
	int *hot = malloc(nu * 4), nh = 0; { long *z = calloc(nu, 8); for (uint32_t i = 0; i < nr; i++) if (r[i].b >= 0) z[r[i].b] += r[i].ln; for (uint32_t i = 0; i < nu; i++) if (z[i] > acc / 100000) hot[nh++] = i; } fprintf(stderr, "%d busy units\n", nh);
	step = 6; long cur = cost(0), best = 1L << 60; time_t t0 = time(0); long n = 0; int cool = getenv("COOL") != 0; double T0 = cur * (cool ? 0.003 : 0.01), T1 = cur * (cool ? 0.0001 : 0.0002), T = T0;
	int *sv[NS], sc[NS]; for (int s = 0; s < NS; s++) sv[s] = malloc(nu * 4);
	for (;; n++) {
		double fr = difftime(time(0), t0) / secs; if (fr >= 1) break; T = T0 * pow(T1 / T0, fr);
		for (int s = 0; s < NS; s++) { memcpy(sv[s], list[s], cnt[s] * 4); sc[s] = cnt[s]; }
		int a = rnd(4) ? hot[rnd(nh)] : (int)rnd(nu), sa = bankof[a], ia = 0; while (list[sa][ia] != a) ia++; int sb;
		if (rnd(2)) { /* swap with another unit, often one of about its size */
			int b, tr = 0; do b = rnd(nu); while (b == a || (++tr < 60 && abs((int)u[b].size - (int)u[a].size) > (int)(u[a].size / 8 + 8))); sb = bankof[b]; int ib = 0; while (list[sb][ib] != b) ib++; list[sa][ia] = b; list[sb][ib] = a;
		} else { /* move, with up to 3 neighbours */
			int k = 1 + (rnd(3) ? 0 : rnd(3)); if (ia + k > cnt[sa]) k = 1; int t[4]; memcpy(t, list[sa] + ia, k * 4); memmove(list[sa] + ia, list[sa] + ia + k, (cnt[sa] - ia - k) * 4); cnt[sa] -= k;
			sb = rnd(2) ? sa : (int)rnd(NS); int at = rnd(cnt[sb] + 1); memmove(list[sb] + at + k, list[sb] + at, (cnt[sb] - at) * 4); memcpy(list[sb] + at, t, k * 4); cnt[sb] += k; }
		addr(sa); if (sb != sa) addr(sb);
		int ok = used[sa] <= cap[sa] && used[sb] <= cap[sb]; long nc = ok ? cost(0) : 0;
		if (ok && (nc <= cur || exp((cur - nc) / T) * 1e6 > rnd(1000000))) { cur = nc; if (nc < best && fr > .5) { best = nc; save(v[4]); } }
		else { for (int s = 0; s < NS; s++) { memcpy(list[s], sv[s], sc[s] * 4); cnt[s] = sc[s]; } addr(sa); if (sb != sa) addr(sb); }
	}
	step = 1; long e = cost(0); fprintf(stderr, "%s: %ld tries; end %ld misses (%u code %u data) = %.1f%% of the start\n", v[4], n, e, missc, missd, 100.0 * e / full0); return 0;
}
