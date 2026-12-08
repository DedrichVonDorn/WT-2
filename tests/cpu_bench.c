/* SPDX-License-Identifier: GPL-3.0-only
 * rc18 (card #1415): the sustained-chord CPU bench, and the render hashes that prove an optimisation changed no sample.
 *
 * Three things in one file (docs/rc18-cpu-notes.md has the numbers and how they were used):
 *   cpu_bench [--only STR]
 *                        the bench: heavy sustained chords on the factory patches and on built scenes, ns per output frame,
 *                        the share of the voices and of the effects / EQ / output, and a hash of every sample rendered
 *                        (--only: the scenes whose name contains STR)
 *   cpu_bench --only STR --spin SECONDS
 *                        holds that scene's chord for SECONDS and prints nothing: something for a profiler to look at
 *   cpu_bench --hash     the same scenes, hashes only (no timing): diff the output of two trees
 *   cpu_bench --fuzz N [SEED] [--par]
 *                        N random patches played with random notes, parameter changes, bends and governor loads; one hash a
 *                        case. Two trees that print the same lines render the same samples. --par runs every other case
 *                        with the second-core hook (the voices split in two jobs, as on the device).
 *   cpu_bench --check    renders the scenes and compares them with RC17[] below: the hashes the rc17 core (83a79e5) gave.
 *                        Exit 1 if any differs. Only meaningful in the device-path WT-2 build.
 *   cpu_bench --math     the 32-bit arithmetic rc18 put in place of 64-bit arithmetic, against the rc17 lines, over every input the
 *                        synth can reach (1.2 thousand million comparisons, a few seconds). Exit 1 if any differs.
 *
 * HOST numbers. They say which of two builds of the same code is cheaper on the Mac, not how busy the FM-1 is.
 *
 * Build (the device code path, as tests/filter2_test.c; -O2 is what tools/build.py gives core/, -Os what the app gets):
 *   cc -O2 -std=gnu99 -fno-builtin -ffp-contract=off -DWT_NODRUMS=1 -DWT_DEVICE=1 -Icore -Ibuild/gen -o build/cpu_bench \
 *      tests/cpu_bench.c core/wt_synth.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_patch.c build/gen/wt_data.c
 * WT-2 host path:  cc -O2 -std=gnu99 -ffp-contract=off -DWT_NODRUMS=1 -Icore ... + core/wt_tables.c -lm
 * WT-1 (drums):    cc -O2 -std=gnu99 -ffp-contract=off -Icore ... + core/wt_tables.c core/wt_drums.c -lm */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "wt_core.h"
#include "wt_patch.h"
#ifdef WT_DEVICE
#include "wt_data.h"
#endif
#if !WT_NODRUMS
#include "wt_drums.h"
static wt_drums_t D;
#endif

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

static void synth_new(const char *patch)
{
    int16_t p[P_COUNT];
    int i;
    wt_synth_init(&S);
    for (i = 0; i < 3; i++) { wt_synth_set_table(&S, i, &tab[i]); wt_synth_set_sample(&S, i, &smp[i]); }
#if WT_LFOSHAPES
    for (i = 0; i < WT_NUSHAPE; i++) { wt_lfoshape_t sh; wt_lfoshape_default(i, &sh); wt_synth_set_shape(&S, i, &sh); }
#endif
#if !WT_NODRUMS
    wt_drums_init(&D); wt_synth_set_drums(&S, &D);
#endif
    if (wt_patch_values(patch, p)) { printf("no patch %s\n", patch); exit(2); }
    for (i = 0; i < P_COUNT; i++) wt_synth_set_param(&S, i, p[i]);
}

/* "NAME=V,NAME=V": parameters by name; F2.n=V is Filter 2's field n (WT-2) */
static void apply(const char *o)
{
    char nm[32];
    while (o && *o) {
        int n = 0, v;
        while (*o && *o != '=' && n < 31) nm[n++] = *o++;
        nm[n] = 0;
        if (*o != '=') break;
        v = atoi(++o);
        while (*o && *o != ',') o++;
        if (*o == ',') o++;
        if (nm[0] == 'F' && nm[1] == '2' && nm[2] == '.') {
#if WT_NODRUMS
            wt_f2_edit(S.p, atoi(nm + 3), v);
#endif
        } else {
            int id = wt_param_find(nm);
            if (id < 0) { printf("no parameter %s\n", nm); exit(2); }
            wt_synth_set_param(&S, id, v);
        }
    }
}

static uint32_t fnv(uint32_t h, const int16_t *b, int n)
{
    int i;
    for (i = 0; i < n; i++) h = (h ^ (uint16_t)b[i]) * 16777619u;
    return h;
}

static double now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1e9 + (double)t.tv_nsec;
}
static uint32_t tick(void) { return (uint32_t)clock_gettime_nsec_np(CLOCK_UPTIME_RAW); }

static int run_other(void (*job)(uint32_t), uint32_t arg) { job(arg); return 1; }
static int wait_other(void) { return 0; }

/* ---------------------------------------------------------------- the scenes */
#define HEAVY "VOICEMODE=0,A_UNI=5,A_DETUNE=300,A_SPREAD=800,A_BLEND=800,B_ON=1,B_UNI=5,B_DETUNE=250,B_WTPOS=250,B_LEVEL=500," \
              "F_TYPE=2,F_CUTOFF=900,F_RESO=300,F_DRIVE=400,SUB_ON=1,SUB_LEVEL=400,NOI_ON=1,NOI_TYPE=1,NOI_STEREO=500,NOI_LEVEL=100," \
              "AMP_ATK=200,AMP_REL=500,CH_MIX=400,RV_SEND=60,RV_SPACE=7,DL_SEND=40,DL_TYPE=1,DL_PING=1,FX_COMP=64,EQ_LOW=30,EQ_HIGH=-30"
typedef struct { const char *name, *patch, *set; int notes; } scene_t;
static const scene_t SC[] = {
    /* the factory patches as they ship (a mono patch plays one voice of the chord) */
    {"init/4", "init", "", 4}, {"pad/4", "pad", "", 4}, {"neuro-1/4", "neuro-1", "", 4}, {"neuro-2/4", "neuro-2", "", 4},
    {"lead/4", "lead", "", 4}, {"d-planet/4", "d-planet", "", 4}, {"d-quantum/4", "d-quantum", "", 4}, {"growl-1/4", "growl-1", "", 4},
    {"reece1/4", "reece1", "", 4}, {"m-gun/4", "m-gun", "", 4}, {"sq-wub/4", "sq-wub", "", 4}, {"reese-2/4", "reese-2", "", 4},
    {"sludge/4", "sludge", "", 4},
    /* the same, made polyphonic, six notes held */
    {"init/6p", "init", "VOICEMODE=0", 6}, {"pad/6p", "pad", "VOICEMODE=0", 6}, {"neuro-1/6p", "neuro-1", "VOICEMODE=0", 6},
    {"neuro-2/6p", "neuro-2", "VOICEMODE=0", 6}, {"lead/6p", "lead", "VOICEMODE=0", 6}, {"d-planet/6p", "d-planet", "VOICEMODE=0", 6},
    {"d-quantum/6p", "d-quantum", "VOICEMODE=0", 6}, {"growl-1/6p", "growl-1", "VOICEMODE=0", 6}, {"reece1/6p", "reece1", "VOICEMODE=0", 6},
    {"m-gun/6p", "m-gun", "VOICEMODE=0", 6}, {"sq-wub/6p", "sq-wub", "VOICEMODE=0", 6}, {"reese-2/6p", "reese-2", "VOICEMODE=0", 6},
    {"sludge/6p", "sludge", "VOICEMODE=0", 6},
    /* the card's case: pad chords with unison and reverb / delay / chorus */
    {"pad+rv+dl+ch/4", "space", "VOICEMODE=0,CH_MIX=400", 4},
    {"pad+rv+dl+ch/6", "space", "VOICEMODE=0,CH_MIX=400", 6},
    {"pad+hall/6", "pad", "VOICEMODE=0,RV_SEND=70,RV_SPACE=7,RV_PRE=8229,CH_MIX=300", 6},      /* HALL, 20 ms pre-delay, HI CUT 32 */
    {"heavy/4", "init", HEAVY, 4}, {"heavy/6", "init", HEAVY, 6}, {"heavy/8", "init", HEAVY, 8},
    {"heavy-wtpos/6", "init", HEAVY ",A_WTPOS=180,B_WTPOS=300,LFO1_RATE=300,MX1_SRC=1,MX1_DST=1,MX1_AMT=200,MX2_SRC=1,MX2_DST=2,MX2_AMT=-200", 6},
    {"heavy-morph/6", "init", HEAVY ",A_TABLE2=1,A_MORPH=500,B_TABLE2=2,B_MORPH=300,A_WTPOS=180", 6},
    {"heavy-warp/6", "init", HEAVY ",A_WARPMODE=1,A_WARP=300,B_WARPMODE=6,B_WARP=500", 6},
    {"heavy-f2/6", "init", HEAVY ",F2.0=2,F2.1=700,F2.7=2,A_FLT=3", 6},
    {"heavy-vowel/6", "init", HEAVY ",F_TYPE=6,F_CUTOFF=500", 6},
    {"heavy-save/6", "init", HEAVY ",CPU_MODE=2", 6},
    {"osc-only 5+5/6", "init", "VOICEMODE=0,A_UNI=5,A_DETUNE=300,B_ON=1,B_UNI=5,B_DETUNE=250,B_WTPOS=250", 6},
    {"fm+pd/4", "reece1", "VOICEMODE=0", 4},
    /* one effect at a time on one plain note: what each stage of the chain after the voices costs */
    {"fx: reverb/1", "init", "RV_SEND=80", 1}, {"fx: hall+pre+cuts/1", "init", "RV_SEND=80,RV_SPACE=7,RV_PRE=8229,RV_LCUT=8260", 1},
    {"fx: delay/1", "init", "DL_SEND=80", 1}, {"fx: tape ping/1", "init", "DL_SEND=80,DL_TYPE=1,DL_PING=1", 1},
    {"fx: chorus/1", "init", "CH_MIX=500", 1}, {"fx: hyper/1", "init", "HYPER=5", 1}, {"fx: eq/1", "init", "EQ_LOW=40,EQ_MID=-30,EQ_HIGH=20", 1},
    {"fx: comp/1", "init", "FX_COMP=80", 1}, {"fx: dist+syn dist/1", "init", "FX_DIST=3,FX_DRIVE=60,SYN_DIST=2,SYN_DRIVE=50", 1},
    {"fx: clipper/1", "init", "CLIP_TYPE=3,CLIP_DRIVE=52", 1},
    {"fx-only/1", "init", "RV_SEND=80,RV_SPACE=9,DL_SEND=60,DL_TYPE=1,DL_PING=1,CH_MIX=500,HYPER=5,FX_COMP=80,FX_DIST=3,FX_DRIVE=60,SYN_DIST=2,SYN_DRIVE=50,EQ_LOW=40,EQ_MID=-30,EQ_HIGH=20,CLIP_TYPE=3,CLIP_DRIVE=52", 1},
};
#define NSC ((int)(sizeof SC / sizeof SC[0]))
static const int CHORD[8] = {45, 52, 57, 60, 64, 67, 72, 76};

/* the rc17 core's hashes of these scenes, in the device-path WT-2 build (cpu_bench --hash on 83a79e5) */
static const uint32_t RC17[] = {
/* RC17-BEGIN */
    0x130c5f7fu,   /* init/4 */
    0x31fe6722u,   /* pad/4 */
    0x1085b04bu,   /* neuro-1/4 */
    0xe0777095u,   /* neuro-2/4 */
    0xf50ca507u,   /* lead/4 */
    0xf60012dbu,   /* d-planet/4 */
    0xcac34073u,   /* d-quantum/4 */
    0xeae2ad14u,   /* growl-1/4 */
    0x95ea6705u,   /* reece1/4 */
    0x732a9999u,   /* m-gun/4 */
    0x992280f1u,   /* sq-wub/4 (rc39: Clipper before the effects) */
    0xc8b42604u,   /* reese-2/4 */
    0xb63423bdu,   /* sludge/4 */
    0xa6f40f97u,   /* init/6p */
    0xca3d490bu,   /* pad/6p */
    0xe6d52035u,   /* neuro-1/6p */
    0xcbf76ad7u,   /* neuro-2/6p */
    0x4f5e6b4cu,   /* lead/6p */
    0xbe8372b7u,   /* d-planet/6p */
    0x9370cd0du,   /* d-quantum/6p */
    0xc8c0c02fu,   /* growl-1/6p */
    0xf253a04eu,   /* reece1/6p */
    0x12d822a9u,   /* m-gun/6p */
    0x2862cbf9u,   /* sq-wub/6p (rc39) */
    0xdd7537d7u,   /* reese-2/6p */
    0x16f20773u,   /* sludge/6p */
    0x13e48e72u,   /* pad+rv+dl+ch/4 */
    0xf472d328u,   /* pad+rv+dl+ch/6 */
    0x8e28c82du,   /* pad+hall/6 */
    0x00093e85u,   /* heavy/4 */
    0xfa196c0cu,   /* heavy/6 */
    0xbcf7fdf7u,   /* heavy/8 */
    0xeaddbab8u,   /* heavy-wtpos/6 */
    0xb54609ccu,   /* heavy-morph/6 */
    0x16797343u,   /* heavy-warp/6 */
    0x70a152d9u,   /* heavy-f2/6 */
    0x7eb9a4b0u,   /* heavy-vowel/6 */
    0x58e06fc2u,   /* heavy-save/6 */
    0x4647aeb0u,   /* osc-only 5+5/6 */
    0x88add9f5u,   /* fm+pd/4 */
    0x212e7a2du,   /* fx: reverb/1 */
    0xda896c13u,   /* fx: hall+pre+cuts/1 */
    0x500a4105u,   /* fx: delay/1 */
    0x84358cf3u,   /* fx: tape ping/1 */
    0x7f563c98u,   /* fx: chorus/1 */
    0x51155f1fu,   /* fx: hyper/1 */
    0x5786e397u,   /* fx: eq/1 */
    0x54f393d1u,   /* fx: comp/1 */
    0x0039d70du,   /* fx: dist+syn dist/1 */
    0x6d6a3397u,   /* fx: clipper/1  (rc39) */
    0xe2412801u,   /* fx-only/1  (rc39) */
    /* RC17-END */
};

/* attack 0.5 s, sustain timed, release 0.5 s; returns the hash of all of it */
static uint32_t scene_run(const scene_t *c, double *ns_frame, double *split)
{
    static int16_t buf[512];
    uint32_t h = 2166136261u;
    int i, f;
    double t0, t1;
    const int WARM = 22016, SUS = 2 * 44032, REL = 22016;
    synth_new(c->patch);
    apply(c->set);
    for (i = 0; i < c->notes; i++) wt_synth_note_on(&S, CHORD[i], 100);
    for (f = 0; f < WARM; f += 256) { wt_synth_render(&S, buf, 256); h = fnv(h, buf, 512); }
    S.prof[0] = S.prof[1] = S.prof[2] = S.prof[3] = 0;
    t0 = now_ns();
    for (f = 0; f < SUS; f += 256) { wt_synth_render(&S, buf, 256); h = fnv(h, buf, 512); }
    t1 = now_ns();
    if (ns_frame) *ns_frame = (t1 - t0) / SUS;
    if (split) { double tot = (double)S.prof[0] + S.prof[2] + S.prof[3]; split[0] = tot > 0 ? S.prof[0] / tot : 0; split[1] = tot > 0 ? S.prof[2] / tot : 0; }
    wt_synth_all_off(&S);
    for (f = 0; f < REL; f += 256) { wt_synth_render(&S, buf, 256); h = fnv(h, buf, 512); }
    return h;
}

/* ---------------------------------------------------------------- the fuzz */
static uint32_t rs;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static int rr(int lo, int hi) { return lo + (int)(rnd() % (uint32_t)(hi - lo + 1)); }
static void rnd_param(void)
{
    /* half of the moves go to the parameters the voice's DSP reads (oscillators, sub, noise, filter, envelopes, LFOs, macros, matrix) */
    int id = (rnd() & 1) ? rr(P_OSC0, P_FX0 - 1) : rr(0, P_COUNT - 1), mn = wt_param_desc[id].min, mx = wt_param_desc[id].max, k = rr(0, 9), v;
    v = k == 0 ? mn : k == 1 ? mx : k == 2 ? wt_param_desc[id].def : rr(mn, mx);
    if (id == P_MASTER && v < 300) v = 300;                 /* keep it audible: a silent case proves nothing */
    wt_synth_set_param(&S, id, v);
}
#if WT_NODRUMS
static void rnd_f2(int field)           /* a Filter 2 field anywhere in its own range (type 0..6, cutoff, .., ENV2 -1000..1000, F1 OUT 0..3) */
{
    static const int16_t MN[F2_NFIELD] = {0, 0, 0, 0, 0, 0, -1000, 0}, MX[F2_NFIELD] = {6, 1350, 1000, 1000, 1000, 1000, 1000, 3};
    wt_f2_edit(S.p, field, rr(MN[field], MX[field]));
}
#endif
static uint32_t fuzz_case(int k, int par, long long *energy)
{
    static const char *const PN[] = {"init", "pad", "neuro-1", "neuro-2", "lead", "d-planet", "d-quantum", "growl-1", "reece1", "m-gun",
                                     "sq-wub", "reese-2", "sludge", "space", "crunch", "bass", "pluck", "sweep", "fmbell", "tmorph", "subnoise"};
    static const int SZ[8] = {16, 64, 128, 256, 256, 256, 512, 48};
    static int16_t buf[2 * 512];
    uint8_t held[16];
    int nheld = 0, i, n, frames = 0, arp;
    uint32_t h = 2166136261u;
    *energy = 0;
    synth_new(PN[rnd() % 21]);
    n = rr(0, 40);
    for (i = 0; i < n; i++) rnd_param();
    if (!(rnd() & 3)) { wt_synth_set_param(&S, P_OSC(0, O_UNI), rr(1, 5)); wt_synth_set_param(&S, P_OSC(1, O_ON), 1); wt_synth_set_param(&S, P_OSC(1, O_UNI), rr(1, 5)); }
    if (!(rnd() & 3)) wt_synth_set_param(&S, P_VOICEMODE, 0);
#if WT_NODRUMS
    if (!(rnd() % 3)) for (i = 0; i < F2_NFIELD; i++) rnd_f2(i);
#else
    if (!(rnd() & 3)) { wt_drums_generate(&S, 0, rr(0, 2), rr(10, 90)); wt_drums_play(&S, 1); }
#endif
    if (!(rnd() & 7)) wt_seq_play(&S, 1);
    if (!(rnd() & 15)) { wt_metro_set(&S, 0, 1); wt_seq_play(&S, 1); }
    arp = !(rnd() & 7);
    if (arp) wt_synth_set_param(&S, P_ARP_ON, 1);
    wt_par_run = par ? run_other : 0; wt_par_wait = par ? wait_other : 0;
    n = rr(1, 6);
    for (i = 0; i < n; i++) { held[nheld] = (uint8_t)rr(28, 96); wt_synth_key_on(&S, held[nheld], rr(1, 127)); nheld++; }
    while (frames < 33075) {
        int m = SZ[rnd() & 7], e = rr(0, 15), q = rr(0, 3);
        while (q-- > 0) rnd_param();                           /* parameters keep moving under held notes */
#if WT_NODRUMS
        if (!(rnd() & 15)) rnd_f2(rr(0, F2_NFIELD - 1));
#endif
        if (e == 0 && nheld < 16) { held[nheld] = (uint8_t)rr(24, 100); wt_synth_key_on(&S, held[nheld], rr(1, 127)); nheld++; }
        else if (e == 1 && nheld) { int j = rr(0, nheld - 1); wt_synth_key_off(&S, held[j]); held[j] = held[--nheld]; }
        else if (e == 2) wt_synth_bend(&S, rr(-8192, 8191));
        else if (e == 3) wt_synth_modwheel(&S, rr(0, 127));
        else if (e == 4) rnd_param();
        else if (e == 5) wt_synth_load(&S, (uint32_t)rr(0, 130));
        else if (e == 6 && !(rnd() & 7)) { wt_synth_all_off(&S); nheld = 0; }
        else if (e == 7 && nheld && !(rnd() & 3)) { int to = rr(30, 90); wt_synth_slide(&S, held[0], to, rr(1, 127), rr(0, 1)); held[0] = (uint8_t)to; }
        wt_synth_render(&S, buf, m);
        h = fnv(h, buf, 2 * m);
        for (i = 0; i < 2 * m; i++) *energy += (long long)buf[i] * buf[i];
        frames += m;
    }
    wt_par_run = 0; wt_par_wait = 0;
    (void)k;
    return h;
}

/* ---------------------------------------------------------------- --math: the 32-bit rewrites against the rc17 lines
 * rc18 replaced 64-bit arithmetic in core/wt_synth.c with 32-bit arithmetic that gives the same numbers. Each pair below is the rc17
 * line (o_*) and the rc18 line (n_*), copied from the two cores, compared over the whole range the synth can reach (exhaustively where
 * that is feasible, else on tens of millions of random points and the edges). The fuzz proves the real code end to end; this proves
 * the arithmetic on every input, including the ones a render seldom meets. */
static inline int32_t m_clampi(int32_t x, int32_t lo, int32_t hi) { return x < lo ? lo : x > hi ? hi : x; }
static int32_t o_softclip(int32_t x)
{
    int32_t t;
    x = m_clampi(x, -49151, 49151);
    t = (int32_t)(((int64_t)x * x) >> 15);
    t = (int32_t)(((int64_t)t * x) >> 15);
    return x - (int32_t)(((int64_t)t * 4854) >> 15);
}
static int32_t n_softclip(int32_t x)
{
    uint32_t ax, t, u;
    int32_t c;
    x = m_clampi(x, -49151, 49151);
    ax = (uint32_t)(x < 0 ? -x : x);
    t = (ax * ax) >> 15;
    u = t * ax;
    c = x < 0 ? -(int32_t)((u + 32767u) >> 15) : (int32_t)(u >> 15);
    return x - ((c * 4854) >> 15);
}
static uint32_t o_warp(uint32_t p, int mode, int32_t amt)
{
    switch (mode) {
    case 1: {
        int64_t x = p >> 16, a = amt;
        int64_t y = x + ((((a * x * (65536 - x)) >> 16) * 1049) >> 20);
        return (uint32_t)m_clampi((int32_t)y, 0, 65535) << 16; }
    case 2: {
        uint32_t r = 256u + (uint32_t)(m_clampi(amt, 0, 1000) * 7 * 256 / 1000);
        return (uint32_t)(((uint64_t)p * r) >> 8); }
    case 3: {
        int32_t x = (int32_t)(p >> 16), tri = x < 32768 ? x * 2 : (65535 - x) * 2;
        return (uint32_t)(x + ((tri - x) * m_clampi(amt, 0, 1000)) / 1000) << 16; }
    case 4: {
        int32_t x = (int32_t)(p >> 16), a = amt, y;
        if (x < 32768) {
            int64_t u = (int64_t)x * 2;
            if (u > 65535) u = 65535;
            y = (int32_t)(u + ((((a * u * (65536 - u)) >> 16) * 1049) >> 20));
            y = m_clampi(y, 0, 65535) >> 1;
        } else y = x;
        return (uint32_t)y << 16; }
    case 5: {
        int steps = 2 + m_clampi(amt, 0, 1000) * 14 / 1000;
        int32_t x = (int32_t)(p >> 16);
        int32_t q = (int32_t)(((int64_t)x * steps) >> 16);
        if (q >= steps) q = steps - 1;
        return (uint32_t)((q * 65536) / steps) << 16; }
    case 6: {
        int32_t x = (int32_t)(p >> 16);
        int32_t pw = 32768 - m_clampi(amt, 0, 1000) * (32768 - 4096) / 1000;
        int32_t y = x < pw ? (int32_t)((int64_t)x * 32768 / pw) : (int32_t)(32768 + (int64_t)(x - pw) * 32768 / (65536 - pw));
        return (uint32_t)m_clampi(y, 0, 65535) << 16; }
    default: return p;
    }
}
static int32_t n_warp_k(int mode, int32_t amt)
{
    switch (mode) {
    case 2: return 256 + m_clampi(amt, 0, 1000) * 7 * 256 / 1000;
    case 3: return m_clampi(amt, 0, 1000);
    case 5: return 2 + m_clampi(amt, 0, 1000) * 14 / 1000;
    case 6: return 32768 - m_clampi(amt, 0, 1000) * (32768 - 4096) / 1000;
    default: return amt;
    }
}
static int32_t n_warp_bend(int32_t x, int32_t a)
{
    int32_t u = x * (65536 - x), t = a * (u >> 16) + ((a * (u & 65535)) >> 16);
    return x + ((1049 * (t >> 10) + ((1049 * (t & 1023)) >> 10)) >> 10);
}
static uint32_t n_warp(uint32_t p, int mode, int32_t k)
{
    switch (mode) {
    case 1:
        if (k < -32768 || k > 32767) {
            int64_t x = p >> 16, a = k;
            int64_t y = x + ((((a * x * (65536 - x)) >> 16) * 1049) >> 20);
            return (uint32_t)m_clampi((int32_t)y, 0, 65535) << 16;
        }
        return (uint32_t)m_clampi(n_warp_bend((int32_t)(p >> 16), k), 0, 65535) << 16;
    case 2:
        return (uint32_t)(((uint64_t)p * (uint32_t)k) >> 8);
    case 3: {
        int32_t x = (int32_t)(p >> 16), tri = x < 32768 ? x * 2 : (65535 - x) * 2;
        return (uint32_t)(x + ((tri - x) * k) / 1000) << 16; }
    case 4: {
        int32_t x = (int32_t)(p >> 16), y;
        if (x < 32768) {
            if (k < -32768 || k > 32767) {
                int64_t u = (int64_t)x * 2;
                int32_t a = k;
                if (u > 65535) u = 65535;
                y = (int32_t)(u + ((((a * u * (65536 - u)) >> 16) * 1049) >> 20));
            } else y = n_warp_bend(x * 2, k);
            y = m_clampi(y, 0, 65535) >> 1;
        } else y = x;
        return (uint32_t)y << 16; }
    case 5: {
        int32_t x = (int32_t)(p >> 16);
        int32_t q = (x * k) >> 16;
        if (q >= k) q = k - 1;
        return (uint32_t)((q * 65536) / k) << 16; }
    case 6: {
        int32_t x = (int32_t)(p >> 16);
        int32_t y = x < k ? (x * 32768) / k : 32768 + ((x - k) * 32768) / (65536 - k);
        return (uint32_t)m_clampi(y, 0, 65535) << 16; }
    default: return p;
    }
}
static uint32_t m_isqrt64(uint64_t x)
{
    uint64_t r = 0, b = 1ull << 62;
    while (b > x) b >>= 2;
    while (b) { if (x >= r + b) { x -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; }
    return (uint32_t)r;
}
static uint32_t m_isqrt32(uint32_t x)
{
    uint32_t r = 0, b = 1u << 30;
    while (b > x) b >>= 2;
    while (b) { if (x >= r + b) { x -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; }
    return r;
}

static long long m_bad, m_n;
#define MEQ(a, b, ...) do { m_n++; if ((a) != (b)) { if (m_bad++ < 10) { printf("  MISMATCH: " __VA_ARGS__); printf("\n"); } } } while (0)
static int math_test(void)
{
    int32_t x, a, b, i;
    int mode;
    rs = 0x1415926u;
    /* soft clip: every input that is not clamped, and beyond; random 32-bit values */
    for (x = -200000; x <= 200000; x++) MEQ(o_softclip(x), n_softclip(x), "softclip %d", x);
    for (i = 0; i < 2000000; i++) { x = (int32_t)rnd(); MEQ(o_softclip(x), n_softclip(x), "softclip %d", x); }
    printf("math: soft clip          %lld points\n", m_n);
    /* warp: every amount -1000..1000 with every 16-bit phase (SYNC also multiplies the low bits: random phases too) */
    for (mode = 1; mode <= 6; mode++) {
        long long n0 = m_n;
        for (a = -1000; a <= 1000; a++) {
            int32_t k = n_warp_k(mode, a);
            uint32_t p, lo = rnd() & 0xFFFFu;
            for (p = 0; p < 65536u; p++) { uint32_t ph = (p << 16) | lo; MEQ(o_warp(ph, mode, a), n_warp(ph, mode, k), "warp %d amt %d ph %08x", mode, a, ph); }
            for (i = 0; i < 2000; i++) { uint32_t ph = rnd(); MEQ(o_warp(ph, mode, a), n_warp(ph, mode, k), "warp %d amt %d ph %08x", mode, a, ph); }
        }
        for (i = 0; i < 3000000; i++) {     /* any amount at all (not reachable from a parameter): the wide ones take the old line */
            int32_t am = (int32_t)rnd() >> (rnd() & 15); uint32_t ph = rnd();
            MEQ(o_warp(ph, mode, am), n_warp(ph, mode, n_warp_k(mode, am)), "warp %d amt %d ph %08x", mode, am, ph);
        }
        printf("math: warp mode %d        %lld points\n", mode, m_n - n0);
    }
    {   /* pink noise poles: (b x c) >> 15 against b + ((b x (c - 32768)) >> 15), over twice the range each state can reach */
        long long n0 = m_n;
        for (b = -3000000; b <= 3000000; b++) MEQ((int32_t)(((int64_t)b * 32687) >> 15), b + ((b * -81) >> 15), "pink b0 %d", b);
        for (b = -600000; b <= 600000; b++) MEQ((int32_t)(((int64_t)b * 31554) >> 15), b + ((b * -1214) >> 15), "pink b1 %d", b);
        for (b = -150000; b <= 150000; b++) MEQ((int32_t)(((int64_t)b * 18678) >> 15), b + ((b * -14090) >> 15), "pink b2 %d", b);
        /* the states' reach: the worst input every sample, in both directions */
        {   int32_t s0 = 0, s1 = 0, s2 = 0, m0 = 0, m1 = 0, m2 = 0, sg;
            for (sg = -1; sg <= 1; sg += 2) for (i = 0, s0 = s1 = s2 = 0; i < 200000; i++) {
                int32_t w = sg < 0 ? -32768 : 32767;
                s0 = s0 + ((s0 * -81) >> 15) + ((w * 3245) >> 15); s1 = s1 + ((s1 * -1214) >> 15) + ((w * 9716) >> 15); s2 = s2 + ((s2 * -14090) >> 15) + ((w * 34495) >> 15);
                if (abs(s0) > m0) m0 = abs(s0);
                if (abs(s1) > m1) m1 = abs(s1);
                if (abs(s2) > m2) m2 = abs(s2);
            }
            m_n++; if (m0 > 1500000 || m1 > 300000 || m2 > 90000) { m_bad++; printf("  pink states reach %d %d %d\n", m0, m1, m2); }
            printf("math: pink noise         %lld points (states reach at most %d, %d, %d)\n", m_n - n0, m0, m1, m2);
        }
        /* geiger: level 0..28191 x white -32768..32767 */
        for (a = 0; a <= 28191; a += 3) for (b = -32768; b <= 32767; b += 5) MEQ((int32_t)(((int64_t)a * b) >> 14), (a * b) >> 14, "geiger %d %d", a, b);
    }
    {   /* sub: sine and triangle scaled by SUBAMP (the value is an int16) */
        long long n0 = m_n;
        for (x = -32768; x <= 32767; x++) MEQ((int32_t)(((int64_t)x * 29490) >> 15), (x * 29490) >> 15, "subamp %d", x);
        /* pulse width: duty 40..500 (and every duty under 1000) x 2^32 / 1000; and the scale */
        for (a = 0; a < 1000; a++) MEQ((uint32_t)((uint64_t)a * 4294967296ull / 1000u), (uint32_t)a * 4294967u + (uint32_t)a * 296u / 1000u, "subthr %d", a);
        for (a = 500; a <= 1000; a++) MEQ((int32_t)(32768ll * 500 / a), 16384000 / a, "subsc %d", a);
        printf("math: sub                %lld points\n", m_n - n0);
    }
    {   /* pan: every gain 0..32768 at every pan step */
        long long n0 = m_n;
        for (a = 0; a <= 32768; a++) for (b = 0; b <= 32767; b += 13)
            MEQ((int32_t)((((int64_t)a * b) >> 15) * 46341 >> 15), (((a * b) >> 15) * 46341) >> 15, "pan %d %d", a, b);
        for (a = 0; a <= 32768; a++) MEQ((int32_t)((((int64_t)a * 32767) >> 15) * 46341 >> 15), (((a * 32767) >> 15) * 46341) >> 15, "pan %d top", a);
        printf("math: pan gains          %lld points\n", m_n - n0);
    }
    {   /* unison: lanes 1..5, BLEND 0..1000, LEVEL 0..1000: the norm (32-bit root) and each lane's gain */
        long long n0 = m_n;
        int n, u, blend, lev;
        for (n = 1; n <= 5; n++) for (blend = 0; blend <= 1000; blend++) {
            int32_t w[5], sumsq = 0, nrm_o, nrm_n;
            for (u = 0; u < n; u++) {
                int32_t centre = (n >= 3 && (n & 1) && u == n / 2);
                w[u] = (n >= 3 && (n & 1) && !centre) ? blend * 1024 / 1000 : 1024;
                sumsq += w[u] * w[u] / 16;
            }
            nrm_o = (int32_t)m_isqrt64((uint64_t)sumsq * 16u);
            nrm_n = (uint32_t)sumsq < (1u << 28) ? (int32_t)m_isqrt32((uint32_t)sumsq * 16u) : (int32_t)m_isqrt64((uint64_t)sumsq * 16u);
            MEQ(nrm_o, nrm_n, "norm n %d blend %d", n, blend);
            for (u = 0; u < n; u++) for (lev = 0; lev <= 1000; lev++) {
                int32_t go = (int32_t)(((int64_t)w[u] * 32768) / (nrm_o ? nrm_o : 1)), gn;
                go = (int32_t)(((int64_t)go * lev * 32768 / 1000) >> 15);
                gn = (w[u] * 32768) / (nrm_n ? nrm_n : 1);
                if (gn >= 0 && gn <= 65536) gn = gn * lev / 1000;
                else gn = (int32_t)(((int64_t)gn * lev * 32768 / 1000) >> 15);
                MEQ(go, gn, "gain n %d blend %d lane %d level %d", n, blend, u, lev);
            }
        }
        for (i = 0; i < 6000000; i++) MEQ(m_isqrt64((uint64_t)(uint32_t)i), m_isqrt32((uint32_t)i), "isqrt %d", i);
        for (i = 0; i < 3000000; i++) { uint32_t q = rnd(); MEQ(m_isqrt64(q), m_isqrt32(q), "isqrt %u", q); }
        printf("math: unison gains, root %lld points\n", m_n - n0);
    }
    {   /* velocity gain, the matrix, the frame position, FM headroom, the noise filter's step */
        long long n0 = m_n;
        int vel, va, wtpos, nf, fm, nfilt;
        for (vel = 1; vel <= 127; vel++) for (va = 0; va <= 1000; va++) {
            int32_t v15 = vel * 32767 / 127;
            MEQ(32768 - (int32_t)(((int64_t)(32768 - v15) * va) / 1000), 32768 - ((32768 - v15) * va) / 1000, "velgain %d %d", vel, va);
        }
        for (a = -32768; a <= 32768; a += 7) for (b = -32768; b <= 32767; b += 11) MEQ((int32_t)(((int64_t)a * b) >> 15), (a * b) >> 15, "matrix %d %d", a, b);
        for (wtpos = 0; wtpos <= 1000; wtpos++) for (nf = 1; nf <= 200; nf++) {
            int64_t fp = (int64_t)wtpos * (nf - 1) * 65536 / 1000;
            int32_t f0o = (int32_t)(fp >> 16), fro = (int32_t)(fp & 0xFFFF), f0n, frn;
            uint32_t xx = (uint32_t)wtpos * (uint32_t)(nf - 1);
            if (xx <= 65535u) { uint32_t q = xx * 65536u / 1000u; frn = (int32_t)(q & 0xFFFFu); f0n = (int32_t)(q >> 16); }
            else { frn = fro; f0n = f0o; }
            MEQ(f0o, f0n, "frame %d of %d", wtpos, nf); MEQ(fro, frn, "frame share %d of %d", wtpos, nf);
        }
        for (i = 0; i < 20000000; i++) {
            uint32_t ie = rnd() >> (rnd() & 15), q, r;
            fm = 1 + (int)(rnd() % 1000u);
            q = ie / 500u; r = ie - q * 500u;
            MEQ((uint32_t)(((uint64_t)ie * (1000u + 2u * (uint32_t)fm)) / 1000u), ie + q * (uint32_t)fm + r * (uint32_t)fm / 500u, "fm room %u %d", ie, fm);
        }
        for (nfilt = -1000; nfilt <= 1000; nfilt++) if (nfilt) {
            int amt = (nfilt < 0 ? -nfilt : nfilt) * 8, sh = amt / 1000, fr = amt % 1000;
            int32_t aa = 32767 >> sh, bb = aa >> 1;
            MEQ(aa - (int32_t)(((int64_t)(aa - bb) * fr) / 1000), aa - (aa - bb) * fr / 1000, "noise filter %d", nfilt);
        }
        printf("math: velocity, matrix, frame, FM room, noise filter  %lld points\n", m_n - n0);
    }
    {   /* the sequencer's playhead phase: acc x 255 / len while acc is under 2^32 / 255 */
        long long n0 = m_n;
        for (i = 0; i < 20000000; i++) {
            uint32_t len = 1u + (rnd() >> (rnd() & 15)), acc = (rnd() >> (rnd() & 15)) % len;
            MEQ((uint8_t)(((uint64_t)acc * 255u) / len), (uint8_t)(acc < 16843009u ? acc * 255u / len : ((uint64_t)acc * 255u) / len), "phase8 %u %u", acc, len);
        }
        for (a = 16843000; a < 16843020; a++) MEQ((uint8_t)(((uint64_t)(uint32_t)a * 255u) / 4000000000u), (uint8_t)((uint32_t)a < 16843009u ? (uint32_t)a * 255u / 4000000000u : ((uint64_t)(uint32_t)a * 255u) / 4000000000u), "phase8 edge %d", a);
        printf("math: sequencer phase    %lld points\n", m_n - n0);
    }
    printf("cpu_bench --math: %lld comparisons, %lld differ\n", m_n, m_bad);
    return m_bad ? 1 : 0;
}

int main(int argc, char **argv)
{
    int i, mode = 0, nf = 200, par = 0;
    uint32_t seed = 0x1415u;
    const char *only = 0;
    double spin = 0;
    tables_init();
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--hash")) mode = 1;
        else if (!strcmp(argv[i], "--check")) mode = 2;
        else if (!strcmp(argv[i], "--fuzz")) { mode = 3; if (i + 1 < argc && argv[i + 1][0] != '-') nf = atoi(argv[++i]); if (i + 1 < argc && argv[i + 1][0] != '-') seed = (uint32_t)strtoul(argv[++i], 0, 0); }
        else if (!strcmp(argv[i], "--par")) par = 1;
        else if (!strcmp(argv[i], "--math")) mode = 4;
        else if (!strcmp(argv[i], "--only") && i + 1 < argc) only = argv[++i];
        else if (!strcmp(argv[i], "--spin") && i + 1 < argc) spin = atof(argv[++i]);
    }
    if (mode == 4) return math_test();
    if (mode == 3) {
        int silent = 0;
        for (i = 0; i < nf; i++) {
            long long e;
            uint32_t h;
            rs = seed * 2654435761u + (uint32_t)i * 40503u + 1u;
            h = fuzz_case(i, par && (i & 1), &e);
            silent += e == 0;
            printf("fuzz %4d %08x %lld\n", i, h, e);
        }
        printf("fuzz: %d cases, %d silent\n", nf, silent);
        return 0;
    }
    if (spin > 0) {                             /* for a profiler: hold the first --only scene's chord for that many seconds */
        static int16_t buf[512];
        double t0 = now_ns();
        for (i = 0; i < NSC; i++) if (!only || strstr(SC[i].name, only)) break;
        if (i == NSC) return 1;
        synth_new(SC[i].patch); apply(SC[i].set);
        { int k; for (k = 0; k < SC[i].notes; k++) wt_synth_note_on(&S, CHORD[k], 100); }
        while (now_ns() - t0 < spin * 1e9) wt_synth_render(&S, buf, 256);
        return 0;
    }
    if (mode == 1) { for (i = 0; i < NSC; i++) printf("0x%08xu,   /* %s */\n", scene_run(&SC[i], 0, 0), SC[i].name); return 0; }
    if (mode == 2) {
        int bad = 0;
        if ((int)(sizeof RC17 / sizeof RC17[0]) != NSC) { puts("cpu_bench: the rc17 table does not match the scenes"); return 1; }
        for (i = 0; i < NSC; i++) { uint32_t h = scene_run(&SC[i], 0, 0); if (h != RC17[i]) { bad++; printf("  DIFFERS: %s %08x, rc17 %08x\n", SC[i].name, h, RC17[i]); } }
        printf("cpu_bench --check: %d scenes, %d differ from rc17\n", NSC, bad);
        return bad ? 1 : 0;
    }
    printf("%-18s %5s %9s %8s %7s %6s  %s\n", "scene", "notes", "ns/frame", "% of rt", "voices", "post", "hash");
    {   double sum = 0;
        for (i = 0; i < NSC; i++) {
            double best = 1e30, ns, split[2];
            uint32_t h = 0;
            int r;
            if (only && !strstr(SC[i].name, only)) continue;
            {   double spent = 0;                                   /* the best of at least 5 runs, and of 0.3 s of timed render: a light scene needs many */
                for (r = 0; r < 5 || (spent < 3e8 && r < 60); r++) { h = scene_run(&SC[i], &ns, 0); if (ns < best) best = ns; spent += ns * 88064.0; }
            }
            wt_clock = tick; scene_run(&SC[i], 0, split); wt_clock = 0;
            sum += best;
            printf("%-18s %5d %9.1f %7.3f%% %6.0f%% %5.0f%%  %08x\n", SC[i].name, SC[i].notes, best, best * 44100.0 / 1e7, 100.0 * split[0], 100.0 * split[1], h);
        }
        printf("%-18s %5s %9.1f\n", "sum", "", sum);
    }
    return 0;
}
