/* SPDX-License-Identifier: GPL-3.0-only
 * rc38 (card #2463): Smooth (wt_smooth_frames), the spectral in-between frames for the packer and the editor.
 *   cc -g -O1 -std=gnu99 -Wall -Wextra -fsanitize=address,undefined -ffp-contract=off -DWT_NODRUMS=1 -Icore -o build/wt_smooth_test tests/wt_smooth_test.c core/wt_build.c -lm
 * wt_tables.c is included, not linked, to reach expand_frames (the factory tables' in-between frames) and check Smooth gives the same. */
#ifndef WT_NODRUMS
#define WT_NODRUMS 1
#endif
#include "../core/wt_tables.c"
#include "../core/wt_int.h"
#include <stdio.h>
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL: " __VA_ARGS__); printf("\n"); } } while (0)
static void mk(int16_t *d, int kind)
{
    int n;
    for (n = 0; n < WT_N; n++) {
        double x = 2 * M_PI * n / WT_N, v;
        switch (kind) {
        case 0: v = sin(x); break;                                    /* sine */
        case 1: v = -sin(x); break;                                   /* the sine upside down */
        case 2: v = sin(2 * x); break;                                /* the octave */
        case 3: { int k; v = 0; for (k = 1; k < 40; k++) v += sin(k * x) / k; v *= 0.55; break; }   /* a saw */
        default: { int k; v = 0; for (k = 1; k < 40; k += 2) v += sin(k * x) / k; v *= 0.9; break; } /* a square */
        }
        d[n] = (int16_t)lround(28000 * v);
    }
}
static double rms(const int16_t *d) { double s = 0; int n; for (n = 0; n < WT_N; n++) s += (double)d[n] * d[n]; return sqrt(s / WT_N); }
int main(void)
{
    static int16_t src[5 * WT_N], out[64 * WT_N], ref[64 * WT_N];
    int k, f, E, ok;
    wt_table_t probe;
    for (k = 0; k < 5; k++) mk(src + k * WT_N, k == 1 ? 3 : k == 2 ? 4 : k == 3 ? 0 : k == 4 ? 2 : 0);   /* sine, saw, square, sine, octave */
    CHECK(wt_smooth_frames(src, 0, 4, out) == -1 && wt_smooth_frames(src, 2, 0, out) == -1 && wt_smooth_frames(src, 2, 65, out) == -1, "bad counts taken");
    CHECK(wt_smooth_frames(src, 5, 5, out) == 0 && !memcmp(out, src, 5 * WT_N * 2), "as many frames out as in: the frames themselves");
    CHECK(wt_smooth_frames(src, 1, 7, out) == 0 && !memcmp(out + 6 * WT_N, src, WT_N * 2), "one frame in: copies");
    /* the factory tables' in-between frames: E - 1 per gap, nout = (nsrc - 1) E + 1, exactly */
    for (E = 2, ok = 1; E <= 8; E++) {
        int nout = 4 * E + 1;
        wt_levels_layout(&probe, nout);
        expand_frames(src, 5, E, probe.H[0], ref);
        wt_smooth_frames(src, 5, nout, out);
        ok &= !memcmp(out, ref, (size_t)nout * WT_N * 2);
    }
    CHECK(ok, "Smooth with (n-1)E+1 frames is not the factory in-between frames");
    /* any count: the frames that land on a source frame are it; the ends are always the first and last frame */
    wt_smooth_frames(src, 5, 13, out);
    for (f = 0, ok = 1; f < 5; f++) ok &= !memcmp(out + (size_t)(f * 3) * WT_N, src + f * WT_N, WT_N * 2);
    CHECK(ok, "13 from 5: frames 0 3 6 9 12 are the sources");
    wt_smooth_frames(src, 5, 16, out);
    CHECK(!memcmp(out, src, WT_N * 2) && !memcmp(out + 15 * WT_N, src + 4 * WT_N, WT_N * 2), "16 from 5: ends kept");
    /* a sine and the same sine upside down: the middle frame keeps its level (a plain crossfade would be silence) */
    {   int16_t two[2 * WT_N], o3[3 * WT_N];
        mk(two, 0); mk(two + WT_N, 1);
        wt_smooth_frames(two, 2, 3, o3);
        CHECK(rms(o3 + WT_N) > 0.9 * rms(two), "sine to -sine: middle level %.0f of %.0f", rms(o3 + WT_N), rms(two));
        /* sine to its octave: the middle frame holds both, about evenly */
        {   int32_t a[8], b[8]; double m1, m2;
            mk(two + WT_N, 2); wt_smooth_frames(two, 2, 3, o3);
            wt_analyse(o3 + WT_N, a, b, 4);
            m1 = hypot(a[1], b[1]); m2 = hypot(a[2], b[2]);
            CHECK(m1 > 0.7 * m2 && m2 > 0.7 * m1, "sine to octave: middle harmonics %.0f / %.0f", m1, m2);
        }
    }
    printf("wt_smooth_test: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
