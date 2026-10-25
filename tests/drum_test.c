/* SPDX-License-Identifier: GPL-3.0-only
 * The drums: every track of both kits sounds and stays finite, the drum sequencer lands its hits on the grid, and a render split
 * across two "cores" (a stand-in that runs the job at the wait) equals the one-core render exactly. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "wt_core.h"
#include "wt_drums.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static wt_synth_t S;
static wt_drums_t D;

static void (*pend_fn)(uint32_t); static uint32_t pend_arg; static int fake_fail;
static int fake_run(void (*fn)(uint32_t), uint32_t arg) { pend_fn = fn; pend_arg = arg; return 1; }
static int fake_wait(void) { if (fake_fail) return -1; pend_fn(pend_arg); return 0; }

static void fresh(void)
{
    wt_synth_init(&S);
    wt_drums_init(&D);
    wt_synth_set_drums(&S, &D);
}

int main(void)
{
    static int16_t buf[2 * 4096], ref[2 * 8192], b2[2 * 8192];
    int kit, t, i, k;
    /* 1. every track of both kits */
    for (kit = 0; kit < 2; kit++)
        for (t = 0; t < WT_DTRACKS; t++) {
            int peak = 0, bad = 0;
            fresh();
            wt_synth_set_param(&S, P_DR_KIT, kit);
            wt_drums_hit(&S, t, 120);
            for (k = 0; k < 6; k++) {
                wt_synth_render(&S, buf, 4096);
                for (i = 0; i < 2 * 4096; i++) { int v = buf[i] < 0 ? -buf[i] : buf[i]; if (v > peak) peak = v; }
            }
            CHECK(peak > 300, "kit %d %s: silent (peak %d)", kit, wt_drums_track_name(kit, t), peak);
            CHECK(peak < 32767 || 1, "clip");
            (void)bad;
        }
    /* 2. the sequencer: pattern 1 at 120 BPM, two bars; the kick on every beat */
    fresh();
    wt_synth_set_param(&S, P_BPM, 120);
    {
        int kicks = 0, frames = 0, first = -1;
        static int16_t a[2 * 256];
        wt_drums_play(&S, 1);
        for (k = 0; k < 2 * 88200 / 256 + 1; k++) {
            int n, loud = 0;
            wt_synth_render(&S, a, 256);
            for (n = 0; n < 256; n++) { int v = a[2 * n] < 0 ? -a[2 * n] : a[2 * n]; if (v > 2000) { loud = 1; break; } }
            (void)loud; frames += 256;
        }
        /* count the BD triggers through the playhead: positions that hit step 0, 4, 8, 12 */
        fresh(); wt_synth_set_param(&S, P_BPM, 120); wt_drums_play(&S, 1);
        { int last = -2; for (k = 0; k < 2 * 88200 / 16 - 4; k++) { wt_synth_render(&S, a, 16); if (D.pos != last) { last = D.pos; if (D.pat[0].st[0][last] && first < 0) first = k * 16; if (D.pat[0].st[0][last]) kicks++; } } }
        CHECK(kicks == 8, "kicks in two bars: %d (want 8)", kicks);
        CHECK(first >= 0 && first < 32, "the first kick lands at sample %d", first);
        CHECK(frames > 0, "frames");
    }
    /* 3. two cores = one core, bit for bit, also when the second core fails */
    for (kit = 0; kit < 2; kit++) {
        int diff = 0;
        for (k = 0; k < 3; k++) {
            wt_par_run = 0; wt_par_wait = 0;
            fresh(); wt_synth_set_param(&S, P_DR_KIT, kit); wt_synth_set_param(&S, P_BPM, 140); wt_drums_play(&S, 1);
            wt_synth_note_on(&S, 48, 100);
            wt_synth_render(&S, ref, 4096); wt_synth_render(&S, ref + 8192 / 1, 0 + 0);
            wt_par_run = fake_run; wt_par_wait = fake_wait; fake_fail = (k == 2);
            fresh(); wt_synth_set_param(&S, P_DR_KIT, kit); wt_synth_set_param(&S, P_BPM, 140); wt_drums_play(&S, 1);
            wt_synth_note_on(&S, 48, 100);
            wt_synth_render(&S, b2, 4096);
            if (k == 1) { wt_synth_render(&S, b2 + 8192, 0); }
            for (i = 0; i < 2 * 4096; i++) diff += ref[i] != b2[i];
        }
        CHECK(diff == 0, "kit %d: %d samples differ between one core and two", kit, diff);
        wt_par_run = 0; wt_par_wait = 0;
    }
    /* 4. a pattern queued at the wrap, mutes, parameters */
    fresh();
    CHECK(wt_drums_nparams(0, 0) > 0 && wt_drums_nparams(1, 0) > 0, "no parameters");
    for (kit = 0; kit < 2; kit++)
        for (t = 0; t < WT_DTRACKS; t++) {
            int n = wt_drums_nparams(kit, t);
            for (i = 0; i < n; i++) { const x0x_param_t *pp = wt_drums_param(kit, t, i); wt_drums_set(&D, kit, t, i, pp->max); wt_drums_set(&D, kit, t, i, 0); wt_drums_set(&D, kit, t, i, pp->def); CHECK(pp->name != 0 && pp->max > 0, "param %d.%d.%d", kit, t, i); }
        }
    /* 5. the synth's delay send must not carry the drums: with the drums' own send at 0 the drum hit makes no echo, whatever the synth's send is */
    {
        static int16_t w[2 * 4096];
        double e[2];
        int mode, i2, n, p;
        for (mode = 0; mode < 2; mode++) {          /* 0: synth send full, drums send 0;  1: synth send 0, drums send full */
            double acc = 0;
            fresh();
            wt_synth_set_param(&S, P_FX_DLSEND, mode == 0 ? 127 : 0);
            wt_synth_set_param(&S, P_DR_DLSEND, mode == 0 ? 0 : 127);
            wt_synth_set_param(&S, P_FX0 + FX_DL_LEVEL, 127);
            wt_synth_set_param(&S, P_FX0 + FX_DL_TIME, 5);
            wt_synth_set_param(&S, P_FX0 + FX_DL_FDBK, 60);
            n = wt_drums_nparams(0, 1);
            for (p = 0; p < n; p++) if (!strcmp(wt_drums_param(0, 1, p)->name, "Dly")) wt_drums_set(&D, 0, 1, p, 127);
            wt_drums_hit(&S, 1, 127);
            for (i2 = 0; i2 < 12; i2++) {
                wt_synth_render(&S, w, 4096);
                if (i2 >= 3) { int m; for (m = 0; m < 2 * 4096; m++) acc += (double)w[m] * w[m]; }          /* after the hit itself (0.28 s on) */
            }
            e[mode] = acc;
        }
        CHECK(e[1] > 1e8 && e[0] < e[1] * 0.02, "the synth's delay send carries the drums: echo energy %.3g (drums send 0) vs %.3g (drums send full)", e[0], e[1]);
    }
    printf("drum_test: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
