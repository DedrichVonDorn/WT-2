/* SPDX-License-Identifier: GPL-3.0-only
 * rc32: the checks the QA agent of rc31 wrote (scratchpad/qa16/qx.c) for what fxmod_test could not see: the stages hold the knobs again after a route, a knob turned during a route, the chord scaling
 * of the modulated drive, the 2-span clamp, the glide rate, saturation at the ends of every knob, a bypassed EQ band under a route, hostile ids. Taken over unchanged apart from this header.
 *   cc -O2 -std=gnu99 -ffp-contract=off -DWT_NODRUMS=1 -Icore -o build/fxmod_qa_test tests/fxmod_qa_test.c core/wt_patch.c core/wt_tables.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_synth.c -lm */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wt_core.h"
#include "wt_patch.h"
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL: " __VA_ARGS__); printf("\n"); } } while (0)
static wt_synth_t S, R;
static wt_table_t tab[3];
static wt_sample_t smp[3];
static void tables_init(void) { wt_global_init(); wt_gen_basic_shapes(&tab[0]); wt_gen_fold_sine(&tab[1]); wt_gen_odd_even(&tab[2]); wt_gen_samples(smp); }
static void synth_fresh(wt_synth_t *s)
{
    int16_t p[P_COUNT];
    int i;
    wt_patch_values("init", p);
    wt_synth_init(s);
    for (i = 0; i < 3; i++) { wt_synth_set_table(s, i, &tab[i]); wt_synth_set_sample(s, i, &smp[i]); }
    for (i = 0; i < WT_NUSHAPE; i++) { wt_lfoshape_t sh; wt_lfoshape_default(i, &sh); wt_synth_set_shape(s, i, &sh); }
    for (i = 0; i < P_COUNT; i++) wt_synth_set_param(s, i, p[i]);
}
static int pid(const char *n) { int id = wt_param_find(n); if (id < 0) { printf("no parameter %s\n", n); exit(2); } return id; }
static void setp(wt_synth_t *s, const char *n, int v) { wt_synth_set_param(s, pid(n), v); }
static int srcid(const char *n) { int i; for (i = 0; i < S_COUNT; i++) if (!strcmp(wt_src_names[i], n)) return i; return -1; }
static void route(wt_synth_t *s, int slot, const char *src, int dst, int amt)
{
    wt_synth_set_param(s, P_MX(slot, 0), srcid(src)); wt_synth_set_param(s, P_MX(slot, 1), dst); wt_synth_set_param(s, P_MX(slot, 2), amt);
}
static void hot(wt_synth_t *s)
{
    setp(s, "A_ON", 1); setp(s, "A_LEVEL", 900); setp(s, "MASTER", 600);
    setp(s, "SYN_DIST", 2); setp(s, "SYN_DRIVE", 50); setp(s, "FX_DIST", 3); setp(s, "FX_DRIVE", 50); setp(s, "FX_COMP", 60); setp(s, "FX_VOL", 90);
    setp(s, "CH_MIX", 300); setp(s, "DL_SEND", 60); setp(s, "DL_FDBK", 50); setp(s, "DL_TIME", 2); setp(s, "DL_LEVEL", 70); setp(s, "RV_SEND", 70); setp(s, "RV_DECAY", 60); setp(s, "RV_LEVEL", 70);
    setp(s, "EQ_ON", 1); setp(s, "EQ_LOW", 60); setp(s, "EQ_LOWF", 150); setp(s, "EQ_MID", -50); setp(s, "EQ_MIDF", 1500); setp(s, "EQ_HIGH", 50);
    setp(s, "CLIP_TYPE", 3); setp(s, "CLIP_DRIVE", WT_CLIP_DRIVE0 + 10); setp(s, "CLIP_MIX", WT_CLIP_MIX0 + 80);
}
static void run(wt_synth_t *s, int blocks, int16_t *out)
{
    int b;
    for (b = 0; b < blocks; b++) wt_synth_render(s, out ? out + b * 128 : (int16_t[128]){0}, 64);
}
static int maxdiff(const int16_t *a, const int16_t *b, int n) { int i, m = 0; for (i = 0; i < n; i++) { int d = abs(a[i] - b[i]); if (d > m) m = d; } return m; }
static int peak(const int16_t *a, int n) { int i, m = 0; for (i = 0; i < n; i++) if (abs(a[i]) > m) m = abs(a[i]); return m; }
static const char *const ND[D_NFXM] = {
    "SYN_DRIVE", "FX_DRIVE", "FX_COMP", "FX_VOL", "SYN_LEVEL", "DIST_THR", "CH_RATE", "CH_DEPTH", "DL_FDBK", "DL_TONE", "DL_LEVEL", "DL_HPF", "DL_WEAR",
    "RV_DECAY", "RV_TONE", "RV_HPF", "RV_LEVEL", "RV_HICUT", "RV_PREDLY", "RV_LCUT", "EQ_LOW", "EQ_MID", "EQ_HIGH", "EQ_LOWF", "EQ_MIDF", "EQ_HIGHF", "EQ_Q",
    "CLIP_DRIVE", "CLIP_THR", "CLIP_MIX", "CLIP_OUT"};

/* the stage state a knob decides: after a route ends the effects hold exactly what a never-routed synth holds */
static int fx_params_equal(const wt_synth_t *a, const wt_synth_t *b, char *why)
{
    const fxbus_t *x = &a->fx, *y = &b->fx;
#define FB(m) if (memcmp(&x->m, &y->m, 5 * sizeof(float))) { snprintf(why, 64, "%s", #m); return 0; }
#define F(m) if (memcmp(&x->m, &y->m, sizeof x->m)) { snprintf(why, 64, "%s", #m); return 0; }
    F(rv_decay) F(rv_tone) F(rv_level) FB(rv_hp) F(dl_fdbk) F(dl_tone) F(dl_level) FB(dl_hp) F(wear) F(drive) F(volume) F(comp) F(c_thr) F(c_slope) F(c_makeup) F(c_atk) F(c_rel)
    F(rv_lc_hz) F(rv_g) F(rv_apg) F(rv_damp) F(hc_at) F(pl_tgt) F(pots) F(dl_div) F(dist_mode)
#undef F
    return 1;
}
static void t_restore(void)
{
    int k;
    for (k = 0; k < D_NFXM; k++) {
        char why[64] = "";
        int b;
        synth_fresh(&S); hot(&S); synth_fresh(&R); hot(&R);
        wt_synth_note_on(&S, 52, 100); wt_synth_note_on(&R, 52, 100);
        route(&S, 0, "MAC1", D_FXM0 + k, 1000); setp(&S, "MACRO1", 1000);
        run(&S, 60, NULL); run(&R, 60, NULL);
        setp(&S, "MACRO1", 0); route(&S, 0, "NONE", 0, 0);
        for (b = 0; b < 100; b++) { wt_synth_render(&S, (int16_t[128]){0}, 64); wt_synth_render(&R, (int16_t[128]){0}, 64); }
        CHECK(fx_params_equal(&S, &R, why), "%s: after the route ends the stage does not hold the knob's value (%s differs)", ND[k], why);
        CHECK(!S.fxm_live, "%s: still live", ND[k]);
        /* a knob turned during a route */
        synth_fresh(&S); hot(&S); synth_fresh(&R); hot(&R);
        wt_synth_note_on(&S, 52, 100); wt_synth_note_on(&R, 52, 100);
        route(&S, 0, "MAC1", D_FXM0 + k, 700); setp(&S, "MACRO1", 1000);
        run(&S, 30, NULL); run(&R, 30, NULL);
        setp(&S, "FX_DRIVE", 33); setp(&R, "FX_DRIVE", 33); setp(&S, "FX_COMP", 44); setp(&R, "FX_COMP", 44); setp(&S, "DL_FDBK", 31); setp(&R, "DL_FDBK", 31);
        setp(&S, "RV_DECAY", 90); setp(&R, "RV_DECAY", 90); setp(&S, "RV_LEVEL", 40); setp(&R, "RV_LEVEL", 40); setp(&S, "DL_TONE", 20); setp(&R, "DL_TONE", 20);
        run(&S, 30, NULL); run(&R, 30, NULL);
        route(&S, 0, "NONE", 0, 0); setp(&S, "MACRO1", 0);
        for (b = 0; b < 100; b++) { wt_synth_render(&S, (int16_t[128]){0}, 64); wt_synth_render(&R, (int16_t[128]){0}, 64); }
        CHECK(fx_params_equal(&S, &R, why), "%s: a knob turned during a route is not what the stage holds afterwards (%s differs)", ND[k], why);
    }
}
static int16_t o1[400 * 128], o2[400 * 128];
/* modulation of zero effect (tiny amount) must stay close to the plain knob sound, also with a chord (the drive's chord scaling) */
static void t_chord_scale(void)
{
    static const int notes[6] = {40, 47, 52, 59, 64, 71};
    int k, d, i;
    for (d = 0; d < 2; d++) {
        for (k = 0; k < 2; k++) synth_fresh(k ? &S : &R);
        hot(&S); hot(&R);
        setp(&S, "SYN_LEVEL", 1000); setp(&R, "SYN_LEVEL", 1000);
        if (d == 0) { setp(&S, "FX_DIST", 0); setp(&R, "FX_DIST", 0); }
        for (i = 0; i < 6; i++) { wt_synth_note_on(&S, notes[i], 120); wt_synth_note_on(&R, notes[i], 120); }
        route(&S, 0, "MAC1", d == 0 ? D_SYN_DRIVE : D_FX_DRIVE, 8); setp(&S, "MACRO1", 1000);      /* about +1 pot step of 127 */
        run(&S, 200, o1); run(&R, 200, o2);
        CHECK(peak(o1 + 100 * 128, 100 * 128) <= peak(o2 + 100 * 128, 100 * 128) * 1.05 + 20, "%s with a 6-note chord and a tiny modulation: peak %d against the knob's %d",
              d == 0 ? "SYN_DRIVE" : "FX_DRIVE", peak(o1 + 100 * 128, 100 * 128), peak(o2 + 100 * 128, 100 * 128));
        printf("  chord %s tiny route: peak %d (knob %d) max diff %d\n", d == 0 ? "SYN_DRIVE" : "FX_DRIVE", peak(o1 + 100 * 128, 100 * 128), peak(o2 + 100 * 128, 100 * 128), maxdiff(o1 + 100 * 128, o2 + 100 * 128, 100 * 128));
        CHECK(maxdiff(o1 + 100 * 128, o2 + 100 * 128, 100 * 128) < 3000, "%s tiny route with a chord is far from the knob's sound (%d)", d == 0 ? "SYN_DRIVE" : "FX_DRIVE", maxdiff(o1 + 100 * 128, o2 + 100 * 128, 100 * 128));
    }
}
static void t_tick(void)
{
    int16_t b[32];
    float c1, tg;
    int k = D_FX_VOL - D_FXM0;
    synth_fresh(&S); hot(&S); route(&S, 0, "MAC1", D_FX_VOL, 500); setp(&S, "MACRO1", 1000);
    wt_synth_render(&S, b, 16);                                   /* exactly one control block */
    c1 = S.fxm_cur[k]; tg = S.fxm_tgt[k];
    CHECK(tg > 60.0f && fabsf(c1 - 0.08f * tg) < 0.001f * tg, "one control block moves the destination by 8%% of its distance (cur %g, target %g)", c1, tg);
    CHECK(fabsf(tg - 499.0f * 127.0f / 1000.0f) < 0.6f, "macro 1000 x amount 500 targets %g of the span 127 (want about 63.4)", tg);
    wt_synth_render(&S, b, 16);
    CHECK(fabsf(S.fxm_cur[k] - (c1 + (tg - c1) * 0.08f)) < 0.001f * tg, "the second block moves it 8%% again (%g)", S.fxm_cur[k]);
    {   /* the sum of the routes is held to +-2 spans */
        int i;
        synth_fresh(&S); hot(&S); setp(&S, "MACRO1", 1000);
        for (i = 0; i < 8; i++) route(&S, i, "MAC1", D_FX_VOL, 1000);
        wt_synth_render(&S, b, 16);
        CHECK(S.fxm_tgt[k] <= 2000.0f * 127.0f * 0.001f + 0.01f, "the target is held to 2 spans (%g)", S.fxm_tgt[k]);
    }
}
static void t_thr_eqbypass(void)
{
    int i;
    /* DIST_THR modulation in the Clip shape moves the sound */
    synth_fresh(&S); hot(&S); synth_fresh(&R); hot(&R);
    setp(&S, "SYN_DIST", WT_DIST_CLIP); setp(&R, "SYN_DIST", WT_DIST_CLIP); setp(&S, "DIST_THR", 0); setp(&R, "DIST_THR", 0); setp(&S, "SYN_DRIVE", 20); setp(&R, "SYN_DRIVE", 20);
    wt_synth_note_on(&S, 52, 120); wt_synth_note_on(&R, 52, 120);
    route(&S, 0, "MAC1", D_DIST_THR, -800); setp(&S, "MACRO1", 1000);
    run(&S, 100, o1); run(&R, 100, o2);
    CHECK(maxdiff(o1 + 60 * 128, o2 + 60 * 128, 40 * 128) > 200, "DIST_THR with the Clip shape: the route does not change the sound (%d)", maxdiff(o1 + 60 * 128, o2 + 60 * 128, 40 * 128));
    /* a bypassed EQ band (negative frequency) stays bypassed under a route */
    for (i = 0; i < 3; i++) {
        static const char *F[3] = {"EQ_LOWF", "EQ_MIDF", "EQ_HIGHF"}; static const int V[3] = {-150, -1500, -6000}; static const int D[3] = {D_EQ_LOWF, D_EQ_MIDF, D_EQ_HIGHF};
        synth_fresh(&S); hot(&S); synth_fresh(&R); hot(&R);
        setp(&S, F[i], V[i]); setp(&R, F[i], V[i]);
        wt_synth_note_on(&S, 52, 100); wt_synth_note_on(&R, 52, 100);
        route(&S, 0, "MAC1", D[i], 900); setp(&S, "MACRO1", 1000);
        run(&S, 100, o1); run(&R, 100, o2);
        CHECK(maxdiff(o1, o2, 100 * 128) <= 2, "%s bypassed (negative): a route un-bypassed the band (diff %d)", F[i], maxdiff(o1, o2, 100 * 128));
    }
}
/* saturation: a knob at its top with a route pushing up (or at its bottom, pushing down) is the knob alone: the destination never goes beyond its range */
static void t_saturate(void)
{
    static const struct { const char *par; int lo, hi; } P[D_NFXM] = {
        {"SYN_DRIVE", 0, 127}, {"FX_DRIVE", 0, 127}, {"FX_COMP", 0, 127}, {"FX_VOL", 0, 127}, {"SYN_LEVEL", 0, 1000}, {"DIST_THR", -48, 0}, {"CH_RATE", 0, 1000}, {"CH_DEPTH", 0, 1000},
        {"DL_FDBK", 0, 127}, {"DL_TONE", 0, 127}, {"DL_LEVEL", 0, 127}, {"DL_HPF", 0, 127}, {"DL_WEAR", 0, 127}, {"RV_DECAY", 0, 127}, {"RV_TONE", 0, 127}, {"RV_HPF", 0, 127}, {"RV_LEVEL", 0, 127},
        {"*HC", 0, 127}, {"*PRE", 0, 200}, {"*LCUT", 0, WT_RV_LCUT_SPAN}, {"EQ_LOW", -120, 120}, {"EQ_MID", -120, 120}, {"EQ_HIGH", -120, 120}, {"EQ_LOWF", 40, 400}, {"EQ_MIDF", 200, 8000}, {"EQ_HIGHF", 2000, 12000}, {"EQ_Q", 3, 40},
        {"CLIP_DRIVE", WT_CLIP_DRIVE0, WT_CLIP_DRIVE0 + 48}, {"CLIP_THR", WT_CLIP_THR0 - 48, WT_CLIP_THR0}, {"CLIP_MIX", WT_CLIP_MIX0, WT_CLIP_MIX0 + 100}, {"CLIP_OUT", WT_CLIP_OUT0 - 48, WT_CLIP_OUT0 + 12}};
    int k, side;
    for (k = 0; k < D_NFXM; k++) for (side = 0; side < 2; side++) {
        wt_synth_t *s2[2] = {&S, &R};
        int v = side ? P[k].lo : P[k].hi, j, md;
        for (j = 0; j < 2; j++) {
            wt_synth_t *s = s2[j];
            synth_fresh(s); hot(s);
            if (!strcmp(P[k].par, "*HC")) setp(s, "RV_PRE", wt_rv_pack(0, v));
            else if (!strcmp(P[k].par, "*PRE")) setp(s, "RV_PRE", wt_rv_pack(v, 0));
            else if (!strcmp(P[k].par, "*LCUT")) setp(s, "RV_LCUT", WT_RV_LCUT_OFF + v);
            else setp(s, P[k].par, v);
            wt_synth_note_on(s, 52, 100);
        }
        route(&S, 0, "MAC1", D_FXM0 + k, side ? -1000 : 1000); route(&S, 1, "MAC1", D_FXM0 + k, side ? -1000 : 1000); setp(&S, "MACRO1", 1000);
        run(&S, 150, o1); run(&R, 150, o2);
        md = maxdiff(o1, o2, 150 * 128);
        CHECK(md <= 3, "%s pushed past its %s: the sound differs from the knob alone by %d", ND[k], side ? "bottom" : "top", md);
    }
}
/* the effect of an out-of-range / hostile id / source never reaches memory outside the arrays: only the effect is audited (ASan build) */
static void t_hostile(void)
{
    int i, id;
    synth_fresh(&S); hot(&S);
    wt_synth_note_on(&S, 52, 100);
    for (id = -70000; id <= 70000; id += 977) {
        for (i = 0; i < 8; i++) { wt_synth_set_param(&S, P_MX(i, 0), id % 21); wt_synth_set_param(&S, P_MX(i, 1), id); wt_synth_set_param(&S, P_MX(i, 2), (id % 2001)); }
        wt_synth_render(&S, (int16_t[128]){0}, 64);
    }
    for (id = 0; id < 8; id++) CHECK(S.p[P_MX(id, 1)] >= 0 && S.p[P_MX(id, 1)] <= 62, "stored destination %d", S.p[P_MX(id, 1)]);
}
/* a route that starts moving a drive under a chord: the knob path truncates the chord-scaled drive to a whole pot step, the modulated path reads between steps. Is the switch audible as a step? */
static int maxstep(const int16_t *a, int n) { int i, m = 0; for (i = 4; i < n; i++) { int d = abs(a[i] - a[i - 2]); if (d > m) m = d; } return m; }
static void t_activation(void)
{
    static const int notes[6] = {40, 47, 52, 59, 64, 71};
    int nn, d;
    for (d = 0; d < 2; d++) for (nn = 1; nn <= 6; nn += 5) {
        int i, s1, s2;
        synth_fresh(&S); hot(&S); synth_fresh(&R); hot(&R);
        setp(&S, "A_LEVEL", 600); setp(&R, "A_LEVEL", 600);
        setp(&S, "SYN_DRIVE", 80); setp(&R, "SYN_DRIVE", 80); setp(&S, "FX_DRIVE", 80); setp(&R, "FX_DRIVE", 80);
        if (d == 0) { setp(&S, "FX_DIST", 0); setp(&R, "FX_DIST", 0); } else { setp(&S, "SYN_DIST", 0); setp(&R, "SYN_DIST", 0); }
        for (i = 0; i < nn; i++) { wt_synth_note_on(&S, notes[i], 100); wt_synth_note_on(&R, notes[i], 100); }
        route(&S, 0, "MAC1", d == 0 ? D_SYN_DRIVE : D_FX_DRIVE, 12);               /* one pot step of 127 at most */
        run(&S, 60, o1); run(&R, 60, o2);
        wt_synth_set_param(&S, P_MAC0, 1000);                                        /* the route starts to move */
        run(&S, 40, o1 + 60 * 128); run(&R, 40, o2 + 60 * 128);
        s1 = maxstep(o1 + 60 * 128, 40 * 128); s2 = maxstep(o2 + 60 * 128, 40 * 128);
        printf("  activation %s, %d note(s): biggest step with the route starting %d, without a route %d\n", d == 0 ? "SYN_DRIVE" : "FX_DRIVE", nn, s1, s2);
        CHECK(s1 <= s2 * 2 + 300, "%s, %d notes: the route starting makes a step of %d (no route: %d)", d == 0 ? "SYN_DRIVE" : "FX_DRIVE", nn, s1, s2);
    }
}
static void t_more(void)
{
    int16_t b[128];
    int k, i;
    /* idle: with no route nothing runs (white box: a stale offset left with the flag down is not touched); amount 0 is no route */
    synth_fresh(&S); hot(&S);
    wt_synth_render(&S, b, 64);
    CHECK(!S.fxm_live && S.fxm_idle, "no route: asleep (live %d idle %d)", S.fxm_live, S.fxm_idle);
    S.fxm_cur[3] = 5.0f;
    wt_synth_render(&S, b, 64);
    CHECK(S.fxm_cur[3] == 5.0f, "no route: the glide code ran (cur moved to %g)", S.fxm_cur[3]);
    route(&S, 0, "MAC1", D_FX_VOL, 0);
    wt_synth_render(&S, b, 64);
    CHECK(!S.fxm_live, "a route with amount 0 woke the effects destinations");
    route(&S, 0, "MAC1", 17, 500);                               /* a voice destination: not ours */
    wt_synth_render(&S, b, 64);
    CHECK(!S.fxm_live, "a route to a voice destination woke the effects destinations");
    route(&S, 0, "MAC1", D_FX_VOL, 500); setp(&S, "MACRO1", 1000);
    wt_synth_render(&S, b, 64);
    CHECK(S.fxm_live && S.fxm_cur[3] != 5.0f, "a route does not wake them");
    /* glide rate over a whole 64-frame chunk: 4 control blocks of 8% */
    synth_fresh(&S); hot(&S); route(&S, 0, "MAC1", D_FX_VOL, 1000); setp(&S, "MACRO1", 1000);
    wt_synth_render(&S, b, 64);
    {   float tg = S.fxm_tgt[3], want = tg * (1.0f - powf(0.92f, 4.0f));
        CHECK(fabsf(S.fxm_cur[3] - want) < 0.002f * tg, "4 control blocks: cur %g, want %g", S.fxm_cur[3], want); }
    /* the same value set on a knob during a route: the stage goes back to the modulated value */
    synth_fresh(&S); hot(&S); route(&S, 0, "MAC1", D_FX_DRIVE, 600); setp(&S, "MACRO1", 1000);
    wt_synth_note_on(&S, 52, 100);
    for (i = 0; i < 40; i++) wt_synth_render(&S, b, 64);
    {   float before = S.fx.drive;
        setp(&S, "FX_DRIVE", 50);                                /* the value it already has */
        wt_synth_render(&S, b, 64);
        CHECK(S.fx.drive == before, "the same knob value set during a route: drive %g, was %g", S.fx.drive, before); }
    /* the synth distortion's shaper is the knob's again when the route ends (no stale modulated shape) */
    synth_fresh(&S); hot(&S); synth_fresh(&R); hot(&R);
    wt_synth_note_on(&S, 52, 100); wt_synth_note_on(&R, 52, 100);
    route(&S, 0, "MAC1", D_SYN_DRIVE, 700); setp(&S, "MACRO1", 1000);
    for (i = 0; i < 60; i++) { wt_synth_render(&S, b, 64); wt_synth_render(&R, b, 64); }
    setp(&S, "MACRO1", 0); route(&S, 0, "NONE", 0, 0);
    for (i = 0; i < 100; i++) { wt_synth_render(&S, b, 64); wt_synth_render(&R, b, 64); }
    CHECK(!memcmp(&S.sdist[0].sh, &R.sdist[0].sh, sizeof S.sdist[0].sh), "the synth distortion's shaper is not the knob's after a route ends");
    CHECK(S.sdist[0].key == R.sdist[0].key, "the synth distortion's key after a route (%d vs %d)", S.sdist[0].key, R.sdist[0].key);
    /* span semantics: the span of a destination is its knob's whole range */
    {   static const int RNG[D_NFXM] = {127, 127, 127, 127, 1000, 48, 1000, 1000, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 200, 128, 240, 240, 240, 360, 7800, 10000, 37, 48, 48, 100, 60};
        for (k = 0; k < D_NFXM; k++) CHECK(wt_dst_span(D_FXM0 + k) == RNG[k], "%s: span %d, the knob's range %d", ND[k], wt_dst_span(D_FXM0 + k), RNG[k]);
    }
}
int main(void)
{
    tables_init();
    wt_synth_init(&S);
    synth_fresh(&S);
    t_hostile(); t_tick(); t_thr_eqbypass(); t_chord_scale(); t_restore(); t_saturate(); t_activation(); t_more();
    printf("fxmod_qa_test: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
