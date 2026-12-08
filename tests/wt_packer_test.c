/* SPDX-License-Identifier: GPL-3.0-only
 * The wavetable packer (core/wt_packer.c, card #1530; QA round 1): its own sin, cos, atan2 and log2 against libm, the choices it makes on frames
 * built to sit on them (how many phase bits, which strength code), and the error figure against hand-made tables and an independent sum.
 *   cc -g -O1 -std=gnu99 -Wall -Wextra -fsanitize=address,undefined -ffp-contract=off -DWT_NODRUMS=1 -Icore -o build/wt_packer_test tests/wt_packer_test.c core/wt_pack.c core/wt_tables.c core/wt_build.c -lm
 * The packer source is included, not linked, to reach its static functions. */
#ifndef WT_NODRUMS
#define WT_NODRUMS 1
#endif
#include "../core/wt_packer.c"
#include <stdio.h>
#include <stdlib.h>

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static uint32_t seed = 12345;
static double rnd(void) { seed = seed * 1664525u + 1013904223u; return seed / 4294967296.0; }

/* a frame of a few harmonics (k, amplitude, phase in degrees: x = amp sin(2 pi k n / 512 + phase)) */
static void make(int16_t *f, int nh, const int *k, const double *amp, const double *deg)
{
    int n, j;
    for (n = 0; n < WT_N; n++) {
        double v = 0;
        for (j = 0; j < nh; j++) v += amp[j] * sin(2 * M_PI * k[j] * n / WT_N + deg[j] * M_PI / 180);
        f[n] = (int16_t)lround(v);
    }
}
static int pbits(const uint8_t *fp) { return fp[1] & 15; }

int main(void)
{
#if !WT_PACKER_LIBM
    /* ---- the packer's own math against libm: the same to 1 or 2 units of the last place, over the packer's own arguments */
    {
        double ms = 0, mc = 0, ma = 0, ml = 0;
        int i, k, n;
        for (k = 1; k <= 127; k++) for (n = 0; n < WT_N; n++) {
            double w = 2 * M_PI * k * n / WT_N, s, c, d;
            pk_sincos(w, &s, &c);
            d = fabs(s - sin(w)); if (d > ms) ms = d;
            d = fabs(c - cos(w)); if (d > mc) mc = d;
        }
        for (i = 0; i < 200000; i++) {
            double w = rnd() * 1000, s, c, y = (rnd() - 0.5) * pow(10, (int)(rnd() * 12) - 6), x = (rnd() - 0.5) * pow(10, (int)(rnd() * 12) - 6), v = pow(2, (rnd() - 0.5) * 80), d;
            pk_sincos(w, &s, &c);
            d = fabs(s - sin(w)); if (d > ms) ms = d;
            d = fabs(c - cos(w)); if (d > mc) mc = d;
            d = fabs(pk_atan2(y, x) - atan2(y, x)); if (d > ma) ma = d;
            d = fabs(pk_log2(v) - log2(v)); if (d > ml) ml = d;
        }
        CHECK(ms < 3e-16 && mc < 3e-16, "sin / cos differ from libm by up to %.3g / %.3g", ms, mc);
        CHECK(ma < 8e-16, "atan2 differs from libm by up to %.3g", ma);
        CHECK(ml < 8e-16, "log2 differs from libm by up to %.3g", ml);
        /* every quadrant and the axes */
        CHECK(pk_atan2(0, 0) == 0 && fabs(pk_atan2(1, 0) - M_PI / 2) < 1e-15 && fabs(pk_atan2(-1, 0) + M_PI / 2) < 1e-15 && fabs(pk_atan2(0, -1) - M_PI) < 1e-15 && pk_atan2(0, 1) == 0, "atan2 on the axes");
        CHECK(fabs(pk_atan2(1, -1) - 3 * M_PI / 4) < 1e-15 && fabs(pk_atan2(-1, -1) + 3 * M_PI / 4) < 1e-15 && fabs(pk_atan2(-1, 1) + M_PI / 4) < 1e-15 && fabs(pk_atan2(1, 1) - M_PI / 4) < 1e-15, "atan2 in the four quadrants");
        /* log2 at and around the points where the argument is reduced (powers of two, 2^-1/2 and 2^1/2 of them) */
        {
            static const double pts[] = {1, 2, 0.5, 4, 1024, 1.0 / 1024, 0.7071067811865476, 0.7071067811865475, 0.7071067811865477, 1.4142135623730951, 0.5000000000000001, 0.9999999999999999, 1.0000000000000002, 3, 1e-9, 65535};
            double m = 0;
            for (i = 0; i < (int)(sizeof pts / sizeof *pts); i++) { double d = fabs(pk_log2(pts[i]) - log2(pts[i])); if (d > m) m = d; }
            CHECK(m < 6e-16 && pk_log2(1) == 0 && fabs(pk_log2(8) - 3) < 1e-15, "log2 at the reduction points (largest difference %.3g)", m);
        }
        /* sin / cos at the quadrant edges of the packer's argument range */
        {
            double s, c;
            pk_sincos(0, &s, &c); CHECK(s == 0 && c == 1, "sincos(0)");
            pk_sincos(M_PI / 2, &s, &c); CHECK(fabs(s - 1) < 1e-15 && fabs(c) < 1e-15, "sincos(pi/2)");
            pk_sincos(797.0, &s, &c); CHECK(fabs(s - sin(797.0)) < 3e-16 && fabs(c - cos(797.0)) < 3e-16, "sincos(797), the largest argument the packer gives");
        }
    }
#endif

    /* ---- choices on frames built to sit on a boundary */
    {
        int16_t f[WT_N];
        uint8_t fp[600];
        int k1[2] = {1, 3};
        double amp[2] = {10000, 0}, deg[2] = {0, 0};
        int nb;
        /* the phase of the one harmonic is d degrees from a multiple of 90: it needs more bits when it is more than 0.2 degrees from every code of fewer bits */
        amp[1] = 0;
        for (nb = 0; nb < 3; nb++) {
            static const double d[3] = {0.1, 0.19, 0.3};
            static const int want[3] = {0, 0, 8};
            deg[0] = d[nb];
            make(f, 1, k1, amp, deg);
            wt_packer_frame(f, fp, 8, 8);
            CHECK(pbits(fp) == want[nb], "a harmonic %.2f degrees off a whole turn: %d phase bits (wanted %d)", d[nb], pbits(fp), want[nb]);
        }
        deg[0] = 0.21;
        make(f, 1, k1, amp, deg);
        wt_packer_frame(f, fp, 8, 8);
        CHECK(pbits(fp) == 8, "0.21 degrees off: all 8 phase bits (not 0)");
        /* a weak harmonic (0.5 % of the loudest) at a quarter turn counts for the phase bits; a very weak one (0.05 %) does not */
        k1[1] = 3; amp[0] = 10000; amp[1] = 50; deg[0] = 0; deg[1] = 45;
        make(f, 2, k1, amp, deg);
        wt_packer_frame(f, fp, 8, 8);
        CHECK(pbits(fp) == 3, "a harmonic of 0.5 %% of the loudest at 45 degrees makes 3 phase bits (got %d)", pbits(fp));
        amp[1] = 4;
        make(f, 2, k1, amp, deg);
        wt_packer_frame(f, fp, 8, 8);
        CHECK(pbits(fp) == 0, "a harmonic of 0.04 %% of the loudest at 45 degrees is below the audible threshold: 0 bits (got %d)", pbits(fp));
        /* strengths: M is the loudest harmonic; a harmonic half as strong is 16 sixteenths of an octave down; 8 bits are 1 step each */
        amp[0] = 8000; amp[1] = 4000; deg[0] = 0; deg[1] = 0; k1[0] = 1; k1[1] = 2;
        make(f, 2, k1, amp, deg);
        wt_packer_frame(f, fp, 8, 8);
        CHECK((fp[2] | (fp[3] << 8)) == 8000 && fp[4] == 0 && fp[5] == 16, "M and the codes (%d %d %d)", fp[2] | (fp[3] << 8), fp[4], fp[5]);
        /* a harmonic of full scale sine: M = 32767 (the int16 limit); nothing clamps below 65535 for any int16 frame */
        amp[0] = 32767; k1[0] = 5;
        make(f, 1, k1, amp, deg);
        wt_packer_frame(f, fp, 8, 8);
        CHECK((fp[2] | (fp[3] << 8)) >= 32700 && (fp[2] | (fp[3] << 8)) <= 32800, "a full-scale sine: M is about 32767 (%d)", fp[2] | (fp[3] << 8));
        { int16_t sq[WT_N]; int n; for (n = 0; n < WT_N; n++) sq[n] = (n & 16) ? 32767 : -32768;      /* the loudest harmonic an int16 frame can have is a full-scale square's first: 4 / pi of full scale */
          wt_packer_frame(sq, fp, 8, 8);
          CHECK((fp[2] | (fp[3] << 8)) > 41000 && (fp[2] | (fp[3] << 8)) < 42500, "a full-scale square: M %d is 4/pi of full scale, far below the clamp at 65535", fp[2] | (fp[3] << 8)); }
        /* the tail: a frame of nothing, of DC only, and of an impulse */
        memset(f, 0, sizeof f);
        wt_packer_frame(f, fp, 8, 8);
        CHECK(fp[0] == 0 && fp[1] == 0x80 && (fp[2] | (fp[3] << 8)) == 1, "a silent frame: no harmonics, M 1 (%d %d %d)", fp[0], fp[1], fp[2] | (fp[3] << 8));
        { int n; for (n = 0; n < WT_N; n++) f[n] = 12000;
          wt_packer_frame(f, fp, 8, 8);
          CHECK(fp[0] == 0, "DC only: no harmonics (nh %d)", fp[0]); }
        memset(f, 0, sizeof f); f[7] = 20000;
        wt_packer_frame(f, fp, 8, 8);
        CHECK(fp[0] == 127 && (fp[2] | (fp[3] << 8)) == 78, "an impulse: all 127 harmonics at the same strength, M = 2 x 20000 / 512 = 78 (nh %d, M %d)", fp[0], fp[2] | (fp[3] << 8));
    }

    /* ---- the error figure: by hand, and by an independent sum */
    {
        static int16_t A0[3 * 32], B0[3 * 32];
        wt_table_t a, b;
        int i, L;
        memset(&a, 0, sizeof a); memset(&b, 0, sizeof b);
        a.nframes = b.nframes = 3;
        for (L = 0; L < 5; L++) { a.lg[L] = b.lg[L] = 5; a.lev[L] = A0; b.lev[L] = B0; }
        for (i = 0; i < 96; i++) { A0[i] = (int16_t)((i * 211) % 997 - 400); B0[i] = A0[i]; }
        B0[40] = (int16_t)(A0[40] + 7);                                  /* frame 1, one sample 7 away: the largest difference is 49 */
        {
            double sr = 0, loud = 1e-9, want, got = wt_packer_err_db(&a, &b, 0);
            int f;
            for (f = 0; f < 3; f++) { sr = 0; for (i = 0; i < 32; i++) sr += (double)A0[f * 32 + i] * A0[f * 32 + i]; if (sr > loud) loud = sr; }
            want = 10 * log10((49 + 1e-9) / loud);
            CHECK(fabs(got - want) < 1e-9, "error figure by hand: %.9f dB, wanted %.9f", got, want);
            /* the largest difference is in the frame that differs most, and the reference is the LOUDEST frame (not the one that differs) */
            B0[70] = (int16_t)(A0[70] - 20);                             /* frame 2: 400 */
            want = 10 * log10((400 + 1e-9) / loud);
            got = wt_packer_err_db(&a, &b, 0);
            CHECK(fabs(got - want) < 1e-9, "the frame that differs most counts: %.9f dB, wanted %.9f", got, want);
            CHECK(wt_packer_err_db(&a, &a, 0) < -80 && wt_packer_err_db(&a, &a, 0) == 10 * log10(1e-9 / loud), "identical tables: the floor %.3f dB", wt_packer_err_db(&a, &a, 0));
            /* 10 log10 (a power ratio), not 20: doubling the difference's amplitude adds 6.02 dB */
            for (i = 0; i < 96; i++) B0[i] = A0[i];
            B0[40] = (int16_t)(A0[40] + 10);
            { double e1 = wt_packer_err_db(&a, &b, 0); B0[40] = (int16_t)(A0[40] + 20); CHECK(fabs(wt_packer_err_db(&a, &b, 0) - e1 - 6.0206) < 0.001, "twice the amplitude is 6.02 dB more"); }
        }
    }
    /* the figure the packer prints for real tables, against a sum made another way (integer sums, no helper) */
    {
        static int16_t fr[16 * WT_N], mem[16 * 1152];
        static uint8_t blob[8192];
        wt_table_t ref, got;
        char name[12] = "T";
        int t, f, i, L, worst_ok = 0;
        wt_global_init();
        for (t = 0; t < 12; t++) {
            int nf = 1 + (t * 5) % 16;
            for (f = 0; f < nf; f++) for (i = 0; i < WT_N; i++) {
                double v = 0; int h;
                for (h = 1; h <= 3 + t * 4; h++) v += sin(2 * M_PI * h * i / WT_N + h * h * 0.37 + f + t) / sqrt(h);
                fr[f * WT_N + i] = (int16_t)lround(v * 7000);
            }
            {
                int n = wt_packer_table(fr, nf, name, blob, 8, 8);
                CHECK(wt_pack_check(blob, n) == n, "table %d passes wt_pack_check", t);
                if (wt_table_build_ex(&ref, name, fr, nf, 0) || wt_table_build_packed(&got, blob, mem, 16 * 1152)) { CHECK(0, "build failed"); continue; }
            }
            for (L = 0; L <= 4; L += 4) {
                int64_t worst = 0, loud = 0;
                int nn = 1 << ref.lg[L];
                for (f = 0; f < ref.nframes; f++) {
                    int64_t sd = 0, sr = 0;
                    for (i = 0; i < nn; i++) { int64_t x = ref.lev[L][f * nn + i], y = got.lev[L][f * nn + i]; sd += (x - y) * (x - y); sr += x * x; }
                    if (sd > worst) worst = sd;
                    if (sr > loud) loud = sr;
                }
                { double want = 10 * log10(((double)worst + 1e-9) / ((double)loud > 1e-9 ? (double)loud : 1e-9)), have = wt_packer_err_db(&ref, &got, L);
                  CHECK(fabs(want - have) < 1e-9, "table %d level %d: error %.9f dB, independent sum %.9f", t, L, have, want);
                  if (have < -20 && have > -80) worst_ok++; }
            }
            wt_table_free(&got); wt_table_free(&ref);
        }
        CHECK(worst_ok == 24, "every packed table is between 20 and 80 dB under its source (%d of 24)", worst_ok);
    }
    printf("wt_packer_test: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
