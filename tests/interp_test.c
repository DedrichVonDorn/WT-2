/* SPDX-License-Identifier: GPL-3.0-only
 * rc38 (card #2463): A_INTERP / B_INTERP, "Between frames" (0 Spectral, 1 Linear, 2 Step), WT-2.
 *   cc -g -O1 -std=gnu99 -fsanitize=address,undefined -ffp-contract=off -DWT_NODRUMS=1 -Icore -o build/interp_test tests/interp_test.c core/wt_patch.c core/wt_tables.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_synth.c -lm
 * Spectral is what every patch did before (the other suites' goldens hold it bit for bit); here: Linear reads only the stored frames (the
 * same as Spectral on them, not between them on a table with in-between frames, the same everywhere on a table without), Step is the
 * nearest stored frame. Also the time each mode takes (host, the device's integer path is the same code). */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include "wt_core.h"
#include "wt_patch.h"
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL: " __VA_ARGS__); printf("\n"); } } while (0)
static wt_synth_t s;
static wt_table_t tm, tp;
static uint32_t render(const wt_table_t *t, int interp, int pos, int ms)
{
    int16_t p[P_COUNT], buf[256]; uint32_t h = 2166136261u; int i, n;
    wt_synth_init(&s); wt_synth_set_table(&s, 0, t);
    wt_patch_values("init", p); for (i = 0; i < P_COUNT; i++) wt_synth_set_param(&s, i, p[i]);
    wt_synth_set_param(&s, P_OSC(0, O_TABLE), 0); wt_synth_set_param(&s, P_OSC(0, O_WTPOS), pos); wt_synth_set_param(&s, P_A_INTERP, interp);
    wt_synth_set_param(&s, P_OSC(0, O_UNI), 1);
    wt_synth_key_on(&s, 57, 100);
    for (n = 0; n < 44100 * ms / 1000; n += 128) { wt_synth_render(&s, buf, 128); for (i = 0; i < 256; i++) h = (h ^ (uint16_t)buf[i]) * 16777619u; }
    return h;
}
int main(void)
{
    static int16_t fr[4 * WT_N];
    int k, n, f;
    wt_global_init();
    wt_gen_basic_shapes(&tm);                               /* sine .. square, spectral in-between frames */
    for (f = 0; f < 4; f++) for (n = 0; n < WT_N; n++) {   /* 4 frames, no in-between ones (as the keyboard's packed tables) */
        double x = 2 * M_PI * n / WT_N, v = 0; int h;
        for (h = 1; h <= 1 + 6 * f; h++) v += sin(h * x) / h;
        fr[f * WT_N + n] = (int16_t)lround(16000 * v);
    }
    CHECK(!wt_table_build_ex(&tp, "PLAIN4", fr, 4, 0), "plain table");
    CHECK(tm.expand > 1 && tm.nsrc > 1 && tm.nframes == (tm.nsrc - 1) * tm.expand + 1, "the factory table has in-between frames (nsrc %d expand %d)", tm.nsrc, tm.expand);
    CHECK(tp.expand == 1 && tp.nsrc == 4, "the plain table has none");
    wt_param_find("MASTER");                               /* (the descriptions are made on first use) */
    CHECK(wt_param_desc[P_A_INTERP].def == WT_INTERP_SPECTRAL && wt_param_desc[P_A_INTERP].max == 2 && !strcmp(wt_param_desc[P_B_INTERP].name, "B_INTERP"), "the parameters");
    {   wt_synth_init(&s); wt_synth_set_param(&s, P_A_INTERP, 7); CHECK(s.p[P_A_INTERP] == 2, "clamped"); }
    /* on a stored frame every mode is the same */
    for (k = 0; k < tm.nsrc; k++) {
        int pos = k * 1000 / (tm.nsrc - 1);
        if (k * 1000 % (tm.nsrc - 1)) continue;
        CHECK(render(&tm, 1, pos, 60) == render(&tm, 0, pos, 60) && render(&tm, 2, pos, 60) == render(&tm, 0, pos, 60), "stored frame %d: the modes differ", k);
    }
    {   int mid = 500 / (tm.nsrc - 1);                       /* half way between the first two stored frames */
        CHECK(render(&tm, 1, mid, 60) != render(&tm, 0, mid, 60), "Linear between stored frames is not Spectral there");
        CHECK(render(&tm, 2, mid - 20, 60) == render(&tm, 0, 0, 60), "Step below half way: the first frame");
        CHECK(render(&tm, 2, mid + 20, 60) == render(&tm, 0, 1000 / (tm.nsrc - 1), 60) || (1000 % (tm.nsrc - 1)), "Step above half way: the second frame");
    }
    for (k = 0; k <= 1000; k += 125) CHECK(render(&tp, 1, k, 30) == render(&tp, 0, k, 30), "plain table: Linear = Spectral at %d", k);
    CHECK(render(&tp, 2, 500, 30) == render(&tp, 0, 667, 30) || render(&tp, 2, 500, 30) == render(&tp, 0, 333, 30), "plain table: Step at 50 %% is a stored frame");
    CHECK(render(&tp, 2, 400, 30) == render(&tp, 0, 333, 30), "plain table: Step at 40 %% is frame 2");
    /* time: 8 voices, 4 lanes, swept */
    {   const char *NM[3] = {"Spectral", "Linear", "Step"}; int m;
        for (m = 0; m < 3; m++) {
            int16_t p[P_COUNT], buf[256]; clock_t c0; double sec; int i, b;
            wt_synth_init(&s); wt_synth_set_table(&s, 0, &tm);
            wt_patch_values("init", p); for (i = 0; i < P_COUNT; i++) wt_synth_set_param(&s, i, p[i]);
            wt_synth_set_param(&s, P_A_INTERP, m); wt_synth_set_param(&s, P_OSC(0, O_UNI), 4);
            for (i = 0; i < 8; i++) wt_synth_key_on(&s, 48 + 3 * i, 100);
            c0 = clock();
            for (b = 0; b < 3000; b++) { wt_synth_set_param(&s, P_OSC(0, O_WTPOS), (b * 7) % 1001); wt_synth_render(&s, buf, 128); }
            sec = (double)(clock() - c0) / CLOCKS_PER_SEC;
            printf("  %-8s %.2f %% of realtime (host, 8 voices x 4 lanes, WT POS sweeping)\n", NM[m], 100.0 * sec / (3000.0 * 128 / 44100));
        }
    }
    printf("interp_test: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
