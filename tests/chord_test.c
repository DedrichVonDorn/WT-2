/* SPDX-License-Identifier: GPL-3.0-only */
/* WT-2 only: chord headroom, the gain rider, unison on the top note, and the CPU governor.
 * Also prints host CPU (fraction of realtime) and the synth object size. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "wt_core.h"
#include "wt_patch.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static wt_table_t gtab;
static wt_synth_t synth;

static int iabs(int x) { return x < 0 ? -x : x; }

static void base(wt_synth_t *s)
{
    wt_synth_init(s);
    wt_synth_set_table(s, 0, &gtab);
    wt_synth_set_param(s, P_OSC(0, O_TABLE), 0);
    wt_synth_set_param(s, P_OSC(0, O_ON), 1);
    wt_synth_set_param(s, P_OSC(0, O_RAND), 0);
    wt_synth_set_param(s, P_OSC(0, O_DETUNE), 0);
    wt_synth_set_param(s, P_OSC(0, O_UNI), 1);
    wt_synth_set_param(s, P_OSC(1, O_ON), 0);
    wt_synth_set_param(s, P_F_TYPE, 0);
    wt_synth_set_param(s, P_SYN_DIST, 0);
    wt_synth_set_param(s, P_DR_DIST, 0);
    wt_synth_set_param(s, P_DR_KIT, 0);
    wt_synth_set_param(s, P_CH_MIX, 0);
    wt_synth_set_param(s, wt_param_find("FX_COMP"), 0);
    wt_synth_set_param(s, P_CPUMODE, 0);
}

/* peak and hard-clip count over `frames` samples, ignoring the first `skip` frames */
static void render_notes(wt_synth_t *s, const int *notes, int nn, int frames, int skip, int *peak, int *clips)
{
    int16_t buf[512];                                          /* stereo: two samples per frame */
    int i, done = 0;
    *peak = 0; *clips = 0;
    for (i = 0; i < nn; i++) wt_synth_note_on(s, notes[i], 110);
    while (done + 16 <= frames) {
        int m = frames - done > 256 ? 256 : frames - done;
        m -= m % 16;
        wt_synth_render(s, buf, m);
        if (done + m > skip) {
            int from = done >= skip ? 0 : (skip - done) * 2;
            for (i = from; i < m * 2; i++) {
                int a = iabs(buf[i]);
                if (a > *peak) *peak = a;
                if (a >= 32767) (*clips)++;
            }
        }
        done += m;
    }
}


/* WT-2 reverb spaces: a short pluck with the reverb send up, then the tail after note-off.
 * Returns the estimated RT60 in ms (3 x the time the 10 ms RMS takes to fall 20 dB from its post-release peak); *pk = tail peak. */
static int space_tail(int space, int *pk)
{
    static int16_t buf[2 * 441];
    double ref = 0; int t, t40 = -1, n = 0;
    base(&synth);
    wt_synth_set_param(&synth, P_ENV(0, E_DEC), 100); wt_synth_set_param(&synth, P_ENV(0, E_SUS), 0); wt_synth_set_param(&synth, P_ENV(0, E_REL), 20);
    wt_synth_set_param(&synth, P_FX_RVSEND, 127);
    wt_synth_set_param(&synth, P_RV_SPACE, space);
    wt_synth_note_on(&synth, 60, 110);
    wt_synth_render(&synth, buf, 441); wt_synth_render(&synth, buf, 441);
    wt_synth_note_off(&synth, 60);
    *pk = 0;
    for (t = 0; t < 1400; t++) {                                       /* 14 s in 10 ms windows */
        double e = 0; int i;
        wt_synth_render(&synth, buf, 441);
        for (i = 0; i < 2 * 441; i++) { e += (double)buf[i] * buf[i]; if (iabs(buf[i]) > *pk) *pk = iabs(buf[i]); }
        if (t >= 2 && t < 12 && e > ref) ref = e;                      /* the tail's level just after the dry pluck has gone */
        if (t >= 12 && t40 < 0 && e < ref * 1e-2) t40 = t - 2;
        n++;
    }
    return t40 < 0 ? 99999 : t40 * 30;
}

static int voice_of(const wt_synth_t *s, int note)
{
    int i;
    for (i = 0; i < WT_NVOICES; i++) if (s->v[i].active && s->v[i].note == note) return i;
    return -1;
}

/* seconds of CPU per second of audio */
static double cpu_load(void (*setup)(wt_synth_t *), int audio_frames)
{
    int16_t buf[512];
    int done = 0;
    clock_t t0, t1;
    setup(&synth);
    t0 = clock();
    while (done + 256 <= audio_frames) { wt_synth_render(&synth, buf, 256); done += 256; }
    t1 = clock();
    return ((double)(t1 - t0) / (double)CLOCKS_PER_SEC) / ((double)done / 44100.0);
}

static void setup_one(wt_synth_t *s) { int n = 60; base(s); wt_synth_note_on(s, n, 110); }
static void setup_four(wt_synth_t *s)
{
    int i, n[4] = {48, 55, 60, 64};
    base(s);
    wt_synth_set_param(s, P_OSC(0, O_UNI), 5);
    wt_synth_set_param(s, P_OSC(1, O_ON), 1);
    wt_synth_set_param(s, P_OSC(1, O_UNI), 5);
    wt_synth_set_param(s, P_OSC(1, O_RAND), 0);
    wt_synth_set_param(s, P_F_TYPE, 1);
    wt_synth_set_param(s, P_F_DRIVE, 700);
    for (i = 0; i < 4; i++) wt_synth_note_on(s, n[i], 110);
}
static void setup_chorus(wt_synth_t *s) { setup_four(s); wt_synth_set_param(s, P_CH_MIX, 800); wt_synth_set_param(s, P_CH_DEPTH, 800); }
static void setup_hyper(wt_synth_t *s) { setup_four(s); wt_synth_set_param(s, P_CH_MIX, 0); wt_synth_set_param(s, P_DR_DIST, 7); }
static void setup_dist(wt_synth_t *s) { setup_four(s); wt_synth_set_param(s, P_SYN_DIST, 2); wt_synth_set_param(s, P_SYN_DRIVE, 90); }
static void setup_comp(wt_synth_t *s) { setup_four(s); wt_synth_set_param(s, wt_param_find("FX_COMP"), 90); }
static int clip_t;
static void setup_clip(wt_synth_t *s) { setup_four(s); wt_synth_set_param(s, P_CLIP_TYPE, WT_CLIP_TYPE0 + clip_t); wt_synth_set_param(s, P_CLIP_DRIVE, WT_CLIP_DRIVE0 + 24); wt_synth_set_param(s, P_CLIP_THR, WT_CLIP_THR0 - 12); }
static void setup_pwm(wt_synth_t *s) { setup_four(s); wt_synth_set_param(s, P_OSC(0, O_WARPMODE), 6); wt_synth_set_param(s, P_OSC(0, O_WARP), 700); }

/* the synth distortion's Clip threshold (DIST_THR): the scene web/test_wasm2.mjs renders too (wt_w_init's tables, the init patch) */
static wt_table_t dtab[3]; static wt_sample_t dsm[3];
static uint32_t dist_hash(int type, int thr, int *peak)
{
    static int ready; int16_t p[P_COUNT], buf[256]; uint32_t h = 2166136261u; int i, n;
    if (!ready) { wt_sample_t g[3]; ready = 1; wt_gen_basic_shapes(&dtab[0]); wt_gen_fold_sine(&dtab[1]); wt_gen_odd_even(&dtab[2]); wt_gen_samples(g); for (i = 0; i < 3; i++) dsm[i] = g[i]; }
    wt_synth_init(&synth);
    for (i = 0; i < 3; i++) { wt_synth_set_table(&synth, i, &dtab[i]); wt_synth_set_sample(&synth, i, &dsm[i]); }
    wt_patch_values("init", p); for (i = 0; i < P_COUNT; i++) wt_synth_set_param(&synth, i, p[i]);
    wt_synth_set_param(&synth, P_SYN_DIST, type); wt_synth_set_param(&synth, P_SYN_DRIVE, 100); wt_synth_set_param(&synth, P_DIST_THR, thr);
    wt_synth_key_on(&synth, 57, 100); wt_synth_key_on(&synth, 64, 90);
    *peak = 0;
    for (n = 0; n < 22050; n += 128) { wt_synth_render(&synth, buf, 128); for (i = 0; i < 256; i++) { h = (h ^ (uint16_t)buf[i]) * 16777619u; if (iabs(buf[i]) > *peak) *peak = iabs(buf[i]); } }
    return h;
}

int main(void)
{
    int one_pk, four_pk, loud_pk, clips, i;
    const int same = 60, chord[4] = {60, 60, 60, 60};
    wt_global_init();
    wt_gen_saw(&gtab);
    printf("sizeof wt_synth_t %zu  wt_voice_t %zu  (host, WT-2)\n", sizeof(wt_synth_t), sizeof(wt_voice_t));
    base(&synth);
    CHECK(P_COUNT == (WT_NODRUMS ? 208 : 206), "param count %d", P_COUNT);
    CHECK(wt_param_desc[P_OSC(0, O_WARPMODE)].max == 6, "warp max %d", wt_param_desc[P_OSC(0, O_WARPMODE)].max);
    CHECK(wt_param_find("UNI_TOP") == P_DR_KIT && wt_param_find("HYPER") == P_DR_DIST, "renamed slots");
    CHECK(!strcmp(wt_dst_names[D_CHMIX], "CH_MIX") && D_MASTER + 1 == D_SYN_DRIVE && D_COUNT == D_CLIP_OUT + 1, "destinations (rc31: the effects destinations are appended after MASTER)");
    wt_synth_set_param(&synth, P_MASTER, 350);
    wt_synth_set_param(&synth, P_OSC(0, O_LEVEL), 1000);
    render_notes(&synth, &same, 1, 12000, 1000, &one_pk, &clips);
    base(&synth);
    wt_synth_set_param(&synth, P_MASTER, 350);
    wt_synth_set_param(&synth, P_OSC(0, O_LEVEL), 1000);
    render_notes(&synth, chord, 4, 12000, 1000, &four_pk, &clips);
    printf("headroom: 1 note peak %d, 4 coherent notes peak %d, hard clips %d\n", one_pk, four_pk, clips);
    CHECK(one_pk > 400 && four_pk <= 32767 && clips == 0, "4-note peak %d clips %d", four_pk, clips);
    CHECK(four_pk * 10 < one_pk * 26 && four_pk * 10 > one_pk * 12, "4-note / 1-note = %d/%d (want about 2)", four_pk, one_pk);

    base(&synth);
    wt_synth_set_param(&synth, P_MASTER, 1000);
    wt_synth_set_param(&synth, P_OSC(0, O_LEVEL), 1000);
    wt_synth_set_param(&synth, P_OSC(0, O_UNI), 5);
    wt_synth_set_param(&synth, P_OSC(1, O_ON), 1);
    wt_synth_set_param(&synth, P_OSC(1, O_LEVEL), 1000);
    wt_synth_set_param(&synth, P_OSC(1, O_UNI), 5);
    render_notes(&synth, chord, 4, 20000, 6000, &loud_pk, &clips);
    printf("rider: sustained peak %d, samples on the rail %d, gain %d\n", loud_pk, clips, synth.lim_g);
    CHECK(loud_pk <= 32767 && clips < 8 && loud_pk < 30000 && loud_pk > 16000, "rider peak %d clips %d gain %d", loud_pk, clips, synth.lim_g);

    /* extra warp modes play and stay inside the converter */
    for (i = 4; i <= 6; i++) {
        int pk, cl;
        base(&synth);
        wt_synth_set_param(&synth, P_OSC(0, O_WARPMODE), i);
        wt_synth_set_param(&synth, P_OSC(0, O_WARP), 800);
        render_notes(&synth, &same, 1, 4000, 500, &pk, &cl);
        CHECK(pk > 200 && pk <= 32767 && cl == 0, "warp mode %d peak %d clips %d", i, pk, cl);
    }
    {   int dry, wet, cl;
        base(&synth);
        render_notes(&synth, &same, 1, 8000, 2000, &dry, &cl);
        base(&synth);
        wt_synth_set_param(&synth, P_DR_DIST, 7);
        render_notes(&synth, &same, 1, 8000, 2000, &wet, &cl);
        printf("hyper: dry %d wet %d\n", dry, wet);
        CHECK(wet > 200 && wet <= 32767 && wet != dry, "hyper peak %d (dry %d)", wet, dry);
    }

    /* UNI_TOP: only the highest note keeps the full unison */
    base(&synth);
    wt_synth_set_param(&synth, P_DR_KIT, 1);
    wt_synth_set_param(&synth, P_OSC(0, O_UNI), 5);
    {   int notes[2] = {48, 72}, lo, hi, pk, cl;
        render_notes(&synth, notes, 2, 64, 0, &pk, &cl);
        lo = voice_of(&synth, 48); hi = voice_of(&synth, 72);
        printf("uni_top: low lanes %d, high lanes %d\n", lo >= 0 ? wt_voice_lanes(&synth, lo) : -1, hi >= 0 ? wt_voice_lanes(&synth, hi) : -1);
        CHECK(lo >= 0 && hi >= 0 && wt_voice_lanes(&synth, hi) > wt_voice_lanes(&synth, lo), "UNI_TOP lanes low %d high %d", lo >= 0 ? wt_voice_lanes(&synth, lo) : -1, hi >= 0 ? wt_voice_lanes(&synth, hi) : -1);
        CHECK(wt_voice_lanes(&synth, hi) == 5 && wt_voice_lanes(&synth, lo) == 1, "UNI_TOP spread");
    }

    /* overload: shed unison on the newest notes; every note still sounds */
    base(&synth);
    wt_synth_set_param(&synth, P_CPUMODE, 2);
    wt_synth_set_param(&synth, P_OSC(0, O_UNI), 5);
    wt_synth_set_param(&synth, P_OSC(1, O_ON), 1);
    wt_synth_set_param(&synth, P_OSC(1, O_UNI), 5);
    {   int notes[4] = {48, 52, 55, 60}, pk, cl, nact = 0, oldest = -1, newest = -1;
        uint32_t oage = 0xFFFFFFFFu, nage = 0;
        for (i = 0; i < 4; i++) wt_synth_note_on(&synth, notes[i], 100);
        for (i = 0; i < 6; i++) wt_synth_load(&synth, 90);
        render_notes(&synth, notes, 0, 64, 0, &pk, &cl);   /* notes already started */
        for (i = 0; i < WT_NVOICES; i++) if (synth.v[i].active) {
            nact++;
            if (synth.v[i].age < oage) { oage = synth.v[i].age; oldest = i; }
            if (synth.v[i].age >= nage) { nage = synth.v[i].age; newest = i; }
        }
        printf("governor: budget %d, oldest lanes %d, newest lanes %d, voices %d\n",
               synth.lane_budget, oldest >= 0 ? wt_voice_lanes(&synth, oldest) : -1, newest >= 0 ? wt_voice_lanes(&synth, newest) : -1, nact);
        CHECK(nact == 4 && oldest >= 0 && newest >= 0, "voices kept %d", nact);
        CHECK(wt_voice_lanes(&synth, oldest) >= wt_voice_lanes(&synth, newest), "oldest keeps lanes");
        CHECK(wt_voice_lanes(&synth, newest) >= 1 && wt_voice_lanes(&synth, newest) < 10, "newest shed to %d", newest >= 0 ? wt_voice_lanes(&synth, newest) : -1);
    }

    {   /* reverb spaces: CLASSIC is the default, old 127 maps to CLASSIC, and the tails grow from BATHROOM to CATHEDRAL */
        int sp, rt[FX_RV_NSPACES], pk;
        CHECK(wt_param_desc[P_RV_SPACE].def == 0 && wt_param_desc[P_RV_SPACE].max == FX_RV_NSPACES - 1, "RV_SPACE desc");
        base(&synth); wt_synth_set_param(&synth, P_RV_SPACE, 127);
        CHECK(synth.p[P_RV_SPACE] == 0, "stored 127 -> CLASSIC (%d)", synth.p[P_RV_SPACE]);
        for (sp = 0; sp < FX_RV_NSPACES; sp++) {
            rt[sp] = space_tail(sp, &pk);
            printf("space %-10s rt60 ~ %5d ms  peak %d\n", wt_fx_space_names[sp], rt[sp], pk);
            CHECK(pk > 200 && pk <= 32767 && rt[sp] < 99999, "space %d peak %d rt %d", sp, pk, rt[sp]);
        }
        CHECK(rt[1] < rt[3] && rt[3] < rt[7] && rt[7] < rt[8] && rt[8] < rt[9] && rt[9] < rt[10], "tails grow");
        CHECK(rt[10] > 6000 && rt[1] < 800, "bathroom %d cathedral %d", rt[1], rt[10]);
    }
    {   /* per-source filter routing: OSC A off the filter bypasses a closed lowpass */
        int on_pk, off_pk, cl, n[1] = {60};
        base(&synth); wt_synth_set_param(&synth, P_F_TYPE, 1); wt_synth_set_param(&synth, P_F_MIX, 1000); wt_synth_set_param(&synth, P_F_CUTOFF, 0); render_notes(&synth, n, 1, 8192, 4096, &on_pk, &cl);
        base(&synth); wt_synth_set_param(&synth, P_F_TYPE, 1); wt_synth_set_param(&synth, P_F_MIX, 1000); wt_synth_set_param(&synth, P_F_CUTOFF, 0); wt_synth_set_param(&synth, P_OSC(0, O_FLT), 0); render_notes(&synth, n, 1, 8192, 4096, &off_pk, &cl);
        CHECK(off_pk > 4 * on_pk && off_pk > 400, "filter bypass on %d off %d", on_pk, off_pk);
    }
    {   /* host CPU, about 4 seconds of audio each. Printed for the report; not a pass/fail (the machine varies). */
        const int N = 44100 * 4;
        struct { const char *name; void (*fn)(wt_synth_t *); } c[] = {
            {"1 note, features off", setup_one},
            {"4-note heavy (uni 5+5, filter drive)", setup_four},
            {"heavy + chorus", setup_chorus},
            {"heavy + hyper", setup_hyper},
            {"heavy + synth dist", setup_dist},
            {"heavy + compressor", setup_comp},
            {"heavy + PWM warp", setup_pwm},
        };
        for (i = 0; i < 7; i++) printf("cpu %-40s %6.2f%% of realtime\n", c[i].name, 100.0 * cpu_load(c[i].fn, N));
    }
    {   /* the Clipper: old patches untouched, every type a curve, the same numbers wasm must give (build/clip_ref.txt) */
        int16_t p[P_COUNT]; int32_t x; int t, k, bad = 0; FILE *f = fopen("build/clip_ref.txt", "w");
        for (k = 0; k < WT_NPATCHES; k++) {
            wt_patch_values(wt_patch_names[k], p);
            if (p[P_CLIP_TYPE] != WT_CLIP_TYPE0 || p[P_CLIP_DRIVE] != WT_CLIP_DRIVE0 || p[P_CLIP_THR] != WT_CLIP_THR0 || p[P_CLIP_MIX] != 255 || p[P_CLIP_OUT] != WT_CLIP_OUT0) bad++;
        }
        CHECK(bad == 0, "factory patches load the Clipper at its defaults (%d not)", bad);
        CHECK(wt_param_find("CLIP_TYPE") == P_DR_SEQ && wt_param_find("CLIP_OUT") == P_DR_SOFT && wt_param_find("DR_SEQ") < 0, "Clipper slots");
        for (k = 0; k < P_COUNT; k++) p[k] = wt_param_desc[k].def;
        for (x = -80000; x <= 80000; x++) if (wt_clip_curve(p, x) != (x > 32767 ? 32767 : x < -32768 ? -32768 : x)) bad++;
        CHECK(bad == 0, "Soft at the defaults = the old clamp (%d differ)", bad);
        for (t = 0; t < WT_CLIP_NTYPES; t++) {
            uint32_t h = 2166136261u; int16_t buf[512]; int n;
            p[P_CLIP_TYPE] = WT_CLIP_TYPE0 + t; p[P_CLIP_DRIVE] = WT_CLIP_DRIVE0 + 24; p[P_CLIP_THR] = WT_CLIP_THR0 - 12; p[P_CLIP_MIX] = WT_CLIP_MIX0 + 80; p[P_CLIP_OUT] = WT_CLIP_OUT0 - 4;
            for (x = -40000; x <= 40000; x += 7) h = (h ^ (uint32_t)wt_clip_curve(p, x)) * 16777619u;
            if (f) fprintf(f, "%s %u\n", wt_clip_names[t], h);
            clip_t = t; base(&synth); wt_synth_set_param(&synth, P_CLIP_TYPE, WT_CLIP_TYPE0 + t); wt_synth_set_param(&synth, P_CLIP_DRIVE, WT_CLIP_DRIVE0 + 24); wt_synth_set_param(&synth, P_CLIP_THR, WT_CLIP_THR0 - 12);
            wt_synth_note_on(&synth, 57, 100);
            for (n = 0; n < 22050; n += 128) { int j; wt_synth_render(&synth, buf, 128); for (j = 0; j < 256; j++) h = (h ^ (uint16_t)buf[j]) * 16777619u; }
            printf("clip %-5s hash %08x\n", wt_clip_names[t], h);
        }
        if (f) fclose(f);
        {   const int N = 44100 * 4; double b0 = cpu_load(setup_four, N);
            for (t = 0; t < WT_CLIP_NTYPES; t++) { clock_t c0; volatile int32_t acc = 0; double ns;
                clip_t = t; printf("cpu heavy + clip %-5s %6.2f%% of realtime (heavy alone %.2f%%)", wt_clip_names[t], 100.0 * cpu_load(setup_clip, N), 100.0 * b0);
                p[P_CLIP_TYPE] = WT_CLIP_TYPE0 + t; c0 = clock();
                for (x = 0; x < 4000000; x++) acc += wt_clip_curve(p, (x * 37) % 120000 - 60000);
                ns = (double)(clock() - c0) / CLOCKS_PER_SEC * 1e9 / 4000000; printf("  curve call %.1f ns\n", ns);
            }
        }
    }
    {   /* DIST_THR: at 0 dB every distortion mode renders exactly as rc1 (c2a64c6) did; lower, only Clip changes, and its peak drops */
        static const uint32_t rc1[8] = {0, 3839869993u, 3517661545u, 2485191097u, 875177929u, 4095042631u, 3665320753u, 2841287667u};
        int16_t p[P_COUNT]; int t, k, bad = 0, pk0, pk1, pk2; FILE *f = fopen("build/dist_ref.txt", "w");
        CHECK(wt_param_find("DIST_THR") == P_DR_MUTE && wt_param_find("DR_MUTE") < 0 && wt_param_desc[P_DIST_THR].min == -48 && wt_param_desc[P_DIST_THR].max == 0 && wt_param_desc[P_DIST_THR].def == 0, "DIST_THR slot and range");
        for (k = 0; k < WT_NPATCHES; k++) { wt_patch_values(wt_patch_names[k], p); if (p[P_DIST_THR] != 0) bad++; }
        CHECK(bad == 0, "factory patches load DIST_THR at 0 dB (%d not)", bad);
        for (t = 1; t <= 7; t++) { uint32_t h = dist_hash(t, 0, &pk0); CHECK(h == rc1[t], "dist %d at 0 dB: %u, rc1 %u", t, h, rc1[t]); }
        for (t = 1; t <= 7; t++) if (t != WT_DIST_CLIP) { uint32_t h = dist_hash(t, -12, &pk0); CHECK(h == rc1[t], "dist %d ignores DIST_THR", t); }
        {   uint32_t h0 = dist_hash(WT_DIST_CLIP, 0, &pk0), h1 = dist_hash(WT_DIST_CLIP, -12, &pk1), h2 = dist_hash(WT_DIST_CLIP, -48, &pk2);
            CHECK(h1 != h0 && h2 != h1 && pk1 < pk0 && pk2 < pk1, "Clip threshold lowers the peak (%d %d %d)", pk0, pk1, pk2);
            CHECK(dist_hash(-WT_DIST_CLIP, -12, &pk1) != h1, "bypassed Clip with a threshold");
            if (f) { fprintf(f, "0 %u\n-12 %u\n-48 %u\n", h0, dist_hash(WT_DIST_CLIP, -12, &pk1), h2); fclose(f); }
            printf("dist Clip peak 0 dB %d, -6 dB %d, -24 dB %d\n", pk0, pk1, pk2);
        }
    }
    {   /* reverb low cut: the default word is the old FDR7 assignment, and those renders match the base branch bit for bit.
         * A high setting takes the low end out of the tail. The filter is on the wet return, so the dry note is not the thing under test. */
        static const uint32_t base_h[4] = {619544977u, 3457843260u, 3487576908u, 1515787164u};
        int16_t p[P_COUNT], buf[256];
        int k, bad = 0, hz0, hz20, hz1k;
        CHECK(wt_param_find("RV_LCUT") == P_FDR7 && wt_param_find("FDR7") < 0, "RV_LCUT reuses FDR7");
        CHECK(wt_param_desc[P_RV_LCUT].def == WT_RV_LCUT_OFF && wt_param_desc[P_RV_LCUT].min == WT_RV_LCUT_OFF && wt_param_desc[P_RV_LCUT].max == WT_RV_LCUT_OFF + WT_RV_LCUT_SPAN, "low cut range");
        CHECK(wt_rv_lcut_hz(WT_RV_LCUT_OFF) == 0 && wt_rv_lcut_hz(WT_RV_LCUT_OFF + 1) >= 20 && wt_rv_lcut_hz(WT_RV_LCUT_OFF + 1) <= 22, "off and 20 Hz");
        CHECK(wt_rv_lcut_hz(WT_RV_LCUT_OFF + WT_RV_LCUT_SPAN) == 1000, "top is 1 kHz (%d)", wt_rv_lcut_hz(WT_RV_LCUT_OFF + WT_RV_LCUT_SPAN));
        hz0 = wt_rv_lcut_hz(WT_RV_LCUT_OFF); hz20 = wt_rv_lcut_hz(WT_RV_LCUT_OFF + 1); hz1k = wt_rv_lcut_hz(WT_RV_LCUT_OFF + WT_RV_LCUT_SPAN);
        printf("low cut Hz: off %d, first %d, top %d\n", hz0, hz20, hz1k);
        for (k = 0; k < WT_NPATCHES; k++) { wt_patch_values(wt_patch_names[k], p); if (p[P_RV_LCUT] != WT_RV_LCUT_OFF) bad++; }
        CHECK(bad == 0, "factory patches load the low cut flat (%d not)", bad);
        wt_synth_init(&synth); wt_synth_set_param(&synth, P_RV_LCUT, 100); CHECK(synth.p[P_RV_LCUT] == WT_RV_LCUT_OFF, "a stray fader word stays flat (%d)", synth.p[P_RV_LCUT]);
        wt_synth_set_param(&synth, P_RV_LCUT, 30000); CHECK(synth.p[P_RV_LCUT] == WT_RV_LCUT_OFF, "above the knob stays flat");
        {
            wt_table_t t[3]; wt_sample_t g[3], sm[3];
            const char *names[4] = {"init", "rev0", "rev3", "pad"};
            int si, send[4] = {0, 110, 110, 0}, spc[4] = {0, 0, 3, 0};
            FILE *f = fopen("build/lcut_ref.txt", "w");
            wt_gen_basic_shapes(&t[0]); wt_gen_fold_sine(&t[1]); wt_gen_odd_even(&t[2]); wt_gen_samples(g);
            for (si = 0; si < 3; si++) sm[si] = g[si];
            for (si = 0; si < 4; si++) {
                uint32_t h = 2166136261u; int n, j;
                wt_synth_init(&synth);
                for (j = 0; j < 3; j++) { wt_synth_set_table(&synth, j, &t[j]); wt_synth_set_sample(&synth, j, &sm[j]); }
                wt_patch_values(si == 3 ? "pad" : "init", p);
                for (j = 0; j < P_COUNT; j++) wt_synth_set_param(&synth, j, p[j]);
                if (send[si]) wt_synth_set_param(&synth, P_FX_RVSEND, send[si]);
                if (spc[si]) wt_synth_set_param(&synth, P_RV_SPACE, spc[si]);
                wt_synth_note_on(&synth, 60, 110);
                for (n = 0; n < 22050; n += 128) { wt_synth_render(&synth, buf, 128); for (j = 0; j < 256; j++) h = (h ^ (uint16_t)buf[j]) * 16777619u; }
                wt_synth_note_off(&synth, 60);
                for (; n < 44100; n += 128) { wt_synth_render(&synth, buf, 128); for (j = 0; j < 256; j++) h = (h ^ (uint16_t)buf[j]) * 16777619u; }
                CHECK(h == base_h[si], "%s hash %u, base %u", names[si], h, base_h[si]);
                if (f) fprintf(f, "%s %u\n", names[si], h);
                printf("low cut default %-5s %u\n", names[si], h);
            }
            if (f) fclose(f);
        }
        {   /* tail after a short note: energy under ~120 Hz, low cut off against 1 kHz */
            double e_off = 0, e_cut = 0, a = 1.0 - exp(-2.0 * 3.141592653589793 * 120.0 / 44100.0);
            int pass, n, j;
            for (pass = 0; pass < 2; pass++) {
                double lp = 0, e = 0;
                base(&synth);
                wt_synth_set_param(&synth, P_ENV(0, E_DEC), 80); wt_synth_set_param(&synth, P_ENV(0, E_SUS), 0); wt_synth_set_param(&synth, P_ENV(0, E_REL), 40);
                wt_synth_set_param(&synth, P_FX_RVSEND, 127); wt_synth_set_param(&synth, P_FX0 + FX_RV_LEVEL, 110);
                wt_synth_set_param(&synth, P_RV_SPACE, 7);
                if (pass) wt_synth_set_param(&synth, P_RV_LCUT, WT_RV_LCUT_OFF + WT_RV_LCUT_SPAN);
                wt_synth_note_on(&synth, 48, 120);
                for (n = 0; n < 8000; n += 128) wt_synth_render(&synth, buf, 128);
                wt_synth_note_off(&synth, 48);
                for (n = 0; n < 20000; n += 128) {
                    wt_synth_render(&synth, buf, 128);
                    if (n < 4000) continue;                          /* let the dry release finish; then the tail */
                    for (j = 0; j < 256; j += 2) { double x = 0.5 * (buf[j] + buf[j + 1]); lp += a * (x - lp); e += lp * lp; }
                }
                if (pass) e_cut = e; else e_off = e;
            }
            printf("reverb tail low energy off %.0f, 1 kHz cut %.0f\n", e_off, e_cut);
            CHECK(e_off > 1.0e5 && e_cut * 8.0 < e_off, "low cut did not thin the tail (%.0f vs %.0f)", e_cut, e_off);
        }
    }
    {   /* per-source filter routing, the other sources: a closed lowpass, then the source taken off the filter */
        int on_pk, off_pk, cl, n[1] = {48};
        base(&synth); wt_synth_set_param(&synth, P_OSC(0, O_LEVEL), 0); wt_synth_set_param(&synth, P_SUB_ON, 1); wt_synth_set_param(&synth, P_SUB_LEVEL, 1000);
        wt_synth_set_param(&synth, P_F_TYPE, 1); wt_synth_set_param(&synth, P_F_MIX, 1000); wt_synth_set_param(&synth, P_F_CUTOFF, 0);
        wt_synth_set_param(&synth, P_SUB_FLT, 1); render_notes(&synth, n, 1, 8192, 2048, &on_pk, &cl);
        base(&synth); wt_synth_set_param(&synth, P_OSC(0, O_LEVEL), 0); wt_synth_set_param(&synth, P_SUB_ON, 1); wt_synth_set_param(&synth, P_SUB_LEVEL, 1000);
        wt_synth_set_param(&synth, P_F_TYPE, 1); wt_synth_set_param(&synth, P_F_MIX, 1000); wt_synth_set_param(&synth, P_F_CUTOFF, 0);
        wt_synth_set_param(&synth, P_SUB_FLT, 0); render_notes(&synth, n, 1, 8192, 2048, &off_pk, &cl);
        CHECK(off_pk > 4 * on_pk && off_pk > 400, "sub bypasses the filter (on %d off %d)", on_pk, off_pk);
        base(&synth); wt_synth_set_param(&synth, P_OSC(0, O_LEVEL), 0); wt_synth_set_param(&synth, P_NOI_ON, 1); wt_synth_set_param(&synth, P_NOI_LEVEL, 1000);
        wt_synth_set_param(&synth, P_F_TYPE, 1); wt_synth_set_param(&synth, P_F_MIX, 1000); wt_synth_set_param(&synth, P_F_CUTOFF, 0);
        wt_synth_set_param(&synth, P_NOI_FLT, 1); render_notes(&synth, n, 1, 8192, 2048, &on_pk, &cl);
        base(&synth); wt_synth_set_param(&synth, P_OSC(0, O_LEVEL), 0); wt_synth_set_param(&synth, P_NOI_ON, 1); wt_synth_set_param(&synth, P_NOI_LEVEL, 1000);
        wt_synth_set_param(&synth, P_F_TYPE, 1); wt_synth_set_param(&synth, P_F_MIX, 1000); wt_synth_set_param(&synth, P_F_CUTOFF, 0);
        wt_synth_set_param(&synth, P_NOI_FLT, 0); render_notes(&synth, n, 1, 8192, 2048, &off_pk, &cl);
        CHECK(off_pk > 4 * on_pk && off_pk > 400, "noise bypasses the filter (on %d off %d)", on_pk, off_pk);
    }
    printf("chord_test: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
