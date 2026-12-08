/* SPDX-License-Identifier: GPL-3.0-only */
/* WT-2 rc39: a retriggered unipolar LFO starts at its shape's lowest point (highest for down only), so the knob starts at its own value
 * (card #2468); bipolar keeps rc38's start. The Clipper runs before the effects: delay and reverb tails are not clipped (card #2494). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wt_core.h"
#include "wt_patch.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL: " __VA_ARGS__); printf("\n"); } } while (0)
static wt_table_t tab;
static wt_synth_t s;
static int16_t buf[2 * 512];

static void setup(int shape, int pol, int key)
{
    wt_synth_init(&s);
    wt_synth_set_table(&s, 0, &tab);
    wt_synth_set_param(&s, P_OSC(0, O_TABLE), 0);
    wt_synth_set_param(&s, P_LFO(0, 0), shape);
    wt_synth_set_param(&s, P_LFO(0, 1), 600);
    wt_synth_set_param(&s, P_LFO1_POL, pol);
    wt_synth_set_param(&s, P_LFO1_KEY, key);
}
static int first_out(int shape, int pol)
{
    setup(shape, pol, 1);
    wt_synth_render(&s, buf, 160);                    /* let it run somewhere else first */
    wt_synth_note_on(&s, 60, 100);
    wt_synth_render(&s, buf, WT_CTL);
    return s.lfo_val[0];
}
static int peak(int fx)
{
    int i, b, pk = 0;
    wt_synth_init(&s);
    wt_synth_set_table(&s, 0, &tab);
    wt_synth_set_param(&s, P_OSC(0, O_TABLE), 0); wt_synth_set_param(&s, P_OSC(0, O_ON), 1); wt_synth_set_param(&s, P_OSC(1, O_ON), 0);
    wt_synth_set_param(&s, P_F_TYPE, 0);
    wt_synth_set_param(&s, P_CLIP_TYPE, WT_CLIP_TYPE0 + 1);           /* Hard */
    wt_synth_set_param(&s, P_CLIP_THR, WT_CLIP_THR0 - 24);            /* -12 dB */
    wt_synth_set_param(&s, P_CLIP_DRIVE, WT_CLIP_DRIVE0 + 24);        /* +12 dB */
    wt_synth_set_param(&s, P_FX_RVSEND, fx ? 127 : 0);
    wt_synth_set_param(&s, P_FX_DLSEND, fx ? 127 : 0);
    wt_synth_note_on(&s, 48, 127); wt_synth_note_on(&s, 55, 127);
    for (b = 0; b < 400; b++) {
        wt_synth_render(&s, buf, 256);
        if (b > 40) for (i = 0; i < 512; i++) { int a = abs(buf[i]); if (a > pk) pk = a; }
    }
    return pk;
}
int main(void)
{
    int sh, pol, p0, p1;
    wt_global_init();
    wt_gen_saw(&tab);
    for (pol = 1; pol <= 2; pol++)
        for (sh = 0; sh <= 6; sh++) {
            int v;
            if (sh == 4 || sh == 5) continue;                       /* random: no fixed lowest point */
            v = first_out(sh, pol);
            CHECK(abs(v) <= 1, "retrig pol %d shape %d: first output %d, want 0 (the knob value)", pol, sh, v);
        }
    for (sh = WT_FIXSHAPE0; sh < WT_FIXSHAPE0 + WT_NFIXSHAPE; sh++)
        for (pol = 1; pol <= 2; pol++) {
            const int16_t *tb = wt_lfofix_table(sh - WT_FIXSHAPE0); int k, m = tb[0], v, want;
            for (k = 1; k < WT_LTAB; k++) if (pol == 1 ? tb[k] < m : tb[k] > m) m = tb[k];
            want = pol == 1 ? (m + 32767) >> 1 : (m - 32767) >> 1;
            v = first_out(sh, pol);
            CHECK(v == want, "built-in shape %d pol %d: first output %d, want the extreme %d", sh, pol, v, want);
        }
    setup(0, 0, 1); wt_synth_render(&s, buf, 160); wt_synth_note_on(&s, 60, 100); wt_synth_render(&s, buf, WT_CTL);
    CHECK(s.lfo_ph[0] != 0 && s.lfo_ph[0] < 0x10000000u, "bipolar retrig: phase 0 then one block on, as rc38 (%08x)", (unsigned)s.lfo_ph[0]);
    setup(0, 1, 0); wt_synth_render(&s, buf, 160); { uint32_t ph = s.lfo_ph[0]; wt_synth_note_on(&s, 60, 100); CHECK(s.lfo_ph[0] == ph, "free running: a note does not move the LFO"); }
    p0 = peak(0); p1 = peak(1);
    printf("clipper -12 dB: peak dry %d, with delay and reverb %d\n", p0, p1);
    CHECK(p0 <= 8400, "the Clipper holds the dry signal near -12 dB (%d)", p0);
    CHECK(p1 > p0 + 500, "delay and reverb come after the Clipper: their tails add above its ceiling (%d vs %d)", p1, p0);
    printf("rc39_test: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
