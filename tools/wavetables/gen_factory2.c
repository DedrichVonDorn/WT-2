/* SPDX-License-Identifier: GPL-3.0-only
 * WT-2: the second set of factory wavetables (card #1454 and its plan cards). 29 original, generated tables: every frame is
 * a formula below (a wave shape, or a list of harmonics), nothing is sampled or copied from another product.
 * Made as core/wt_tables.c makes the first three: 16 stored frames of WT_N = 512 samples, harmonics 1..255, each frame
 * scaled to a peak of 0.9. This is a host tool: the firmware and the editor are to take its output (packed), not this code.
 *
 *   cc -O2 -ffp-contract=off -o gen_factory2 tools/wavetables/gen_factory2.c -lm     (no fused multiply-add, as the tests build:
 *                                                                                    the same bytes on every host)
 *   gen_factory2 OUTDIR      writes OUTDIR/frames.bin   int16 LE, tables x 16 frames x 512 samples (the masters)
 *                                   OUTDIR/tables.txt   number, name, morph, what it is. morph "off" = build this table without
 *                                                       the spectral in-between frames (plain crossfade between its 16 frames)
 *                                                       until the core's in-between is fixed for it (card #1463)
 *                                   OUTDIR/stats.txt    per table: harmonics in use, brightness, how alike neighbours are
 *                                   OUTDIR/wav/NN-NAME.wav   16 frames x 2048 samples, 16 bit, with a clm chunk: the same
 *                                                             harmonics at a finer step, for the web editor (or any synth)
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define N 512                   /* WT_N */
#define KMAX (N / 2 - 1)        /* 255 harmonics */
#define NF 16                   /* stored frames per table */
#define NP 8192                 /* points a shape is analysed at */
#define WN 2048                 /* samples per frame in the audition files */
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

typedef struct { double a[KMAX + 1], b[KMAX + 1]; } spec_t;    /* sum of a[k] cos(2 pi k x) + b[k] sin(2 pi k x) */
typedef double (*shape_fn)(double w, double x);                /* w = frame / 15 (0..1), x = 0..1 through the cycle */
typedef void (*harm_fn)(double w, int f, spec_t *s);
typedef struct { const char *name; shape_fn sh; harm_fn hm; int morph; const char *what; } table_t;

static double CT[2 * NP], ST[2 * NP];   /* cos and sin at steps of 1 / (2 NP) of a cycle: a shape is analysed at (n + 0.5) / NP */

static double frac(double x) { return x - floor(x); }
static double tri(double x) { x = frac(x); return x < 0.25 ? 4 * x : x < 0.75 ? 2 - 4 * x : 4 * x - 4; }
static double saw(double x) { return 2 * frac(x + 0.5) - 1; }
static double clamp01(double x) { return x < 0 ? 0 : x > 1 ? 1 : x; }

/* ---------------------------------------------------------------- shapes ---- */
static double sh_pwm(double w, double x) { return frac(x) < 0.5 * pow(0.12, w) ? 1 : -1; }      /* 50 % to 6 %, in equal ratios */
/* sync: 1 to 2.75 times the pitch (a wider sweep steps between 16 frames, and a whole-number end has no fundamental);
 * the saw starts half a cycle in, so frame 1 is the saw of the other tables */
static double sh_sawsync(double w, double x) { return 2 * frac(frac(x + 0.5) * (1 + 1.75 * w)) - 1; }
static double sh_sqrsync(double w, double x) { return frac(frac(x) * (1 + 1.75 * w)) < 0.5 ? 1 : -1; }
static double sh_trifold(double w, double x) { return tri((1 + 7 * w) * tri(x) / 4); }
static double sh_octstack(double w, double x)
{
    return saw(x) + 0.7 * clamp01(3 * w) * saw(2 * x) + 0.5 * clamp01(3 * w - 1) * saw(4 * x) + 0.35 * clamp01(3 * w - 2) * saw(8 * x);
}
static double sh_drive(double w, double x) { return tanh((1 + 24 * w * w) * (sin(2 * M_PI * x) + 0.3 * w)); }
static double sh_fm11(double w, double x) { return sin(2 * M_PI * x + 6 * w * sin(2 * M_PI * x)); }
static double sh_fm12(double w, double x) { return sin(2 * M_PI * x + 5 * w * sin(4 * M_PI * x)); }
static double sh_fm13(double w, double x) { return sin(2 * M_PI * x + 4 * w * sin(6 * M_PI * x)); }
static double sh_fmfb(double w, double x)          /* y = sin(theta + beta y): one root for beta < 1, by bisection */
{
    double beta = 0.99 * (1 - (1 - w) * (1 - w)), th = 2 * M_PI * x, lo = -1, hi = 1;
    int i;
    for (i = 0; i < 60; i++) {
        double y = 0.5 * (lo + hi);
        if (y - sin(th + beta * y) > 0) hi = y; else lo = y;
    }
    return 0.5 * (lo + hi);
}
static double sh_fmbell(double w, double x)
{
    return sin(2 * M_PI * x + 2.2 * w * sin(2 * M_PI * 3 * x) + 1.4 * w * w * sin(2 * M_PI * 7 * x));
}
static double sh_fmtine(double w, double x)
{
    return sin(2 * M_PI * x + (0.2 + 1.6 * w) * sin(2 * M_PI * x)) + (0.05 + 0.4 * w) * sin(2 * M_PI * 14 * x + 0.5 * sin(2 * M_PI * x));
}
static double sh_pdreso(double w, double x) { x = frac(x); return sin(2 * M_PI * (1 + 11 * w) * x) * (1 - x); }
static double sh_bitsine(double w, double x)       /* a sine on fewer and fewer levels: 65 down to 3 */
{
    static const double HALF[NF] = {32, 26, 21, 17, 14, 11, 9, 8, 7, 6, 5, 4, 3, 2.5, 2, 1};
    double h = HALF[(int)(w * (NF - 1) + 0.5)];
    return floor(sin(2 * M_PI * x) * h + 0.5) / h;
}

/* ------------------------------------------------------ harmonic recipes ---- */
static double sawb(int k) { return ((k & 1) ? 1.0 : -1.0) / k; }             /* a rising saw: b[k], a[k] = 0 */
/* multiply the spectrum's harmonic k by the complex gain hr + j hi (c = a - j b) */
static void cgain(spec_t *s, int k, double hr, double hi)
{
    double cr = s->a[k], ci = -s->b[k], r = cr * hr - ci * hi, i = cr * hi + ci * hr;
    s->a[k] = r; s->b[k] = -i;
}
static void hm_resosaw(double w, int f, spec_t *s)  /* a saw through a resonant low-pass that opens */
{
    double fc = 1.5 + 70 * pow(w, 1.6), q = 6;
    int k;
    (void)f;
    for (k = 1; k <= KMAX; k++) {
        double u = k / fc, dr = 1 - u * u, di = u / q, m = dr * dr + di * di;
        s->b[k] = sawb(k);
        cgain(s, k, dr / m, -di / m);
    }
}
static void hm_combsaw(double w, int f, spec_t *s)  /* a saw plus itself delayed: the notches slide */
{
    double d = 0.35 - 0.32 * w, g = 0.9;      /* (a delay of half the cycle would cancel the fundamental) */
    int k;
    (void)f;
    for (k = 1; k <= KMAX; k++) {
        s->b[k] = sawb(k);
        cgain(s, k, 1 + g * cos(2 * M_PI * k * d), -g * sin(2 * M_PI * k * d));
    }
}
static void hm_tiltsaw(double w, int f, spec_t *s)  /* a saw's harmonics from steeply falling (dark) to gently falling (bright) */
{
    int k;
    (void)f;
    for (k = 1; k <= KMAX; k++) s->b[k] = ((k & 1) ? 1.0 : -1.0) * pow(k, -(2.6 - 1.8 * w));   /* (flatter than k^-0.8 is a spike: very quiet at the same peak) */
}
static void hm_harm(double w, int f, spec_t *s)     /* one harmonic at a time, the 1st to the 8th; between two, both (equal power) */
{
    double pos = 1 + 7 * w, tt;
    int k = (int)pos;
    (void)f;
    tt = pos - k;
    s->b[k] = cos(tt * M_PI / 2);
    if (tt > 1e-9) s->b[k + 1] = sin(tt * M_PI / 2);
}
static void hm_primes(double w, int f, spec_t *s)   /* the fundamental, then the prime-numbered harmonics joining one by one */
{
    static const int P[16] = {2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43, 47, 53};
    double nf = 16 * w;
    int i;
    (void)f;
    s->b[1] = 1;
    for (i = 0; i < 16; i++) s->b[P[i]] = ((i & 1) ? -1.0 : 1.0) * clamp01(nf - i) / sqrt((double)P[i]);
}
static void hm_addsaw(double w, int f, spec_t *s)   /* a sine that grows into a saw, one harmonic after another (1 to 128) */
{
    double nf = pow(2.0, 7 * w);
    int k;
    (void)f;
    for (k = 1; k <= KMAX; k++) s->b[k] = sawb(k) * clamp01(nf - k + 1);
}
static void hm_organ(double w, int f, spec_t *s)    /* seven drawbars (8', 4', 2 2/3', 2', 1 3/5', 1 1/3', 1'), sixteen settings */
{
    static const int H[7] = {1, 2, 3, 4, 5, 6, 8};
    static const int REG[NF][7] = {
        {8, 0, 0, 0, 0, 0, 0}, {8, 4, 0, 0, 0, 0, 0}, {8, 8, 0, 0, 0, 0, 0}, {8, 8, 4, 0, 0, 0, 0},
        {8, 8, 8, 0, 0, 0, 0}, {8, 6, 8, 4, 0, 0, 0}, {8, 4, 8, 8, 0, 0, 0}, {8, 8, 8, 8, 0, 0, 0},
        {8, 8, 6, 8, 4, 0, 0}, {8, 8, 4, 8, 8, 0, 0}, {8, 8, 8, 8, 4, 4, 0}, {8, 6, 8, 8, 6, 6, 2},
        {8, 8, 8, 8, 8, 6, 4}, {8, 8, 8, 8, 8, 8, 6}, {6, 8, 8, 8, 8, 8, 8}, {8, 8, 8, 8, 8, 8, 8}};
    int i;
    (void)w;
    static const double PH[7] = {0, 90, 0, 90, 0, 270, 90};    /* degrees: spread so the pipes do not all peak together (full organ's
                                                                 * crest 8.9 -> 4.1 dB; all in sine phase it was 6 dB quieter than one flute) */
    for (i = 0; i < 7; i++) {                       /* 3 dB a step */
        double m = REG[f][i] ? pow(10.0, -(8 - REG[f][i]) * 3.0 / 20.0) : 0, ph = PH[i] * M_PI / 180.0;
        s->a[H[i]] = m * sin(ph); s->b[H[i]] = m * cos(ph);
    }
}
static void hm_pluck(double w, int f, spec_t *s)    /* a string plucked a fifth of the way along, dying away: bright, then mellow */
{
    double d = 0.02 * pow(30.0, w);
    int k;
    (void)f;
    for (k = 1; k <= KMAX; k++) s->b[k] = sin(M_PI * k / 5.0) / k * exp(-d * (k - 1));
}
/* a source (harmonic k at k^-roll, saw phases) under formants: centre Hz, width Hz, gain; f0 = the pitch the formants are for */
static void formants(spec_t *s, double f0, double roll, const double (*F)[3], int nf, double floor_)
{
    int k, i;
    for (k = 1; k <= KMAX; k++) {
        double hz = k * f0, e = floor_;
        for (i = 0; i < nf; i++) { double d = (hz - F[i][0]) / F[i][1]; e += F[i][2] / (1 + d * d); }
        s->b[k] = ((k & 1) ? 1.0 : -1.0) * pow(k, -roll) * e;
    }
}
static void hm_formant(double w, int f, spec_t *s)  /* a saw with one peak that climbs from harmonic 2 to 24 */
{
    double c = 2 * pow(12.0, w), bw = c / 4;
    int k;
    (void)f;
    for (k = 1; k <= KMAX; k++) { double d = (k - c) / bw; s->b[k] = sawb(k) * (0.25 + 3 / (1 + d * d)); }
}
static void hm_vowels(double w, int f, spec_t *s)   /* A E I O U, gliding from one to the next */
{
    static const double V[5][3] = {{700, 1220, 2600}, {530, 1840, 2480}, {270, 2290, 3010}, {570, 840, 2410}, {300, 870, 2240}};
    double F[3][3], t = w * 4;
    int i = t >= 4 ? 3 : (int)t, j;
    (void)f;
    t -= i;
    for (j = 0; j < 3; j++) { F[j][0] = V[i][j] + t * (V[i + 1][j] - V[i][j]); F[j][1] = j == 0 ? 80 : j == 1 ? 100 : 140; F[j][2] = j == 0 ? 1 : j == 1 ? 0.6 : 0.35; }
    formants(s, 130, 0.8, (const double (*)[3])F, 3, 0.02);
}
static void hm_choir(double w, int f, spec_t *s)    /* a soft AH that closes through OH to OO */
{
    double F[3][3] = {{800 - 450 * w, 120, 1}, {1150 - 400 * w, 150, 0.6}, {2900 - 300 * w, 200, 0.3}};
    (void)f;
    formants(s, 220, 1.6, (const double (*)[3])F, 3, 0.01);
}
static void hm_growl(double w, int f, spec_t *s)    /* a low, harsh source under two narrow formants; the lower one opens and closes */
{
    double sn = sin(M_PI * w), F[2][3] = {{300 + 700 * sn * sn, 60, 1}, {900 + 700 * w, 90, 0.8}};   /* peaks stay under harmonic 25 */
    int k;
    (void)f;
    formants(s, 65, 0.6, (const double (*)[3])F, 2, 0.03);
    for (k = 1; k <= KMAX; k += 2) s->b[k] *= 1.4;
}
static void hm_screech(double w, int f, spec_t *s)  /* a very bright source under a narrow main peak that climbs from harmonic 8 to 24 (a weaker one at 1.5 times that) */
{
    double c = 880 * pow(3.0, w), F[2][3] = {{c, 150, 1}, {1.5 * c, 220, 0.35}};
    (void)f;
    formants(s, 110, 0.3, (const double (*)[3])F, 2, 0.02);
}
static uint32_t lcg(uint32_t *st) { *st = *st * 1664525u + 1013904223u; return *st >> 8; }
static void hm_glass(double w, int f, spec_t *s)    /* four sparse sets of partials (fixed random choice), faded one into the next */
{
    static double amp[4][65], ph[65];
    static int done;
    double t = w * 3;
    int i = t >= 3 ? 2 : (int)t, k, set;
    (void)f;
    if (!done) {
        uint32_t st = 0x57323232u;                              /* a fixed seed: the same table on every run */
        for (k = 1; k <= 64; k++) ph[k] = 2 * M_PI * (lcg(&st) & 0xFFFF) / 65536.0;
        for (set = 0; set < 4; set++) {
            int n;
            amp[set][1] = 1;
            for (n = 0; n < 11; n++) { k = 2 + (int)(lcg(&st) % 63u); amp[set][k] = (0.4 + 0.6 * (lcg(&st) & 0xFF) / 255.0) / pow((double)k, 0.25); }
        }
        done = 1;
    }
    t -= i;
    for (k = 1; k <= 64; k++) {
        double m = amp[i][k] + t * (amp[i + 1][k] - amp[i][k]);
        s->a[k] = m * sin(ph[k]); s->b[k] = m * cos(ph[k]);
    }
    s->a[1] = 0; s->b[1] = amp[i][1] + t * (amp[i + 1][1] - amp[i][1]);
}
static void hm_metal(double w, int f, spec_t *s)    /* partials spaced like a struck bar's (wider and wider apart), bright then dull */
{
    static const int H[9] = {1, 3, 5, 9, 13, 19, 25, 32, 40};
    double d = 0.15 + 2.2 * w;
    int i;
    (void)f;
    for (i = 0; i < 9; i++) s->b[H[i]] = ((i & 1) ? -1.0 : 1.0) * exp(-i * d);
}

static const table_t TABLES[] = {
    {"PWM", sh_pwm, 0, 1, "pulse wave, the width narrowing from a square (50 %) to 6 %"},
    {"SAW SYNC", sh_sawsync, 0, 0, "hard-synced saw: the inner saw from 1 to 2.75 times the pitch"},
    {"SQR SYNC", sh_sqrsync, 0, 0, "hard-synced square: the inner square from 1 to 2.75 times the pitch"},
    {"TRI FOLD", sh_trifold, 0, 0, "triangle through a wavefolder, gain 1 to 8"},
    {"OCT STACK", sh_octstack, 0, 1, "saw, then saws one, two and three octaves up added on top"},
    {"SINE DRIVE", sh_drive, 0, 1, "sine driven into soft clipping, with a growing offset (even harmonics)"},
    {"TILT SAW", 0, hm_tiltsaw, 1, "saw harmonics from steeply falling (dark) to gently falling (bright)"},
    {"RESO SAW", 0, hm_resosaw, 1, "saw through a resonant low-pass filter that opens"},
    {"COMB SAW", 0, hm_combsaw, 1, "saw plus itself delayed: comb notches that slide"},
    {"ADD SAW", 0, hm_addsaw, 1, "sine growing into a saw, harmonic by harmonic (1 to 128)"},
    {"HARM 1-8", 0, hm_harm, 1, "a single harmonic sliding from the 1st to the 8th (between two, both sound)"},
    {"PRIMES", 0, hm_primes, 1, "the fundamental, then the prime-numbered harmonics joining one by one (2 to 53)"},
    {"ORGAN", 0, hm_organ, 1, "seven drawbars, sixteen settings from one flute to full organ"},
    {"PLUCK", 0, hm_pluck, 1, "plucked string dying away: bright, then mellow"},
    {"FM 1-1", sh_fm11, 0, 0, "two-operator FM, modulator at the carrier's pitch, index 0 to 6"},
    {"FM 1-2", sh_fm12, 0, 1, "two-operator FM, modulator an octave up, index 0 to 5"},
    {"FM 1-3", sh_fm13, 0, 0, "two-operator FM, modulator at three times the pitch, index 0 to 4"},
    {"FM FEEDBK", sh_fmfb, 0, 1, "one operator modulating itself: sine to a saw-like edge"},
    {"FM BELL", sh_fmbell, 0, 1, "carrier with modulators at 3 and 7 times the pitch: bell tones"},
    {"FM TINE", sh_fmtine, 0, 1, "electric-piano style: a soft body plus a tine at 14 times the pitch"},
    {"PD RESO", sh_pdreso, 0, 1, "phase distortion resonance: a windowed sine from 1 to 12 times the pitch"},
    {"BIT SINE", sh_bitsine, 0, 1, "sine on fewer and fewer levels, 65 down to 3"},
    {"GLASS", 0, hm_glass, 1, "four sparse sets of partials, faded one into the next"},
    {"METAL BAR", 0, hm_metal, 1, "partials spaced like a struck bar's, bright then dull"},
    {"FORMANT", 0, hm_formant, 1, "saw with one peak climbing from harmonic 2 to 24"},
    {"VOWELS", 0, hm_vowels, 1, "A, E, I, O, U, gliding from one to the next (voiced for low notes, around C3)"},
    {"CHOIR AH", 0, hm_choir, 1, "a soft AH closing through OH to OO (voiced around A3)"},
    {"GROWL", 0, hm_growl, 1, "low harsh source under two narrow formants; the lower opens and closes (a bass table)"},
    {"SCREECH", 0, hm_screech, 1, "very bright source under a narrow peak climbing from harmonic 8 to 24 (a bass table)"},
};
#define NT ((int)(sizeof TABLES / sizeof TABLES[0]))

static void analyse(shape_fn fn, double w, spec_t *s)
{
    static double v[NP];
    int n, k;
    for (n = 0; n < NP; n++) v[n] = fn(w, (n + 0.5) / NP);      /* between the grid points: an edge of a shape never falls on one */
    for (k = 1; k <= KMAX; k++) {
        double sc = 0, ss = 0;
        for (n = 0; n < NP; n++) { int i = (int)((long)k * (2 * n + 1) % (2 * NP)); sc += v[n] * CT[i]; ss += v[n] * ST[i]; }
        s->a[k] = 2 * sc / NP; s->b[k] = 2 * ss / NP;
    }
}
static double render(const spec_t *s, int len, double *y)       /* one cycle of len samples; returns its peak */
{
    double pk = 0;
    int n, k, step = 2 * NP / len;
    for (n = 0; n < len; n++) {
        double acc = 0;
        for (k = 1; k <= KMAX; k++) { int i = (int)((long)k * n * step % (2 * NP)); acc += s->a[k] * CT[i] + s->b[k] * ST[i]; }
        y[n] = acc;
        if (fabs(acc) > pk) pk = fabs(acc);
    }
    return pk;
}
static void w16(FILE *f, int v) { fputc(v & 255, f); fputc((v >> 8) & 255, f); }
static void w32(FILE *f, uint32_t v) { w16(f, (int)(v & 0xFFFF)); w16(f, (int)(v >> 16)); }

int main(int argc, char **argv)
{
    static spec_t sp[NF];
    static double y[WN], wy[NF][WN], wpk[NF];
    static int16_t fr[NF * N], wv[NF * WN];
    char path[1024];
    FILE *fb, *ft, *fs;
    int t, f, n, k, bad = 0;
    if (argc < 2) { fprintf(stderr, "usage: gen_factory2 OUTDIR (with OUTDIR/wav existing)\n"); return 2; }
    for (n = 0; n < 2 * NP; n++) { CT[n] = cos(M_PI * n / NP); ST[n] = sin(M_PI * n / NP); }
    snprintf(path, sizeof path, "%s/frames.bin", argv[1]); fb = fopen(path, "wb");
    snprintf(path, sizeof path, "%s/tables.txt", argv[1]); ft = fopen(path, "w");
    snprintf(path, sizeof path, "%s/stats.txt", argv[1]); fs = fopen(path, "w");
    if (!fb || !ft || !fs) { perror("open"); return 1; }
    fprintf(fs, "# table: harmonics above -60 dB (fewest..most over the 16 frames); brightness = amplitude-weighted mean harmonic (first > last frame);\n"
                "# alike = how alike neighbouring frames' spectra are (1 = the same, 0 = unrelated): lowest of the 15 steps, and the mean\n");
    for (t = 0; t < NT; t++) {
        const table_t *T = &TABLES[t];
        double hmin = 1e9, hmax = 0, c0 = 0, c1 = 0, simmin = 1, simsum = 0;
        FILE *fw;
        if (strlen(T->name) > 11) { fprintf(stderr, "%s: name over 11 characters\n", T->name); bad = 1; }
        for (f = 0; f < NF; f++) {
            double w = f / (double)(NF - 1), pk, g, mx = 0, num = 0, den = 0;
            int cnt = 0;
            memset(&sp[f], 0, sizeof sp[f]);
            if (T->sh) analyse(T->sh, w, &sp[f]); else T->hm(w, f, &sp[f]);
            pk = render(&sp[f], N, y);
            if (!(pk > 1e-9)) { fprintf(stderr, "%s frame %d is silent\n", T->name, f); bad = 1; pk = 1; }
            g = 0.9 * 32767.0 / pk;
            for (n = 0; n < N; n++) fr[f * N + n] = (int16_t)lround(y[n] * g);
            wpk[f] = render(&sp[f], WN, y) * g;                 /* the same harmonics and the same scale, at a finer step */
            for (n = 0; n < WN; n++) wy[f][n] = y[n] * g;
            for (k = 1; k <= KMAX; k++) { double m = hypot(sp[f].a[k], sp[f].b[k]); if (m > mx) mx = m; }
            for (k = 1; k <= KMAX; k++) { double m = hypot(sp[f].a[k], sp[f].b[k]); if (m > mx * 0.001) cnt++; num += m * k; den += m; }
            if (cnt < hmin) hmin = cnt;
            if (cnt > hmax) hmax = cnt;
            if (f == 0) c0 = num / den;
            if (f == NF - 1) c1 = num / den;
            if (f) {                                            /* cosine similarity of the two complex spectra */
                double dot = 0, na = 0, nb = 0, sim;
                for (k = 1; k <= KMAX; k++) {
                    dot += sp[f].a[k] * sp[f - 1].a[k] + sp[f].b[k] * sp[f - 1].b[k];
                    na += sp[f].a[k] * sp[f].a[k] + sp[f].b[k] * sp[f].b[k];
                    nb += sp[f - 1].a[k] * sp[f - 1].a[k] + sp[f - 1].b[k] * sp[f - 1].b[k];
                }
                sim = dot / sqrt(na * nb);
                if (sim < simmin) simmin = sim;
                simsum += sim;
            }
        }
        {   double top = 0, sc;                                 /* the finer step can catch a higher peak than 512 samples do:
                                                                 * one factor for the whole table keeps the file from clipping
                                                                 * (an importer that normalises gets the masters back) */
            for (f = 0; f < NF; f++) if (wpk[f] > top) top = wpk[f];
            sc = top > 32767.0 ? 32767.0 / top : 1.0;
            for (f = 0; f < NF; f++) for (n = 0; n < WN; n++) wv[f * WN + n] = (int16_t)lround(wy[f][n] * sc);
        }
        for (n = 0; n < NF * N; n++) w16(fb, fr[n]);                   /* little-endian whatever the host */
        fprintf(ft, "%2d  %-11s morph %-3s  %s\n", t + 4, T->name, T->morph ? "on" : "off", T->what);   /* numbered after the three there are */
        fprintf(fs, "%2d %-11s harmonics %3.0f..%3.0f  brightness %6.1f > %6.1f  alike min %5.2f mean %5.2f\n",
                t + 4, T->name, hmin, hmax, c0, c1, simmin, simsum / (NF - 1));
        {   char nm[32]; int i;
            snprintf(nm, sizeof nm, "%s", T->name);
            for (i = 0; nm[i]; i++) if (nm[i] == ' ' || nm[i] == ':') nm[i] = '-';
            snprintf(path, sizeof path, "%s/wav/%02d-%s.wav", argv[1], t + 4, nm);
        }
        fw = fopen(path, "wb");
        if (!fw) { perror(path); return 1; }
        {   static const char clm[] = "<!>2048 00000000 wt-2";   /* 21 characters + a pad byte */
            uint32_t dn = NF * WN * 2, cn = (uint32_t)(sizeof clm - 1);
            fwrite("RIFF", 1, 4, fw); w32(fw, 4 + 24 + 8 + cn + (cn & 1) + 8 + dn); fwrite("WAVE", 1, 4, fw);
            fwrite("fmt ", 1, 4, fw); w32(fw, 16); w16(fw, 1); w16(fw, 1); w32(fw, 44100); w32(fw, 88200); w16(fw, 2); w16(fw, 16);
            fwrite("clm ", 1, 4, fw); w32(fw, cn); fwrite(clm, 1, cn, fw); if (cn & 1) fputc(0, fw);
            fwrite("data", 1, 4, fw); w32(fw, dn);
            for (n = 0; n < NF * WN; n++) w16(fw, wv[n]);
        }
        if (ferror(fw) || fclose(fw)) { perror(path); return 1; }
    }
    if (ferror(fb) || ferror(ft) || ferror(fs)) bad = 1;
    if (fclose(fb) || fclose(ft) || fclose(fs)) bad = 1;
    printf("%d tables, %d frames of %d samples each; frames.bin %d bytes\n", NT, NF, N, NT * NF * N * 2);
    return bad;
}
