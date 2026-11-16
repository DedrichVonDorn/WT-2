/* SPDX-License-Identifier: GPL-3.0-only
 * The factory wavetables, as built (rc22, card #1463): their internal frames and every band-limited level, pinned by hash,
 * for WT-1 (as rc20b made them) and for WT-2 (-DWT_NODRUMS=1), which from rc22 has its own in-between frames and levels.
 * Built three ways by tests/run_tests.sh:
 *   WT-1, host tables (core/wt_tables.c)          the rc20b hashes: WT-1's tables have not moved
 *   WT-2, host tables                             the rc22 hashes, and the checks below
 *   WT-2, the device's path (-DWT_DEVICE=1, the generated wt_data.c)   the same rc22 hashes: the firmware gets these tables
 * Checks:
 *   - the frames the fix is not about are the same in both products (REST, one constant for WT-1 and WT-2): WT-2 differs
 *     from WT-1 in FOLD-SINE's internal frames 11, 13 and 23 and ODD-EVEN's 29, and nowhere else
 *   - WT-2: no hole between neighbouring internal frames, at any level. Sixteen points along each crossfade, against the
 *     straight line between the two frames' levels: within 1 dB at levels 0 to 4, within 3.5 dB at the two top levels
 *     (a fundamental that changes sign costs 3 dB there at best). Up to rc21 FOLD-SINE was up to 18.7 dB down
 *     between two internal frames near WT POS 42 %
 *   - WT-2: a level whose peak would pass full scale is turned down, not clipped (WT-1 clips, as it always has)
 *   - WT-2: the in-between frame's rules, on two-frame tables made for the purpose (CASES below): a flipped fundamental,
 *     a shifted cycle, turns under and over a quarter cycle, the weights of the vote, the anchor's threshold
 *   wt_tables_test [--print]      --print: the hashes, to paste below after an intended change */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wt_core.h"
#include "wt_int.h"
#ifdef WT_DEVICE
#include "wt_data.h"
#endif

#ifndef WT_NODRUMS
#define WT_NODRUMS 0
#endif

static const char *const NAME[3] = {"BASIC SHP", "FOLD-SINE", "ODD-EVEN"};
/* the internal frames rc22 changed in WT-2 (-1 ends a list) */
static const int CHANGED[3][4] = {{-1, -1, -1, -1}, {11, 13, 23, -1}, {29, -1, -1, -1}};
/* FNV-1a (64 bit) of: every internal frame but the CHANGED ones (both products) */
static const uint64_t REST[3] = {0xb0552fb246f58c3eull, 0x568a27775692a959ull, 0x2d364afd6e39927dull};
/* ... of all internal frames, and of all levels: WT-1 (rc20b), then WT-2 (rc22) */
static const uint64_t FRAMES[2][3] = {{0xb0552fb246f58c3eull, 0x6503cc2c981fcf8full, 0xe5e5bb8c963639d7ull},
                                      {0xb0552fb246f58c3eull, 0x35b25eabc33cb25aull, 0xe6a2a229e04cc57aull}};
static const uint64_t LEVELS[2][3] = {{0x708791f8cdb09164ull, 0x71368141251bea96ull, 0x0a7b7354cd099888ull},
                                      {0x16dbfa9f32fec50aull, 0xbca3d1ba17b7d1dfull, 0xc45fb5c632443f45ull}};

static int checks, failed;
static void ok(int cond, const char *what, int t, double v)
{
    checks++;
    if (!cond) { failed++; printf("FAIL %s: %s (%g)\n", t >= 0 ? NAME[t] : "builder", what, v); }
}

static uint64_t fnv(uint64_t h, const int16_t *p, size_t n)       /* the samples as little-endian bytes */
{
    size_t i;
    for (i = 0; i < n; i++) {
        h = (h ^ (uint8_t)(p[i] & 255)) * 1099511628211ull;
        h = (h ^ (uint8_t)((p[i] >> 8) & 255)) * 1099511628211ull;
    }
    return h;
}

static double rmsmix(const int16_t *a, const int16_t *b, double u, int n)      /* of a, or of a crossfaded u of the way to b */
{
    double s = 0;
    int i;
    for (i = 0; i < n; i++) { double v = b ? (1 - u) * a[i] + u * b[i] : a[i]; s += v * v; }
    return sqrt(s / n) + 1e-9;
}

static double low(const double *v, int from, int to)
{
    double m = 0;
    for (; from < to; from++) if (v[from] < m) m = v[from];
    return m;
}

static int16_t fr[WT_MAXFRAMES * WT_N], mem[WT_MAXFRAMES * 1152];

#if WT_NODRUMS && !defined(WT_DEVICE)
/* The in-between frame's rules (core/wt_tables.c, spectral_mix), each on a table of two frames A and B with one frame made
 * half way between them. A frame is up to four harmonics: number, amplitude, phase in degrees (sin(k x + phase)).
 * want[]: how far each of those harmonics' phases has moved on in the in-between frame from where A has it, in degrees. The values
 * were worked out by hand from the rules and are what rc22 gives; the phases are odd numbers on purpose, so nothing sits
 * on a half-cycle boundary where the last bit of the arithmetic would decide. */
typedef struct { const char *what; int k[4]; double aa[4], ap[4], ba[4], bp[4], want[4]; } mcase;
static const mcase CASES[] = {
    /* the fundamental has changed sign, nothing else moved: the others stay put, the fundamental is a quarter turn on */
    {"a flipped fundamental", {1, 2, 3}, {1, .5, .3}, {0, 40, 109}, {1, .5, .3}, {180, 40, 109}, {-90, 0, 0}},
    /* the same, and the whole cycle 30 degrees later as well: the fundamental goes the short way (150 degrees, so 75) */
    {"a flipped fundamental in a shifted cycle", {1, 2, 3}, {1, .5, .3}, {0, 40, 109}, {1, .5, .3}, {150, 40 - 60, 109 - 90}, {75, -30, -45}},
    /* B is A 0.4 of a cycle later (its third harmonic 17 degrees off that): a shift, carried round as a moving shape
     * exactly as rc20b does (a "flip whenever it is over a quarter cycle" rule fails here) */
    {"a cycle shifted by 0.4", {1, 2, 3}, {1, .5, .3}, {0, 40, 109}, {1, .5, .3}, {-144, 40 - 288, 109 - 432 + 17}, {-72, -144, 152.5}},
    /* the fundamental alone has turned 50 degrees, under the quarter cycle: never put to the vote (as a flip the third
     * harmonic would turn less, 30 degrees against 150, and would end up half a turn from here) */
    {"a turn under a quarter cycle", {1, 3}, {1, .6}, {0, 23}, {1, .6}, {50, 23}, {25, 0}},
    /* the fundamental alone has turned 115 degrees, over the quarter cycle: put to the vote, and the fifth harmonic turns
     * less as a flip (36 degrees against 144). Neither a shift nor a flip, really: this pins the vote, not a good sound */
    {"a turn over a quarter cycle", {1, 5}, {1, .6}, {0, 23}, {1, .6}, {115.2, 23}, {57.6, 180}},
    /* either side of the quarter cycle, with a third harmonic that has moved on by itself as well. At 86 degrees there is
     * no vote (a flip would have won it); at 94 there is, and the flip wins it */
    {"just under a quarter cycle", {1, 3}, {1, .6}, {0, 23}, {1, .6}, {86, 123}, {43, 50}},
    {"just over a quarter cycle", {1, 3}, {1, .6}, {0, 23}, {1, .6}, {94, 143}, {47, -120}},
    /* the vote is weighted by what both frames have. The third harmonic says shift; the fifth says flip but is strong in
     * A only, and the eleventh says flip but is weak: the shift wins (with equal weights, or the larger, the flip would) */
    {"the vote's weights", {1, 3, 5, 11}, {1, .5, .9, .04}, {0, 23, 63, 80}, {1, .5, .05, .04}, {115.2, 23, 63, 80}, {57.6, 180, 0, 0}},
    /* a fundamental at 20 % and at 8 % of the strongest harmonic anchors the phases (B is A 57 degrees later, and the
     * fourth harmonic is carried with it); at 3 % it does not, and the fourth harmonic goes the short way */
    {"the anchor at 20 %", {1, 4}, {.2, 1}, {0, 23}, {.2, 1}, {-57, 23 - 228}, {-28.5, -114}},
    {"the anchor at 8 %", {1, 4}, {.08, 1}, {0, 23}, {.08, 1}, {-57, 23 - 228}, {-28.5, -114}},
    {"no anchor at 3 %", {1, 4}, {.03, 1}, {0, 23}, {.03, 1}, {-57, 23 - 228}, {-28.5, 66}},
    /* without an anchor a fundamental that has turned 170 degrees goes the short way like any harmonic: the fixed way
     * round is only for the exact half turn */
    {"no anchor, the fundamental 170 degrees on", {1, 4}, {.03, 1}, {0, 23}, {.03, 1}, {170, 23}, {85, 0}},
};

static void rules(int print)
{
    int c, i, n, cap = wt_cfg.morph_cap;
    wt_cfg.morph_cap = 3;                       /* two stored frames and one in-between */
    for (c = 0; c < (int)(sizeof CASES / sizeof CASES[0]); c++) {
        const mcase *m = &CASES[c];
        wt_table_t tb;
        int32_t a0[16], b0[16], a1[16], b1[16];
        for (n = 0; n < WT_N; n++) {
            double x = 2 * M_PI * n / WT_N, va = 0, vb = 0;
            for (i = 0; i < 4; i++) if (m->k[i]) {
                va += m->aa[i] * sin(m->k[i] * x + m->ap[i] * M_PI / 180);
                vb += m->ba[i] * sin(m->k[i] * x + m->bp[i] * M_PI / 180);
            }
            fr[n] = (int16_t)lround(9000 * va); fr[WT_N + n] = (int16_t)lround(9000 * vb);
        }
        if (wt_table_build_ex(&tb, "T", fr, 2, 1) || tb.nframes != 3) { printf("FAIL %s: build\n", m->what); failed++; continue; }
        wt_analyse(tb.lev[0], a0, b0, 15); wt_analyse(tb.lev[0] + WT_N, a1, b1, 15);
        for (i = 0; i < 4; i++) if (m->k[i]) {
            int k = m->k[i];
            /* sin(k x + p): a harmonic that has turned on by d has its (a, b) turned by -d */
            double d = (atan2((double)b0[k], (double)a0[k]) - atan2((double)b1[k], (double)a1[k])) * 180 / M_PI, e;
            while (d > 180) d -= 360;
            while (d <= -180) d += 360;
            e = fabs(d - m->want[i]); if (e > 180) e = 360 - e;
            if (print) printf("rule \"%s\": harmonic %d turned %+.1f degrees (want %+.1f)\n", m->what, k, d, m->want[i]);
            ok(e < 3, m->what, -1, d);
        }
        wt_table_free(&tb);
    }
    wt_cfg.morph_cap = cap;
}
#endif

int main(int argc, char **argv)
{
    int print = argc > 1 && !strcmp(argv[1], "--print"), t, f, L, k, w2 = WT_NODRUMS ? 1 : 0;
#ifndef WT_DEVICE
    wt_global_init();
#endif
    for (t = 0; t < 3; t++) {
        wt_table_t tb;
        const int16_t *src;
        int nsrc, E, nint;
        uint64_t hall = 14695981039346656037ull, hrest = hall, hlev = hall;
        double worst = 0, wl[WT_MAXLEV];
#ifdef WT_DEVICE
        static const int16_t *const FAC[3] = {wt_fac_frames_0, wt_fac_frames_1, wt_fac_frames_2};
        src = FAC[t]; nint = wt_fac_nint[t]; nsrc = wt_fac_nsrc[t]; E = wt_fac_expand[t];
#else
        nint = wt_gen_internal(t, 1, fr, &nsrc, &E); src = fr;
#endif
        for (f = 0; f < nint; f++) {
            int changed = 0;
            for (k = 0; k < 4; k++) if (CHANGED[t][k] == f) changed = 1;
            hall = fnv(hall, src + (size_t)f * WT_N, WT_N);
            if (!changed) hrest = fnv(hrest, src + (size_t)f * WT_N, WT_N);
        }
        if (wt_table_build_levels(&tb, NAME[t], src, nint, nsrc, E, 1, mem, WT_MAXFRAMES * 1152)) { printf("%s: build failed\n", NAME[t]); return 1; }
        for (L = 0; L < tb.nlev; L++) hlev = fnv(hlev, tb.lev[L], (size_t)nint << tb.lg[L]);
        /* along the crossfade between two neighbouring internal frames, against the straight line between their levels */
        for (L = 0; L < tb.nlev; L++) {
            int n = 1 << tb.lg[L], q;
            double loud = 0;
            wl[L] = 0;
            for (f = 0; f < nint; f++) { double r = rmsmix(tb.lev[L] + (size_t)f * n, NULL, 0, n); if (r > loud) loud = r; }
            for (f = 0; f + 1 < nint; f++) {
                const int16_t *a = tb.lev[L] + (size_t)f * n, *b = a + n;
                double ra = rmsmix(a, NULL, 0, n), rb = rmsmix(b, NULL, 0, n);
                if (ra < 0.01 * loud && rb < 0.01 * loud) continue;       /* both 40 dB under the level's loudest frame */
                for (q = 1; q < 16; q++) {
                    double u = q / 16.0, d = 20 * log10(rmsmix(a, b, u, n) / ((1 - u) * ra + u * rb));
                    if (d < wl[L]) wl[L] = d;
                }
            }
            if (wl[L] < worst) worst = wl[L];
        }
        if (print) printf("%s (%s%s): %d internal frames; REST 0x%016llxull FRAMES 0x%016llxull LEVELS 0x%016llxull; deepest hole between neighbours %.2f dB (levels 0-4 %.2f, top two %.2f)\n",
                          NAME[t], w2 ? "WT-2" : "WT-1",
#ifdef WT_DEVICE
                          ", device path",
#else
                          "",
#endif
                          nint, (unsigned long long)hrest, (unsigned long long)hall, (unsigned long long)hlev, worst, low(wl, 0, tb.nlev - 2), low(wl, tb.nlev - 2, tb.nlev));
        ok(hrest == REST[t], "a frame rc22 was not to change is not as in rc20b", t, 0);
        ok(hall == FRAMES[w2][t], "the internal frames are not the pinned ones", t, 0);
        ok(hlev == LEVELS[w2][t], "the levels are not the pinned ones", t, 0);
        if (w2) {
            ok(tb.nlev == 7, "the table does not have 7 levels", t, tb.nlev);
            ok(low(wl, 0, tb.nlev - 2) > -1.0, "a hole between two neighbouring internal frames, levels 0 to 4, dB", t, low(wl, 0, tb.nlev - 2));
            ok(low(wl, tb.nlev - 2, tb.nlev) > -3.5, "a hole between two neighbouring internal frames, the two top levels, dB", t, low(wl, tb.nlev - 2, tb.nlev));
        }
    }
    /* A frame that fits at full bandwidth but whose fundamental alone is taller than full scale: sin x + sin 3x / 3 peaks
     * at 0.943 of its fundamental. The top level (the fundamental only) must come out a whole sine in WT-2; WT-1 clips it. */
    {
        wt_table_t tb;
        int n, top, flat = 0, pk = 0, err = 0;
        for (n = 0; n < WT_N; n++) {
            double x = 2 * M_PI * n / WT_N;
            fr[n] = (int16_t)lround(34400.0 * (sin(x) + sin(3 * x) / 3));
        }
        if (wt_table_build_levels(&tb, "T", fr, 1, 1, 1, 0, mem, WT_MAXFRAMES * 1152)) { puts("build failed"); return 1; }
        top = tb.nlev - 1;
        for (n = 0; n < 1 << tb.lg[top]; n++) {
            int v = tb.lev[top][n], want = (int)lround(32767.0 * sin(2 * M_PI * n / (1 << tb.lg[top])));
            if (abs(v) > pk) pk = abs(v);
            if (abs(v) >= 32767) flat++;
            if (abs(v - want) > err) err = abs(v - want);
        }
        if (print) printf("builder, a fundamental of 34400: top level (%d harmonic) peak %d, %d samples at full scale, furthest from a full-scale sine %d\n", tb.H[top], pk, flat, err);
        ok(tb.H[top] == 1, "the top level is not the fundamental alone", -1, tb.H[top]);
        if (w2) {
            ok(pk >= 32760 && pk <= 32767, "the turned-down level does not peak at full scale", -1, pk);
            ok(err <= 8, "the turned-down level is not a sine", -1, err);
        } else ok(flat >= 5, "WT-1 no longer clips this level (it must stay as it was)", -1, flat);
        /* and a frame that fits is left alone: the same shape at 0.9 of full scale */
        for (n = 0; n < WT_N; n++) {
            double x = 2 * M_PI * n / WT_N;
            fr[n] = (int16_t)lround(29000.0 * (sin(x) + sin(3 * x) / 3));
        }
        wt_table_build_levels(&tb, "T", fr, 1, 1, 1, 0, mem, WT_MAXFRAMES * 1152);
        for (pk = 0, n = 0; n < 1 << tb.lg[top]; n++) if (abs(tb.lev[top][n]) > pk) pk = abs(tb.lev[top][n]);
        ok(pk > 28900 && pk < 29100, "a level that fits was changed", -1, pk);
    }
#if WT_NODRUMS && !defined(WT_DEVICE)
    rules(print);
#endif
    printf("wt_tables_test (%s%s): %d checks, %d failed\n", w2 ? "WT-2" : "WT-1",
#ifdef WT_DEVICE
           ", device path",
#else
           "",
#endif
           checks, failed);
    return failed != 0;
}
