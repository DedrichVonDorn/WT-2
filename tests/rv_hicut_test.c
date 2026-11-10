/* SPDX-License-Identifier: GPL-3.0-only
 * rc16 (card #1099): the reverb's HI CUT on the real WT_DEVICE core (no editor DSP).
 *  1. HI CUT open is bit-identical to rc15: tests/rv_hicut_golden.txt holds hashes rendered by the rc15 core (44e2985)
 *     with this same file (--write prints them; it builds against rc15, which has no HI CUT, too).
 *  2. HI CUT closed darkens the wet tail; switching it in and out does not click; open again, it leaves the path. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wt_core.h"
#include "wt_patch.h"
#include "wt_data.h"
#ifndef WT_RV_HC_SHIFT
#define wt_rv_pack(ms, hc) (WT_RV_PRE0 + (ms))        /* rc15: no HI CUT */
#endif
static wt_synth_t s;
static wt_table_t tables[3];
static int16_t memory[3][31 * 1152];
static int checks, fails;
#define CHECK(x, ...) do { checks++; if (!(x)) { fails++; printf("FAIL: " __VA_ARGS__); puts(""); } } while (0)
#define SEC 44100
static int16_t buf[2 * 2 * SEC];
static void load(const char *patch)
{
    int16_t v[P_COUNT];
    wt_synth_init(&s); wt_patch_values(patch, v);
    for (int i = 0; i < P_COUNT; i++) wt_synth_set_param(&s, i, v[i]);
    for (int i = 0; i < 3; i++) wt_synth_set_table(&s, i, &tables[i]);
    wt_synth_set_param(&s, P_CPUMODE, 0);
}
/* 2 s: a chord for 0.5 s, then its reverb tail. hc_at / hc_to: HI CUT switched at those times (-1 = never) */
static unsigned render(int hc_at1, int hc1, int hc_at2, int hc2, int pre)
{
    unsigned hash = 2166136261u;
    wt_synth_note_on(&s, 48, 95); wt_synth_note_on(&s, 55, 100); wt_synth_note_on(&s, 60, 105); wt_synth_note_on(&s, 64, 110);
    for (int t = 0; t < 2 * SEC - 255; t += 256) {
        if (t >= SEC / 2 && t < SEC / 2 + 256) wt_synth_all_off(&s);
        if (hc_at1 >= 0 && t >= hc_at1 && t < hc_at1 + 256) wt_synth_set_param(&s, P_RV_PRE, wt_rv_pack(pre, hc1));
        if (hc_at2 >= 0 && t >= hc_at2 && t < hc_at2 + 256) wt_synth_set_param(&s, P_RV_PRE, wt_rv_pack(pre, hc2));
        wt_synth_render(&s, buf + 2 * t, 256);
    }
    for (int i = 0; i < 2 * (2 * SEC - 255) / 256 * 256; i++) hash = (hash ^ (unsigned short)buf[i]) * 16777619u;
    return hash;
}
static void scene(int k, const char **name)
{
    static const char *const N[6] = {"init_classic", "init_classic_pre40", "init_hall", "init_hall_pre40", "init_cathedral_pre200", "init_old_drch10"};
    load("init");
    wt_synth_set_param(&s, P_FX_RVSEND, 110);
    wt_synth_set_param(&s, P_ENV(0, E_REL), 0);              /* the dry chord stops at the note off: the rest is the tail */
    wt_synth_set_param(&s, P_RV_SPACE, k < 2 ? 0 : k < 4 ? 7 : 10);
    wt_synth_set_param(&s, P_RV_PRE, k == 5 ? 10 : wt_rv_pack(k == 4 ? 200 : (k & 1) ? 40 : 0, 0));
    *name = N[k];
}
static double tail_hf(void)       /* third-difference energy of the tail (1.0 .. 2.0 s, left): rises as f^6, so it is the top end */
{
    double e = 0;
    for (int i = 2 * SEC; i < 2 * (2 * SEC - 256); i += 2) { double d = (double)buf[i] - 3.0 * buf[i - 2] + 3.0 * buf[i - 4] - buf[i - 6]; e += d * d; }
    return e;
}
static int max_step(int from, int to)
{
    int m = 0;
    for (int i = 2 * from + 2; i < 2 * to; i++) { int d = buf[i] - buf[i - 2]; if (d < 0) d = -d; if (d > m) m = d; }
    return m;
}
int main(int argc, char **argv)
{
    const int16_t *fr[3] = {wt_fac_frames_0, wt_fac_frames_1, wt_fac_frames_2};
    int write = argc > 1 && !strcmp(argv[1], "--write");
    for (int i = 0; i < 3; i++) wt_table_build_levels(&tables[i], "GOLDEN", fr[i], wt_fac_nint[i], wt_fac_nsrc[i], wt_fac_expand[i], 1, memory[i], 31 * 1152);
    FILE *g = write ? 0 : fopen("tests/rv_hicut_golden.txt", "r");
    if (!write) CHECK(g != 0, "open tests/rv_hicut_golden.txt");
    /* 1. open = rc15: six reverb scenes and every factory patch (its own reverb settings) */
    for (int k = 0; k < 6 + WT_NPATCHES; k++) {
        const char *name; char gn[64]; unsigned h, want = 0;
        if (k < 6) scene(k, &name); else { name = wt_patch_names[k - 6]; load(name); }
        h = render(-1, 0, -1, 0, 0);
        if (write) { printf("%s %u\n", name, h); continue; }
        CHECK(g && fscanf(g, "%63s %u", gn, &want) == 2 && !strcmp(gn, name) && want == h, "HI CUT open, %s: %u, rc15 %u", name, h, want);
#ifdef WT_RV_HC_SHIFT
        CHECK(!s.fx.hc_on, "%s: HI CUT never came into the path", name);
#endif
    }
    if (g) fclose(g);
    if (write) return 0;
#ifdef WT_RV_HC_SHIFT
    {   /* 2. closed: a darker tail */
        const char *name; double open, cut; int step_open, step_sw; unsigned h0, h1;
        scene(3, &name); h0 = render(-1, 0, -1, 0, 0); open = tail_hf(); step_open = max_step(SEC * 6 / 10, 2 * SEC - 512);
        scene(3, &name); s.p[P_RV_PRE] = 0; wt_synth_set_param(&s, P_RV_PRE, wt_rv_pack(40, 127)); h1 = render(-1, 0, -1, 0, 0); cut = tail_hf();
        CHECK(h1 != h0 && cut < open * 0.25, "HI CUT 1 kHz darkens the tail: %.3g of open", cut / open);
        printf("HI CUT 1 kHz: tail top end %.4f of open\n", cut / open);
        scene(3, &name); wt_synth_set_param(&s, P_RV_PRE, wt_rv_pack(40, 1)); render(-1, 0, -1, 0, 0);
        CHECK(tail_hf() < open && tail_hf() > open * 0.5, "HI CUT 18 kHz: a little darker (%.3g)", tail_hf() / open);
        printf("HI CUT 18 kHz: tail top end %.4f of open\n", tail_hf() / open);
        /* 3. switched in the tail: open -> 1 kHz at 0.8 s, -> open at 1.3 s; no step bigger than the open tail's */
        scene(3, &name); render(SEC * 8 / 10, 127, SEC * 13 / 10, 0, 40);
        step_sw = max_step(SEC * 6 / 10, 2 * SEC - 512);
        printf("switched open -> 1 kHz -> open in the tail: largest step %d (open %d)\n", step_sw, step_open);
        CHECK(step_sw <= step_open + 8, "no click switching HI CUT: largest step %d, open %d", step_sw, step_open);
        CHECK(!s.fx.hc_on, "open again: HI CUT left the path");
        /* 4. a sweep every block, both ways, during the chord */
        scene(2, &name); {
            int m0, m1;
            render(-1, 0, -1, 0, 0); m0 = max_step(0, 2 * SEC - 512);
            scene(2, &name);
            wt_synth_note_on(&s, 48, 95); wt_synth_note_on(&s, 55, 100); wt_synth_note_on(&s, 60, 105); wt_synth_note_on(&s, 64, 110);
            for (int t = 0; t < 2 * SEC - 255; t += 256) {
                int ph = (t / 256) % 64, hc = ph < 32 ? ph * 4 : (63 - ph) * 4;
                if (t >= SEC / 2 && t < SEC / 2 + 256) wt_synth_all_off(&s);
                wt_synth_set_param(&s, P_RV_PRE, wt_rv_pack(0, hc > 127 ? 127 : hc));
                wt_synth_render(&s, buf + 2 * t, 256);
            }
            m1 = max_step(0, 2 * SEC - 512);
            printf("swept every block: largest step %d (open %d)\n", m1, m0);
            CHECK(m1 <= m0 + 8, "HI CUT swept every block: largest step %d, open %d", m1, m0);
        }
        /* 5. the old drum-channel words never turn it on */
        for (int w = 0; w <= WT_RV_PRE0 + WT_RV_PRE_MAX; w++) { wt_synth_set_param(&s, P_RV_PRE, w); if (s.fx.hc_open == 0) break; }
        CHECK(s.fx.hc_open, "every rc15 word (0..217) keeps HI CUT open");
    }
#endif
    printf("rv_hicut_test: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
