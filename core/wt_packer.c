/* SPDX-License-Identifier: GPL-3.0-only
 * The wavetable packer, moved out of tools/wavetables/wt_pack_tool.c (rc29, card #1530) so the editor's wasm can use it too.
 *
 * ONE RESULT ON EVERY PLATFORM. The packer's choices (a strength code, a phase code, how many phase bits) are roundings of numbers that
 * sometimes sit on a rounding boundary: a harmonic whose phase is exactly a quarter turn, a strength that is exactly between two codes.
 * Different libm builds (Apple's, emscripten's musl, V8's) give sin, cos, atan2 and log2 that differ in the last bit, and that last bit
 * decided those cases differently, so the browser and the Mac tool gave different bytes for about one table in ten (always in the phase
 * bits of harmonics too weak to hear). So this file does not call libm for those four: it has its own (below), made of + - * / sqrt only,
 * which every IEEE-754 double machine computes to the same bits. It must be compiled without fused multiply-add (-ffp-contract=off, and the
 * pragma below) and with doubles that really are 64 bits (no x87 extended precision).
 * -DWT_PACKER_LIBM=1 compiles the original libm version instead (what tools/wavetables/wt_pack_tool.c did up to rc28): the Mac tool then writes
 * exactly factory/wt2-tables.wtp again; the bytes can differ from the browser's in those inaudible bits. */
#include <math.h>
#include <string.h>
#include "wt_packer.h"

#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize ("fp-contract=off")
#endif

#if WT_PACKER_LIBM
#define pk_sincos(w, s, c) do { *(s) = sin(w); *(c) = cos(w); } while (0)
#define pk_atan2 atan2
#define pk_hypot hypot
#define pk_log2 log2
#else
/* sin and cos of w (0 <= w < 1000): w - q pi/2 with pi/2 in four pieces (fdlibm's), then Taylor series on |r| <= pi/4 */
static void pk_sincos(double w, double *sn, double *cs)
{
    static const double P1 = 1.57079632673412561417e+00, P2 = 6.07710050630396597660e-11, P3 = 2.02226624871116645580e-21, P3T = 8.47842766036889956997e-32;
    double q = floor(w * 0.63661977236758134308 + 0.5), r = (((w - q * P1) - q * P2) - q * P3) - q * P3T, r2 = r * r, s, c;
    int i, quad = (int)q & 3;
    s = 1; c = 1;
    for (i = 14; i >= 1; i--) { s = 1 - r2 / ((2.0 * i) * (2.0 * i + 1)) * s; c = 1 - r2 / ((2.0 * i - 1) * (2.0 * i)) * c; }
    s *= r;
    *sn = quad == 0 ? s : quad == 1 ? c : quad == 2 ? -s : -c;
    *cs = quad == 0 ? c : quad == 1 ? -s : quad == 2 ? -c : s;
}

static double pk_atan_pos(double t)               /* t >= 0: atan(t) */
{
    double u, r = 0, u2;
    int i, hi = t > 0.41421356237309503;           /* tan(pi/8): above it atan t = pi/4 + atan((t - 1) / (t + 1)) */
    u = hi ? (t - 1) / (t + 1) : t;
    u2 = u * u;
    for (i = 40; i >= 0; i--) r = 1.0 / (2.0 * i + 1) - u2 * r;      /* u - u^3/3 + u^5/5 ... as 1/1 - u2 (1/3 - u2 (1/5 - ...)) */
    r *= u;
    return hi ? 0.78539816339744830962 + r : r;
}

static double pk_atan2(double y, double x)
{
    double ax = x < 0 ? -x : x, ay = y < 0 ? -y : y, a;
    if (ax == 0 && ay == 0) return 0;
    a = ax >= ay ? pk_atan_pos(ay / ax) : 1.57079632679489661923 - pk_atan_pos(ax / ay);
    if (x < 0) a = 3.14159265358979323846 - a;
    return y < 0 ? -a : a;
}

static double pk_hypot(double a, double b) { return sqrt(a * a + b * b); }

static double pk_log2(double x)                  /* x > 0 */
{
    int e, i;
    double m = frexp(x, &e), z, z2, r = 0;
    if (m < 0.70710678118654752440) { m *= 2; e--; }
    z = (m - 1) / (m + 1); z2 = z * z;
    for (i = 16; i >= 0; i--) r = 1.0 / (2.0 * i + 1) + z2 * r;      /* ln m = 2 (z + z^3/3 + z^5/5 ...) */
    return e + 2 * z * r * 1.44269504088896340736;
}
#endif

static void put(uint8_t *p, uint32_t *pos, uint32_t v, int n)
{
    int i;
    for (i = n - 1; i >= 0; i--, (*pos)++) if ((v >> i) & 1) p[*pos >> 3] |= (uint8_t)(0x80 >> (*pos & 7));
}

/* (x <= -180 or x < -180 gives the same fabs() for the one value, -180, where they differ: the phase code (-180 + 360) / step is 180 / step too) */
static double wrapd(double x) { while (x > 180) x -= 360; while (x <= -180) x += 360; return x; }

int wt_packer_frame(const int16_t *x, uint8_t *fp, int mbits, int pbits_max)
{
    double amp[128], ph[128], big = 0;
    int k, n, nh = 0, pb, c[128], pc[128];
    uint32_t M, pos = 0;
    for (k = 1; k <= 127; k++) {
        double sc = 0, ss = 0;
        for (n = 0; n < WT_N; n++) { double w = 2 * M_PI * k * n / WT_N, sw, cw; pk_sincos(w, &sw, &cw); sc += x[n] * cw; ss += x[n] * sw; }
        sc /= WT_N / 2; ss /= WT_N / 2;                     /* x = sum sc cos + ss sin = sum amp sin(k x + ph) */
        amp[k] = pk_hypot(sc, ss); ph[k] = pk_atan2(sc, ss) * 180 / M_PI;
        if (amp[k] > big) big = amp[k];
    }
    M = (uint32_t)lround(big); if (M > 65535) M = 65535; if (M < 1) M = 1;       /* (the clamp is never reached: an int16 frame's loudest harmonic is at most 4/pi of full scale, about 41,700) */
    for (k = 1; k <= 127; k++) {
        double steps = amp[k] > 0 ? -pk_log2(amp[k] / M) * 16 : 1e9;      /* sixteenths of an octave under M */
        int q = (int)lround(steps / (1 << (8 - mbits)));
        if (q < 0) q = 0;
        if (q >= (1 << mbits) - 1) q = (1 << mbits) - 1; else nh = k;
        c[k] = q;
    }
    for (pb = 0; pb < pbits_max; pb++) {        /* the fewest phase bits that put every audible harmonic within 0.2 degrees */
        double worst = 0, step = 360.0 / (1 << pb);
        for (k = 1; k <= nh; k++) if (c[k] < (1 << mbits) - 1 && amp[k] > big * 0.001) {
            double e = fabs(wrapd(ph[k] - step * lround(ph[k] / step)));
            if (e > worst) worst = e;
        }
        if (worst < 0.2) break;
    }
    for (k = 1; k <= nh; k++) pc[k] = (int)lround(wrapd(ph[k]) < 0 ? (wrapd(ph[k]) + 360) / (360.0 / (1 << pb)) : wrapd(ph[k]) / (360.0 / (1 << pb))) & ((1 << pb) - 1);
    fp[0] = (uint8_t)nh; fp[1] = (uint8_t)((mbits << 4) | pb); fp[2] = (uint8_t)(M & 255); fp[3] = (uint8_t)(M >> 8);
    memset(fp + 4, 0, (size_t)((nh * (mbits + pb) + 7) >> 3));
    for (k = 1; k <= nh; k++) put(fp + 4, &pos, (uint32_t)c[k], mbits);
    for (k = 1; k <= nh; k++) put(fp + 4, &pos, (uint32_t)pc[k], pb);
    return 4 + ((nh * (mbits + pb) + 7) >> 3);
}

void wt_packer_name(const char *nm, char name[12])
{
    int i;
    memset(name, 0, 12);
    for (i = 0; i < 11 && nm[i]; i++) name[i] = nm[i] >= 'a' && nm[i] <= 'z' ? (char)(nm[i] - 32) : nm[i];
}

int wt_packer_table(const int16_t *fr, int nf, const char name[12], uint8_t *blob, int mbits, int pbits_max)
{
    int k, n;
    memset(blob, 0, (size_t)WTP_HDR + (size_t)nf * 2);
    blob[0] = WTP_MAGIC; blob[1] = (uint8_t)nf; memcpy(blob + 5, name, 11);
    n = WTP_HDR + 2 * nf;
    for (k = 0; k < nf; k++) {
        blob[WTP_HDR + 2 * k] = (uint8_t)(n & 255); blob[WTP_HDR + 2 * k + 1] = (uint8_t)(n >> 8);
        n += wt_packer_frame(fr + k * WT_N, blob + n, mbits, pbits_max);
    }
    blob[2] = (uint8_t)(n & 255); blob[3] = (uint8_t)(n >> 8);
    return n;
}

int wt_packer_silent_frames(const uint8_t *blob)
{
    int f, s = 0, nf = blob[1];
    for (f = 0; f < nf; f++) s += blob[blob[WTP_HDR + 2 * f] | (blob[WTP_HDR + 2 * f + 1] << 8)] == 0;
    return s;
}

double wt_packer_err_db(const wt_table_t *a, const wt_table_t *b, int L)
{
    int f, i, n = 1 << a->lg[L];
    double worst = 0, loud = 1e-9;
    for (f = 0; f < a->nframes; f++) {
        double sd = 0, sr = 0;
        for (i = 0; i < n; i++) { double x = a->lev[L][f * n + i], y = b->lev[L][f * n + i]; sd += (x - y) * (x - y); sr += x * x; }
        if (sd > worst) worst = sd;
        if (sr > loud) loud = sr;
    }
    return 10 * log10((worst + 1e-9) / loud);
}
