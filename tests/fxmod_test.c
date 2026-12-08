/* SPDX-License-Identifier: GPL-3.0-only
 * WT-2 only (cards #1649, #1650, #1652, #1689): the effects destinations of the mod matrix (ids 32..62, appended after MASTER), and the wet/dry Mix
 * of the synth's distortion, the master distortion and the master compressor (wt_synth_set_xmix: not a patch value).
 *
 *   fxmod_test --golden tests/fxmod_golden.txt    the checks; old patches must render the samples the rc25c core gave (the golden file was
 *                                                 written by that core: every factory patch, a held chord, macros moving, and 300 random
 *                                                 patches whose routes use destinations 0..31 only)
 *   fxmod_test --gen                              prints the golden lines (run it against the base core only)
 *
 * Build (host path):   cc -O2 -std=gnu99 -ffp-contract=off -DWT_NODRUMS=1 -Icore -o build/fxmod_test tests/fxmod_test.c core/wt_patch.c \
 *                         core/wt_tables.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_synth.c -lm
 * Build (device path): cc -O2 -std=gnu99 -fno-builtin -ffp-contract=off -DWT_NODRUMS=1 -DWT_DEVICE=1 -Icore -Ibuild/gen_wt2 -o build/fxmod_test_dev \
 *                         tests/fxmod_test.c core/wt_synth.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_patch.c build/gen_wt2/wt_data.c
 *                      (no golden file there: the device path has its own tables; tests/cpu_bench.c --check holds its old-patch hashes)
 * rc39 (cards #2468, #2494, Manish 2026-12-08): the golden file re-written by this core (fxmod_test --gen): the Clipper now runs before the
 *   effects and a unipolar LFO retriggers at its lowest point, so 203 of the 313 lines changed on purpose (1 factory patch, sq-wub; 202 random).
 * -DFXMOD_BASE_ONLY builds only what the base core (before cards #1649 / #1650) can run, to write the golden file. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wt_core.h"
#include "wt_patch.h"
#ifdef WT_DEVICE
#include "wt_data.h"
#endif

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static wt_synth_t S;
static wt_table_t tab[3];
static wt_sample_t smp[3];
#ifdef WT_DEVICE
static int16_t tmem[3][WT_FAC_NINT * 1152];
#endif

static void tables_init(void)
{
#ifdef WT_DEVICE
    const int16_t *fr[3] = {wt_fac_frames_0, wt_fac_frames_1, wt_fac_frames_2}, *lp[3] = {wt_loop_0, wt_loop_1, wt_loop_2};
    int i;
    for (i = 0; i < 3; i++) {
        if (wt_table_build_levels(&tab[i], "T", fr[i], wt_fac_nint[i], wt_fac_nsrc[i], wt_fac_expand[i], 1, tmem[i], WT_FAC_NINT * 1152)) { puts("table build failed"); exit(2); }
        memset(&smp[i], 0, sizeof smp[i]); smp[i].d = lp[i]; smp[i].n = WT_LOOP_N;
    }
#else
    wt_global_init();
    wt_gen_basic_shapes(&tab[0]); wt_gen_fold_sine(&tab[1]); wt_gen_odd_even(&tab[2]);
    wt_gen_samples(smp);
#endif
}

static void synth_new(const int16_t *p)
{
    int i;
    wt_synth_init(&S);
    for (i = 0; i < 3; i++) { wt_synth_set_table(&S, i, &tab[i]); wt_synth_set_sample(&S, i, &smp[i]); }
    for (i = 0; i < WT_NUSHAPE; i++) { wt_lfoshape_t sh; wt_lfoshape_default(i, &sh); wt_synth_set_shape(&S, i, &sh); }
    for (i = 0; i < P_COUNT; i++) wt_synth_set_param(&S, i, p[i]);
}
static void synth_patch(const char *name)
{
    int16_t p[P_COUNT];
    if (wt_patch_values(name, p)) { printf("no patch %s\n", name); exit(2); }
    synth_new(p);
}
static int pid(const char *n) { int id = wt_param_find(n); if (id < 0) { printf("no parameter %s\n", n); exit(2); } return id; }
static void setp(const char *n, int v) { wt_synth_set_param(&S, pid(n), v); }
static int srcid(const char *n) { int i; for (i = 0; i < S_COUNT; i++) if (!strcmp(wt_src_names[i], n)) return i; return -1; }
static void route(int slot, const char *src, int dst, int amt)
{
    wt_synth_set_param(&S, P_MX(slot, 0), srcid(src));
    wt_synth_set_param(&S, P_MX(slot, 1), dst);
    wt_synth_set_param(&S, P_MX(slot, 2), amt);
}

static uint32_t fnv(uint32_t h, const int16_t *b, int n)
{
    int i;
    for (i = 0; i < n; i++) h = (h ^ (uint16_t)b[i]) * 16777619u;
    return h;
}
/* a held three-note chord, the macros and the mod wheel moving, a bend: `blocks` blocks of 64 frames; the hash of everything rendered */
static uint32_t scene(int blocks, int macros)
{
    int16_t buf[128];
    uint32_t h = 2166136261u;
    int b;
    wt_synth_note_on(&S, 52, 90); wt_synth_note_on(&S, 59, 90); wt_synth_note_on(&S, 64, 90);
    for (b = 0; b < blocks; b++) {
        if (macros) {
            int k;
            for (k = 0; k < 4; k++) wt_synth_set_param(&S, P_MAC0 + k, (b * (37 + 11 * k) + 100 * k) % 1001);
            wt_synth_modwheel(&S, (b * 3) & 127);
        }
        if (b == blocks * 2 / 3) { wt_synth_note_off(&S, 59); wt_synth_note_off(&S, 64); }
        wt_synth_render(&S, buf, 64);
        h = fnv(h, buf, 128);
    }
    return h;
}

/* ---- the golden: what the base core rendered ---- */
static uint32_t lcg_s;
static uint32_t rnd(void) { lcg_s = lcg_s * 1664525u + 1013904223u; return lcg_s >> 8; }
static void random_patch(int16_t *p, int seed, int maxdst)
{
    int i;
    lcg_s = 12345u + (uint32_t)seed * 7919u;
    for (i = 0; i < P_COUNT; i++) {
        const wt_param_desc_t *d = &wt_param_desc[i];
        int dmin = d->min, dmax = d->max, span;
        /* the three words that carry a Mix since rc32 are drawn from the range they had: 0..127, the compressor's -127..127 (the golden is the old patches') */
        if (i == wt_param_find("SYN_DRIVE") || i == wt_param_find("FX_DRIVE")) { dmin = 0; dmax = 127; }
        if (i == wt_param_find("FX_COMP")) { dmin = -127; dmax = 127; }
        if (i == P_LFO(0, 0) || i == P_LFO(1, 0)) dmax = 6 + WT_NUSHAPE;      /* rc38: LFO SHAPE grew to 24 (built-in shapes); drawn from the old 0..14 (the golden is the old patches') */
        span = dmax - dmin + 1;
        if (i >= P_FDR0 && i <= P_FDR7) { p[i] = d->def; continue; }                 /* assignments / filter 2 words: keep the defaults */
        if (i >= WT_PSTORE) { p[i] = d->def; continue; }                              /* rc38: A_INTERP / B_INTERP (WT-2's 207th, 208th): Spectral, as the golden's patches */
        if (i == P_CPUMODE || i == P_CLK_SRC || i == P_USB_AUDIO || i == P_CORE2 || i == P_SYN_MUTE || i == P_ARP_ON) { p[i] = d->def; continue; }
        p[i] = (int16_t)(dmin + (int)(rnd() % (uint32_t)span));
    }
    for (i = 0; i < 8; i++) {
        p[P_MX(i, 0)] = (int16_t)(rnd() % S_COUNT);
        p[P_MX(i, 1)] = (int16_t)(rnd() % (uint32_t)maxdst);
        p[P_MX(i, 2)] = (int16_t)((int)(rnd() % 2001) - 1000);
    }
    p[P_OSC(0, O_UNI)] = (int16_t)(1 + rnd() % 3); p[P_OSC(1, O_UNI)] = (int16_t)(1 + rnd() % 3);
    /* random but audible: a patch that is silent says nothing about the effects */
    p[P_OSC(0, O_TABLE)] = (int16_t)(rnd() % 3); p[P_OSC(1, O_TABLE)] = (int16_t)(rnd() % 3); p[P_OSC(0, O_TABLE2)] = (int16_t)(rnd() % 3); p[P_OSC(1, O_TABLE2)] = (int16_t)(rnd() % 3);
    p[P_OSC(0, O_ON)] = 1; p[P_OSC(0, O_LEVEL)] = (int16_t)(400 + rnd() % 600); p[P_MASTER] = (int16_t)(500 + rnd() % 500);
    p[P_ENV(0, E_ATK)] = (int16_t)(rnd() % 150); p[P_ENV(0, E_DLY)] = 0; p[P_ENV(0, E_SUS)] = (int16_t)(500 + rnd() % 500);
    p[P_F_CUTOFF] = (int16_t)(700 + rnd() % 650); p[P_SYN_LEVEL] = (int16_t)(500 + rnd() % 500);
    p[P_FX0 + FX_VOLUME] = (int16_t)(40 + rnd() % 88);
}
#define NRAND 300
static void golden_lines(FILE *out)
{
    int k, n = 0;
    int16_t p[P_COUNT];
    for (k = 0; k < WT_NPATCHES; k++) {
        synth_patch(wt_patch_names[k]);
        fprintf(out, "patch %s %08x\n", wt_patch_names[k], scene(600, 1));
        n++;
    }
    for (k = 0; k < NRAND; k++) {
        random_patch(p, k, 32);
        synth_new(p);
        fprintf(out, "random %d %08x\n", k, scene(100, 1));
    }
    (void)n;
}

#ifndef FXMOD_BASE_ONLY
/* peak and the largest step between neighbouring samples over `n` blocks, left channel */
typedef struct { int peak, maxstep; } wave_t;
static wave_t measure(int blocks, void (*each)(int b))
{
    int16_t buf[128];
    wave_t w = {0, 0};
    int b, i, last = 0;
    for (b = 0; b < blocks; b++) {
        if (each) each(b);
        wt_synth_render(&S, buf, 64);
        for (i = 0; i < 64; i++) {
            int a = abs(buf[2 * i]), st = abs(buf[2 * i] - last);
            if (a > w.peak) w.peak = a;
            if (b > 3 && st > w.maxstep) w.maxstep = st;
            last = buf[2 * i];
        }
    }
    return w;
}

static void all_effects_on(void)
{
    setp("SYN_DIST", 2); setp("SYN_DRIVE", 50); setp("DIST_THR", -10); setp("FX_DIST", 3); setp("FX_DRIVE", 60); setp("FX_COMP", 60);
    setp("FX_VOL", 90); setp("SYN_LEVEL", 700);
    setp("CH_MIX", 500); setp("CH_RATE", 400); setp("CH_DEPTH", 500);
    setp("DL_SEND", 70); setp("DL_FDBK", 60); setp("DL_TONE", 64); setp("DL_LEVEL", 80); setp("DL_HPF", 20); setp("DL_WEAR", 40); setp("DL_TIME", 2); setp("DL_TYPE", 1);
    setp("RV_SEND", 80); setp("RV_DECAY", 70); setp("RV_TONE", 64); setp("RV_HPF", 20); setp("RV_LEVEL", 80);
    setp("RV_PRE", wt_rv_pack(30, 40)); setp("RV_LCUT", WT_RV_LCUT_OFF + 40);
    setp("EQ_ON", 1); setp("EQ_LOW", 40); setp("EQ_LOWF", 150); setp("EQ_MID", -40); setp("EQ_MIDF", 1500); setp("EQ_Q", 12); setp("EQ_HIGH", 40); setp("EQ_HIGHF", 6000);
    setp("CLIP_TYPE", 3); setp("CLIP_DRIVE", WT_CLIP_DRIVE0 + 20); setp("CLIP_THR", WT_CLIP_THR0 - 10); setp("CLIP_MIX", WT_CLIP_MIX0 + 80); setp("CLIP_OUT", WT_CLIP_OUT0);
}

static const char *const NEWD[D_NFXM] = {
    "SYN_DRIVE", "FX_DRIVE", "FX_COMP", "FX_VOL", "SYN_LEVEL", "DIST_THR", "CH_RATE", "CH_DEPTH", "DL_FDBK", "DL_TONE", "DL_LEVEL", "DL_HPF", "DL_WEAR",
    "RV_DECAY", "RV_TONE", "RV_HPF", "RV_LEVEL", "RV_HICUT", "RV_PREDLY", "RV_LCUT", "EQ_LOW", "EQ_MID", "EQ_HIGH", "EQ_LOWF", "EQ_MIDF", "EQ_HIGHF", "EQ_Q",
    "CLIP_DRIVE", "CLIP_THR", "CLIP_MIX", "CLIP_OUT"};

static void jump_mac(int b) { if (b == 40) wt_synth_set_param(&S, P_MAC0, 1000); }
static int knob_id, knob_to;
static void jump_knob(int b) { if (b == 40) wt_synth_set_param(&S, knob_id, knob_to); }

static void test_ids(void)
{
    int k, i;
    CHECK(P_COUNT == (WT_NODRUMS ? 208 : 206), "the patch store is still 206 parameters (%d)", P_COUNT);
    CHECK(D_MASTER == 31 && D_SYN_DRIVE == 32 && D_FX_DRIVE == 33 && D_CLIP_OUT == 62 && D_COUNT == 63 && D_NFXM == 31, "ids: MASTER %d SYN_DRIVE %d FX_DRIVE %d CLIP_OUT %d count %d", D_MASTER, D_SYN_DRIVE, D_FX_DRIVE, D_CLIP_OUT, D_COUNT);
    CHECK(wt_param_desc[P_MX(0, 1)].min == 0 && wt_param_desc[P_MX(0, 1)].max == 62 && wt_param_desc[P_MX(7, 1)].max == 62, "MX_DST range 0..62");
    CHECK(!strcmp(wt_dst_names[0], "NONE") && !strcmp(wt_dst_names[D_CHMIX], "CH_MIX") && !strcmp(wt_dst_names[D_MASTER], "MASTER"), "the old names keep their numbers");
    for (k = 0; k < D_NFXM; k++) CHECK(!strcmp(wt_dst_names[D_FXM0 + k], NEWD[k]) && wt_dst_span(D_FXM0 + k) > 0, "destination %d is %s (span %d)", D_FXM0 + k, wt_dst_names[D_FXM0 + k], wt_dst_span(D_FXM0 + k));
    for (i = 0; i < D_COUNT; i++) for (k = i + 1; k < D_COUNT; k++) CHECK(strcmp(wt_dst_names[i], wt_dst_names[k]), "names %d and %d are both %s", i, k, wt_dst_names[i]);
    CHECK(wt_dst_span(D_MASTER) == 0 && wt_dst_span(D_CUTOFF) == 0 && wt_dst_span(0) == 0, "no span for a voice destination");
    {   /* the text patch loader resolves the new names; a stored id above the range clamps (the old firmware's behaviour is the same clamp to 31) */
        int16_t p[P_COUNT];
        wt_patch_values("init", p);
        synth_new(p);
        wt_synth_set_param(&S, P_MX(0, 1), 62); CHECK(S.p[P_MX(0, 1)] == 62, "62 stored");
        wt_synth_set_param(&S, P_MX(0, 1), 63); CHECK(S.p[P_MX(0, 1)] == 62, "63 clamps to the top (%d)", S.p[P_MX(0, 1)]);
        wt_synth_set_param(&S, P_MX(0, 1), -3); CHECK(S.p[P_MX(0, 1)] == 0, "negative clamps to NONE");
    }
}

/* every new destination moves the sound; amount 0 is no route at all (the same samples as no route) */
static void test_each(void)
{
    int k;
    int16_t p[P_COUNT];
    for (k = 0; k < D_NFXM; k++) {
        uint32_t h_off, h_pos, h_neg, h_zero;
        wt_patch_values("init", p);
        synth_new(p); all_effects_on(); h_off = scene(400, 0);
        synth_new(p); all_effects_on(); setp("MACRO1", 1000); route(0, "MAC1", D_FXM0 + k, 0); h_zero = scene(400, 0);
        synth_new(p); all_effects_on(); setp("MACRO1", 1000); route(0, "MAC1", D_FXM0 + k, 600); h_pos = scene(400, 0);
        synth_new(p); all_effects_on(); setp("MACRO1", 1000); route(0, "MAC1", D_FXM0 + k, -600); h_neg = scene(400, 0);
        {   /* macro 1000 with amount 0 must equal macro 0 and no route: the macro itself is not audible */
            uint32_t h_m0;
            synth_new(p); all_effects_on(); setp("MACRO1", 0); h_m0 = scene(400, 0);
            CHECK(h_zero == h_m0, "%s: amount 0 changes the sound", NEWD[k]);
        }
        CHECK(h_pos != h_off || h_neg != h_off, "%s: the route does not move the sound", NEWD[k]);
    }
}

/* the effects destinations ride every source the matrix has, the ones of the voice too (ENV 2, velocity), and a macro still moves a tail */
static void test_sources(void)
{
    uint32_t a, b, c;
    int16_t p[P_COUNT];
    wt_patch_values("init", p);
    synth_new(p); all_effects_on(); a = scene(120, 0);
    synth_new(p); all_effects_on(); route(0, "ENV2", D_FX_DRIVE, 800); setp("ENV2_ATK", 300); b = scene(120, 0);
    CHECK(a != b, "ENV2 does not reach FX_DRIVE");
    synth_new(p); all_effects_on(); route(0, "VEL", D_EQ_HIGH, 800); c = scene(120, 0);
    CHECK(a != c, "VEL does not reach EQ_HIGH");
    {   /* no voice sounding: the macro, an LFO and the mod wheel still move an effect while it rings */
        int16_t buf[128];
        uint32_t h1 = 2166136261u, h2 = 2166136261u;
        int bl;
        synth_new(p); all_effects_on(); setp("RV_SEND", 127); wt_synth_note_on(&S, 60, 100);
        for (bl = 0; bl < 30; bl++) wt_synth_render(&S, buf, 64);
        wt_synth_note_off(&S, 60);
        route(0, "MAC1", D_RV_LEVEL, -900);
        for (bl = 0; bl < 4; bl++) wt_synth_render(&S, buf, 64);
        for (bl = 0; bl < 100; bl++) { wt_synth_render(&S, buf, 64); h1 = fnv(h1, buf, 128); }
        synth_new(p); all_effects_on(); setp("RV_SEND", 127); wt_synth_note_on(&S, 60, 100);
        for (bl = 0; bl < 30; bl++) wt_synth_render(&S, buf, 64);
        wt_synth_note_off(&S, 60);
        route(0, "MAC1", D_RV_LEVEL, -900); setp("MACRO1", 1000);
        for (bl = 0; bl < 4; bl++) wt_synth_render(&S, buf, 64);
        for (bl = 0; bl < 100; bl++) { wt_synth_render(&S, buf, 64); h2 = fnv(h2, buf, 128); }
        CHECK(h1 != h2, "a macro does not move the reverb level of a tail with no voice sounding");
    }
}

/* after the route goes the glide lands on 0 and the stages hold the knobs again; the effects destinations then do no work */
static void test_sleep(void)
{
    int16_t p[P_COUNT], buf[128];
    int bl, k;
    wt_patch_values("init", p);
    synth_new(p); all_effects_on();
    setp("MACRO1", 1000); route(0, "MAC1", D_FX_DRIVE, 500); route(1, "MAC1", D_DL_FDBK, 500); route(2, "MAC1", D_RV_HICUT, 500); route(3, "MAC1", D_RV_LCUT, 500);
    wt_synth_note_on(&S, 60, 100);
    for (bl = 0; bl < 40; bl++) wt_synth_render(&S, buf, 64);
    CHECK(S.fxm_live && S.fxm_cur[D_FX_DRIVE - D_FXM0] != 0.0f, "the route runs");
    CHECK(fxbus_get(&S.fx, FX_DRIVE) == 60 || S.fxm_app[D_FX_DRIVE - D_FXM0] >= 0.0f, "drive stage held a modulated value");
    route(0, "NONE", 0, 0); route(1, "NONE", 0, 0); route(2, "NONE", 0, 0); route(3, "NONE", 0, 0);
    for (bl = 0; bl < 80; bl++) wt_synth_render(&S, buf, 64);
    for (k = 0; k < D_NFXM; k++) CHECK(S.fxm_cur[k] == 0.0f && S.fxm_app[k] < 0.0f, "destination %s did not return to the knob (%g, %g)", NEWD[k], S.fxm_cur[k], S.fxm_app[k]);
    CHECK(!S.fxm_live, "the effects destinations are asleep again");
    CHECK(fxbus_get(&S.fx, FX_DRIVE) == 60 && fxbus_get(&S.fx, FX_DL_FDBK) == 60, "the stages hold the knobs (drive %d, feedback %d)", fxbus_get(&S.fx, FX_DRIVE), fxbus_get(&S.fx, FX_DL_FDBK));
    /* a knob turned while a route runs still lands: the stage is pushed again */
    route(0, "MAC1", D_FX_DRIVE, 500);
    for (bl = 0; bl < 20; bl++) wt_synth_render(&S, buf, 64);
    setp("FX_DRIVE", 30);
    for (bl = 0; bl < 20; bl++) wt_synth_render(&S, buf, 64);
    route(0, "NONE", 0, 0);
    for (bl = 0; bl < 80; bl++) wt_synth_render(&S, buf, 64);
    CHECK(fxbus_get(&S.fx, FX_DRIVE) == 30, "a knob turned during a route is kept (%d)", fxbus_get(&S.fx, FX_DRIVE));
}

/* drive modulation: no zipper, no click, gain-safe. A macro that jumps the drive from 10 to 50 is compared with the same jump made on
 * the knob (which does click: the shaper is remade at one sample) and with the steady sound at 50 */
static void test_drive_click(void)
{
    static const struct { const char *drive, *dist; int dtype, base, d; } T[2] = {
        {"SYN_DRIVE", "SYN_DIST", 2, 10, D_SYN_DRIVE}, {"FX_DRIVE", "FX_DIST", 3, 10, D_FX_DRIVE}};
    int t;
    for (t = 0; t < 2; t++) {
        wave_t steady, mod, knob, full;
        int16_t p[P_COUNT];
        const int amt = 40 * 1000 / 127 + 1;                                        /* +40 pot steps (1000 = the whole 127) */
        wt_patch_values("init", p);
        p[P_OSC(0, O_TABLE)] = 1; p[P_OSC(0, O_WTPOS)] = 0; p[P_OSC(0, O_UNI)] = 1; p[P_OSC(0, O_DETUNE)] = 0;      /* a sine: no step of its own */
        synth_new(p); setp(T[t].dist, T[t].dtype); setp(T[t].drive, T[t].base + 40); setp("MASTER", 600);
        wt_synth_note_on(&S, 40, 100);
        steady = measure(100, NULL);
        synth_new(p); setp(T[t].dist, T[t].dtype); setp(T[t].drive, T[t].base); setp("MASTER", 600); setp("MACRO1", 0); route(0, "MAC1", T[t].d, amt);
        wt_synth_note_on(&S, 40, 100);
        mod = measure(100, jump_mac);
        synth_new(p); setp(T[t].dist, T[t].dtype); setp(T[t].drive, T[t].base); setp("MASTER", 600);
        wt_synth_note_on(&S, 40, 100);
        knob_id = pid(T[t].drive); knob_to = T[t].base + 40;
        knob = measure(100, jump_knob);
        synth_new(p); setp(T[t].dist, T[t].dtype); setp(T[t].drive, T[t].base + 127); setp("MASTER", 600);
        wt_synth_note_on(&S, 40, 100);
        full = measure(100, NULL);
        printf("  %s 10 -> 50: macro jump: biggest step %d, peak %d | the same jump on the knob: step %d, peak %d | steady at 50: step %d, peak %d (full drive peak %d)\n",
               T[t].drive, mod.maxstep, mod.peak, knob.maxstep, knob.peak, steady.maxstep, steady.peak, full.peak);
        CHECK(knob.maxstep > steady.maxstep * 2, "%s: the test cannot see a click (knob jump step %d, steady %d)", T[t].drive, knob.maxstep, steady.maxstep);
        CHECK(mod.maxstep <= steady.maxstep * 3 + 200 && mod.maxstep * 5 <= knob.maxstep, "%s: a macro jump clicks: step %d (steady %d, the knob's jump %d)", T[t].drive, mod.maxstep, steady.maxstep, knob.maxstep);
        CHECK(mod.peak <= full.peak, "%s: the modulated peak %d is over what the knob alone gives at full drive %d", T[t].drive, mod.peak, full.peak);
    }
}

/* every glide target moves once per block by a bounded step: a macro that jumps 0 to 1000 moves each destination smoothly */
static void test_glide(void)
{
    int16_t p[P_COUNT], buf[128];
    int bl, k;
    float prev[D_NFXM], big = 0.0f;
    wt_patch_values("init", p);
    synth_new(p); all_effects_on();
    for (k = 0; k < D_NFXM; k++) route(k < 8 ? k : 0, "MAC1", D_FXM0 + (k < 8 ? k : 0), 1000);
    wt_synth_note_on(&S, 60, 100);
    for (bl = 0; bl < 4; bl++) wt_synth_render(&S, buf, 64);
    for (k = 0; k < D_NFXM; k++) prev[k] = S.fxm_cur[k];
    setp("MACRO1", 1000);
    for (bl = 0; bl < 6; bl++) {
        wt_synth_render(&S, buf, 64);
        for (k = 0; k < 8; k++) {
            float step = (float)fabs((double)(S.fxm_cur[k] - prev[k])), span = (float)wt_dst_span(D_FXM0 + k);
            if (step / span > big) big = step / span;
            prev[k] = S.fxm_cur[k];
        }
    }
    printf("  glide: largest move of a destination in one chunk (64 frames) after a macro jump: %.1f %% of its range\n", (double)(big * 100.0f));
    CHECK(big < 0.5f, "a destination jumps %.2f of its range in one chunk", (double)big);
}

/* The effects destinations are updated once a chunk (the block the host renders: up to 256 frames) from the newest voice and the globals, and the effects stages run
 * over the whole chunk with the values they ended it with, so the output for ids 32..62 depends on the host's block size, as it does for the global destinations that
 * are older (CH_MIX, DL_SEND, RV_SEND, MASTER) and for every LFO-driven one. Pinned: it is a difference in how fast a route is followed, not in what it does (the same
 * scene rendered in chunks of 16 and of 256 frames has the same level and spectrum to within a few percent). docs/manual-notes.md, rc32. */
static void scene_buf(int chunk, int total, int16_t *out)
{
    int16_t buf[512];
    int done = 0, i;
    int16_t p[P_COUNT];
    wt_patch_values("pad", p);
    synth_new(p); all_effects_on();
    route(0, "ENV2", D_FX_DRIVE, 700); route(1, "LFO1", D_EQ_HIGH, 600); route(2, "MAC1", D_DL_FDBK, 500); route(3, "VEL", D_CH_DEPTH, 400); route(4, "ENV3", D_CLIP_DRIVE, 500);
    route(5, "NOTE", D_RV_LEVEL, 600); route(6, "MOD", D_SYN_DRIVE, 500);
    setp("ENV2_ATK", 300); setp("ENV3_DEC", 300); setp("MACRO1", 800); setp("LFO1_RATE", 700);
    wt_synth_modwheel(&S, 90);
    wt_synth_note_on(&S, 52, 100); wt_synth_note_on(&S, 59, 80); wt_synth_note_on(&S, 66, 120);
    while (done < total) {
        wt_synth_render(&S, buf, chunk);
        for (i = 0; i < chunk * 2; i++) out[done * 2 + i] = buf[i];
        done += chunk;
    }
}
static void test_blocksize(void)
{
    static int16_t a[16384 * 2], b[16384 * 2];
    static const int C[4] = {32, 64, 128, 256};
    double ea = 0.0;
    int k, i, pa = 0;
    scene_buf(16, 16384, a);
    for (i = 0; i < 16384 * 2; i++) { ea += (double)a[i] * a[i]; if (abs(a[i]) > pa) pa = abs(a[i]); }
    for (k = 0; k < 4; k++) {
        double eb = 0.0;
        int pb = 0;
        scene_buf(C[k], 16384, b);
        for (i = 0; i < 16384 * 2; i++) { eb += (double)b[i] * b[i]; if (abs(b[i]) > pb) pb = abs(b[i]); }
        printf("  chunks of %d frames against 16: level (rms) %.2f%%, peak %.2f%%\n", C[k], 100.0 * (sqrt(eb / ea) - 1.0), 100.0 * ((double)pb / pa - 1.0));
        CHECK(fabs(sqrt(eb / ea) - 1.0) < 0.01 && fabs((double)pb / pa - 1.0) < 0.02, "chunks of %d frames change the level of the effects destinations by more than a few percent", C[k]);
    }
}

/* #1652 QA round 1 (MAJOR): what a patch with a route to an effects destination does on an OLDER firmware / editor / plugin / app: their MX_DST range is 0..31, so id 32..62 is
 * stored as 31 = MASTER (the old clamp) and the route moves the MASTER volume. Measured here with the same route written to MASTER on this core (the code is the same): a macro at 100 %
 * with +80 % is about +12 dB louder, with -80 % it is silent at the default MASTER of 80 %. */
static int old_clamp_dst(int id) { return id < 0 ? 0 : id > 31 ? 31 : id; }
static void test_old_clamp(void)
{
    static const int MST[3] = {800, 500, 300};
    int k, m, bad = 0;
    double ups[3], downs[3];
    for (k = D_FXM0; k < D_COUNT; k++) if (old_clamp_dst(k) != D_MASTER) bad++;
    CHECK(bad == 0, "every effects destination is MASTER to an older firmware");
    for (m = 0; m < 3; m++) {
        double r[3];
        int v, i;
        static const int AMT[3] = {0, 800, -800};
        int16_t p[P_COUNT];
        wt_patch_values("init", p); p[P_MASTER] = (int16_t)MST[m];
        for (v = 0; v < 3; v++) {
            int16_t buf[128];
            double e = 0.0;
            synth_new(p); setp("MACRO1", 1000); route(0, "MAC1", old_clamp_dst(D_CLIP_OUT), AMT[v]);
            wt_synth_note_on(&S, 48, 100);
            for (k = 0; k < 150; k++) { wt_synth_render(&S, buf, 64); if (k >= 50) for (i = 0; i < 128; i++) e += (double)buf[i] * buf[i]; }
            r[v] = sqrt(e);
        }
        ups[m] = 20.0 * log10(r[1] / r[0]); downs[m] = 20.0 * log10(r[2] / r[0] + 1e-12);
    }
    printf("  an older firmware reads a route to an effects destination as MASTER; macro 100%% x +80%% / x -80%% at MASTER 80%%: %+.1f / %+.1f dB, at 50%%: %+.1f / %+.1f dB, at 30%%: %+.1f / %+.1f dB (-240 = silence)\n",
           ups[0], downs[0], ups[1], downs[1], ups[2], downs[2]);
    CHECK(ups[0] > 3.0 && ups[1] > ups[0] && ups[2] > ups[1] && ups[2] > 10.0 && downs[0] < -20.0, "the older firmware's MASTER route: louder with +80 %% (more the lower MASTER is), silent with -80 %%");
}

/* ---- card #1689: a wet/dry Mix for the synth's distortion, the master distortion and the master compressor ---- */
#define XN 160
static int16_t xbuf[XN * 128];
static void render_buf(void)
{
    int b;
    wt_synth_note_on(&S, 52, 100); wt_synth_note_on(&S, 59, 100); wt_synth_note_on(&S, 64, 100);
    for (b = 0; b < XN; b++) wt_synth_render(&S, xbuf + b * 128, 64);
}
static uint32_t buf_hash(void) { return fnv(2166136261u, xbuf, XN * 128); }
static int buf_maxdiff(const int16_t *a, const int16_t *b)
{
    int i, m = 0;
    for (i = 0; i < XN * 128; i++) { int d = abs(a[i] - b[i]); if (d > m) m = d; }
    return m;
}
static int buf_peak(const int16_t *a) { int i, m = 0; for (i = 0; i < XN * 128; i++) if (abs(a[i]) > m) m = abs(a[i]); return m; }
static int16_t xwet[XN * 128], xdry[XN * 128], xhalf[XN * 128];

static void xbase(const int16_t *p)
{
    synth_new(p);
    setp("SYN_LEVEL", 1000); setp("MASTER", 700); setp("FX_VOL", 127); setp("CH_MIX", 0); setp("RV_SEND", 0); setp("DL_SEND", 0);
    setp("EQ_ON", 0); setp("CLIP_TYPE", 1);
}
static void xsetup(int which, int on)
{
    if (which == WT_XMIX_SYN_DIST) { setp("SYN_DIST", on ? 2 : 0); setp("SYN_DRIVE", 90); }
    if (which == WT_XMIX_FX_DIST) { setp("FX_DIST", on ? 3 : 0); setp("FX_DRIVE", 90); }
    if (which == WT_XMIX_FX_COMP) { setp("FX_COMP", on ? 100 : -100); }
}
static void xsetupw(int w) { xsetup(w, 1); }
static void test_xmix(void)
{
    static const char *const NAME[3] = {"synth distortion", "master distortion", "master compressor"};
    int w, i;
    int16_t p[P_COUNT];
    wt_patch_values("init", p);
    p[P_OSC(0, O_TABLE)] = 0; p[P_OSC(0, O_WTPOS)] = 200; p[P_OSC(0, O_UNI)] = 1;
    synth_new(p);
    for (w = 0; w < WT_XMIX_COUNT; w++) CHECK(wt_synth_get_xmix(&S, w) == 1000, "%s: the default mix is 100 %% wet", NAME[w]);
    CHECK(wt_synth_get_xmix(&S, -1) == 1000 && wt_synth_get_xmix(&S, 3) == 1000, "a mix that does not exist reads 1000");
    wt_synth_set_xmix(&S, 0, 400); CHECK(wt_synth_get_xmix(&S, 0) == 400 && wt_synth_get_xmix(&S, 1) == 1000, "set and get");
    wt_synth_set_xmix(&S, 0, -50); CHECK(wt_synth_get_xmix(&S, 0) == 0, "clamps low");
    wt_synth_set_xmix(&S, 0, 5000); CHECK(wt_synth_get_xmix(&S, 0) == 1000, "clamps high");
    wt_synth_set_xmix(&S, 7, 10); CHECK(wt_synth_get_xmix(&S, 0) == 1000, "a mix that does not exist is ignored");
    for (w = 0; w < WT_XMIX_COUNT; w++) {
        uint32_t h_plain, h_full;
        int mid, dmid;
        xbase(p); xsetup(w, 1); render_buf(); h_plain = buf_hash(); memcpy(xwet, xbuf, sizeof xwet);
        xbase(p); xsetup(w, 1); wt_synth_set_xmix(&S, w, 1000); render_buf(); h_full = buf_hash();
        CHECK(h_plain == h_full, "%s: mix 100 %% is not the old sound", NAME[w]);
        xbase(p); xsetup(w, 0); render_buf(); memcpy(xdry, xbuf, sizeof xdry);            /* the effect off */
        CHECK(buf_maxdiff(xwet, xdry) > 500, "%s: the effect changes nothing in this scene (%d)", NAME[w], buf_maxdiff(xwet, xdry));
        xbase(p); xsetup(w, 1); wt_synth_set_xmix(&S, w, 0); render_buf();
        CHECK(buf_maxdiff(xbuf, xdry) <= 1, "%s: mix 0 is not the dry sound (largest difference %d)", NAME[w], buf_maxdiff(xbuf, xdry));
        xbase(p); xsetup(w, 1); wt_synth_set_xmix(&S, w, 500); render_buf(); memcpy(xhalf, xbuf, sizeof xhalf);
        mid = 0; dmid = 0;
        for (i = 0; i < XN * 128; i++) { int m = (xwet[i] + xdry[i]) / 2, d = abs(xhalf[i] - m); if (d > dmid) dmid = d; if (xhalf[i] != xwet[i] && xhalf[i] != xdry[i]) mid++; }
        printf("  %s: mix 50 %%: largest distance from the average of wet and dry %d (peak %d, wet %d, dry %d)\n", NAME[w], dmid, buf_peak(xhalf), buf_peak(xwet), buf_peak(xdry));
        CHECK(mid > XN * 100 && dmid <= buf_peak(xwet) / 25 + 2, "%s: mix 50 %% is not between wet and dry (%d samples between, %d from the average)", NAME[w], mid, dmid);
        {   /* 25 % and 75 % fall in order: the distance from the dry sound grows with the wet share */
            int d25, d75;
            xbase(p); xsetup(w, 1); wt_synth_set_xmix(&S, w, 250); render_buf(); d25 = buf_maxdiff(xbuf, xdry);
            xbase(p); xsetup(w, 1); wt_synth_set_xmix(&S, w, 750); render_buf(); d75 = buf_maxdiff(xbuf, xdry);
            CHECK(d25 < buf_maxdiff(xhalf, xdry) && buf_maxdiff(xhalf, xdry) < d75 && d75 < buf_maxdiff(xwet, xdry), "%s: the mix does not grow steadily (%d %d %d %d)", NAME[w], d25, buf_maxdiff(xhalf, xdry), d75, buf_maxdiff(xwet, xdry));
        }
    }
    {   /* the mixes ride in the patch's own words (rc32): loading every parameter of a patch sets them; a plain (older) patch is 100 % wet; wt_synth_init puts them back to 100 % */
        int k;
        wt_patch_values("pad", p);
        synth_new(p); wt_synth_set_xmix(&S, WT_XMIX_FX_DIST, 300); wt_synth_set_xmix(&S, WT_XMIX_FX_COMP, 200);
        for (k = 0; k < P_COUNT; k++) wt_synth_set_param(&S, k, p[k]);
        CHECK(wt_synth_get_xmix(&S, WT_XMIX_FX_DIST) == 1000 && wt_synth_get_xmix(&S, WT_XMIX_FX_COMP) == 1000, "a plain patch load is Mix 100 %%");
        wt_synth_init(&S);
        CHECK(wt_synth_get_xmix(&S, WT_XMIX_FX_DIST) == 1000 && wt_synth_get_xmix(&S, WT_XMIX_FX_COMP) == 1000 && S.fx.dist_dry == 0.0f && S.fx.comp_dry == 0.0f, "wt_synth_init: 100 %% wet");
    }
    {   /* a Mix moved while a note sounds does not step (rc32: it glides about 4 ms, like the effects destinations): 100 % -> 50 % on a sine, against the same sound at 50 % throughout */
        static const int8_t W[3] = {WT_XMIX_SYN_DIST, WT_XMIX_FX_DIST, WT_XMIX_FX_COMP};
        int ww;
        int16_t ps[P_COUNT];
        wt_patch_values("init", ps);
        ps[P_OSC(0, O_TABLE)] = 1; ps[P_OSC(0, O_WTPOS)] = 0; ps[P_OSC(0, O_UNI)] = 1; ps[P_OSC(0, O_DETUNE)] = 0;
        for (ww = 0; ww < 3; ww++) {
            int pass, step[2] = {0, 0}, pk[2] = {0, 0};
            for (pass = 0; pass < 2; pass++) {                                  /* 0: 50 % from the start; 1: 100 % then 50 % at block 40 */
                int16_t buf[128];
                int b2_, last = 0;
                xbase(ps); xsetup(W[ww], 1); wt_synth_set_xmix(&S, W[ww], pass ? 1000 : 500);
                wt_synth_note_on(&S, 40, 100);
                for (b2_ = 0; b2_ < 100; b2_++) {
                    int i;
                    if (pass && b2_ == 50) wt_synth_set_xmix(&S, W[ww], 500);
                    wt_synth_render(&S, buf, 64);
                    for (i = 0; i < 64; i++) { int a = abs(buf[2 * i]), st = abs(buf[2 * i] - last); if (a > pk[pass]) pk[pass] = a; if (b2_ > 4 && st > step[pass]) step[pass] = st; last = buf[2 * i]; }
                }
            }
            printf("  %s mix 100 -> 50 %% while a note sounds: biggest step %d (at 50 %% throughout: %d), peak %d\n", NAME[ww], step[1], step[0], pk[1]);
            CHECK(step[1] <= step[0] * 2 + 150, "%s: a Mix change steps (%d against %d)", NAME[ww], step[1], step[0]);
        }
    }

}

/* ---- rc32 (card #1689, Manish: "Pack into drive words"): the three Mix values live in the high bits of SYN_DRIVE, FX_DRIVE and FX_COMP ----
 * word = knob (bits 0..7, 0..127, the old value) | dry share (bits 8..14, 0..100 %, 0 = fully wet = Mix 100 %); FX_COMP keeps its sign (negative = bypassed)
 * on the whole magnitude. Every old value has no high bits, so every old patch has Mix 100 % and plays as it did. */
static int carrier_id(int w) { return w == 0 ? pid("SYN_DRIVE") : w == 1 ? pid("FX_DRIVE") : pid("FX_COMP"); }
static const char *const CNAME[3] = {"SYN_DRIVE", "FX_DRIVE", "FX_COMP"};
/* the firmware before rc32: the parameter is clamped to its old range 0..127 (the compressor's -127..127) */
static int old_firmware(int w, int v) { int lo = w == 2 ? -127 : 0; return v < lo ? lo : v > 127 ? 127 : v; }

static void test_packed_helpers(void)
{
    int w, k, d;
    for (w = 0; w < 3; w++) {
        int id = carrier_id(w);
        CHECK(wt_xmix_pid(w) == id && wt_xmix_which(id) == w, "%s: carrier id", CNAME[w]);
        CHECK(wt_param_desc[id].max == WT_XM_WMAX && wt_param_desc[id].min == (w == 2 ? -WT_XM_WMAX : 0), "%s: the parameter's range is the packed one (%d..%d)", CNAME[w], wt_param_desc[id].min, wt_param_desc[id].max);
        CHECK(wt_param_kmax(id) == 127, "%s: the knob's range is still 0..127", CNAME[w]);
    }
    CHECK(wt_xmix_which(P_SYN_DIST) < 0 && wt_xmix_which(P_FX0 + FX_DIST) < 0 && wt_xmix_which(P_DIST_THR) < 0 && wt_xmix_which(P_SYN_LEVEL) < 0, "the other words are not carriers");
    CHECK(WT_XM_WMAX == 25727, "packed maximum %d", WT_XM_WMAX);
    for (k = 0; k <= 127; k++) {
        CHECK(wt_xm_knob(k) == k && wt_xm_dry(k) == 0 && wt_xm_pack(k, 0) == k, "an old value %d: knob %d, dry %d", k, wt_xm_knob(k), wt_xm_dry(k));
        CHECK(wt_xm_knob(-k) == -k && wt_xm_dry(-k) == 0 && wt_xm_pack(-k, 0) == -k, "an old bypassed comp value -%d", k);
        for (d = 0; d <= 100; d++) {
            int x = wt_xm_pack(k, d);
            CHECK(x == (k | d << 8) && wt_xm_knob(x) == k && wt_xm_dry(x) == d, "pack %d %d -> %d", k, d, x);
            x = wt_xm_pack(-k, d);        /* (a bypassed compressor at amount 0 has no sign to carry: it is the same word as an amount of 0 that is on, which also does nothing) */
            CHECK(k == 0 ? (x == (d << 8)) : (x == -(k | d << 8) && wt_xm_knob(x) == -k && wt_xm_dry(x) == d), "pack -%d %d -> %d", k, d, x);
        }
    }
    CHECK(wt_xm_pack(300, 7) == (127 | 7 << 8) && wt_xm_pack(5, 400) == (5 | 100 << 8) && wt_xm_pack(-300, -4) == -127, "pack clamps");
}

/* a word set through the core is made canonical; an old value is stored as it was */
static void test_packed_set(void)
{
    int w, v;
    int16_t p[P_COUNT];
    wt_patch_values("init", p); synth_new(p);
    for (w = 0; w < 3; w++) {
        int id = carrier_id(w);
        for (v = (w == 2 ? -127 : 0); v <= 127; v++) { wt_synth_set_param(&S, id, v); CHECK(S.p[id] == v, "%s: old value %d stored as %d", CNAME[w], v, S.p[id]); }
        wt_synth_set_param(&S, id, 200); CHECK(S.p[id] == 127, "%s: 200 is 127 as before (%d)", CNAME[w], S.p[id]);
        wt_synth_set_param(&S, id, 25727); CHECK(S.p[id] == 25727, "%s: the top word", CNAME[w]);
        wt_synth_set_param(&S, id, 30000); CHECK(S.p[id] == (30000 & 255) + 100 * 256, "%s: above the top is canonical (%d)", CNAME[w], S.p[id]);
        if (w != 2) { wt_synth_set_param(&S, id, -5); CHECK(S.p[id] == 0, "%s: negative is 0 as before", CNAME[w]); }
        else { wt_synth_set_param(&S, id, -(60 | 30 << 8)); CHECK(S.p[id] == -(60 | 30 << 8), "bypassed comp keeps its amount and its mix"); }
    }
}

/* rc33 (QA of rc32): a bypassed compressor with an amount of 0 and a Mix is -(dry << 8) everywhere (the editor held it, the core used to turn it into +(dry << 8)); INT_MIN and its neighbours are safe */
static void test_packed_bypass0(void)
{
    int id = pid("FX_COMP"), dry = 20, d;
    int16_t p[P_COUNT];
    wt_patch_values("init", p); synth_new(p);
    wt_synth_set_param(&S, id, -(dry << 8)); CHECK(S.p[id] == -(dry << 8), "a bypassed amount of 0 with a Mix is kept (%d)", S.p[id]);
    wt_synth_set_param_knob(&S, id, 0); CHECK(S.p[id] == -(dry << 8), "a knob turned to 0 keeps the bypass and the Mix (%d)", S.p[id]);
    wt_synth_set_param(&S, id, -(50 | 30 << 8)); wt_synth_set_param_knob(&S, id, 0); CHECK(S.p[id] == -(30 << 8), "a bypassed amount turned to 0 stays bypassed with its Mix (%d)", S.p[id]);
    wt_synth_set_param(&S, id, -(dry << 8)); wt_synth_set_xmix(&S, WT_XMIX_FX_COMP, 1000 - 40 * 10); CHECK(S.p[id] == -(40 << 8), "the Mix of a bypassed 0 keeps the bypass (%d)", S.p[id]);
    wt_synth_set_param(&S, id, (dry << 8)); wt_synth_set_param_knob(&S, id, 0); CHECK(S.p[id] == (dry << 8), "an amount on, turned to 0, stays on (%d)", S.p[id]);
    CHECK(wt_xm_merge(0, -(dry << 8)) == -(dry << 8) && wt_xm_merge(7, -(dry << 8)) == (7 | dry << 8) && wt_xm_with_dry(-(dry << 8), 5) == -(5 << 8) && wt_xm_norm(-(dry << 8)) == -(dry << 8), "the helpers");
    for (d = 0; d < 3; d++) {
        static const int V[6] = {-2147483647 - 1, -2147483647, 2147483647, -32769, 32768, 65535};
        int j, w = d == 0 ? pid("SYN_DRIVE") : d == 1 ? pid("FX_DRIVE") : id;
        for (j = 0; j < 6; j++) { wt_synth_set_param(&S, w, V[j]); CHECK(S.p[w] >= -WT_XM_WMAX && S.p[w] <= WT_XM_WMAX && (d == 2 || S.p[w] >= 0), "set_param(%d) on word %d gives %d", V[j], d, S.p[w]); }
    }
}

/* every writer keeps the other field. other = random values of the field the writer does not touch */
static void test_packed_writers(void)
{
    int w, n;
    int16_t p[P_COUNT];
    wt_patch_values("init", p); synth_new(p);
    lcg_s = 777;
    for (w = 0; w < 3; w++) {
        int id = carrier_id(w);
        for (n = 0; n < 3000; n++) {
            int knob = (int)(rnd() % 128), dry = (int)(rnd() % 101), nk = (int)(rnd() % 128), nd = (int)(rnd() % 101), neg = w == 2 && (rnd() & 1);
            int word = wt_xm_pack(neg ? -knob : knob, dry);
            wt_synth_set_param(&S, id, word);
            /* the knob: a pot or encoder turn, the editor's slider, a lock */
            wt_synth_set_param_knob(&S, id, neg ? -nk : nk);
            CHECK(wt_xm_knob(S.p[id]) == (neg ? -nk : nk) && wt_xm_dry(S.p[id]) == dry, "%s: the knob %d -> %d changed the mix %d -> %d", CNAME[w], knob, nk, dry, wt_xm_dry(S.p[id]));
            /* the mix */
            wt_synth_set_param(&S, id, word);
            wt_synth_set_xmix(&S, w, 1000 - nd * 10);
            CHECK(wt_xm_knob(S.p[id]) == (neg ? -knob : knob) && wt_xm_dry(S.p[id]) == nd && wt_synth_get_xmix(&S, w) == 1000 - nd * 10,
                  "%s: the mix %d -> %d changed the knob %d -> %d (word %d)", CNAME[w], dry, nd, knob, wt_xm_knob(S.p[id]), S.p[id]);
        }
        /* a patch load writes whole words: it reproduces them exactly, the caches follow */
        {   int16_t q[P_COUNT];
            int k;
            for (k = 0; k < P_COUNT; k++) q[k] = S.p[k];
            q[id] = (int16_t)wt_xm_pack(w == 2 ? -33 : 33, 41);
            for (k = 0; k < P_COUNT; k++) wt_synth_set_param(&S, k, q[k]);
            CHECK(S.p[id] == q[id] && wt_synth_get_xmix(&S, w) == 590, "%s: a patch load keeps the word (%d, mix %d)", CNAME[w], S.p[id], wt_synth_get_xmix(&S, w));
            for (k = 0; k < P_COUNT; k++) wt_synth_set_param(&S, k, p[k]);
            CHECK(wt_synth_get_xmix(&S, w) == 1000 && S.p[id] == p[id], "%s: the next patch (plain) is 100 %% wet again", CNAME[w]);
        }
    }
}

/* a parameter lock sets the knob for its step and leaves the mix; the word it replaced is put back whole */
static void test_packed_locks(void)
{
    static wt_lock_t lk[3];
    static wt_patx_t px;
    int w, b, ok_during, ok_after;
    int16_t p[P_COUNT], buf[128];
    for (w = 0; w < 3; w++) {
        int id = carrier_id(w), word = wt_xm_pack(w == 2 ? -20 : 20, 37), lockv = w == 2 ? -99 : 99;
        wt_patch_values("init", p); synth_new(p);
        wt_synth_set_param(&S, id, word);
        wt_seq_clear(&S.seq.pat[0]);
        S.seq.pat[0].len = 2; S.seq.pat[0].rsv[2] = WT_PAT_V2;
        S.seq.pat[0].step[0].note[0] = 60; S.seq.pat[0].step[0].flags = SF_ON; S.seq.pat[0].step[0].vel = 100; S.seq.pat[0].step[0].gate = 50; S.seq.pat[0].step[0].prob = 100;
        S.seq.pat[0].step[1] = S.seq.pat[0].step[0]; S.seq.pat[0].step[1].note[0] = 62;
        lk[0].step = 0; lk[0].param = (uint8_t)id; lk[0].value = (int16_t)lockv;
        px.nlock = 1; px.lock = lk;
        S.seq.ext[0] = &px;
        wt_synth_set_param(&S, P_BPM, 240);
        wt_seq_play(&S, 1);
        ok_during = 0; ok_after = 0;
        for (b = 0; b < 400; b++) {
            wt_synth_render(&S, buf, 64);
            if (wt_xm_knob(S.p[id]) == lockv && wt_xm_dry(S.p[id]) == 37) ok_during = 1;
            if (S.p[id] != word && wt_xm_knob(S.p[id]) != lockv) ok_after = -1;      /* neither the lock nor the original */
            if (S.p[id] == word && ok_during) ok_after = ok_after < 0 ? ok_after : 1;
        }
        CHECK(ok_during, "%s: a lock set the knob and kept the mix (word now %d)", CNAME[w], S.p[id]);
        CHECK(ok_after == 1, "%s: the word is put back whole after the step (%d vs %d)", CNAME[w], S.p[id], word);
    }
}

/* a route to the drive moves the knob only: the word, and so the mix, are not touched; the effects still sound dry/wet as set */
static void test_packed_routes(void)
{
    int16_t p[P_COUNT], buf[128];
    int b, w;
    wt_patch_values("init", p);
    for (w = 0; w < 3; w++) {
        int id = carrier_id(w), word = wt_xm_pack(30, 60);
        synth_new(p); xsetupw(w);
        wt_synth_set_param(&S, id, word);
        route(0, "MAC1", w == 0 ? D_SYN_DRIVE : w == 1 ? D_FX_DRIVE : D_FX_COMP, 800); setp("MACRO1", 1000);
        wt_synth_note_on(&S, 48, 100);
        for (b = 0; b < 100; b++) wt_synth_render(&S, buf, 64);
        CHECK(S.p[id] == word && wt_synth_get_xmix(&S, w) == 400, "%s: a route changed the word (%d)", CNAME[w], S.p[id]);
    }
}

/* the sound set by the packed word is the sound the mix API gave in rc31, and a comp amount of 0 with a mix does not switch the effects stage on */
static void test_packed_sound(void)
{
    int w;
    int16_t p[P_COUNT];
    wt_patch_values("init", p);
    p[P_OSC(0, O_TABLE)] = 0; p[P_OSC(0, O_WTPOS)] = 200; p[P_OSC(0, O_UNI)] = 1;
    for (w = 0; w < 3; w++) {
        uint32_t ha, hb;
        int id = carrier_id(w);
        xbase(p); xsetup(w, 1); wt_synth_set_xmix(&S, w, 300); render_buf(); ha = buf_hash();
        xbase(p); xsetup(w, 1); wt_synth_set_param(&S, id, wt_xm_pack(wt_xm_knob(S.p[id]), 70)); render_buf(); hb = buf_hash();
        CHECK(ha == hb, "%s: the word and the API give different sound", CNAME[w]);
    }
    {   uint32_t h0, h1;      /* comp amount 0 and a mix: nothing to compress, nothing different (FX_VOL is only applied while an effect is on) */
        xbase(p); setp("FX_VOL", 90); setp("FX_COMP", 0); render_buf(); h0 = buf_hash();
        xbase(p); setp("FX_VOL", 90); wt_synth_set_param(&S, pid("FX_COMP"), wt_xm_pack(0, 50)); render_buf(); h1 = buf_hash();
        CHECK(h0 == h1, "comp amount 0 with a mix switched the effects stage on");
    }
}

/* what the firmware and the editor of rc31 and before do with a word of this kind: they clamp it to 0..127 (the compressor to -127..127) */
static void test_packed_old_firmware(void)
{
    int w, k, d, bad = 0;
    for (w = 0; w < 3; w++) {
        for (k = 0; k <= 127; k++) {
            if (old_firmware(w, wt_xm_pack(k, 0)) != k) bad++;                     /* mix 100 %: the same sound */
            if (w == 2 && old_firmware(w, wt_xm_pack(-k, 0)) != -k) bad++;
            for (d = 1; d <= 100; d++) {                                             /* any other mix: the maximum drive / amount, bypass kept */
                if (old_firmware(w, wt_xm_pack(k, d)) != 127) bad++;
                if (w == 2 && k > 0 && old_firmware(w, wt_xm_pack(-k, d)) != -127) bad++;
            }
        }
    }
    CHECK(bad == 0, "the old firmware's clamp: %d surprises", bad);
    printf("  an older firmware or editor clamps the three words to 0..127 (FX_COMP -127..127): Mix 100 %% reads as written; any other Mix reads as 127 (the top drive, the top compressor amount, a bypassed compressor stays bypassed)\n");
}

static int golden_check(const char *path)
{
    FILE *f = fopen(path, "r");
    char line[128], want[128];
    int n = 0, bad = 0, k;
    int16_t p[P_COUNT];
    if (!f) { printf("  FAIL: no golden file %s\n", path); return 1; }
    for (k = 0; k < WT_NPATCHES; k++) {
        synth_patch(wt_patch_names[k]);
        snprintf(want, sizeof want, "patch %s %08x", wt_patch_names[k], scene(600, 1));
        if (!fgets(line, sizeof line, f)) { bad++; break; }
        line[strcspn(line, "\n")] = 0;
        CHECK(!strcmp(line, want), "factory patch differs from the base core: %s (wanted %s)", want, line);
        n++;
    }
    for (k = 0; k < NRAND; k++) {
        random_patch(p, k, 32);
        synth_new(p);
        snprintf(want, sizeof want, "random %d %08x", k, scene(100, 1));
        if (!fgets(line, sizeof line, f)) { bad++; break; }
        line[strcspn(line, "\n")] = 0;
        CHECK(!strcmp(line, want), "random patch differs from the base core: %s (wanted %s)", want, line);
        n++;
    }
    fclose(f);
    CHECK(!bad && n == WT_NPATCHES + NRAND, "golden file complete (%d lines)", n);
    printf("  old patches: %d scenes (every factory patch, %d random patches with routes to destinations 0..31) against the base core\n", n, NRAND);
    return 0;
}
#endif

int main(int argc, char **argv)
{
    tables_init();
    wt_synth_init(&S);                  /* the parameter table is made by the first init */
    if (argc > 1 && !strcmp(argv[1], "--gen")) { golden_lines(stdout); return 0; }
#ifndef FXMOD_BASE_ONLY
    if (argc > 2 && !strcmp(argv[1], "--golden")) golden_check(argv[2]);
    test_ids();
    test_each();
    test_sources();
    test_sleep();
    test_drive_click();
    test_glide();
    test_blocksize();
    test_old_clamp();
    test_xmix();
    test_packed_helpers(); test_packed_set(); test_packed_bypass0(); test_packed_writers(); test_packed_locks(); test_packed_routes(); test_packed_sound(); test_packed_old_firmware();
#endif
    printf("fxmod_test: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
