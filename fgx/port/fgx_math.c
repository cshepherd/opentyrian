/* FGX: the <math.h> float functions OpenTyrian calls.  FGX's libc has none.
 *
 * Each one works in double and rounds to float once at the end.  The double
 * result is good to about 1e-15 relative, so the float comes out correctly
 * rounded except when the true value sits within that distance of a float
 * rounding boundary.  That matches glibc's correctly rounded sinf/cosf on
 * desktop, which matters because game state (aimed shots, the link gun,
 * sidekick orbits) goes through roundf(sinf(...) * n) and the FGX run is
 * compared against desktop traces.
 *
 * EXCEPT sinf and cosf, which are float only: see the note above them.
 * Double arithmetic goes through the fpsim module, which Phase 0 measured
 * at over half of a link-gun demo's time. */
#include <math.h>


float fabsf(float x)
{
    return x < 0 ? -x : x;
}

/* |x| at or past 2^23 is already integral as a float. */
float floorf(float x)
{
    long i;
    float f;
    if (x >= 8388608.0f || x <= -8388608.0f)
        return x;
    i = (long)x;                    /* toward zero */
    f = (float)i;
    if (f > x)
        f = f - 1.0f;
    return f;
}

/* Half away from zero, exactly: x - floorf(x) is exact below 2^23, so there
 * is no `x + 0.5f' rounding (0.49999997f must give 0, not 1). */
float roundf(float x)
{
    float f, d;
    if (x < 0)
        return -roundf(-x);
    if (x >= 8388608.0f)
        return x;
    f = floorf(x);
    d = x - f;
    if (d >= 0.5f)
        f = f + 1.0f;
    return f;
}

float sqrtf(float x)
{
    double y, d;
    int k;
    if (x <= 0)
        return 0;                   /* sqrt(-x) is a NaN on desktop; unused */
    d = x;
    /* seed: scale into [1,4) by powers of 4, so Newton starts close */
    y = 1.0;
    while (d >= 4.0)  { d = d / 4.0; y = y * 2.0; }
    while (d < 1.0)   { d = d * 4.0; y = y / 2.0; }
    {
        double s = (d + 1.0) / 2.0;          /* within 25% of sqrt(d) */
        for (k = 0; k < 6; k++)
            s = (s + d / s) / 2.0;
        y = y * s;
    }
    return (float)y;
}

/* sinf and cosf IN FLOAT ONLY (Cephes' octant reduction and polynomials,
 * S. L. Moshier).  The double versions above went through the fpsim module,
 * which made a link-gun or orbiting-sidekick tick cost 0.5-2 s at 16 MHz
 * (Phase 0 B.3, demo 4: 53% of all time in fpsim).
 *
 * Accuracy against the desktop (Apple libm), every float from 2^-10 to 2048
 * of both signs (352,321,538 values; host clang -ffp-contract=off, which
 * matches FCC's IEEE round-to-nearest float):
 *   the float result differs in about 10% of cases (absolute error ~1e-7);
 *   roundf(f(x) * k) differs for some k in -26..26 for 800 of them (~2e-6).
 * The game only ever uses roundf(sinf(a) * k) with |k| <= 26, so a desktop
 * mismatch is a one-pixel difference about once in half a million calls.
 * The Phase 0 state comparison of demos 1-5 is the check that none is hit. */
static const float FOPI = 1.27323954473516f;          /* 4/pi */
static const float DP1 = 0.78515625f;
static const float DP2 = 2.4187564849853515625e-4f;
static const float DP3 = 3.77489497744594108e-8f;

static float sin_poly(float x, float z)
{
	return ((-1.9515295891e-4f * z + 8.3321608736e-3f) * z - 1.6666654611e-1f) * z * x + x;
}

static float cos_poly(float z)
{
	return ((2.443315711809948e-5f * z - 1.388731625493765e-3f) * z + 4.166664568298827e-2f) * z * z
	       - 0.5f * z + 1.0f;
}

float sinf(float xx)
{
	float x = xx, y, z;
	long j;
	int sign = 1;

	if (x < 0) { x = -x; sign = -1; }
	j = (long)(x * FOPI);
	y = (float)j;
	if (j & 1) { j += 1; y += 1.0f; }
	j &= 7;
	if (j > 3) { sign = -sign; j -= 4; }
	x = ((x - y * DP1) - y * DP2) - y * DP3;
	z = x * x;
	y = (j == 1 || j == 2) ? cos_poly(z) : sin_poly(x, z);
	return sign < 0 ? -y : y;
}

float cosf(float xx)
{
	float x = xx, y, z;
	long j;
	int sign = 1;

	if (x < 0) x = -x;
	j = (long)(x * FOPI);
	y = (float)j;
	if (j & 1) { j += 1; y += 1.0f; }
	j &= 7;
	if (j > 3) { j -= 4; sign = -sign; }
	if (j > 1) sign = -sign;
	x = ((x - y * DP1) - y * DP2) - y * DP3;
	z = x * x;
	y = (j == 1 || j == 2) ? sin_poly(x, z) : cos_poly(z);
	return sign < 0 ? -y : y;
}

/* pow for a positive base (loudness.c's powf(10, y) only):
 * exp(y * ln x), both in double. */
static double dlog(double m)
{
    static const double LN2 = 0.69314718055994530942;
    double z, z2, term, sum;
    int e = 0, n;
    while (m >= 2.0) { m = m / 2.0; e++; }
    while (m < 1.0)  { m = m * 2.0; e--; }
    if (m > 1.41421356237309504880) { m = m / 2.0; e++; }
    z = (m - 1.0) / (m + 1.0);       /* |z| <= 0.172: ln m = 2 atanh z */
    z2 = z * z; term = z; sum = z;
    for (n = 3; n < 40; n += 2) {
        term = term * z2;
        sum = sum + term / n;
    }
    return 2.0 * sum + e * LN2;
}

static double dexp(double t)
{
    static const double LN2 = 0.69314718055994530942;
    double kf = t / LN2, r, term, sum;
    long k = (long)(kf < 0 ? kf - 0.5 : kf + 0.5);
    int n;
    r = t - (double)k * LN2;         /* |r| <= 0.35 */
    term = 1.0; sum = 1.0;
    for (n = 1; n < 20; n++) {
        term = term * r / n;
        sum = sum + term;
    }
    while (k > 0) { sum = sum * 2.0; k--; }
    while (k < 0) { sum = sum / 2.0; k++; }
    return sum;
}

float powf(float x, float y)
{
    if (y == 0)
        return 1.0f;
    if (x <= 0)
        return 0;                   /* unused on this path */
    return (float)dexp((double)y * dlog((double)x));
}
