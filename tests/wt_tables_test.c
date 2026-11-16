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
 *   - WT-2: no hole between neighbouring internal frames. Half way between two of them the level is within 1 dB of the
 *     mean of the two (up to rc21 FOLD-SINE was as much as 18.4 dB down there, around WT POS 40 %)
 *   - WT-2: a level whose peak would pass full scale is turned down, not clipped (WT-1 clips, as it always has)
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
                                      {0xb0552fb246f58c3eull, 0x12760f3684dcde14ull, 0xe6a2a229e04cc57aull}};
static const uint64_t LEVELS[2][3] = {{0x708791f8cdb09164ull, 0x71368141251bea96ull, 0x0a7b7354cd099888ull},
                                      {0x16dbfa9f32fec50aull, 0x167ea1b455a2cc88ull, 0xc45fb5c632443f45ull}};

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

static double rms(const int16_t *a, const int16_t *b)             /* of a, or of the mean of a and b */
{
    double s = 0;
    int n;
    for (n = 0; n < WT_N; n++) { double v = b ? 0.5 * (a[n] + b[n]) : a[n]; s += v * v; }
    return sqrt(s / WT_N);
}

static int16_t fr[WT_MAXFRAMES * WT_N], mem[WT_MAXFRAMES * 1152];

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
        double worst = 0;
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
        /* half way between two neighbouring internal frames (level 0 is what low notes play), against the mean of the two */
        for (f = 0; f + 1 < nint; f++) {
            const int16_t *a = tb.lev[0] + (size_t)f * WT_N, *b = a + WT_N;
            double d = 20 * log10(rms(a, b) / (0.5 * (rms(a, NULL) + rms(b, NULL))));
            if (d < worst) worst = d;
        }
        if (print) printf("%s (%s%s): %d internal frames; REST 0x%016llxull FRAMES 0x%016llxull LEVELS 0x%016llxull; deepest hole between neighbours %.2f dB\n",
                          NAME[t], w2 ? "WT-2" : "WT-1",
#ifdef WT_DEVICE
                          ", device path",
#else
                          "",
#endif
                          nint, (unsigned long long)hrest, (unsigned long long)hall, (unsigned long long)hlev, worst);
        ok(hrest == REST[t], "a frame rc22 was not to change is not as in rc20b", t, 0);
        ok(hall == FRAMES[w2][t], "the internal frames are not the pinned ones", t, 0);
        ok(hlev == LEVELS[w2][t], "the levels are not the pinned ones", t, 0);
        if (w2) ok(worst > -1.0, "a hole between two neighbouring internal frames, dB", t, worst);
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
    printf("wt_tables_test (%s%s): %d checks, %d failed\n", w2 ? "WT-2" : "WT-1",
#ifdef WT_DEVICE
           ", device path",
#else
           "",
#endif
           checks, failed);
    return failed != 0;
}
