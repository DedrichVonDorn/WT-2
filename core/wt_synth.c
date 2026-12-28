/* SPDX-License-Identifier: GPL-3.0-only
 * WT-1 core: voices, wavetable oscillators (unison, warp), filter, envelopes, LFOs, mod matrix.
 * Integer only. Control values are recomputed every WT_CTL samples. */
#include "wt_int.h"
#if !WT_NODRUMS
#include "wt_drums.h"
#endif
#ifdef WT_DEVICE                    /* firmware/src/libc.c has exactly these two */
void *memset(void *d, int c, unsigned n);
void *memcpy(void *d, const void *s, unsigned n);
#else
#include <string.h>
#endif

/* ---------------------------------------------------------------- parameters */
const char *const wt_src_names[S_COUNT] = {"NONE", "LFO1", "LFO2", "ENV2", "ENV3", "VEL", "NOTE", "MAC1", "MAC2", "MAC3",
                                           "MAC4", "RAND", "MOD", "ACCENT"};
const char *const wt_dst_names[D_COUNT] = {"NONE", "A_WTPOS", "B_WTPOS", "A_WARP", "B_WARP", "A_DETUNE", "B_DETUNE",
                                           "A_LEVEL", "B_LEVEL", "A_PAN", "B_PAN", "A_PITCH", "B_PITCH", "A_FM", "B_FM",
                                           "A_MORPH", "B_MORPH", "CUTOFF", "RESO", "DRIVE", "SUB_PW"
#if WT_NODRUMS
                                           , "SUB_LVL", "NOI_LVL", "AMP_ATK", "AMP_DEC", "AMP_REL", "LFO1_RATE", "LFO2_RATE",
                                           "CH_MIX", "DL_SEND", "RV_SEND", "MASTER",
                                           /* cards #1649 / #1650: named as the parameters they move, so a knob finds its destination by name */
                                           "SYN_DRIVE", "FX_DRIVE", "FX_COMP", "FX_VOL", "SYN_LEVEL", "DIST_THR",
                                           "CH_RATE", "CH_DEPTH",
                                           "DL_FDBK", "DL_TONE", "DL_LEVEL", "DL_HPF", "DL_WEAR",
                                           "RV_DECAY", "RV_TONE", "RV_HPF", "RV_LEVEL", "RV_HICUT", "RV_PREDLY", "RV_LCUT",
                                           "EQ_LOW", "EQ_MID", "EQ_HIGH", "EQ_LOWF", "EQ_MIDF", "EQ_HIGHF", "EQ_Q",
                                           "CLIP_DRIVE", "CLIP_THR", "CLIP_MIX", "CLIP_OUT"
#endif
                                           };
#if WT_NODRUMS
/* the knob range of each effects destination (param units), which a matrix sum of +-1000 moves it by */
static const int16_t fxm_span[D_NFXM] = {
    127, 127, 127, 127, 1000, 48,                       /* SYN_DRIVE, FX_DRIVE, FX_COMP, FX_VOL, SYN_LEVEL, DIST_THR (0.5 dB steps) */
    1000, 1000,                                         /* CH_RATE, CH_DEPTH */
    127, 127, 127, 127, 127,                            /* DL_FDBK, DL_TONE, DL_LEVEL, DL_HPF, DL_WEAR */
    127, 127, 127, 127, WT_RV_HC_MAX, WT_RV_PRE_MAX, WT_RV_LCUT_SPAN,   /* RV_DECAY, _TONE, _HPF, _LEVEL, HI CUT, PRE-DELAY ms, LOW CUT */
    240, 240, 240, 400 - 40, 8000 - 200, 12000 - 2000, 40 - 3,          /* EQ gains (0.1 dB), frequencies (Hz, the knob ranges), Q */
    48, 48, 100, 60                                     /* CLIP_DRIVE, CLIP_THR (0.5 dB), CLIP_MIX (%), CLIP_OUT (0.5 dB) */
};
/* the X0X effects pot a destination moves (FX_*), -1 = handled where the stage runs */
static const int8_t fxm_fx[D_NFXM] = {
    -1, FX_DRIVE, FX_COMP, FX_VOLUME, -1, -1,
    -1, -1,
    FX_DL_FDBK, FX_DL_TONE, FX_DL_LEVEL, FX_DL_HPF, FX_DL_WEAR,
    FX_RV_DECAY, FX_RV_TONE, FX_RV_HPF, FX_RV_LEVEL, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1
};
#define FXM(s, d) ((s)->fxm_cur[(d) - D_FXM0])
#endif
#if WT_NODRUMS
int wt_dst_span(int d)
{
    if (d >= D_FXM0 && d < D_COUNT) return fxm_span[d - D_FXM0];
    return 0;
}
#endif

wt_param_desc_t wt_param_desc[P_COUNT];
static char pname[P_COUNT][20];
static int pdesc_ready;

/* name = a + decimal n (omitted when n < 0) + b, without libc */
static void mkname(char *d, const char *a, int n, const char *b)
{
    while (*a) *d++ = *a++;
    if (n >= 0) { if (n >= 10) *d++ = (char)('0' + n / 10); *d++ = (char)('0' + n % 10); }
    while (*b) *d++ = *b++;
    *d = 0;
}
static void pd(int id, const char *name, int mn, int mx, int def)
{
    mkname(pname[id], name, -1, "");
    wt_param_desc[id].name = pname[id];
    wt_param_desc[id].min = (int16_t)mn; wt_param_desc[id].max = (int16_t)mx; wt_param_desc[id].def = (int16_t)def;
}

static void params_init(void)
{
    int o, i, f;
    char nm[24];
    static const char *const osc_pre[2] = {"A_", "B_"};
    static const char *of[O_SIZE] = {"ON", "TABLE", "WTPOS", "WARPMODE", "WARP", "OCT", "SEMI", "FINE", "PHASE", "RAND",
                                     "UNI", "DETUNE", "BLEND", "SPREAD", "LEVEL", "PAN", "FM", "PD", "TABLE2", "MORPH", "FLT"};
    static const int omin[O_SIZE] = {0, 0, 0, 0, -1000, -3, -12, -100, 0, 0, 1, 0, 0, 0, 0, -1000, 0, 0, 0, 0, 0};
    static const int omax[O_SIZE] = {1, WT_TABLE_IDS - 1, 1000, 3, 1000, 3, 12, 100, 360, 100, WT_MAXUNI, 1000, 1000, 1000,
                                     1000, 1000, 1000, 1000, WT_TABLE_IDS - 1, 1000, 1};
    static const int odef[O_SIZE] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 250, 750, 500, 700, 0, 0, 0, 0, 0, 1};
    static const char *ef[E_SIZE] = {"DLY", "ATK", "HLD", "DEC", "SUS", "REL"};
    if (pdesc_ready) return;
    pdesc_ready = 1;
    pd(P_MASTER, "MASTER", 0, 1000, 800); pd(P_TUNE, "TUNE", -100, 100, 0); pd(P_VOICEMODE, "VOICEMODE", 0, 8, 0);
    pd(P_GLIDE, "GLIDE", 0, 1000, 0); pd(P_BEND, "BEND", 0, 24, 2); pd(P_VELAMP, "VELAMP", 0, 1000, 500);
    for (o = 0; o < 2; o++)
        for (f = 0; f < O_SIZE; f++) {
            mkname(nm, osc_pre[o], -1, of[f]);
#if WT_NODRUMS
            pd(P_OSC(o, f), nm, omin[f], f == O_WARPMODE ? 6 : f == O_FLT ? 3 : omax[f], f == O_ON ? (o == 0) : odef[f]);
#else
            pd(P_OSC(o, f), nm, omin[f], omax[f], f == O_ON ? (o == 0) : odef[f]);
#endif
        }
    pd(P_SUB_ON, "SUB_ON", 0, 1, 0); pd(P_SUB_WAVE, "SUB_WAVE", 0, 3, 0); pd(P_SUB_OCT, "SUB_OCT", -3, 3, -1);
    pd(P_SUB_CRS, "SUB_CRS", -1200, 1200, 0); pd(P_SUB_PW, "SUB_PW", 0, 1000, 500); pd(P_SUB_PHASE, "SUB_PHASE", 0, 360, 0);
    pd(P_SUB_CONT, "SUB_CONT", 0, 1, 0); pd(P_SUB_LEVEL, "SUB_LEVEL", 0, 1000, 500); pd(P_SUB_PAN, "SUB_PAN", -1000, 1000, 0);
    pd(P_SUB_FLT, "SUB_FLT", 0, 1, 1);
    pd(P_NOI_ON, "NOI_ON", 0, 1, 0); pd(P_NOI_TYPE, "NOI_TYPE", 0, 4, 0); pd(P_NOI_STEREO, "NOI_STEREO", 0, 1000, 0);
    pd(P_NOI_FILTER, "NOI_FILTER", -1000, 1000, 0); pd(P_NOI_LEVEL, "NOI_LEVEL", 0, 1000, 200);
    pd(P_NOI_PAN, "NOI_PAN", -1000, 1000, 0); pd(P_NOI_FLT, "NOI_FLT", 0, 1, 1);
#if WT_NODRUMS
    pd(P_SUB_FLT, "SUB_FLT", 0, 3, 1); pd(P_NOI_FLT, "NOI_FLT", 0, 3, 1);
#endif
    pd(P_NOI_SMP, "NOI_SMP", 0, WT_NSAMPLES, 0); pd(P_NOI_SMP_LEVEL, "NOI_SMP_LEVEL", 0, 1000, 500);
    pd(P_NOI_SMP_PITCH, "NOI_SMP_PITCH", -24, 24, 0); pd(P_NOI_SMP_FINE, "NOI_SMP_FINE", -100, 100, 0);
    pd(P_NOI_SMP_KEY, "NOI_SMP_KEY", 0, 1, 0); pd(P_NOI_SMP_START, "NOI_SMP_START", 0, 1000, 0);
    pd(P_NOI_SMP_RAND, "NOI_SMP_RAND", 0, 1000, 0); pd(P_NOI_SMP_LOOP, "NOI_SMP_LOOP", 0, 1, 1);
    pd(P_F_TYPE, "F_TYPE", 0, 6, 0); pd(P_F_CUTOFF, "F_CUTOFF", 0, 1350, 1000); pd(P_F_RESO, "F_RESO", 0, 1000, 200);
    pd(P_F_DRIVE, "F_DRIVE", 0, 1000, 0); pd(P_F_KEYTRK, "F_KEYTRK", 0, 1000, 0); pd(P_F_MIX, "F_MIX", 0, 1000, 1000);
    for (i = 0; i < 3; i++)
        for (f = 0; f < E_SIZE; f++) {
            mkname(nm, i == 0 ? "AMP_" : i == 1 ? "ENV2_" : "ENV3_", -1, ef[f]);
            pd(P_ENV(i, f), nm, 0, 1000, f == E_DEC ? 500 : f == E_SUS ? (i == 0 ? 1000 : 0) : f == E_REL ? 300 : 0);
        }
    for (i = 0; i < 2; i++) {
        mkname(nm, "LFO", i + 1, "_SHAPE"); pd(P_LFO(i, 0), nm, 0, WT_LFOSHAPES ? 6 + WT_NUSHAPE + WT_NFIXSHAPE : 6, 0);   /* rc38: + the 10 built-in shapes (15..24) */
        mkname(nm, "LFO", i + 1, "_RATE"); pd(P_LFO(i, 1), nm, 0, 1000, 400);
    }
    for (i = 0; i < 4; i++) { mkname(nm, "MACRO", i + 1, ""); pd(P_MAC0 + i, nm, 0, 1000, 0); }
    {
        static const char *const fxn[FX_NPARAMS] = {"FX_VOL", "FX_DIST", "FX_DRIVE", "FX_COMP", "RV_DECAY", "RV_TONE", "RV_HPF",
                                                    "RV_LEVEL", "DL_TIME", "DL_FDBK", "DL_TONE", "DL_LEVEL", "DL_HPF", "DL_TYPE",
                                                    "DL_WEAR", "DL_PING"};
        for (f = 0; f < FX_NPARAMS; f++) {
            const wt_fxp_t *q = fxbus_param(f);
#if WT_NODRUMS
            if (f == FX_DRIVE || f == FX_COMP) { pd(P_FX0 + f, fxn[f], f == FX_COMP ? -WT_XM_WMAX : 0, WT_XM_WMAX, q->def); continue; }   /* rc32: knob | mix << 8 (wt_core.h) */
#endif
            pd(P_FX0 + f, fxn[f], (f == FX_DIST || f == FX_COMP) ? -(int)q->max : 0, q->max, q->def);   /* negative: bypassed */
        }
        pd(P_FX_RVSEND, "RV_SEND", -127, 127, 0); pd(P_FX_DLSEND, "DL_SEND", -127, 127, 0); pd(P_BPM, "BPM", 40, 240, 120);
        pd(P_ACCENT, "ACCENT", 0, 1000, 600); pd(P_SLIDE, "SLIDE", 0, 1000, 300); pd(P_CPUMODE, "CPU_MODE", 0, 2, 1);
        pd(P_ARP_ON, "ARP_ON", 0, 1, 0); pd(P_ARP_MODE, "ARP_MODE", 0, AM_N - 1, 0); pd(P_ARP_RATE, "ARP_RATE", 0, 5, 3); pd(P_ARP_OCT, "ARP_OCT", 1, 4, 1);
        pd(P_ARP_GATE, "ARP_GATE", 5, 100, 60); pd(P_ARP_SWING, "ARP_SWING", 50, 75, 50); pd(P_ARP_LATCH, "ARP_LATCH", 0, 1, 0);
        pd(P_EQ_ON, "EQ_ON", 0, 1, 1); pd(P_EQ_LOW, "EQ_LOW", -120, 120, 0); pd(P_EQ_LOWF, "EQ_LOWF", -400, 400, 120);
        pd(P_EQ_MID, "EQ_MID", -120, 120, 0); pd(P_EQ_MIDF, "EQ_MIDF", -8000, 8000, 1000); pd(P_EQ_Q, "EQ_Q", 3, 40, 10);
        pd(P_EQ_HIGH, "EQ_HIGH", -120, 120, 0); pd(P_EQ_HIGHF, "EQ_HIGHF", -12000, 12000, 6000);
#if WT_NODRUMS
        pd(P_DR_KIT, "UNI_TOP", 0, 1, 0);
#else
        pd(P_DR_KIT, "DR_KIT", 0, 1, 0);
#endif
        pd(P_DR_LEVEL, WT_LFOSHAPES ? "CH_DEPTH" : "DR_LEVEL", 0, 1000, WT_LFOSHAPES ? 500 : 800); pd(P_CORE2, "CORE2", 0, 1, 1);
#if WT_NODRUMS
        pd(P_CLIP_TYPE, "CLIP_TYPE", -5, 5, 1); pd(P_CLIP_MIX, "CLIP_MIX", 155, 255, 255); pd(P_CLIP_OUT, "CLIP_OUT", -23, 37, 25);
#else
        pd(P_DR_SEQ, "DR_SEQ", 0, 1, 1); pd(P_DR_ACCENT, "DR_ACCENT", -127, 255, 255); pd(P_DR_SOFT, "DR_SOFT", -127, 255, 25);
#endif
#if WT_NODRUMS
        pd(P_A_INTERP, "A_INTERP", 0, WT_INTERP_N - 1, WT_INTERP_SPECTRAL); pd(P_B_INTERP, "B_INTERP", 0, WT_INTERP_N - 1, WT_INTERP_SPECTRAL);   /* rc38 (card #2463) */
#endif
        pd(P_SYN_DIST, "SYN_DIST", -7, 7, 0);
#if WT_NODRUMS
        pd(P_SYN_DRIVE, "SYN_DRIVE", 0, WT_XM_WMAX, 40);          /* rc32: knob | mix << 8 (wt_core.h) */
#else
        pd(P_SYN_DRIVE, "SYN_DRIVE", 0, 127, 40);
#endif
#if WT_NODRUMS
        pd(P_DR_DIST, "HYPER", -7, 7, 0);
#else
        pd(P_DR_DIST, "DR_DIST", 0, 7, 0);
#endif
#if WT_NODRUMS
        pd(P_CLIP_DRIVE, "CLIP_DRIVE", 40, 88, 40); pd(P_CLIP_THR, "CLIP_THR", 79, 127, 127);
        pd(P_DR_RVSEND, "RV_SPACE", 0, FX_RV_NSPACES - 1, 0);    /* WT-2: the drums' reverb send slot carries the reverb space (0 CLASSIC .. 10 CATHEDRAL) */
#else
        pd(P_DR_DRIVE, "DR_DRIVE", 0, 127, 40);
        pd(P_DR_RVSEND, "DR_RVSEND", 0, 127, 127); pd(P_DR_DLSEND, "DR_DLSEND", 0, 127, 127);
#endif
        pd(P_SYN_LEVEL, "SYN_LEVEL", 0, 1000, 1000);
        pd(P_SC_AMT, WT_LFOSHAPES ? "CH_MIX" : "SC_AMT", WT_LFOSHAPES ? -1000 : 0, 1000, 0); pd(P_SC_REL, WT_LFOSHAPES ? "CH_RATE" : "SC_REL", 0, 1000, WT_LFOSHAPES ? 350 : 450);
        pd(P_SCALE, "SCALE", 0, WT_NSCALES - 1, 0); pd(P_ROOT, "ROOT", 0, 11, 0); pd(P_SCALE_SEQ, "SCALE_SEQ", 0, 1, 0);
        pd(P_SYN_MUTE, "SYN_MUTE", 0, 2, 0);
#if WT_NODRUMS
        pd(P_DIST_THR, "DIST_THR", -48, 0, 0);
#else
        pd(P_DR_MUTE, "DR_MUTE", 0, 2, 0);
#endif
#if WT_NODRUMS
        pd(P_MIDI_CH, "MIDI_CH", 0, 16, 0); pd(P_RV_PRE, "RV_PRE", WT_RV_PRE0, WT_RV_PRE_WMAX, WT_RV_PRE0);   /* rc15: the MIDI_DRCH slot; rc16: + HI CUT << 8 */
#else
        pd(P_MIDI_CH, "MIDI_CH", 0, 16, 0); pd(P_MIDI_DRCH, "MIDI_DRCH", 0, 16, 10);
#endif
        pd(P_MIDI_OUTCH, "MIDI_OUTCH", 0, 16, 0); pd(P_USB_AUDIO, "USB_AUDIO", 0, 1, 1);
        pd(P_CLK_SRC, "CLK_SRC", 0, 2, 0); pd(P_CLK_SS, "CLK_SS", 0, 1, 1);
        pd(P_LFO1_SYNC, "LFO1_SYNC", 0, 15, 0); pd(P_LFO2_SYNC, "LFO2_SYNC", 0, 15, 0);
        pd(P_LFO1_KEY, "LFO1_KEY", 0, 2, 0); pd(P_LFO2_KEY, "LFO2_KEY", 0, 2, 0);
        pd(P_LFO1_POL, "LFO1_POL", 0, 2, 0); pd(P_LFO2_POL, "LFO2_POL", 0, 2, 0);
        {   /* the P37's fader banks: MIX, AMP ENV, MOD, OSC */
            static const int DEF[16] = {P_MASTER, P_SYN_LEVEL, P_DR_LEVEL, P_FX_RVSEND,
                                        P_ENV(0, E_ATK), P_ENV(0, E_DEC), P_ENV(0, E_SUS), P_ENV(0, E_REL),
                                        P_LFO(0, 1), P_LFO(1, 1), P_MAC0, P_MAC0 + 1,
                                        P_OSC(0, O_WTPOS), P_OSC(1, O_WTPOS), P_OSC(0, O_WARP), P_OSC(1, O_WARP)};
            int f;
            for (f = 0; f < 8; f++) {
                char nm[8] = "FDR0";
                int def = (int)(int16_t)(uint16_t)((DEF[2 * f] + 1) | ((DEF[2 * f + 1] + 1) << 8));
                nm[3] = (char)('0' + f);
#if WT_NODRUMS
                /* FM-1 has no faders. FDR7's word (8203, the OSC-warp assignment) is the reverb low cut, flat at that word. */
                if (f == 7) pd(P_FDR0 + f, "RV_LCUT", WT_RV_LCUT_OFF, WT_RV_LCUT_OFF + WT_RV_LCUT_SPAN, WT_RV_LCUT_OFF);
                else
#endif
                pd(P_FDR0 + f, nm, -32768, 32767, def);
            }
        }
    }
    for (i = 0; i < 8; i++) {
        mkname(nm, "MX", i + 1, "_SRC"); pd(P_MX(i, 0), nm, 0, S_COUNT - 1, 0);
        mkname(nm, "MX", i + 1, "_DST"); pd(P_MX(i, 1), nm, 0, D_COUNT - 1, 0);
        mkname(nm, "MX", i + 1, "_AMT"); pd(P_MX(i, 2), nm, -1000, 1000, 0);
    }
}

static int up(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }

int wt_param_find(const char *name)
{
    int i;
    params_init();
    for (i = 0; i < P_COUNT; i++) {
        const char *a = wt_param_desc[i].name, *b = name;
        while (*a && *b && up(*a) == up(*b)) { a++; b++; }
        if (!*a && !*b) return i;
    }
    return -1;
}

/* ---------------------------------------------------------------- helpers */
static inline int32_t clampi(int32_t x, int32_t lo, int32_t hi) { return x < lo ? lo : x > hi ? hi : x; }
static inline uint32_t rnd32(wt_synth_t *s)
{
    uint32_t x = s->rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return s->rng = x;
}

/* ---------------------------------------------------------------- envelopes (level is Q30) */
enum { ES_IDLE, ES_DLY, ES_ATK, ES_HLD, ES_DEC, ES_SUS, ES_REL };
#define ONE 0x40000000

static void env_on(wt_env_t *e, const int16_t *p)
{
    e->st = p[E_DLY] ? ES_DLY : ES_ATK;
    e->cnt = wt_samples[p[E_DLY]];
}
static void env_off(wt_env_t *e) { if (e->st != ES_IDLE) e->st = ES_REL; }

static inline int32_t env_tick(wt_env_t *e, const int16_t *p)
{
    switch (e->st) {
    case ES_DLY: if (e->cnt) e->cnt--; else e->st = ES_ATK; break;
    case ES_ATK:
        e->lvl += (int32_t)wt_atk_step[p[E_ATK]];
        if (e->lvl >= ONE || e->lvl < 0) { e->lvl = ONE; e->st = ES_HLD; e->cnt = wt_samples[p[E_HLD]]; }
        break;
    case ES_HLD: if (e->cnt) e->cnt--; else e->st = ES_DEC; break;
    case ES_DEC: {
        int32_t sus = p[E_SUS] >= 1000 ? ONE : p[E_SUS] * 1073741;
        int32_t d = (int32_t)(((int64_t)(sus - e->lvl) * wt_coef[p[E_DEC]]) >> 24);
        if (d == 0) d = sus > e->lvl ? 1 : -1;
        e->lvl += d;
        if ((e->lvl > sus ? e->lvl - sus : sus - e->lvl) < (ONE >> 12)) { e->lvl = sus; e->st = ES_SUS; }
        break; }
    case ES_SUS: e->lvl = p[E_SUS] >= 1000 ? ONE : p[E_SUS] * 1073741; break;
    case ES_REL: {
        int32_t d = (int32_t)(((int64_t)e->lvl * wt_coef[p[E_REL]]) >> 24);
        e->lvl -= d < 1 ? 1 : d;
        if (e->lvl < (ONE >> 14)) { e->lvl = 0; e->st = ES_IDLE; }
        break; }
    default: break;
    }
    return e->lvl >> 15;
}

/* ---------------------------------------------------------------- oscillator read */
D9_INLINE int32_t rd(const int16_t *p, int sh, uint32_t ph, int cubic)      /* rc18: always inline: the block loops rely on it */
{
    /* rc18 (card #1415): the index and the fraction from one shift: the top sh bits of the phase are the index, and the 15 (linear) or
     * 10 (cubic) bits under them the fraction, the same bits (ph << sh) >> 16 gave after its >> 1 or >> 6. One shift amount for the
     * lane's loop to keep in a register instead of two. (sh is 6..10: a table's samples per cycle.) */
    const uint32_t mask = (1u << sh) - 1u;
    if (!cubic) {
        const uint32_t q = ph >> (17 - sh), i = q >> 15;
        const int32_t y0 = p[i], y1 = p[(i + 1) & mask];
        return y0 + (((y1 - y0) * (int32_t)(q & 32767u)) >> 15);
    }
    {   /* Catmull-Rom in 32 bits (the fraction in Q10: every product stays under 2^30): the 64-bit version cost three 64-bit multiplies per read */
        const uint32_t q = ph >> (22 - sh), i = q >> 10;
        const int32_t y0 = p[i], y1 = p[(i + 1) & mask];
        int32_t ym = p[(i - 1) & mask], y2 = p[(i + 2) & mask], x = (int32_t)(q & 1023u), t;
        t = ((3 * (y0 - y1) + y2 - ym) * x) >> 10;
        t += 2 * ym - 5 * y0 + 4 * y1 - y2;
        t = (t * x) >> 10;
        t += y1 - ym;
        t = (t * x) >> 10;
        return y0 + (t >> 1);
    }
}

/* rc18 (card #1415): the warp in two steps. warp_k is the part that depends on the mode and the amount only: once per oscillator and
 * control block (it used to be worked out again for every lane of every sample, with a divide in it). warp_phase_k is the part per
 * sample, now in 32-bit arithmetic: BEND and ASYM were three 64 x 64-bit multiplies, PWM a 64-bit divide, per lane and sample. */
static inline int32_t warp_k(int mode, int32_t amt)
{
    switch (mode) {
    case 2: return 256 + clampi(amt, 0, 1000) * 7 * 256 / 1000;                     /* SYNC: ratio 1 .. 8, Q8 */
    case 3: return clampi(amt, 0, 1000);                                            /* MIRROR */
    case 5: return 2 + clampi(amt, 0, 1000) * 14 / 1000;                            /* QUANTIZE: steps */
    case 6: return 32768 - clampi(amt, 0, 1000) * (32768 - 4096) / 1000;            /* PWM: the window, 4096 .. 32768 */
    default: return amt;                                                            /* BEND, ASYM: the amount itself */
    }
}
/* x + a x (1 - x), x 0..65535 (Q16), a the amount in per mille (about / 1000): x + (((a x (65536 - x)) >> 16) x 1049 >> 20), the 64-bit
 * line it replaces, in 32 bits. u = x (65536 - x) is at most 2^30. (a u) >> 16 = a (u >> 16) + ((a (u & 65535)) >> 16): the shift rounds
 * down in both. Then (t x 1049) >> 20 with t = 1024 th + tl (th = t >> 10, 0 <= tl < 1024) is (1049 th + ((1049 tl) >> 10)) >> 10. */
static inline int32_t warp_bend(int32_t x, int32_t a)
{
    int32_t u = x * (65536 - x), t = a * (u >> 16) + ((a * (u & 65535)) >> 16);
    return x + ((1049 * (t >> 10) + ((1049 * (t & 1023)) >> 10)) >> 10);
}
D9_INLINE uint32_t warp_phase_k(uint32_t p, int mode, int32_t k)
{
    switch (mode) {
    case 1:     /* BEND: x + a x (1 - x) */
        if (k < -32768 || k > 32767) {      /* never from a parameter (the amount is -1000..1000): the old line, for any number */
            int64_t x = p >> 16, a = k;
            int64_t y = x + ((((a * x * (65536 - x)) >> 16) * 1049) >> 20);     /* about / 1000 */
            return (uint32_t)clampi((int32_t)y, 0, 65535) << 16;
        }
        return (uint32_t)clampi(warp_bend((int32_t)(p >> 16), k), 0, 65535) << 16;
    case 2:     /* SYNC: ratio 1 .. 8 */
        return (uint32_t)(((uint64_t)p * (uint32_t)k) >> 8);
    case 3: {   /* MIRROR: crossfade to a folded phase */
        int32_t x = (int32_t)(p >> 16), tri = x < 32768 ? x * 2 : (65535 - x) * 2;
        return (uint32_t)(x + ((tri - x) * k) / 1000) << 16; }
    case 4: {   /* ASYM: the bend sits on the first half of the cycle; the second half stays linear */
        int32_t x = (int32_t)(p >> 16), y;
        if (x < 32768) {
            if (k < -32768 || k > 32767) {
                int64_t u = (int64_t)x * 2;
                int32_t a = k;
                if (u > 65535) u = 65535;
                y = (int32_t)(u + ((((a * u * (65536 - u)) >> 16) * 1049) >> 20));
            } else y = warp_bend(x * 2, k);                     /* x < 32768: 2 x is at most 65534 */
            y = clampi(y, 0, 65535) >> 1;
        } else y = x;
        return (uint32_t)y << 16; }
    case 5: {   /* QUANTIZE: the phase snaps to 2..16 steps across the cycle */
        int32_t x = (int32_t)(p >> 16);
        int32_t q = (x * k) >> 16;                              /* rc18: 65535 x 16 fits 32 bits */
        if (q >= k) q = k - 1;
        return (uint32_t)((q * 65536) / k) << 16; }
    case 6: {   /* PWM: a window that narrows as the amount rises, then stretches to fill the cycle */
        int32_t x = (int32_t)(p >> 16);
        /* rc18: x < pw <= 32768, so x x 32768 is under 2^30; and x - pw is at most 61439, x 32768 under 2^31: 32-bit divides */
        int32_t y = x < k ? (x * 32768) / k : 32768 + ((x - k) * 32768) / (65536 - k);
        return (uint32_t)clampi(y, 0, 65535) << 16; }
    default: return p;
    }
}

#if WT_NODRUMS
static const int16_t F2_DEFAULT[F2_NFIELD] = {0, 1000, 200, 0, 0, 1000, 0, 0};
static const int16_t F2_MIN[F2_NFIELD] = {0, 0, 0, 0, 0, 0, -1000, 0};
static const int16_t F2_MAX[F2_NFIELD] = {6, 1350, 1000, 1000, 1000, 1000, 1000, 3};
int wt_f2_get(const int16_t *p, int field)
{
    uint16_t cfg = (uint16_t)p[P_F2_CFG];
    if (field < 0 || field >= F2_NFIELD) return 0;
    if ((cfg & WT_F2_MASK) != WT_F2_TAG || (cfg & 7) > 6) return F2_DEFAULT[field];
    if (field == F2_TYPE) return cfg & 7;
    if (field == F2_F1OUT) return (cfg >> 3) & 3;
    return clampi(p[P_F2_CFG + field], F2_MIN[field], F2_MAX[field]);
}
void wt_f2_edit(int16_t *p, int field, int value)
{
    uint16_t cfg = (uint16_t)p[P_F2_CFG];
    if (field < 0 || field >= F2_NFIELD) return;
    if ((cfg & WT_F2_MASK) != WT_F2_TAG || (cfg & 7) > 6) {
        for (int i = 1; i <= F2_ENV; i++) p[P_F2_CFG + i] = F2_DEFAULT[i];
        cfg = WT_F2_TAG;
    }
    value = clampi(value, F2_MIN[field], F2_MAX[field]);
    if (field == F2_TYPE) cfg = (uint16_t)((cfg & ~7u) | (uint16_t)value);
    else if (field == F2_F1OUT) cfg = (uint16_t)((cfg & ~24u) | ((uint16_t)value << 3));
    else p[P_F2_CFG + field] = (int16_t)value;
    p[P_F2_CFG] = (int16_t)cfg;
}
#endif

/* ---------------------------------------------------------------- filter */
/* VOWEL: two band-pass formants that glide A - E - I - O - U as the CUTOFF goes up; RESONANCE narrows them. Formant centres in 0.1 semitone
 * from 8.18 Hz (the cutoff table's index): F1 730 530 270 570 300 Hz, F2 1090 1840 2290 840 870 Hz. */
static const int16_t VOW_F1[5] = {778, 722, 605, 735, 624}, VOW_F2[5] = {847, 938, 976, 802, 808};
static void set_coef(int64_t g, int64_t k, int32_t *a1, int32_t *a2, int32_t *a3)
{
    int64_t den = (1 << 24) + ((g * (g + k)) >> 24);
    *a1 = (int32_t)((1ll << 48) / den);
    *a2 = (int32_t)((g * *a1) >> 24);
    *a3 = (int32_t)((g * *a2) >> 24);
}
static inline int32_t softclip(int32_t x)           /* x - x^3 / 6.75, input clamped to +-1.5 (Q15) */
{
    /* rc18 (card #1415): in 32 bits (it was three 64-bit multiplies, and a chord runs it twice per voice and sample). |x| <= 49151, so
     * x^2 (2.42e9) fits unsigned; t = x^2 >> 15 is at most 73725 and t |x| (3.63e9) fits unsigned too. The 64-bit lines shifted the signed
     * product down, which rounds toward minus infinity: for a negative x that is the magnitude rounded up. The last product is under 2^30. */
    uint32_t ax, t, u;
    int32_t c;
    x = clampi(x, -49151, 49151);
    ax = (uint32_t)(x < 0 ? -x : x);
    t = (ax * ax) >> 15;
    u = t * ax;
    c = x < 0 ? -(int32_t)((u + 32767u) >> 15) : (int32_t)(u >> 15);
    return x - ((c * 4854) >> 15);
}

#if WT_NODRUMS
static int32_t wt2_vc_q15(int n);
static void filter2_prep(wt_synth_t *s, wt_voice_t *v)
{
    wt_filter2_t *f = &v->f2;
    int type = wt_f2_get(s->p, F2_TYPE), dest = wt_f2_get(s->p, F2_F1OUT);
    v->f1out = (uint8_t)(dest == 0 ? 1 : dest == 1 ? 2 : dest == 2 ? 3 : 0);
    if (f->type != type) memset(f->fs, 0, sizeof f->fs);
    f->type = type;
    if (!type) return;                       /* legacy/default path: no second filter coefficients or samples */
    int32_t cut = wt_f2_get(s->p, F2_CUTOFF);
    int32_t env = wt_f2_get(s->p, F2_ENV);
    int32_t res = wt_f2_get(s->p, F2_RESO);
    env = (int32_t)(((int64_t)(v->env[1].lvl >> 15) * env) >> 15);  /* envelope storage is Q30, matrix input Q15 */
    cut += env * 600 / 1000;
    f->mix = wt_f2_get(s->p, F2_MIX) * 32768 / 1000;
    int32_t drive = wt_f2_get(s->p, F2_DRIVE);
    if (s->nact > 1) drive = (int32_t)(((int64_t)drive * wt2_vc_q15(s->nact)) >> 15);
    f->drive = 256 + drive * 1792 / 1000;
    /* rc18 (card #1415): as Filter 1 (wt_voice_t.fkey): the same cutoff step and resonance = the same coefficients, kept */
    if (type == 6) {
        int32_t pos = clampi(cut, 0, 1350) * 1024 / 1350, sg = pos >> 8, fr = pos & 255;
        uint32_t key = 0xC0000000u | ((uint32_t)pos << 10) | (uint32_t)res;
        if (key == f->key) return;
        int64_t k = 16777216 - (int64_t)res * 14000;
        if (sg >= 4) { sg = 3; fr = 256; }
        int f1 = VOW_F1[sg] + (VOW_F1[sg + 1] - VOW_F1[sg]) * fr / 256;
        int f2 = VOW_F2[sg] + (VOW_F2[sg + 1] - VOW_F2[sg]) * fr / 256;
        set_coef(wt_g_tbl[f1], k, &f->a1, &f->a2, &f->a3); f->k = (int32_t)k;
        set_coef(wt_g_tbl[f2], k, &f->b1, &f->b2, &f->b3); f->kb = (int32_t)k;
        f->key = key;
    } else {
        cut += (v->pitch / 256 - 60) * 10 * wt_f2_get(s->p, F2_KEYTRK) / 1000;
        cut = clampi(cut, 0, 1350);
        uint32_t key = 0x80000000u | ((uint32_t)cut << 10) | (uint32_t)res;
        if (key == f->key) return;
        int64_t k = 33554432 - (int64_t)res * 32884;
        set_coef(wt_g_tbl[cut], k, &f->a1, &f->a2, &f->a3); f->k = (int32_t)k;
        f->key = key;
    }
}
#endif

#if WT_NODRUMS
/* WT-2 from rc23: what an oscillator plays while its table is not loaded: one frame of silence (every level reads the same
 * 512 zeros, which nothing writes) */
static const int16_t g_zero[WT_N];
static wt_table_t g_quiet;
static void quiet_init(void)
{
    int L;
    if (g_quiet.nlev) return;
    wt_levels_layout(&g_quiet, 1);
    g_quiet.nframes = g_quiet.nsrc = g_quiet.expand = 1;
    for (L = 0; L < g_quiet.nlev; L++) g_quiet.lev[L] = (int16_t *)g_zero;
}
#endif

/* ---------------------------------------------------------------- sub oscillator (analytic, anti-aliased) */
#define SUBAMP 29490
static wt_table_t g_saw;                          /* one band-limited saw cycle, shared */
#ifdef WT_DEVICE
extern const int16_t wt_saw_frame[WT_N];          /* generated (tools/gen_wt_data) */
#if WT_NODRUMS
static int16_t g_saw_mem[1152];                   /* the sub's saw. rc23: in the RAM again on WT-2 (the wavetable units took the pool's spare) */
#else
static int16_t g_saw_mem[1152];                   /* 7 levels of one frame: 512 + 256 + 128 + 4 x 64 samples */
#endif
static void saw_init(void)
{
    if (!g_saw.mem) wt_table_build_levels(&g_saw, "SAW", wt_saw_frame, 1, 1, 1, 0, g_saw_mem, 1152);
}
#else
static void saw_init(void) { if (!g_saw.mem) wt_gen_saw(&g_saw); }
#endif

static inline int32_t sub_sample(uint32_t ph, int wave)
{
    switch (wave) {
    case 0: {   /* sine */
        uint32_t i = ph >> 22, fr = (ph >> 6) & 0xFFFF;
        int32_t a = wt_sin1024[i], b = wt_sin1024[(i + 1) & 1023];
        return ((a + (((b - a) * (int32_t)(fr >> 1)) >> 15)) * SUBAMP) >> 15; }     /* rc18: an int16 x 29490 fits 32 bits */
    case 1: {   /* triangle, zero at the start of the cycle and rising */
        int32_t t = (int32_t)(((ph >> 16) + 16384u) & 0xFFFF);
        int32_t y = t < 32768 ? t * 2 - 32768 : 98303 - t * 2;
        return (y * SUBAMP) >> 15; }
    default: return 0;      /* square and pulse are read from the band-limited saw (voice_render) */
    }
}

/* ---------------------------------------------------------------- noise colours */
static inline int32_t noise_color(wt_synth_t *s, wt_voice_t *v, int ch, int type)
{
    int32_t w = (int32_t)(rnd32(s) >> 16) - 32768;
    switch (type) {
    case 0: return w;
    case 1: {   /* pink: Paul Kellet's three-pole filter */
        int32_t *b = v->nz_pk[ch];
        /* rc18 (card #1415): (b x c) >> 15 = b + ((b x (c - 32768)) >> 15), and with the small factor the product fits 32 bits: the
         * poles keep |b0| under 1.4e6 (x 81), |b1| under 2.7e5 (x 1214), |b2| under 8.1e4 (x 14090). Three 64-bit multiplies less. */
        b[0] = b[0] + ((b[0] * -81) >> 15) + ((w * 3245) >> 15);
        b[1] = b[1] + ((b[1] * -1214) >> 15) + ((w * 9716) >> 15);
        b[2] = b[2] + ((b[2] * -14090) >> 15) + ((w * 34495) >> 15);
        return ((b[0] + b[1] + b[2] + ((w * 6056) >> 15)) * 6554) >> 15; }
    case 2:     /* brown: a leaky integrator of white */
        v->nz_brown[ch] = clampi(((v->nz_brown[ch] * 32702) >> 15) + (w >> 5), -32767, 32767);
        return v->nz_brown[ch];
    default:    /* geiger: random bursts of noise that die away */
        if ((rnd32(s) >> 20) < 3u) v->nz_geig[ch] = 20000 + (int32_t)((rnd32(s) >> 18) & 0x1FFF);
        v->nz_geig[ch] = (v->nz_geig[ch] * 31000) >> 15;
        return (v->nz_geig[ch] * w) >> 14;           /* rc18: under 28200 x 32768: fits 32 bits */
    }
}

/* ---------------------------------------------------------------- effects */
static int16_t g_dly[WT_DLY_LEN] WT_POOL;          /* the delay line (one synth per program) */
/* the second core's hooks live with the synth: WT-2 does not link the drum unit that used to define them */
int (*wt_par_run)(void (*fn)(uint32_t), uint32_t arg);
int (*wt_par_wait)(void);

#if WT_NODRUMS
/* the effects' view of a carrier word: the stage takes the knob, the mix is its dry share */
static int fx_knob(const wt_synth_t *s, int i) { return i == FX_DRIVE || i == FX_COMP ? wt_xm_knob(s->p[P_FX0 + i]) : s->p[P_FX0 + i]; }
static void fx_mix_push(wt_synth_t *s, int snap)
{
    s->xdry[WT_XMIX_SYN_DIST] = (int16_t)(10 * wt_xm_dry(s->p[P_SYN_DRIVE]));
    s->xdry[WT_XMIX_FX_DIST] = (int16_t)(10 * wt_xm_dry(s->p[P_FX0 + FX_DRIVE]));
    s->xdry[WT_XMIX_FX_COMP] = (int16_t)(10 * wt_xm_dry(s->p[P_FX0 + FX_COMP]));
    s->fx.dist_dry = (float)s->xdry[WT_XMIX_FX_DIST] * (1.0f / 1000.0f);
    s->fx.comp_dry = (float)s->xdry[WT_XMIX_FX_COMP] * (1.0f / 1000.0f);
    if (snap || (s->nact == 0 && !fxbus_busy(&s->fx))) {      /* rc32: nothing sounding: no ramp (a change ramps over a chunk while sound goes through, so a Mix turned then does not step) */
        s->fx.dist_dry_cur = s->fx.dist_dry; s->fx.comp_dry_cur = s->fx.comp_dry;
        s->xm_prv = s->xm_cur = (float)s->xdry[WT_XMIX_SYN_DIST] * (1.0f / 1000.0f);
    }
}
#endif
static void fx_push(wt_synth_t *s, int id)          /* a parameter changed: tell the effects */
{
#if WT_NODRUMS
    {   /* cards #1649 / #1650: a modulated stage was just set to the knob: push the modulation again on the next block */
        int k;
        for (k = 0; k < D_NFXM; k++)
            if (s->fxm_app[k] >= 0.0f && ((fxm_fx[k] >= 0 && id == P_FX0 + fxm_fx[k]) ||
                                          (id == P_RV_PRE && (k == D_RV_HICUT - D_FXM0 || k == D_RV_PREDLY - D_FXM0)) ||
                                          (id == P_RV_LCUT && k == D_RV_LCUT - D_FXM0)))
                s->fxm_app[k] = 1.0e9f;
    }
#endif
#if WT_NODRUMS
    if (id >= P_FX0 && id < P_FX0 + FX_NPARAMS) fxbus_set(&s->fx, id - P_FX0, fx_knob(s, id - P_FX0));
    if (wt_xmix_which(id) >= 0) fx_mix_push(s, 0);
#else
    if (id >= P_FX0 && id < P_FX0 + FX_NPARAMS) fxbus_set(&s->fx, id - P_FX0, s->p[id]);
#endif
    else if (id == P_BPM) fxbus_set_bpm(&s->fx, (float)s->p[P_BPM]);
#if WT_NODRUMS
    else if (id == P_RV_SPACE) fxbus_set_space(&s->fx, s->p[P_RV_SPACE]);
    else if (id == P_RV_LCUT) fxbus_set_lcut(&s->fx, s->p[P_RV_LCUT]);
    else if (id == P_RV_PRE) { fxbus_set_predelay(&s->fx, wt_rv_pre_ms(s->p[P_RV_PRE])); fxbus_set_hicut(&s->fx, wt_rv_hc(s->p[P_RV_PRE])); }
#endif
}

static void fx_reset(wt_synth_t *s)
{
    int i;
    fxbus_init(&s->fx, g_dly, WT_DLY_LEN);
#if WT_NODRUMS
    for (i = 0; i < FX_NPARAMS; i++) fxbus_set(&s->fx, i, fx_knob(s, i));
#else
    for (i = 0; i < FX_NPARAMS; i++) fxbus_set(&s->fx, i, s->p[P_FX0 + i]);
#endif
    fxbus_set_bpm(&s->fx, (float)s->p[P_BPM]);
#if WT_NODRUMS
    fx_mix_push(s, 1);                                    /* fxbus_init cleared the dry shares */
    fxbus_set_space(&s->fx, s->p[P_RV_SPACE]);
    fxbus_set_lcut(&s->fx, s->p[P_RV_LCUT]);
    fxbus_set_predelay(&s->fx, wt_rv_pre_ms(s->p[P_RV_PRE]));
    fxbus_set_hicut(&s->fx, wt_rv_hc(s->p[P_RV_PRE]));
    for (i = 0; i < D_NFXM; i++) s->fxm_app[i] = -1.0f;   /* the stages hold the knobs' values */
#endif
}

/* Runs the effects on one block of the voices' sum: dry in, X0X's chain (reverb and delay returns, distortion, glue compressor) out.
 * Off (no distortion, no compressor, no sends) and silent: not touched, so a dry sound is exactly what it was. */
/* X0X's effects are made for a mix that peaks near full scale; the voices' sum is 12 dB lower, so the chain gets it 4 x hotter and gives it back 4 x quieter */
#define FX_IN 4.0f
#define FX_OUT 0.25f

int wt_param_byp(int id)
{
    return id == P_FX0 + FX_DIST || id == P_FX0 + FX_COMP || id == P_FX_RVSEND || id == P_FX_DLSEND || id == P_SYN_DIST ||
           id == P_EQ_LOWF || id == P_EQ_MIDF || id == P_EQ_HIGHF
#if WT_NODRUMS
           || id == P_CLIP_TYPE || id == P_DR_DIST
#endif
#if WT_LFOSHAPES
           || id == P_CH_MIX
#endif
        ;
}
int wt_param_kmin(int id)
{
    if (id < 0 || id >= P_COUNT) return 0;
    if (!wt_param_byp(id)) return wt_param_desc[id].min;
    if (id == P_EQ_LOWF) return 40;
    if (id == P_EQ_MIDF) return 200;
    if (id == P_EQ_HIGHF) return 2000;
#if WT_NODRUMS
    if (id == P_CLIP_TYPE) return 1;
#endif
    return 0;
}

/* WT-2 bypass. A negative value is the effect switched off with its amount kept (|v|); 0 and up is the old meaning.
 * byp_ramp moves the effect's gain toward on / off over 10 ms: 1 = fully on (the old code exactly), 0 = fully off (skipped),
 * 2 = fading, gb holds the block's gains. A gain of -1 (not yet known) snaps, so a patch that loads bypassed never fades. */
enum { BY_CH, BY_HY, BY_RV, BY_DL, BY_EQ, BY_EQB, BY_CLIP = BY_EQB + 3, BY_N };
typedef char by_fits[BY_N <= (int)(sizeof ((wt_synth_t *)0)->byp / sizeof(float)) ? 1 : -1];
static int byp_ramp(float *gp, int on, float *gb)
{
    float g = *gp, t = on ? 1.0f : 0.0f;
    int i;
    if (g < 0.0f) g = t;
    if (g == t) { *gp = g; return on; }
    for (i = 0; i < WT_CTL; i++) {
        g += on ? 1.0f / 441.0f : -1.0f / 441.0f;
        g = g > 1.0f ? 1.0f : g < 0.0f ? 0.0f : g;
        gb[i] = g;
    }
    *gp = g;
    return 2;
}
static void byp_mix(int32_t *acc, const int32_t *dry, const float *gb)
{
    int i;
    for (i = 0; i < WT_CTL; i++) acc[i] = dry[i] + (int32_t)((float)(acc[i] - dry[i]) * gb[i]);
}
static inline int iabs16(int v) { return v < 0 ? -v : v; }
#if WT_NODRUMS
static inline int fxm_round(float x) { return (int)(x < 0.0f ? x - 0.5f : x + 0.5f); }
#endif

/* smono: the synth alone, mono, in the effects' units, when the drums are in the mix too (the synth's sends must not carry the drums); null = the mix itself */
static void fx_block(wt_synth_t *s, int32_t *accL, int32_t *accR, const float *drev, const float *ddly, const float *smono)
{
    const int16_t *P = s->p;
    int rsv = iabs16(P[P_FX_RVSEND]), dsv = iabs16(P[P_FX_DLSEND]);
    int on;
    float dl[WT_CTL], dr[WT_CTL], rv[WT_CTL], dy[WT_CTL], ol[WT_CTL], orr[WT_CTL], rs, ds, grv[WT_CTL], gdl[WT_CTL];
    int i, rr = byp_ramp(&s->byp[BY_RV], P[P_FX_RVSEND] >= 0, grv), dr2 = byp_ramp(&s->byp[BY_DL], P[P_FX_DLSEND] >= 0, gdl);
#if WT_NODRUMS
    rsv = clampi(rsv + s->hold_gd[4], 0, 127);
    dsv = clampi(dsv + s->hold_gd[3], 0, 127);
#endif
    if (!rr) rsv = 0;                    /* a bypassed send: nothing new goes in, the tail rings out */
    if (!dr2) dsv = 0;
#if WT_NODRUMS
    on = P[P_FX0 + FX_DIST] > 0 || wt_xm_knob(P[P_FX0 + FX_COMP]) > 0 || rsv || dsv || drev || fxbus_busy(&s->fx);      /* rc32: the compressor's amount, not its mix bits */
#else
    on = P[P_FX0 + FX_DIST] > 0 || P[P_FX0 + FX_COMP] > 0 || rsv || dsv || drev || fxbus_busy(&s->fx);
#endif
#if WT_NODRUMS
    if (s->fx.pl_on && s->fx.pl_quiet <= 2 * FX_PL_LEN + 8) on = 1;   /* rc15: the pre-delay still holds sound for the reverb */
#endif
    if (!on && s->fx.rv_quiet >= FX_RV_QUIET_LEN && s->fx.dl_quiet >= s->fx.dlen) { s->fx_ran = 0; return; }
    rs = (float)rsv * (1.0f / 127.0f);
    ds = (float)dsv * (1.0f / 127.0f);
    for (i = 0; i < WT_CTL; i++) {
        float m;
        dl[i] = (float)accL[i] * (FX_IN / 32768.0f);
        dr[i] = (float)accR[i] * (FX_IN / 32768.0f);
        m = smono ? smono[i] : (dl[i] + dr[i]) * 0.5f;
        rv[i] = rr == 2 ? m * rs * grv[i] : m * rs;
        dy[i] = dr2 == 2 ? m * ds * gdl[i] : m * ds;
        if (drev) { rv[i] += drev[i]; dy[i] += ddly[i]; }
    }
    fxbus_process_st(&s->fx, dl, dr, rv, dy, ol, orr, WT_CTL);
    for (i = 0; i < WT_CTL; i++) {
        float l = ol[i] * (32768.0f * FX_OUT), r = orr[i] * (32768.0f * FX_OUT);
        accL[i] = (int32_t)(l > 1.0e8f ? 1.0e8f : l < -1.0e8f ? -1.0e8f : l);
        accR[i] = (int32_t)(r > 1.0e8f ? 1.0e8f : r < -1.0e8f ? -1.0e8f : r);
    }
    s->fx_ran = 1;
}

/* ---------------------------------------------------------------- EQ */
/* Low shelf, peak, high shelf: RBJ's cookbook biquads (shelf slope 1), float, transposed direct form II, stereo. Bypassed (no work)
 * while every gain is 0 dB. Coefficients are remade when a parameter changes. */
#if WT_NODRUMS
#define EQ_COEFS(e, key) eq_coefs(e, key)
/* k: LOW, LOWF, MID, MIDF, Q, HIGH, HIGHF (eq_block's key) */
static void eq_coefs(wt_eq_t *e, const int16_t *k)
{
    static const int8_t KIND[3] = {0, 1, 2};      /* low shelf, peak, high shelf */
    int b;
    for (b = 0; b < 3; b++) {
        float db;
        float f, q = 0.7071f;
        int gi = b == 0 ? 0 : b == 1 ? 2 : 5, fi = b == 0 ? 1 : b == 1 ? 3 : 6;
        float A, w0, cs, sn, al, sa, a0;
        eq_coef_t *c = &e->c[b];
        db = (float)k[gi] * 0.1f;
        f = (float)iabs16(k[fi]);                                  /* negative: the band bypassed, its frequency kept */
        if (f > 20000.0f) f = 20000.0f;
        if (b == 1) q = (float)k[4] * 0.1f;
        A = fm_db2lin(db * 0.5f);
        w0 = 6.2831853f * f * (1.0f / 44100.0f);
        cs = fm_cosf(w0); sn = fm_sinf(w0);
        if (KIND[b] == 1) {
            al = sn / (2.0f * q);
            c->b0 = 1.0f + al * A; c->b1 = -2.0f * cs; c->b2 = 1.0f - al * A;
            a0 = 1.0f + al / A; c->a1 = -2.0f * cs; c->a2 = 1.0f - al / A;
        } else {
            sa = 2.0f * fm_sqrtf(A) * (sn * 0.70710678f);                 /* 2 sqrt(A) alpha, slope 1: alpha = sin(w0) / sqrt(2) */
            if (KIND[b] == 0) {
                c->b0 = A * ((A + 1.0f) - (A - 1.0f) * cs + sa);
                c->b1 = 2.0f * A * ((A - 1.0f) - (A + 1.0f) * cs);
                c->b2 = A * ((A + 1.0f) - (A - 1.0f) * cs - sa);
                a0 = (A + 1.0f) + (A - 1.0f) * cs + sa;
                c->a1 = -2.0f * ((A - 1.0f) + (A + 1.0f) * cs);
                c->a2 = (A + 1.0f) + (A - 1.0f) * cs - sa;
            } else {
                c->b0 = A * ((A + 1.0f) + (A - 1.0f) * cs + sa);
                c->b1 = -2.0f * A * ((A - 1.0f) + (A + 1.0f) * cs);
                c->b2 = A * ((A + 1.0f) + (A - 1.0f) * cs - sa);
                a0 = (A + 1.0f) - (A - 1.0f) * cs + sa;
                c->a1 = 2.0f * ((A - 1.0f) - (A + 1.0f) * cs);
                c->a2 = (A + 1.0f) - (A - 1.0f) * cs - sa;
            }
        }
        a0 = 1.0f / a0;
        c->b0 *= a0; c->b1 *= a0; c->b2 *= a0; c->a1 *= a0; c->a2 *= a0;
    }
}
#else
#define EQ_COEFS(e, key) eq_coefs(e, P)
static void eq_coefs(wt_eq_t *e, const int16_t *P)
{
    static const int8_t KIND[3] = {0, 1, 2};      /* low shelf, peak, high shelf */
    int b;
    for (b = 0; b < 3; b++) {
        float db;
        float f, q = 0.7071f;
        int gi = b == 0 ? P_EQ_LOW : b == 1 ? P_EQ_MID : P_EQ_HIGH, fi = b == 0 ? P_EQ_LOWF : b == 1 ? P_EQ_MIDF : P_EQ_HIGHF;
        float A, w0, cs, sn, al, sa, a0;
        eq_coef_t *c = &e->c[b];
        db = (float)P[gi] * 0.1f;
        f = (float)iabs16(P[fi]);                                  /* negative: the band bypassed, its frequency kept */
        if (f > 20000.0f) f = 20000.0f;
        if (b == 1) q = (float)P[P_EQ_Q] * 0.1f;
        A = fm_db2lin(db * 0.5f);
        w0 = 6.2831853f * f * (1.0f / 44100.0f);
        cs = fm_cosf(w0); sn = fm_sinf(w0);
        if (KIND[b] == 1) {
            al = sn / (2.0f * q);
            c->b0 = 1.0f + al * A; c->b1 = -2.0f * cs; c->b2 = 1.0f - al * A;
            a0 = 1.0f + al / A; c->a1 = -2.0f * cs; c->a2 = 1.0f - al / A;
        } else {
            sa = 2.0f * fm_sqrtf(A) * (sn * 0.70710678f);                 /* 2 sqrt(A) alpha, slope 1: alpha = sin(w0) / sqrt(2) */
            if (KIND[b] == 0) {
                c->b0 = A * ((A + 1.0f) - (A - 1.0f) * cs + sa);
                c->b1 = 2.0f * A * ((A - 1.0f) - (A + 1.0f) * cs);
                c->b2 = A * ((A + 1.0f) - (A - 1.0f) * cs - sa);
                a0 = (A + 1.0f) + (A - 1.0f) * cs + sa;
                c->a1 = -2.0f * ((A - 1.0f) + (A + 1.0f) * cs);
                c->a2 = (A + 1.0f) + (A - 1.0f) * cs - sa;
            } else {
                c->b0 = A * ((A + 1.0f) + (A - 1.0f) * cs + sa);
                c->b1 = -2.0f * A * ((A - 1.0f) + (A + 1.0f) * cs);
                c->b2 = A * ((A + 1.0f) + (A - 1.0f) * cs - sa);
                a0 = (A + 1.0f) - (A - 1.0f) * cs + sa;
                c->a1 = 2.0f * ((A - 1.0f) - (A + 1.0f) * cs);
                c->a2 = (A + 1.0f) - (A - 1.0f) * cs - sa;
            }
        }
        a0 = 1.0f / a0;
        c->b0 *= a0; c->b1 *= a0; c->b2 *= a0; c->a1 *= a0; c->a2 *= a0;
    }
}
#endif

static void eq_block(wt_synth_t *s, int32_t *accL, int32_t *accR)
{
    const int16_t *P = s->p;
    wt_eq_t *e = &s->eq;
    int16_t key[8] = {P[P_EQ_LOW], P[P_EQ_LOWF], P[P_EQ_MID], P[P_EQ_MIDF], P[P_EQ_Q], P[P_EQ_HIGH], P[P_EQ_HIGHF], 0};
    float gm[WT_CTL], gbd[3][WT_CTL];
#if WT_NODRUMS
    int i, b, ch, flat;
    {   /* cards #1649 / #1650: modulated gains, frequencies and Q (a bypassed band stays bypassed: the sign is kept). Unmodulated: the knobs */
        static const int8_t D[7] = {D_EQ_LOW, D_EQ_LOWF, D_EQ_MID, D_EQ_MIDF, D_EQ_Q, D_EQ_HIGH, D_EQ_HIGHF};
        static const int16_t LO[7] = {-120, 40, -120, 200, 3, -120, 2000}, HI[7] = {120, 400, 120, 8000, 40, 120, 12000};
        for (i = 0; i < 7; i++) {
            float off = FXM(s, D[i]);
            if (off != 0.0f) {
                int neg = key[i] < 0 && (i == 1 || i == 3 || i == 6), v = (neg ? -key[i] : key[i]) + fxm_round(off);
                v = clampi(v, LO[i], HI[i]);
                key[i] = (int16_t)(neg ? -v : v);
            }
        }
    }
    flat = !P[P_EQ_ON] || (!key[0] && !key[2] && !key[5]);
#else
    int i, b, ch, flat = !P[P_EQ_ON] || (!P[P_EQ_LOW] && !P[P_EQ_MID] && !P[P_EQ_HIGH]);
#endif
    int mr = byp_ramp(&s->byp[BY_EQ], !flat, gm), br[3], all = 1;
    /* WT-2 bypass: EQ_ON fades the whole EQ over 10 ms; a negative band frequency fades that band out (the others keep
     * playing). Every band on and EQ_ON steady: the old cascade exactly. */
    for (b = 0; b < 3; b++) { br[b] = byp_ramp(&s->byp[BY_EQB + b], P[b == 0 ? P_EQ_LOWF : b == 1 ? P_EQ_MIDF : P_EQ_HIGHF] >= 0, gbd[b]); if (br[b] != 1) all = 0; }
    if (!mr) { e->on = 0; return; }
    if (mr == 2) all = 0;
    for (i = 0; i < 7; i++)
        if (key[i] != e->key[i] || !e->on) { EQ_COEFS(e, key); for (b = 0; b < 8; b++) e->key[b] = key[b]; break; }
    if (!e->on) { for (ch = 0; ch < 2; ch++) for (b = 0; b < 3; b++) e->z[ch][b][0] = e->z[ch][b][1] = 0.0f; e->on = 1; }
    for (ch = 0; ch < 2; ch++) {
        int32_t *acc = ch ? accR : accL;
        for (i = 0; i < WT_CTL; i++) {
            float x = (float)acc[i], x0 = x;
            for (b = 0; b < 3; b++) {
                const eq_coef_t *c = &e->c[b];
                float *z = e->z[ch][b], y = c->b0 * x + z[0];
                z[0] = fm_flush(c->b1 * x - c->a1 * y + z[1]);
                z[1] = fm_flush(c->b2 * x - c->a2 * y);
                if (!all && br[b] != 1) y = br[b] ? x + (y - x) * gbd[b][i] : x;   /* the filter keeps running, so it comes back clean */
                x = y;
            }
            if (mr == 2) x = x0 + (x - x0) * gm[i];
            acc[i] = (int32_t)(x > 1.0e8f ? 1.0e8f : x < -1.0e8f ? -1.0e8f : x);
        }
    }
}

/* ---------------------------------------------------------------- synth */
#if !WT_NODRUMS
/* Master limiter: untouched below 0.6 of full scale, then a smooth curve (slope 1 at the knee, 0 at the end) that
 * reaches full scale at an input of 1.4. Transparent at ordinary levels, unlike a cubic through the origin.
 * WT-2 uses a gain rider instead (wt2_ride). */
static inline int32_t limiter(int32_t x)
{
    int32_t ax = x < 0 ? -x : x, y;
    const int32_t T = 19661, D = 26214;
    if (ax <= T) return x;
    ax -= T;
    if (ax > D) ax = D;
    y = T + ax - (ax * ax) / (2 * D);
    if (y > 32767) y = 32767;
    return x < 0 ? -y : y;
}
#endif

void wt_synth_defaults(wt_synth_t *s)
{
    int i;
    params_init();
    for (i = 0; i < P_COUNT; i++) s->p[i] = wt_param_desc[i].def;
    fx_reset(s);
}

void wt_synth_init(wt_synth_t *s)
{
#ifndef WT_DEVICE
    wt_global_init();
#endif
    params_init();
    memset(s, 0, sizeof *s);
#if WT_NODRUMS
    quiet_init();
#endif
    { int k; for (k = 0; k < 10; k++) s->byp[k] = -1.0f; }
    s->rng = 0x12345679u;
    s->lane_budget = WT_NVOICES * 2 * WT_MAXUNI;
    s->mix_syn_g = 1.0f;
#if WT_NODRUMS
    s->vc_g = 32768; s->lim_g = 32768;
#else
    s->sc_gain = 1.0f; s->mix_dr_g = 1.0f;
#endif
    s->lfo_rnd[0][0] = rnd32(s); s->lfo_rnd[0][1] = rnd32(s);
    s->lfo_rnd[1][0] = rnd32(s); s->lfo_rnd[1][1] = rnd32(s);
    saw_init();
    wt_synth_defaults(s);
    wt_seq_init(&s->seq);
    s->metro.volume = 60;
}


void wt_synth_set_table(wt_synth_t *s, int slot, const wt_table_t *t)
{
    if (slot >= 0 && slot < WT_TABLE_IDS) s->table[slot] = t;
}

void wt_synth_set_sample(wt_synth_t *s, int slot, const wt_sample_t *smp)
{
    if (slot < 0 || slot >= WT_NSAMPLES) return;
    if (smp) s->smp[slot] = *smp; else memset(&s->smp[slot], 0, sizeof s->smp[slot]);
    s->smp[slot].owned = 0;
}

void wt_synth_set_param(wt_synth_t *s, int id, int value)
{
    if (id < 0 || id >= P_COUNT) return;
#if WT_NODRUMS
    if (id == P_RV_SPACE && (value < 0 || value >= FX_RV_NSPACES)) value = 0;   /* a patch from before the spaces held DR_RVSEND (127): CLASSIC */
    if (id == P_RV_LCUT && (value < WT_RV_LCUT_OFF || value > WT_RV_LCUT_OFF + WT_RV_LCUT_SPAN))
        value = WT_RV_LCUT_OFF;   /* an old fader assignment outside the knob is still flat */
    if (id == P_RV_PRE)           /* rc15: an old patch's drum channel (0..16) is no pre-delay; rc16: HI CUT in bits 8..14 */
        value = wt_rv_pack(wt_rv_pre_ms(value), wt_rv_hc(value));
    {   int w = wt_xmix_which(id);   /* rc32: knob | mix << 8: made canonical (an old value is stored as it was; the drives were never negative) */
        if (w >= 0) value = (w != WT_XMIX_FX_COMP && value < 0) ? 0 : wt_xm_norm(value);
    }
#endif
    s->p[id] = (int16_t)clampi(value, wt_param_desc[id].min, wt_param_desc[id].max);
    fx_push(s, id);
}

#if WT_NODRUMS
int wt_xmix_pid(int which) { return which == WT_XMIX_SYN_DIST ? P_SYN_DRIVE : which == WT_XMIX_FX_DIST ? P_FX0 + FX_DRIVE : which == WT_XMIX_FX_COMP ? P_FX0 + FX_COMP : -1; }
int wt_xmix_which(int id) { return id == P_SYN_DRIVE ? WT_XMIX_SYN_DIST : id == P_FX0 + FX_DRIVE ? WT_XMIX_FX_DIST : id == P_FX0 + FX_COMP ? WT_XMIX_FX_COMP : -1; }
int wt_param_kmax(int id)
{
    if (id < 0 || id >= P_COUNT) return 0;
    return wt_xmix_which(id) >= 0 ? WT_XM_KMAX : wt_param_desc[id].max;
}
void wt_synth_set_param_knob(wt_synth_t *s, int id, int knob)
{
    if (id >= 0 && id < P_COUNT && wt_xmix_which(id) >= 0) knob = wt_xm_merge(knob, s->p[id]);
    wt_synth_set_param(s, id, knob);
}
void wt_synth_set_xmix(wt_synth_t *s, int which, int mix)
{
    int id = wt_xmix_pid(which);
    if (id < 0) return;
    mix = mix < 0 ? 0 : mix > 1000 ? 1000 : mix;
    wt_synth_set_param(s, id, wt_xm_with_dry(s->p[id], (1000 - mix + 5) / 10));
}
int wt_synth_get_xmix(const wt_synth_t *s, int which)
{
    int id = wt_xmix_pid(which);
    return id < 0 ? 1000 : 1000 - 10 * wt_xm_dry(s->p[id]);
}
#endif

static void voice_start(wt_synth_t *s, wt_voice_t *v, int note, int vel, int retrig, int glide_from_current, int accent)
{
    const int16_t *P = s->p;
    int o, u, was = v->active;
    v->target = note * 256;
    if (!(glide_from_current && was && P[P_GLIDE])) v->pitch = v->target;
    v->note = (uint8_t)note;
    v->accent = (uint8_t)(accent != 0);
    v->slide = 0;
    v->vel = vel * 32767 / 127;
    v->rnd = (int32_t)(rnd32(s) >> 17) - 16384;
    v->rnd *= 2;
    v->age = ++s->age;
    v->active = 1;
    v->gate = 1;
    if (!retrig) return;
    for (o = 0; o < 2; o++) {
        uint32_t base = (uint32_t)(((uint64_t)P[P_OSC(o, O_PHASE)] << 32) / 360u);
        for (u = 0; u < WT_MAXUNI; u++)
            v->ph[o][u] = base + (uint32_t)(((uint64_t)rnd32(s) * (uint32_t)P[P_OSC(o, O_RAND)]) / 100u);
    }
    v->phsub = P[P_SUB_CONT] ? s->last_subph : (uint32_t)(((uint64_t)P[P_SUB_PHASE] << 32) / 360u);
    {   /* sample layer: START plus a random share of the loop (Serum's START and RAND) */
        int idx = P[P_NOI_SMP];
        const wt_sample_t *sm = idx > 0 ? &s->smp[idx - 1] : NULL;
        v->sd = sm ? sm->d : NULL; v->sn = sm && sm->d ? sm->n : 0; v->sdone = 0;
        if (v->sn) {
            uint64_t off = (uint64_t)P[P_NOI_SMP_START] * (uint64_t)v->sn / 1000u +
                           (((uint64_t)rnd32(s) * ((uint64_t)P[P_NOI_SMP_RAND] * (uint64_t)v->sn / 1000u)) >> 32);
            v->spos = ((uint32_t)off % (uint32_t)v->sn) << 16;          /* 32-bit modulo: the device has no 64-bit divide */
        }
    }
    for (o = 0; o < 3; o++) env_on(&v->env[o], P + P_ENV(o, 0));
}

static void stack_drop(wt_synth_t *s, int note)
{
    int i, j;
    for (i = 0; i < s->nstack; i++)
        if (s->stack[i] == note) { for (j = i; j + 1 < s->nstack; j++) s->stack[j] = s->stack[j + 1]; s->nstack--; return; }
}

void (*wt_midi_out)(uint32_t pkt);
static void midi_note(wt_synth_t *s, int on, int note, int vel)
{
    int ch = s->p[P_MIDI_OUTCH];
    if (!wt_midi_out || !ch || s->no_midi_out) return;
    wt_midi_out((uint32_t)(on ? 9u : 8u) | ((uint32_t)((on ? 0x90 : 0x80) | (ch - 1)) << 8) | ((uint32_t)(note & 127) << 16) | ((uint32_t)(vel & 127) << 24));
}

int wt_syn_audible(const wt_synth_t *s)
{
    /* P_DR_MUTE stays in every patch. Solo on the drum machine (2) still silences the synth, so a stored patch sounds as it did. */
#if WT_NODRUMS
    int any = s->p[P_SYN_MUTE] == 2;            /* WT-2: the slot is DIST_THR */
#else
    int any = s->p[P_SYN_MUTE] == 2 || s->p[P_DR_MUTE] == 2;
    int t;
    if (s->dr) for (t = 0; t < WT_DTRACKS; t++) any |= s->dr->mute[t] == 2;
#endif
    return s->p[P_SYN_MUTE] != 1 && (!any || s->p[P_SYN_MUTE] == 2);
}
#if !WT_NODRUMS
int wt_drums_audible(const wt_synth_t *s)
{
    int any = s->p[P_SYN_MUTE] == 2 || s->p[P_DR_MUTE] == 2, trk = 0, t;
    if (s->dr) for (t = 0; t < WT_DTRACKS; t++) trk |= s->dr->mute[t] == 2;
    return s->p[P_DR_MUTE] != 1 && (!(any || trk) || s->p[P_DR_MUTE] == 2 || trk);
}
int wt_track_audible(const wt_synth_t *s, int t)
{
    int any, tt, trk = 0;
    if (!s->dr || t < 0 || t >= WT_DTRACKS) return 1;
    any = s->p[P_SYN_MUTE] == 2 || s->p[P_DR_MUTE] == 2;
    for (tt = 0; tt < WT_DTRACKS; tt++) trk |= s->dr->mute[tt] == 2;
    if (s->dr->mute[t] == 1 || s->p[P_DR_MUTE] == 1) return 0;
    return !(any || trk) || s->dr->mute[t] == 2 || s->p[P_DR_MUTE] == 2;
}
#endif

#if WT_NODRUMS
static void lfo_retrig(wt_synth_t *s, int l);     /* rc39 (card #2468), below lfo_block's tables */
#endif

void wt_synth_note_on_ex(wt_synth_t *s, int note, int vel, int accent)
{
    int i, mode = s->p[P_VOICEMODE], pick = 0, cap = WT_NVOICES, nact = 0;      /* mode 3..8: polyphonic, but at most mode - 1 notes sounding (the oldest is cut): heavy sounds keep the CPU in time */
    uint32_t best = 0xFFFFFFFFu;
    if (mode >= 3) { cap = mode - 1; mode = 0; }
    note = clampi(note, 0, 127);
    vel = clampi(vel, 1, 127);
    {   int held = 0, l;                                         /* an LFO set to restart: at every note, or only when no note is sounding */
        for (l = 0; l < WT_NVOICES; l++) if (s->v[l].active && s->v[l].gate) held = 1;
#if WT_NODRUMS
        for (l = 0; l < 2; l++) { int k = s->p[P_LFO1_KEY + l]; if (k == 1 || (k == 2 && !held)) lfo_retrig(s, l); }
#else
        for (l = 0; l < 2; l++) { int k = s->p[P_LFO1_KEY + l]; if (k == 1 || (k == 2 && !held)) s->lfo_ph[l] = 0; }
#endif
    }
    if (accent) vel += (127 - vel) * s->p[P_ACCENT] / 1000;      /* an accent lifts the velocity towards the top */
    if (mode != 0) {
        wt_voice_t *v = &s->v[0];
        int legato = mode == 2 && v->active && v->gate;
        stack_drop(s, note);
        if (s->nstack < 16) s->stack[s->nstack++] = (uint8_t)note;
        voice_start(s, v, note, vel, !legato, 1, accent);
        midi_note(s, 1, note, vel);
        return;
    }
    for (i = 0; i < WT_NVOICES; i++) nact += s->v[i].active != 0;
    if (nact < cap)
        for (i = 0; i < WT_NVOICES; i++)
            if (!s->v[i].active) { pick = i; best = 0; break; }
    if (best) {
        for (i = 0; i < WT_NVOICES; i++) {
            uint32_t sc;
            if (!s->v[i].active) continue;
            sc = s->v[i].age + (s->v[i].gate ? 0x40000000u : 0u);
            if (sc < best) { best = sc; pick = i; }
        }
    }
    voice_start(s, &s->v[pick], note, vel, 1, 0, accent);
    midi_note(s, 1, note, vel);
}

void wt_synth_note_on(wt_synth_t *s, int note, int vel) { wt_synth_note_on_ex(s, note, vel, 0); }

void wt_synth_slide(wt_synth_t *s, int from, int to, int vel, int accent)
{
    int i;
    for (i = 0; i < WT_NVOICES; i++) {
        wt_voice_t *v = &s->v[i];
        if (v->active && v->gate && v->note == from) {      /* the same voice carries on: no new attack, the pitch glides */
            v->target = clampi(to, 0, 127) * 256;
            v->note = (uint8_t)clampi(to, 0, 127);
            v->slide = 1;
            v->accent = (uint8_t)(accent != 0);
            if (s->p[P_VOICEMODE] == 1 || s->p[P_VOICEMODE] == 2) {      /* mono: the note stack follows, so the slid note's release does not jump back */
                stack_drop(s, from); stack_drop(s, v->note);
                if (s->nstack < 16) s->stack[s->nstack++] = v->note;
            }
            return;
        }
    }
    wt_synth_note_on_ex(s, to, vel, accent);
}

void wt_synth_note_off(wt_synth_t *s, int note)
{
    int i;
    midi_note(s, 0, note, 0);
    if (s->p[P_VOICEMODE] == 1 || s->p[P_VOICEMODE] == 2) {
        wt_voice_t *v = &s->v[0];
        stack_drop(s, note);
        if (!v->active) return;
        if (s->nstack) { v->target = s->stack[s->nstack - 1] * 256; v->note = s->stack[s->nstack - 1]; if (!s->p[P_GLIDE]) v->pitch = v->target; }
        else if (v->gate) { v->gate = 0; for (i = 0; i < 3; i++) env_off(&v->env[i]); }
        return;
    }
    for (i = 0; i < WT_NVOICES; i++) {
        wt_voice_t *v = &s->v[i];
        if (v->active && v->gate && v->note == note) {
            int e;
            v->gate = 0;
            for (e = 0; e < 3; e++) env_off(&v->env[e]);
        }
    }
}

void wt_synth_all_off(wt_synth_t *s)
{
    int i, e;
    s->nstack = 0;
    s->arp.nheld = 0; s->arp.nsnd = 0; s->arp.run = 0; s->arp.off_in = -1;
    wt_chord_stop(s);
    for (i = 0; i < WT_NVOICES; i++)
        if (s->v[i].active) { s->v[i].gate = 0; for (e = 0; e < 3; e++) env_off(&s->v[i].env[e]); }
}
void wt_synth_bend(wt_synth_t *s, int v) { s->bend = clampi(v, -8192, 8191); }
void wt_synth_modwheel(wt_synth_t *s, int v) { s->modwheel = clampi(v, 0, 127); }
int wt_synth_active_voices(const wt_synth_t *s)
{
    int i, n = 0;
    for (i = 0; i < WT_NVOICES; i++) n += s->v[i].active;
    return n;
}

/* ---------------------------------------------------------------- per-block control */
static const int16_t uni_off[WT_MAXUNI + 1][WT_MAXUNI] = {
    {0}, {0}, {-1024, 1024}, {-1024, 0, 1024}, {-1024, -341, 341, 1024}, {-1024, -512, 0, 512, 1024}};

/* an LFO cycle in beats, for the sync values 1..15: 4 bars down to a 1/32, plain, triplet and dotted */
const char *const wt_lfo_div_names[16] = {"FREE", "4 BARS", "2 BARS", "1 BAR", "1/2.", "1/2", "1/4.", "1/4", "1/4T", "1/8.", "1/8", "1/8T", "1/16.", "1/16", "1/16T", "1/32"};
/* ---- drawn LFO shapes ---- */
static const char *const SHAPE_NM[WT_NUSHAPE] = {"SHARK FIN", "FALL", "STAIRS", "PULSE 25", "SKEW TRI", "TWIN HUMP", "BOUNCE", "BLANK"};
const char *wt_lfoshape_name(int k) { return SHAPE_NM[k & (WT_NUSHAPE - 1)]; }
void wt_lfoshape_default(int k, wt_lfoshape_t *o)
{
    static const struct { uint8_t n; uint8_t x[8]; int8_t y[8], c[8]; } D[WT_NUSHAPE] = {
        {3, {0, 225, 255}, {-127, 127, -127}, {0, -80, 0}},                                       /* SHARK FIN: a curved climb, then the drop */
        {2, {0, 255}, {127, -127}, {0, 80}},                                                       /* FALL: a plucked decay */
        {8, {0, 63, 64, 127, 128, 191, 192, 255}, {-127, -127, -42, -42, 42, 42, 127, 127}, {0, 0, 0, 0, 0, 0, 0, 0}},
        {4, {0, 63, 64, 255}, {127, 127, -127, -127}, {0, 0, 0, 0}},
        {3, {0, 64, 255}, {-127, 127, -127}, {0, 0, 0}},
        {5, {0, 64, 128, 160, 255}, {-127, 127, -127, 60, -127}, {0, 40, 40, 40, 40}},
        {5, {0, 40, 90, 150, 255}, {127, -127, 70, -127, -127}, {0, 60, -60, 60, 0}},
        {2, {0, 255}, {0, 0}, {0, 0}} };
    int i;
    k &= WT_NUSHAPE - 1;
    for (i = 0; i < WT_SHP_PTS; i++) { o->x[i] = 255; o->y[i] = 0; o->c[i] = 0; }
    o->n = D[k].n;
    for (i = 0; i < D[k].n; i++) { o->x[i] = D[k].x[i]; o->y[i] = D[k].y[i]; o->c[i] = D[k].c[i]; }
}
static int32_t shp_bend(int32_t t, int c)                       /* t Q15 -> Q15, bent by c (-100..100): t + a t (1-t), three times for a strong curve */
{
    int pass;
    for (pass = 0; pass < 3; pass++) t += (int32_t)c * ((t * (32768 - t)) >> 15) / 100;
    return t < 0 ? 0 : t > 32768 ? 32768 : t;
}
void wt_lfoshape_table(const wt_lfoshape_t *sh, int16_t out[WT_LTAB])
{
    int i, j, n = sh->n < 2 ? 2 : sh->n > WT_SHP_PTS ? WT_SHP_PTS : sh->n;
    for (i = 0; i < WT_LTAB; i++) {
        int32_t xq = i * 510;                                    /* 0..255 in 1/256 */
        int32_t y;
        j = 1;
        while (j < n && ((int32_t)sh->x[j] << 8) <= xq) j++;
        if (xq < ((int32_t)sh->x[0] << 8)) y = sh->y[0];
        else if (j >= n) y = sh->y[n - 1];
        else {
            int32_t x0 = (int32_t)sh->x[j - 1] << 8, dx = ((int32_t)sh->x[j] << 8) - x0, y0 = sh->y[j - 1], y1 = sh->y[j];
            int32_t t = dx > 0 ? ((xq - x0) << 15) / dx : 32768;
            t = shp_bend(t, sh->c[j]);
            y = y0 + (int32_t)(((int64_t)(y1 - y0) * t) >> 15);
        }
        out[i] = (int16_t)(y * 258);
    }
}
/* ---- rc38 (card #2464): the 10 built-in shapes, LFO SHAPE 15..24 (core/wt_lfofix.h: points; core/wt_lfofix_tab.inc: their tables) ---- */
#if WT_LFOSHAPES                                                /* (WT-1 and the SMK-37 build: not there, their binaries unchanged) */
#include "wt_lfofix.h"
#ifdef WT_LFOFIX_GEN
static const int16_t wt_lfofix_tab[WT_NFIXSHAPE][WT_LTAB];      /* tools/gen_lfofix.c makes the real ones from the points */
#else
#include "wt_lfofix_tab.inc"
#endif
_Static_assert(sizeof WT_LFOFIX_PTS / sizeof WT_LFOFIX_PTS[0] == WT_NFIXSHAPE, "one set of points per built-in shape");
static int fix_k(int k) { return k < 0 ? 0 : k >= WT_NFIXSHAPE ? WT_NFIXSHAPE - 1 : k; }
const char *wt_lfofix_name(int k) { return WT_LFOFIX_PTS[fix_k(k)].name; }
const int16_t *wt_lfofix_table(int k) { return wt_lfofix_tab[fix_k(k)]; }
void wt_lfofix_points(int k, wt_lfoshape_t *o)
{
    const wt_lfofix_pts_t *d = &WT_LFOFIX_PTS[fix_k(k)];
    int i;
    for (i = 0; i < WT_SHP_PTS; i++) { o->x[i] = 255; o->y[i] = 0; o->c[i] = 0; }
    o->n = d->n;
    for (i = 0; i < d->n && i < WT_SHP_PTS; i++) { o->x[i] = d->x[i]; o->y[i] = d->y[i]; o->c[i] = d->c[i]; }
}
#endif
void wt_synth_set_shape(wt_synth_t *s, int k, const wt_lfoshape_t *sh)
{
#if WT_LFOSHAPES
    wt_lfoshape_table(sh, s->lfo_tab[k & (WT_NUSHAPE - 1)]);
#else
    (void)s; (void)k; (void)sh;
#endif
}

#if WT_NODRUMS
/* rc39 (card #2468): where a retriggered LFO starts. Bipolar: phase 0, as before. Unipolar (POL 1, up only): the phase of the shape's
 * lowest point; POL 2 (down only): its highest point. Either way the first output is 0, so the modulated knob starts at its own value.
 * The random shapes (4, 5) have no fixed lowest point: phase 0. Drawn and built-in shapes: the first lowest (highest) entry of the table. */
static uint32_t lfo_start_phase(const wt_synth_t *s, int i)
{
    int pol = s->p[P_LFO1_POL + i], shape = s->p[P_LFO(i, 0)], hi = pol == 2;
    if (pol != 1 && pol != 2) return 0;
#if WT_LFOSHAPES
    if (shape >= 7) {
        const int16_t *tb = shape >= WT_FIXSHAPE0 ? wt_lfofix_tab[fix_k(shape - WT_FIXSHAPE0)] : s->lfo_tab[(shape - 7) & (WT_NUSHAPE - 1)];
        int k, best = 0;
        for (k = 1; k < WT_LTAB; k++) if (hi ? tb[k] > tb[best] : tb[k] < tb[best]) best = k;
        return (uint32_t)best << 25;
    }
#endif
    switch (shape) {
    case 0: return hi ? 0x40000000u : 0xC0000000u;          /* sine: top at a quarter, bottom at three quarters */
    case 1: return hi ? 0x80000000u : 0u;                   /* triangle: bottom at 0, top at the half */
    case 2: return hi ? 0xFFFF0000u : 0u;                   /* saw up: bottom at 0, top at the end */
    case 3: return hi ? 0u : 0x80000000u;                   /* square: high half first */
    case 6: return hi ? 0u : 0xFFFF0000u;                   /* saw down: top at 0, bottom at the end */
    default: return 0u;
    }
}
static void lfo_retrig(wt_synth_t *s, int l)
{
    int pol = s->p[P_LFO1_POL + l];
    s->lfo_ph[l] = lfo_start_phase(s, l);
    if (pol == 1 || pol == 2) s->lfo_rst |= (uint8_t)(1 << l);   /* unipolar: the next block reads the start point itself (bipolar keeps rc38's timing) */
}
#endif

static const float LFO_BEATS[16] = {0.0f, 16.0f, 8.0f, 4.0f, 3.0f, 2.0f, 1.5f, 1.0f, 2.0f / 3.0f, 0.75f, 0.5f, 1.0f / 3.0f, 0.375f, 0.25f, 1.0f / 6.0f, 0.125f};

static void lfo_block(wt_synth_t *s)
{
    int i;
    for (i = 0; i < 2; i++) {
        uint32_t old = s->lfo_ph[i], ph;
        int shape = s->p[P_LFO(i, 0)];
        int32_t t, out;
        int sy = s->p[P_LFO1_SYNC + i];
#if WT_NODRUMS
        if (s->lfo_rst & (1 << i)) { s->lfo_rst &= (uint8_t)~(1 << i); ph = old; }   /* rc39: just retriggered unipolar: read the start point */
        else
#endif
        if (sy > 0 && sy < 16) {                                    /* tempo sync: cycles of a note value; the tempo, and the external clock's corrections, move it */
            float spc = LFO_BEATS[sy] * (44100.0f * 60.0f * 16.0f / (float)wt_bpm_x16(s));          /* samples per cycle */
            float adv = (float)s->blk_inc[s->cur_blk & 15] * (1.0f / 256.0f);                      /* samples this block is worth */
            s->lfo_ph[i] = ph = old + (uint32_t)(adv * (4294967296.0f / spc));
        } else {
            int rate = s->p[P_LFO(i, 1)];
#if WT_NODRUMS
            rate = clampi(rate + s->hold_gd[i], 0, 1000);   /* previous block's rate mod: this block's voices have not run yet */
#endif
            s->lfo_ph[i] = ph = old + wt_lfo_inc[rate] * WT_CTL;
        }
        if (ph < old) { s->lfo_rnd[i][0] = s->lfo_rnd[i][1]; s->lfo_rnd[i][1] = rnd32(s); }
        t = (int32_t)(ph >> 16);
#if WT_LFOSHAPES
        if (shape >= 7) {                                           /* a drawn shape: its table, read with a linear interpolation */
            const int16_t *tb = shape >= WT_FIXSHAPE0 ? wt_lfofix_tab[fix_k(shape - WT_FIXSHAPE0)]       /* rc38: a built-in shape (15..24) */
                                                     : s->lfo_tab[(shape - 7) & (WT_NUSHAPE - 1)];
            int ix = (int)(ph >> 25);
            int32_t a = tb[ix], b = tb[(ix + 1) & (WT_LTAB - 1)], fr = (int32_t)((ph >> 9) & 0xFFFF);
            out = a + (int32_t)(((int64_t)(b - a) * fr) >> 16);
        } else
#endif
        switch (shape) {
        case 0: out = wt_sin1024[ph >> 22]; break;
        case 1: out = t < 32768 ? t * 2 - 32768 : 98303 - t * 2; break;
        case 2: out = t - 32768; break;
        case 3: out = t < 32768 ? 32767 : -32767; break;
        case 6: out = 32767 - t; break;                 /* SAW DOWN (case 2, SAW UP, keeps its number: patches use it) */
        case 4: out = (int32_t)(s->lfo_rnd[i][1] >> 17) - 16384; out *= 2; break;
        default: {
            int32_t a = (int32_t)(s->lfo_rnd[i][0] >> 17) * 2 - 32768, b = (int32_t)(s->lfo_rnd[i][1] >> 17) * 2 - 32768;
            out = a + (int32_t)(((int64_t)(b - a) * t) >> 16); }
        }
        { int pol = s->p[P_LFO1_POL + i];                       /* positive only: the shape from 0 up to the top; negative only: from the bottom up to 0 */
          if (pol == 1) out = (out + 32767) >> 1; else if (pol == 2) out = (out - 32767) >> 1; }
        s->lfo_val[i] = out;
    }
}

static void pan_gains(int pan, int32_t *l, int32_t *r)
{
    int idx = (clampi(pan, -1000, 1000) + 1000) * 128 / 2000;
    *l = wt_pan_l[idx]; *r = wt_pan_r[idx];
}
/* equal-power pan with unity at the centre: gain g (Q15) -> left and right (Q15) */
static void pan_lr(int32_t g, int pan, int32_t *l, int32_t *r)
{
    int32_t pl, pr;
    pan_gains(pan, &pl, &pr);
    if ((uint32_t)g <= 32768u) {            /* rc18 (card #1415): every gain the synth makes is 0..32768 and the pan table is 0..32767, so both
                                             * products stay under 2^31: the same numbers without the two 64-bit multiplies per lane and block */
        *l = (((g * pl) >> 15) * 46341) >> 15;
        *r = (((g * pr) >> 15) * 46341) >> 15;
        return;
    }
    *l = (int32_t)((((int64_t)g * pl) >> 15) * 46341 >> 15);
    *r = (int32_t)((((int64_t)g * pr) >> 15) * 46341 >> 15);
}
/* rc18 (card #1415): wt_isqrt's algorithm on 32 bits (the same root for any x under 2^32). The 64-bit one runs about 30 rounds of
 * 64-bit shifts and compares on a 32-bit core, twice per voice and control block. */
static inline uint32_t isqrt32(uint32_t x)
{
    uint32_t r = 0, b = 1u << 30;
    while (b > x) b >>= 2;
    while (b) {
        if (x >= r + b) { x -= r + b; r = (r >> 1) + b; } else r >>= 1;
        b >>= 2;
    }
    return r;
}

#if WT_NODRUMS
/* 1/sqrt(n) in Q15, n = 1..8. One voice is unity, so a single note is not turned down. */
static int wt2_vc_q15(int n)
{
    static const int T[9] = {32768, 32768, 23170, 18918, 16384, 14654, 13377, 12385, 11585};
    if (n < 1) n = 1;
    if (n > 8) n = 8;
    return T[n];
}
/* Oldest notes keep their unison. A new note gets whatever lanes are left, and still plays (one lane) rather than being cut. */
static void wt2_alloc_lanes(wt_synth_t *s)
{
    int ord[WT_NVOICES], n = 0, i, j, top = -1, topn = -1, left, want;
    want = s->p[P_OSC(0, O_UNI)] + (s->p[P_OSC(1, O_ON)] ? s->p[P_OSC(1, O_UNI)] : 0);
    if (want < 1) want = 1;
    for (i = 0; i < WT_NVOICES; i++) {
        s->lane_of[i] = 0;
        if (!s->v[i].active) continue;
        ord[n++] = i;
        if (s->v[i].note >= topn) { topn = s->v[i].note; top = i; }
    }
    for (i = 0; i < n; i++)
        for (j = i + 1; j < n; j++)
            if (s->v[ord[j]].age < s->v[ord[i]].age) { int t = ord[i]; ord[i] = ord[j]; ord[j] = t; }
    left = s->lane_budget;
    for (j = 0; j < n; j++) {
        int id = ord[j], w = want;
        if (s->p[P_DR_KIT] && id != top) w = 1;          /* UNI_TOP: only the highest note spreads */
        if (w > left) w = left;
        if (w < 1) w = 1;
        left -= w;
        if (left < 0) left = 0;
        s->lane_of[id] = (int8_t)w;
    }
}
#endif
/* x x lv / 1000 (lv 0..1000). rc18 (card #1415): a sample under 2^20 (any sane mix) times 1000 fits 32 bits; a 64-bit divide otherwise, as before */
static inline int32_t lvl1000(int32_t x, int32_t lv)
{
    if (x > -1048576 && x < 1048576 && lv >= 0 && lv <= 1000) return x * lv / 1000;
    return (int32_t)(((int64_t)x * lv) / 1000);
}
#if WT_NODRUMS
static void wt2_grab_gd(wt_synth_t *s)
{
    int i, best = -1, k;
    uint32_t ag = 0;
    for (i = 0; i < WT_NVOICES; i++)
        if (s->v[i].active && (best < 0 || s->v[i].age >= ag)) { ag = s->v[i].age; best = i; }
    if (best < 0) return;
    for (k = 0; k < 6; k++) s->hold_gd[k] = s->v[best].gd[k];
}
/* Cards #1649 / #1650 (2026-11-21): the effects destinations. The effects are one chain for all voices, so their modulation is the
 * matrix worked out once a chunk with the newest sounding voice's own sources (ENV2, ENV3, velocity, note, random, accent) and the
 * global ones (LFOs, macros, mod wheel). With no voice sounding the voice sources are 0, so the macros, the LFOs and the mod wheel
 * still move an effect while its tail rings. Units: a sum of 1000 moves the knob by its whole range (fxm_span). No route to an
 * effects destination: every target is 0 and nothing below runs, so the old path is kept to the bit. */
static void wt2_fxm_targets(wt_synth_t *s)
{
    const int16_t *P = s->p;
    int32_t src[S_COUNT], mod[D_NFXM];
    int i, k, best = -1, any = 0;
    uint32_t ag = 0;
    for (i = 0; i < 8; i++) {
        int ds = P[P_MX(i, 1)];
        if (P[P_MX(i, 0)] > 0 && P[P_MX(i, 0)] < S_COUNT && ds >= D_FXM0 && ds < D_COUNT && P[P_MX(i, 2)]) any = 1;
    }
    s->fxm_idle = !any;
    if (!any) { for (k = 0; k < D_NFXM; k++) s->fxm_tgt[k] = 0.0f; return; }
    s->fxm_live = 1;
    for (i = 0; i < WT_NVOICES; i++)
        if (s->v[i].active && (best < 0 || s->v[i].age >= ag)) { ag = s->v[i].age; best = i; }
    for (i = 0; i < S_COUNT; i++) src[i] = 0;
    src[S_LFO1] = s->lfo_val[0]; src[S_LFO2] = s->lfo_val[1];
    for (i = 0; i < 4; i++) src[S_MAC1 + i] = P[P_MAC0 + i] * 32767 / 1000;
    src[S_MOD] = s->modwheel * 32767 / 127;
    if (best >= 0) {                                  /* as voice_block */
        const wt_voice_t *v = &s->v[best];
        src[S_ENV2] = v->env[1].lvl >> 15; src[S_ENV3] = v->env[2].lvl >> 15;
        src[S_VEL] = v->vel; src[S_NOTE] = clampi((v->note - 60) * 32767 / 60, -32767, 32767);
        src[S_RAND] = v->rnd; src[S_ACCENT] = v->accent ? 32767 : 0;
    }
    for (k = 0; k < D_NFXM; k++) mod[k] = 0;
    for (i = 0; i < 8; i++) {
        int sr = P[P_MX(i, 0)], ds = P[P_MX(i, 1)];
        if (sr > 0 && sr < S_COUNT && ds >= D_FXM0 && ds < D_COUNT) mod[ds - D_FXM0] += (src[sr] * P[P_MX(i, 2)]) >> 15;
    }
    for (k = 0; k < D_NFXM; k++) s->fxm_tgt[k] = (float)clampi(mod[k], -2000, 2000) * (float)fxm_span[k] * 0.001f;
}
/* Once a control block (16 samples): each effects modulation glides to its target (a one-pole, about 4 ms), so a target that moves
 * once a chunk and a stepped source (S&H, a macro jump) neither zip nor click; the stateful stages get their modulated value. */
#define FXM_GLIDE 0.08f
#define XM_GLIDE 0.08f
static void wt2_xm_tick(wt_synth_t *s)                 /* rc32: once a control block: the synth distortion's dry share glides (about 4 ms) to what its word says; with nothing sounding it snaps */
{
    const float t = (float)s->xdry[WT_XMIX_SYN_DIST] * (1.0f / 1000.0f);
    s->xm_prv = s->xm_cur;
    if (s->xm_cur == t) return;
    if (s->nact == 0) { s->xm_cur = s->xm_prv = t; return; }
    s->xm_cur += (t - s->xm_cur) * XM_GLIDE;
    if (fm_fabsf(t - s->xm_cur) < 1.0e-4f) s->xm_cur = t;
}
static void wt2_fxm_tick(wt_synth_t *s)
{
    const int16_t *P = s->p;
    int k, busy = 0;
    if (!s->fxm_live) return;                         /* no route to an effects destination and nothing left to glide or restore: no work */
    for (k = 0; k < D_NFXM; k++) {
        float c = s->fxm_cur[k], t = s->fxm_tgt[k];
        if (c == t) continue;
        c += (t - c) * FXM_GLIDE;
        if (fm_fabsf(t - c) < (float)fxm_span[k] * 1.0e-4f) c = t;    /* lands exactly (0 = the knob alone) */
        s->fxm_cur[k] = c;
    }
    for (k = 0; k < D_NFXM; k++) s->mod_view[D_FXM0 + k] = (int32_t)(s->fxm_cur[k] * 1000.0f / (float)fxm_span[k]);   /* for the screen's rings: units of the matrix */
    for (k = 0; k < D_NFXM; k++) {                    /* the X0X pots: a fractional pot, the knob's value restored when it ends */
        int fi = fxm_fx[k];
        float off = s->fxm_cur[k];
        if (fi < 0) continue;
        if (off != 0.0f) {
            float pot = (float)fxbus_get(&s->fx, fi) + off;
            pot = pot < 0.0f ? 0.0f : pot > 127.0f ? 127.0f : pot;
            if (pot != s->fxm_app[k]) { fxbus_mod(&s->fx, fi, pot); s->fxm_app[k] = pot; }
        } else if (s->fxm_app[k] >= 0.0f) { fxbus_set(&s->fx, fi, fx_knob(s, fi)); s->fxm_app[k] = -1.0f; }
    }
    {   /* the reverb's HI CUT, PRE-DELAY and LOW CUT (their stages glide on their own: 15 ms, 28 ms; the low cut moves in 1/128 steps) */
        static const int8_t D[3] = {D_RV_HICUT, D_RV_PREDLY, D_RV_LCUT};
        int j;
        for (j = 0; j < 3; j++) {
            int kk = D[j] - D_FXM0, base, v, lo, hi;
            float off = s->fxm_cur[kk];
            if (off == 0.0f && s->fxm_app[kk] < 0.0f) continue;
            base = j == 0 ? wt_rv_hc(P[P_RV_PRE]) : j == 1 ? wt_rv_pre_ms(P[P_RV_PRE]) : P[P_RV_LCUT];
            lo = j == 2 ? WT_RV_LCUT_OFF : 0;
            hi = j == 0 ? WT_RV_HC_MAX : j == 1 ? WT_RV_PRE_MAX : WT_RV_LCUT_OFF + WT_RV_LCUT_SPAN;
            v = off != 0.0f ? clampi(base + fxm_round(off), lo, hi) : base;
            if (off == 0.0f || (float)v != s->fxm_app[kk]) {
                if (j == 0) fxbus_set_hicut(&s->fx, v);
                else if (j == 1) fxbus_set_predelay(&s->fx, v);
                else fxbus_set_lcut(&s->fx, v);
                s->fxm_app[kk] = off != 0.0f ? (float)v : -1.0f;
            }
        }
    }
    for (k = 0; k < D_NFXM; k++) if (s->fxm_cur[k] != 0.0f || s->fxm_app[k] >= 0.0f) busy = 1;
    if (!busy && s->fxm_idle) s->fxm_live = 0;       /* every glide has landed on 0 and every stage holds its knob: asleep until a route appears */
}
/* x0x_pot_exp's drive curve at a fractional pot (0..127) */
static float fxm_drive(float pot)
{
    int k;
    float fr;
    if (!(pot > 0.0f)) pot = 0.0f;
    if (pot > 127.0f) pot = 127.0f;
    k = (int)pot; fr = pot - (float)k;
    if (k >= 127) { k = 126; fr = 1.0f; }
    return x0x_pot_exp[WT_EXP_DRIVE][k] + (x0x_pot_exp[WT_EXP_DRIVE][k + 1] - x0x_pot_exp[WT_EXP_DRIVE][k]) * fr;
}
/* The 1/sqrt(voices) gain, ramped over the block from g0 to g1, then the 6 dB of headroom (>> 1).
 * rc18 (card #1415): a chord that is not changing has g0 = g1, and one voice has unity: no ramp to work out (it was a 64-bit divide
 * per sample, moving or not), and at unity no multiply either. A moving gain differs by less than 2^16, so its ramp is 32-bit. */
static void wt2_q15_ramp(int32_t *L, int32_t *R, int32_t g0, int32_t g1)
{
    int i;
    if (g0 == g1) {
        if (g0 == 32768) { for (i = 0; i < WT_CTL; i++) { L[i] >>= 1; R[i] >>= 1; } return; }     /* (x x 32768) >> 15 is x */
        for (i = 0; i < WT_CTL; i++) {
            L[i] = (int32_t)(((int64_t)L[i] * g0) >> 15) >> 1;
            R[i] = (int32_t)(((int64_t)R[i] * g0) >> 15) >> 1;
        }
        return;
    }
    for (i = 0; i < WT_CTL; i++) {
        int32_t d = g1 - g0;
        int32_t g = g0 + (d >= -65536 && d <= 65536 ? d * (i + 1) / WT_CTL : (int32_t)(((int64_t)d * (i + 1)) / WT_CTL));
        L[i] = (int32_t)(((int64_t)L[i] * g) >> 15) >> 1;
        R[i] = (int32_t)(((int64_t)R[i] * g) >> 15) >> 1;
    }
}
/* ---- WT-2 Clipper (integer only, so the device, native and wasm builds agree to the bit) ---- */
const char *const wt_clip_names[WT_CLIP_NTYPES] = {"Soft", "Hard", "Tube", "Fold", "Crush"};
static const int32_t clip_db[97] = {   /* Q16 gain for -24..+24 dB in 0.5 dB steps */
    4135, 4380, 4640, 4915, 5206, 5514, 5841, 6187, 6554, 6942, 7353, 7789,
    8250, 8739, 9257, 9806, 10387, 11002, 11654, 12345, 13076, 13851, 14672, 15541,
    16462, 17437, 18471, 19565, 20724, 21952, 23253, 24631, 26090, 27636, 29274, 31008,
    32846, 34792, 36854, 39037, 41350, 43801, 46396, 49145, 52057, 55142, 58409, 61870,
    65536, 69419, 73533, 77890, 82505, 87394, 92572, 98057, 103868, 110022, 116541, 123447,
    130762, 138510, 146717, 155410, 164619, 174373, 184706, 195650, 207243, 219523, 232531, 246309,
    260904, 276363, 292739, 310084, 328458, 347920, 368536, 390373, 413504, 438006, 463959, 491451,
    520571, 551417, 584090, 618700, 655360, 694193, 735326, 778897, 825049, 873937, 925721, 980573,
    1038676
};
typedef struct { int type, on; int32_t gd, thr, mixq, go; } clip_cfg_t;
static int clip_cfg(const int16_t *p, clip_cfg_t *c)
{
    int t = iabs16(p[P_CLIP_TYPE]) - WT_CLIP_TYPE0,   /* negative: bypassed (wt_synth_render), the type kept */ d = p[P_CLIP_DRIVE] - WT_CLIP_DRIVE0, th = p[P_CLIP_THR] - WT_CLIP_THR0;
    int m = p[P_CLIP_MIX] - WT_CLIP_MIX0, o = p[P_CLIP_OUT] - WT_CLIP_OUT0;
    c->type = t < 0 || t >= WT_CLIP_NTYPES ? 0 : t;
    d = clampi(d, 0, 48); th = clampi(th, -48, 0); m = clampi(m, 0, 100); o = clampi(o, -48, 12);
    c->gd = clip_db[48 + d]; c->thr = (int32_t)(((int64_t)32768 * clip_db[48 + th]) >> 16); c->go = clip_db[48 + o];
    c->mixq = m == 100 ? 65536 : m * 65536 / 100;
    if (c->thr < 1) c->thr = 1;
    /* at the defaults Soft is the identity up to full scale, so with the final clamp it is the old output exactly */
    c->on = !(c->type <= 1 && d == 0 && th == 0 && m == 100 && o == 0);
    return c->on;
}
/* clip_db between its steps: x in 0.5 dB steps, -48..48 */
static float clip_dbf(float x)
{
    int k;
    float fr;
    x += 48.0f;
    if (!(x > 0.0f)) x = 0.0f;
    if (x > 96.0f) x = 96.0f;
    k = (int)x; fr = x - (float)k;
    if (k >= 96) { k = 95; fr = 1.0f; }
    return (float)clip_db[k] + (float)(clip_db[k + 1] - clip_db[k]) * fr;
}
/* cards #1649 / #1650: the Clipper's settings with modulated DRIVE / THRESHOLD / MIX / OUTPUT (o: their offsets in 0.5 dB, %, 0.5 dB) */
static int clip_cfg_mod(const int16_t *p, const float *o4, clip_cfg_t *c)
{
    int t = iabs16(p[P_CLIP_TYPE]) - WT_CLIP_TYPE0;
    float d = (float)(p[P_CLIP_DRIVE] - WT_CLIP_DRIVE0) + o4[0], th = (float)(p[P_CLIP_THR] - WT_CLIP_THR0) + o4[1];
    float m = (float)(p[P_CLIP_MIX] - WT_CLIP_MIX0) + o4[2], o = (float)(p[P_CLIP_OUT] - WT_CLIP_OUT0) + o4[3];
    c->type = t < 0 || t >= WT_CLIP_NTYPES ? 0 : t;
    d = d < 0.0f ? 0.0f : d > 48.0f ? 48.0f : d; th = th < -48.0f ? -48.0f : th > 0.0f ? 0.0f : th;
    m = m < 0.0f ? 0.0f : m > 100.0f ? 100.0f : m; o = o < -48.0f ? -48.0f : o > 12.0f ? 12.0f : o;
    c->gd = (int32_t)clip_dbf(d); c->thr = (int32_t)(32768.0f * clip_dbf(th) * (1.0f / 65536.0f)); c->go = (int32_t)clip_dbf(o);
    c->mixq = m >= 100.0f ? 65536 : (int32_t)(m * 655.36f);
    if (c->thr < 1) c->thr = 1;
    c->on = !(c->type <= 1 && d == 0.0f && th == 0.0f && m >= 100.0f && o == 0.0f);
    return c->on;
}
static int32_t clip_knee(int32_t a, int32_t k, int32_t r)    /* a over the knee k bends toward k + r: k + r - r^2 / (r + a - k) */
{
    if (a <= k) return a;
    if (a - k > (1 << 30) - r) return k + r;
    return k + r - (int32_t)((uint32_t)r * (uint32_t)r / (uint32_t)(r + a - k));
}
static int32_t clip_one(const clip_cfg_t *c, int32_t x)
{
    int64_t d64 = ((int64_t)x * c->gd) >> 16;
    int32_t d = d64 > (1 << 30) ? (1 << 30) : d64 < -(1 << 30) ? -(1 << 30) : (int32_t)d64;
    int32_t a = d < 0 ? -d : d, T = c->thr, w, y;
    switch (c->type) {
    default:                                                     /* Soft: rounds over the threshold, never more than 6 dB over it */
        w = clip_knee(a, T, T); break;
    case 1: w = a > T ? T : a; break;                            /* Hard */
    case 2:                                                      /* Tube: the negative half bends earlier and flatter */
        w = d >= 0 ? clip_knee(a, T, T >> 1) : clip_knee(a, (T * 3) >> 2, T >> 2); break;
    case 3: {                                                    /* Fold: past the threshold the peaks fold back */
        int32_t P = (a + T) % (4 * T);
        w = P < 2 * T ? P - T : 3 * T - P; break; }
    case 4: {                                                    /* Crush: hard clip, then 16 steps across the range */
        int32_t q = T >> 3, cc = a > T ? T : a;
        if (q < 1) q = 1;
        w = (cc + (q >> 1)) / q * q; if (w > T) w = T; break; }
    }
    if (d < 0) w = -w;
    y = c->mixq == 65536 ? w : (int32_t)(x + (((int64_t)(w - x) * c->mixq) >> 16));
    y = (int32_t)(((int64_t)y * c->go) >> 16);
    return y;
}
int32_t wt_clip_curve(const int16_t *p, int32_t x)
{
    clip_cfg_t c; int32_t y;
    clip_cfg(p, &c);
    y = clip_one(&c, x);
    return y > 32767 ? 32767 : y < -32768 ? -32768 : y;
}
static int32_t wt2_shl(int32_t x)
{
    if (x > 1000000000) return 2000000000;
    if (x < -1000000000) return -2000000000;
    return x * 2;                         /* defined for negative samples; range guarded above */
}
#if WT_NODRUMS
/* rc39 (card #2494): the Clipper, moved from the very end (after EQ and MASTER) to before the effects: synth > Synth dist > Clipper >
 * effects (master distortion, compressor, delay, reverb) > EQ > MASTER. Delay and reverb tails are no longer clipped. It works at the
 * output's level (the 6 dB the effects give back), so its DRIVE and THRESHOLD read as before, but MASTER no longer drives it. */
static void clip_pre(wt_synth_t *s, int32_t *accL, int32_t *accR)
{
    clip_cfg_t cc; float gcl[WT_CTL]; int i;
    const float *co = &s->fxm_cur[D_CLIP_DRIVE - D_FXM0];
    int con = co[0] != 0.0f || co[1] != 0.0f || co[2] != 0.0f || co[3] != 0.0f ? clip_cfg_mod(s->p, co, &cc) : clip_cfg(s->p, &cc);
    int cr = byp_ramp(&s->byp[BY_CLIP], s->p[P_CLIP_TYPE] >= 0, gcl);
    if (!cr || !con) return;
    for (i = 0; i < WT_CTL; i++) {
        int32_t L = wt2_shl(accL[i]), R = wt2_shl(accR[i]), cl = clip_one(&cc, L), crr = clip_one(&cc, R);
        if (cr != 1) { cl = L + (int32_t)((float)(cl - L) * gcl[i]); crr = R + (int32_t)((float)(crr - R) * gcl[i]); }
        if (cl != L) accL[i] = cl >> 1;
        if (crr != R) accR[i] = crr >> 1;
    }
}
#endif
/* Gain rider: fast attack, slow release. Under the threshold it sits at unity, so a quiet patch is not touched. */
static void wt2_ride(wt_synth_t *s, int32_t *L, int32_t *R)
{
    int32_t xL = *L, xR = *R;
    int32_t aL = xL < 0 ? -xL : xL, aR = xR < 0 ? -xR : xR, peak = aL > aR ? aL : aR;
    int32_t want = 32768, g, d;
    const int32_t thr = 26214;                                   /* about -2 dBFS */
    if (peak > thr) {
        want = (thr << 15) / peak;                               /* rc18 (card #1415): 26214 << 15 fits 32 bits. A loud chord took a 64-bit divide here on every sample */
        if (want < 1024) want = 1024;
    }
    g = s->lim_g > 0 ? s->lim_g : 32768;
    if (want < g) {
        d = (want - g) >> 2;                                     /* attack: a few samples */
        if (d == 0) d = -1;
    } else if (want > g) {
        d = (want - g) >> 11;                                    /* release: about 50 ms */
        if (d == 0) d = 1;                                       /* the shift stalls inside the last 2048 counts */
    } else d = 0;
    g += d;
    if (g > 32768) g = 32768;
    if (g < 1024) g = 1024;
    s->lim_g = g;
    *L = (int32_t)(((int64_t)xL * g) >> 15);
    *R = (int32_t)(((int64_t)xR * g) >> 15);
}
#endif
/* rc18 (card #1415): WT POS (0..1000) across nfm1 + 1 frames -> the frame and the 16-bit share of the next one. The product is at most
 * 1000 x 63 for a table of 64 frames, so the Q16 position fits 32 bits unsigned and the divide is a 32-bit one (it was a 64-bit divide
 * per oscillator and control block). A table with more frames takes the old 64-bit way: the same numbers either way. */
static inline int32_t frame_pos(int32_t wtpos, int32_t nfm1, int32_t *frac)
{
    uint32_t x = (uint32_t)wtpos * (uint32_t)nfm1;
    if (wtpos >= 0 && nfm1 >= 0 && x <= 65535u) {
        uint32_t fp = x * 65536u / 1000u;
        *frac = (int32_t)(fp & 0xFFFFu);
        return (int32_t)(fp >> 16);
    }
    {   int64_t fp = (int64_t)wtpos * nfm1 * 65536 / 1000;
        *frac = (int32_t)(fp & 0xFFFF);
        return (int32_t)(fp >> 16);
    }
}
#if WT_NODRUMS
/* rc38 (card #2463): Linear (1) and Step (2) between the table's STORED frames. Stored frame k is internal frame k * expand (wt_build.c);
 * a table without in-between frames (expand 1) has them one to one, so Linear there is exactly Spectral. Step is the nearest stored frame. */
static void interp_src(int mode, int32_t wtpos, const wt_table_t *t, int32_t *f0, int32_t *f1, int32_t *ff)
{
    int32_t ns = t->nsrc > 0 ? t->nsrc : 1, E = t->expand > 0 ? t->expand : 1, fr, k;
    if (ns < 2 || t->nframes != (ns - 1) * E + 1) return;             /* not the layout above: as Spectral */
    if (mode == WT_INTERP_LINEAR && E == 1) return;                   /* the same numbers */
    k = frame_pos(wtpos, ns - 1, &fr);
    if (k >= ns - 1) { k = ns - 1; fr = 0; }
    if (mode == WT_INTERP_STEP) { if (fr >= 32768 && k < ns - 1) k++; fr = 0; }
    else if (fr < 256) fr = 0;
    else if (fr > 65536 - 256 && k < ns - 1) { k++; fr = 0; }
    *f0 = k * E; *f1 = k + 1 < ns ? (k + 1) * E : k * E; *ff = fr;
}
#endif
static void voice_block(wt_synth_t *s, wt_voice_t *v)
{
    const int16_t *P = s->p;
    int32_t src[S_COUNT], mod[D_COUNT];
    int i, o, u;
    if (v->pitch != v->target) {            /* glide: the GLIDE time, or SLIDE's after a sequencer slide */
        int gl = v->slide ? WT_SLIDE_IDX(P[P_SLIDE]) : P[P_GLIDE];  /* a slide always glides (its own time, also when GLIDE is 0) */
        if (gl) {
            int64_t c = (int64_t)wt_coef[gl] * WT_CTL;
            int32_t d;
            if (c > (1 << 24)) c = 1 << 24;
            d = (int32_t)(((int64_t)(v->target - v->pitch) * c) >> 24);
            if (v->slide && !d) d = v->target > v->pitch ? 1 : -1;     /* a slide always lands on its note */
            v->pitch += d;
            if (v->pitch - v->target < 4 && v->target - v->pitch < 4) v->pitch = v->target;
        } else v->pitch = v->target;
    } else v->slide = 0;
    for (i = 0; i < S_COUNT; i++) src[i] = 0;      /* rc18 (card #1415): word loops; the device's memset (firmware/src/libc.c) goes a byte at a time */
    src[S_LFO1] = s->lfo_val[0]; src[S_LFO2] = s->lfo_val[1];
    src[S_ENV2] = v->env[1].lvl >> 15; src[S_ENV3] = v->env[2].lvl >> 15;
    src[S_VEL] = v->vel; src[S_NOTE] = clampi((v->note - 60) * 32767 / 60, -32767, 32767);
    for (i = 0; i < 4; i++) src[S_MAC1 + i] = P[P_MAC0 + i] * 32767 / 1000;
    src[S_RAND] = v->rnd; src[S_MOD] = s->modwheel * 32767 / 127;
    src[S_ACCENT] = v->accent ? 32767 : 0;
    for (i = 0; i < D_COUNT; i++) mod[i] = 0;
    for (i = 0; i < 8; i++) {
        int sr = P[P_MX(i, 0)], ds = P[P_MX(i, 1)];
        if (sr && ds) mod[ds] += (src[sr] * P[P_MX(i, 2)]) >> 15;      /* rc18: a source is within +-32768 and the amount is an int16: under 2^30, no 64-bit multiply */
    }
    v->velgain = 32768 - ((32768 - v->vel) * P[P_VELAMP]) / 1000;    /* rc18: (1..32768) x int16 fits 32 bits: this was a 64-bit divide per voice and block */
    for (i = 0; i < D_COUNT; i++) s->mod_view[i] = mod[i];                     /* for the screen: the last voice's modulation */
#if WT_NODRUMS
    v->amp_atk = (int16_t)clampi(P[P_ENV(0, E_ATK)] + mod[D_AMPATK], 0, 1000);
    v->amp_dec = (int16_t)clampi(P[P_ENV(0, E_DEC)] + mod[D_AMPDEC], 0, 1000);
    v->amp_rel = (int16_t)clampi(P[P_ENV(0, E_REL)] + mod[D_AMPREL], 0, 1000);
    v->gd[0] = (int16_t)clampi(mod[D_LFO1R], -1000, 1000);
    v->gd[1] = (int16_t)clampi(mod[D_LFO2R], -1000, 1000);
    v->gd[2] = (int16_t)clampi(mod[D_CHMIX], -1000, 1000);
    v->gd[3] = (int16_t)clampi(mod[D_DLSEND] * 127 / 1000, -127, 127);
    v->gd[4] = (int16_t)clampi(mod[D_RVSEND] * 127 / 1000, -127, 127);
    v->gd[5] = (int16_t)clampi(mod[D_MASTER], -1000, 1000);
#endif

    for (o = 0; o < 2; o++) {
        const wt_table_t *t = s->table[P[P_OSC(o, O_TABLE)]];
        const wt_table_t *t2 = s->table[P[P_OSC(o, O_TABLE2)]];
#if WT_NODRUMS
        if (!t) { int id = P[P_OSC(o, O_TABLE)]; s->table_miss[id >> 5] |= 1u << (id & 31); t = &g_quiet; }
        if (!t2) { int id = P[P_OSC(o, O_TABLE2)]; s->table_miss[id >> 5] |= 1u << (id & 31); t2 = &g_quiet; }
#endif
        int n = P[P_OSC(o, O_UNI)];
        {   int n0 = P[P_OSC(0, O_UNI)], n1 = P[P_OSC(1, O_ON)] ? P[P_OSC(1, O_UNI)] : 0, tot = n0 + n1;
#if WT_NODRUMS
            /* lanes were given out oldest-first: a new note loses unison before any note is dropped */
            int give = s->lane_of[(int)(v - s->v)];
            if (give < 1) give = 1;
            if (tot < 1) tot = 1;
            n = n * give / tot; if (n < 1) n = 1;
#else
            int32_t cap = s->lane_budget / (s->nact > 0 ? s->nact : 1);          /* the load governor: lanes per sounding voice */
            if (cap < 2) cap = 2;
            if (tot > cap) { n = n * cap / tot; if (n < 1) n = 1; }
#endif
        }
        int32_t wtpos = clampi(P[P_OSC(o, O_WTPOS)] + mod[D_WTPOS + o], 0, 1000);
        int32_t warp = clampi(P[P_OSC(o, O_WARP)] + mod[D_WARP + o], -1000, 1000);
        int32_t det = clampi(P[P_OSC(o, O_DETUNE)] + mod[D_DETUNE + o], 0, 1000);
        int32_t lev = clampi(P[P_OSC(o, O_LEVEL)] + mod[D_LEVEL + o], 0, 1000);
        int32_t morph = clampi(P[P_OSC(o, O_MORPH)] + mod[D_MORPH + o], 0, 1000);
        int32_t fm = clampi(P[P_OSC(o, O_FM)] + mod[D_FM + o], 0, 1000);
        int32_t other_fm = clampi(P[P_OSC(1 - o, O_FM)] + mod[D_FM + 1 - o], 0, 1000);
        int32_t other_pd = P[P_OSC(1 - o, O_PD)];
        int32_t pan = P[P_OSC(o, O_PAN)] + mod[D_PAN + o];
        int32_t pitch = v->pitch + P[P_TUNE] * 256 / 100 + s->bend * P[P_BEND] * 256 / 8192 +
                        (P[P_OSC(o, O_OCT)] * 12 + P[P_OSC(o, O_SEMI)]) * 256 + P[P_OSC(o, O_FINE)] * 256 / 100 +
                        mod[D_PITCH + o] * 24 * 256 / 1000;
        int32_t detmax = det * det * 256 / 1000000;
        int32_t w[WT_MAXUNI], sumsq = 0, nrm = 0, f0, f1, g0 = 0, g1 = 0;
        uint32_t ratio = 256;
        int same_inc, same_gain;
        int mode = P[P_OSC(o, O_WARPMODE)], use2;
        v->o[o].on = P[P_OSC(o, O_ON)] && t && (lev > 0 || other_fm > 0 || other_pd > 0);
        if (!v->o[o].on) continue;
        use2 = morph > 0 && t2 && t2 != t && t2->nlev == t->nlev;
        v->o[o].n = n; v->o[o].mode = mode; v->o[o].warp = warp; v->o[o].fm = fm * 32768 / 1000; v->o[o].pd = P[P_OSC(o, O_PD)] * 32768 / 1000;
        v->o[o].t2 = use2; v->o[o].flt = P[P_OSC(o, O_FLT)];
        v->o[o].morph = morph * 32768 / 1000;
        v->o[o].rawnorm = 32768 / n;
        if (mode == 2) ratio = 256u + (uint32_t)(clampi(warp, 0, 1000) * 7 * 256 / 1000);
        f0 = frame_pos(wtpos, t->nframes - 1, &v->o[o].ff);
        if (f0 >= t->nframes - 1) { f0 = t->nframes - 1; v->o[o].ff = 0; }
        if (v->o[o].ff < 256) v->o[o].ff = 0;                      /* within 0.4 % of a frame: that frame (one read instead of two per lane) */
        else if (v->o[o].ff > 65536 - 256 && f0 < t->nframes - 1) { f0++; v->o[o].ff = 0; }
        f1 = f0 + 1 < t->nframes ? f0 + 1 : f0;
        if (use2) {
            g0 = frame_pos(wtpos, t2->nframes - 1, &v->o[o].ff2);
            if (g0 >= t2->nframes - 1) { g0 = t2->nframes - 1; v->o[o].ff2 = 0; }
            if (v->o[o].ff2 < 256) v->o[o].ff2 = 0;
            else if (v->o[o].ff2 > 65536 - 256 && g0 < t2->nframes - 1) { g0++; v->o[o].ff2 = 0; }
            g1 = g0 + 1 < t2->nframes ? g0 + 1 : g0;
        }
#if WT_NODRUMS
        if (P[P_OSC_INTERP(o)] != WT_INTERP_SPECTRAL) {                /* rc38 (card #2463): Linear / Step read the stored frames only */
            interp_src(P[P_OSC_INTERP(o)], wtpos, t, &f0, &f1, &v->o[o].ff);
            if (use2) interp_src(P[P_OSC_INTERP(o)], wtpos, t2, &g0, &g1, &v->o[o].ff2);
        }
#endif
        /* rc18 (card #1415): a held note asks for the same lane increments and the same lane gains block after block. The increments are
         * a function of the pitch, the detune spread and the lane count; the gains of blend, level, pan, spread and the lane count. Both
         * sets stay in the voice with what they were made from (kpitch / kdet, kgain / kpan), and a block with the same keys keeps them:
         * no pitch table look-ups, no norm, no gain divides, no pan gains. The table levels and frame pointers below are always redone
         * (a table may have been replaced under the same pointer). The keys are exact: a key that would not fit its bits is not kept. */
        {   const int32_t blend = P[P_OSC(o, O_BLEND)], spread = P[P_OSC(o, O_SPREAD)];
            const uint32_t kd = 0x80000000u | (uint32_t)detmax | ((uint32_t)n << 12);
            const uint32_t kg = 0x80000000u | (uint32_t)blend | ((uint32_t)lev << 10) | ((uint32_t)spread << 20);
            const uint32_t kp = (uint32_t)(pan + 524288) | ((uint32_t)n << 20);
            const int fits = detmax >= 0 && detmax < 4096 && blend >= 0 && blend < 1024 && spread >= 0 && spread < 1024 && pan > -524288 && pan < 524288;
            same_inc = fits && v->o[o].kpitch == pitch && v->o[o].kdet == kd;
            same_gain = fits && v->o[o].kgain == kg && v->o[o].kpan == kp;
            v->o[o].kpitch = pitch; v->o[o].kdet = fits ? kd : 0;
            v->o[o].kgain = fits ? kg : 0; v->o[o].kpan = kp;
        }
        if (!same_gain) {
            for (u = 0; u < n; u++) {
                int32_t centre = (n >= 3 && (n & 1) && u == n / 2);
                w[u] = (n >= 3 && (n & 1) && !centre) ? P[P_OSC(o, O_BLEND)] * 1024 / 1000 : 1024;
                sumsq += w[u] * w[u] / 16;
            }
            /* rc18 (card #1415): the lanes' weights are at most 1024 each, so the sum is far inside 32 bits: the 32-bit root (the 64-bit
             * one stays for a sum that would not fit) */
            nrm = (uint32_t)sumsq < (1u << 28) ? (int32_t)isqrt32((uint32_t)sumsq * 16u) : (int32_t)wt_isqrt((uint64_t)sumsq * 16u);
        }
        for (u = 0; u < n; u++) {
            int32_t off = uni_off[n][u];
            uint32_t inc = same_inc ? v->o[o].inc[u] : wt_pitch_inc(pitch + (off * detmax >> 10));
            uint32_t ie = ratio == 256u ? inc : (uint32_t)(((uint64_t)inc * ratio) >> 8);   /* rc18: no SYNC = x 256 >> 8 = inc itself */
            uint32_t hmax;
            int L = 0, lg;
            if (fm) {   /* leave room for the modulation: ie x (1000 + 2 fm) / 1000, the low 32 bits. rc18 (card #1415): = ie + ie x fm / 500, taken
                         * apart so every step is 32-bit (it was a 64-bit divide per lane and block): ie = 500 q + r, ie x fm / 500 = q fm + r fm / 500 */
                uint32_t q = ie / 500u, r = ie - q * 500u;
                ie = ie + q * (uint32_t)fm + r * (uint32_t)fm / 500u;
            }
            hmax = ie ? 0x80000000u / ie : 0xFFFFu;
            while (L < t->nlev - 1 && (uint32_t)t->H[L] > hmax) L++;
            lg = t->lg[L];
            if (use2 && t2->lg[L] != lg) { use2 = 0; v->o[o].t2 = 0; }
            v->o[o].inc[u] = inc;
            v->o[o].sh[u] = lg;
            v->o[o].p0[u] = t->lev[L] + ((size_t)f0 << lg);
            v->o[o].p1[u] = t->lev[L] + ((size_t)f1 << lg);
            if (use2) { v->o[o].p2[u] = t2->lev[L] + ((size_t)g0 << lg); v->o[o].p3[u] = t2->lev[L] + ((size_t)g1 << lg); }
            if (!same_gain) {
                /* rc18 (card #1415): the weight is an int16 x 1024 / 1000 at most, so w x 32768 fits 32 bits; and for a gain that is not
                 * negative, (gain x lev x 32768 / 1000) >> 15 is gain x lev / 1000 exactly (both round down). Two 64-bit divides per lane
                 * and control block became two 32-bit ones. */
                int32_t gain = (w[u] * 32768) / (nrm ? nrm : 1);
                if (gain >= 0 && gain <= 65536) gain = gain * lev / 1000;
                else gain = (int32_t)(((int64_t)gain * lev * 32768 / 1000) >> 15);
                pan_lr(gain, pan + off * P[P_OSC(o, O_SPREAD)] / 1024, &v->o[o].wl[u], &v->o[o].wr[u]);
            }
        }
    }
    /* sub oscillator. rc18 (card #1415): SUB off = its gains 0 and nothing else worked out (voice_render reads the rest only when a
     * gain is not 0, and every block sets it afresh): the pitch, the saw's level and two 64-bit divides were made for nothing. */
    if (!P[P_SUB_ON]) v->sub_wl = v->sub_wr = 0;
    else {
        int32_t pitch = v->pitch + P[P_TUNE] * 256 / 100 + s->bend * P[P_BEND] * 256 / 8192 + P[P_SUB_OCT] * 12 * 256 +
                        P[P_SUB_CRS] * 256 / 100;
        int32_t pw = clampi(P[P_SUB_PW] + mod[D_SUBPW], 0, 1000);
        v->subinc = (int32_t)wt_pitch_inc(pitch);
        v->subw = P[P_SUB_WAVE];
        {   /* square / pulse = saw(x) - saw(x - duty), from the band-limited saw; duty in per mille */
            int32_t duty = v->subw == 3 ? 500 - 460 * pw / 1000 : 500, big = duty > 1000 - duty ? duty : 1000 - duty;
            uint32_t inc = (uint32_t)v->subinc, hmax = inc ? 0x80000000u / inc : 0xFFFFu;
            int L = 0;
            while (L < g_saw.nlev - 1 && (uint32_t)g_saw.H[L] > hmax) L++;
            /* rc18: duty (40..500) x 2^32 / 1000 in 32 bits: 2^32 = 4294967 x 1000 + 296. And 32768 x 500 / big fits as it is. */
            v->subthr = (uint32_t)duty * 4294967u + (uint32_t)duty * 296u / 1000u;
            v->subsc = 16384000 / big;
            v->subp = g_saw.lev[L]; v->subsh = g_saw.lg[L];
        }
        v->subflt = P[P_SUB_FLT];
        {
            int32_t sl = P[P_SUB_LEVEL];
#if WT_NODRUMS
            sl = clampi(sl + mod[D_SUBLVL], 0, 1000);
#endif
            pan_lr(sl * 32768 / 1000, P[P_SUB_PAN], &v->sub_wl, &v->sub_wr);
        }
    }
    /* noise oscillator: colour generator and looping sample layer */
    {
        v->noiflt = P[P_NOI_FLT];
        v->ntype = P[P_NOI_TYPE];
        /* rc18 (card #1415): no colour playing (NOISE off, or the sample layer only) = gains 0 and the colour's settings left alone:
         * voice_render reads them only when a gain is not 0 */
        if (!(P[P_NOI_ON] && v->ntype < 4)) v->noi_wl = v->noi_wr = 0;
        else {
            int32_t nl = P[P_NOI_LEVEL];
            v->nstereo = P[P_NOI_STEREO] * 32768 / 1000;       /* Q15 */
            v->nfilt = P[P_NOI_FILTER];
            if (v->nfilt) {         /* one-pole: coefficient from 1 down to 1/256 over the knob's travel (an octave per 1/8) */
                int amt = (v->nfilt < 0 ? -v->nfilt : v->nfilt) * 8, sh = amt / 1000, fr = amt % 1000;
                int32_t a = 32767 >> sh, b = a >> 1;
                a = a - (a - b) * fr / 1000;                   /* rc18: at most 16384 x 999: a 32-bit divide, not a 64-bit one */
                v->nfa = v->nfilt < 0 ? a : 32767 - a > 0 ? 32767 - a + 1 : 1;     /* low-pass: slower as the knob rises; high-pass: the inner low-pass speeds up */
                if (v->nfilt > 0) v->nfa = clampi(32768 - a, 1, 32767);
            }
#if WT_NODRUMS
            nl = clampi(nl + mod[D_NOILVL], 0, 1000);
#endif
            pan_lr(nl * 32768 / 1000, P[P_NOI_PAN], &v->noi_wl, &v->noi_wr);
        }
        if (P[P_NOI_ON] && v->sn && !v->sdone) {
            int32_t semi = P[P_NOI_SMP_PITCH] * 256 + P[P_NOI_SMP_FINE] * 256 / 100;
            uint32_t a, b;
            if (P[P_NOI_SMP_KEY]) semi += v->pitch - 60 * 256;
            semi = clampi(semi, -36 * 256, 36 * 256);
            a = wt_pitch_inc(60 * 256 + semi); b = wt_pitch_inc(60 * 256);
            v->sinc = (uint32_t)(((uint64_t)a << 16) / b);
            pan_lr(P[P_NOI_SMP_LEVEL] * 32768 / 1000, P[P_NOI_PAN], &v->smp_wl, &v->smp_wr);
        } else v->smp_wl = v->smp_wr = 0;
    }
    /* filter: Simper's zero-delay-feedback state variable filter, coefficients in Q24 */
    /* rc18 (card #1415): the coefficients are a function of the cutoff step (0..1350, or the vowel position 0..1024) and the resonance
     * (0..1000) alone. A held chord asks for the same two block after block, and each asking was a 64-bit divide (2^48 / den) per voice,
     * two for VOWEL. fkey remembers what they were made from; the same key = the same coefficients, kept. */
    v->ftype = P[P_F_TYPE];
    if (v->ftype == 6) {
        int32_t pos = clampi(P[P_F_CUTOFF] + mod[D_CUTOFF] * 600 / 1000, 0, 1350) * 1024 / 1350;    /* 0..1024 = A .. U */
        int32_t res = clampi(P[P_F_RESO] + mod[D_RESO], 0, 1000);
        uint32_t key = 0xC0000000u | ((uint32_t)pos << 10) | (uint32_t)res;
        if (key != v->fkey) {
            int32_t sg = pos >> 8, fr = pos & 255, f1, f2;
            int64_t k = 16777216 - (int64_t)res * 14000;
            if (sg >= 4) { sg = 3; fr = 256; }
            f1 = VOW_F1[sg] + (VOW_F1[sg + 1] - VOW_F1[sg]) * fr / 256;
            f2 = VOW_F2[sg] + (VOW_F2[sg + 1] - VOW_F2[sg]) * fr / 256;
            set_coef(wt_g_tbl[f1], k, &v->fa1, &v->fa2, &v->fa3); v->fk = (int32_t)k;
            set_coef(wt_g_tbl[f2], k, &v->fb1, &v->fb2, &v->fb3); v->fkb = (int32_t)k;
            v->fkey = key;
        }
        v->fmix = P[P_F_MIX] * 32768 / 1000;
        {   int32_t d = clampi(P[P_F_DRIVE] + mod[D_DRIVE], 0, 1000);
#if WT_NODRUMS
            if (s->nact > 1) d = (int32_t)(((int64_t)d * wt2_vc_q15(s->nact)) >> 15);   /* less drive as the chord gets bigger */
#endif
            v->fdrive = 256 + d * 1792 / 1000;
        }
    } else if (v->ftype) {
        int32_t cut = P[P_F_CUTOFF] + (v->pitch / 256 - 60) * 10 * P[P_F_KEYTRK] / 1000 + mod[D_CUTOFF] * 600 / 1000;
        int32_t res = clampi(P[P_F_RESO] + mod[D_RESO], 0, 1000);
        uint32_t key;
        cut = clampi(cut, 0, 1350);
        key = 0x80000000u | ((uint32_t)cut << 10) | (uint32_t)res;
        if (key != v->fkey) {
            int64_t g, k, den;
            g = wt_g_tbl[cut];
            k = 33554432 - (int64_t)res * 32884;             /* 2 - 1.96 res */
            den = (1 << 24) + ((g * (g + k)) >> 24);
            v->fa1 = (int32_t)((1ll << 48) / den);
            v->fa2 = (int32_t)((g * v->fa1) >> 24);
            v->fa3 = (int32_t)((g * v->fa2) >> 24);
            v->fk = (int32_t)k;
            v->fkey = key;
        }
        v->fmix = P[P_F_MIX] * 32768 / 1000;                  /* Q15 */
        {   int32_t d = clampi(P[P_F_DRIVE] + mod[D_DRIVE], 0, 1000);
#if WT_NODRUMS
            if (s->nact > 1) d = (int32_t)(((int64_t)d * wt2_vc_q15(s->nact)) >> 15);   /* less drive as the chord gets bigger */
#endif
            v->fdrive = 256 + d * 1792 / 1000;
        }
    }
#if WT_NODRUMS
    filter2_prep(s, v);
#endif
}

/* ---------------------------------------------------------------- the voice's render: a control block at a time
 * rc18 (card #1415). Until rc17 this was one loop over the 16 samples of the block with everything inside it: three envelope ticks,
 * each oscillator's lanes (the lane's phase, increment, table pointers and gains read from the voice, and the FM / warp / frame /
 * morph / cubic choices taken again for every lane of every sample), sub, noise, sample layer, filters, amp. None of those choices
 * changes inside a block. Now each stage runs over the whole block into small buses on the stack:
 *   - a unison lane is one tight loop of 16 samples with its phase, increment, table and gains in registers, and the loop is picked
 *     once per oscillator (plain / two frames, cubic / linear; warp and morph take the general loop)
 *   - the amp envelope is ticked 16 times only while it moves (SUSTAIN: one level for the block); ENV 2 and ENV 3, which are read once
 *     per block, are stepped after the block's samples, and a held or finished one is not stepped at all
 *   - a filter runs a channel at a time with its coefficients and state in registers; low-pass (12 / 24 dB) has its own loop without
 *     the band-pass product, and MIX at 100 % skips the dry copy and the mix multiply
 *   - Filter 2 is not entered when it is off and nothing is routed to it
 * The arithmetic of every sample is the old one, and so is the order of everything that keeps state between samples (each lane's
 * phase, the noise's random numbers, each filter channel, each envelope), so the output is the same bit for bit: sums of integers
 * do not mind the order. One case keeps the old sample-by-sample oscillator loop: FM or PD, where an oscillator needs the other's
 * previous sample. Stack: the buses are 6 x 16 words (4 on WT-1), 384 bytes, on whichever core renders the voice. */
#define BUS_D 0                         /* straight to the amp */
#define BUS_F (2 * WT_CTL)              /* into Filter 1 */
#if WT_NODRUMS
#define BUS_2 (4 * WT_CTL)              /* into Filter 2 */
#define BUS_N (6 * WT_CTL)
#else
#define BUS_N (4 * WT_CTL)
#endif

/* one lane over the block: READ sets y from the phase ph; the lane's gains put it on the bus (left at l, right WT_CTL words on) */
#define LANE(READ) do { for (i = 0; i < WT_CTL; i++) { ph += inc; READ; l[i] += (y * wl) >> 15; l[WT_CTL + i] += (y * wr) >> 15; } } while (0)

/* An oscillator that nobody modulates, all its lanes, added to the bus at l; returns the lanes' sum at the block's last sample (what
 * v->last holds after it: the FM / PD source, should the next block switch one on). Two functions, so each one's loops get all the
 * registers and a small frame: osc_block for no warp and one table (the four plain loops), osc_warp_block for the rest. */
D9_NOINLINE int32_t osc_block(wt_voice_t *v, int o, int cubic, int32_t *l)
{
    const int n = v->o[o].n;
    const int32_t ff = v->o[o].ff, ffh = ff >> 1;
    int32_t raw = 0;
    int u, i;
    for (u = 0; u < n; u++) {
        uint32_t ph = v->ph[o][u];
        const uint32_t inc = v->o[o].inc[u];
        const int16_t *p0 = v->o[o].p0[u], *p1 = v->o[o].p1[u];
        const int sh = v->o[o].sh[u];
        const int32_t wl = v->o[o].wl[u], wr = v->o[o].wr[u];
        int32_t y = 0;
        if (cubic) {
            if (!ff) LANE(y = rd(p0, sh, ph, 1));
            else LANE(y = rd(p0, sh, ph, 1); y += ((rd(p1, sh, ph, 1) - y) * ffh) >> 15);
        } else {
            if (!ff) LANE(y = rd(p0, sh, ph, 0));
            else LANE(y = rd(p0, sh, ph, 0); y += ((rd(p1, sh, ph, 0) - y) * ffh) >> 15);
        }
        v->ph[o][u] = ph;
        raw += y;
    }
    return raw;
}
/* warp and / or a second table: the block's warped phases first (the mode's own loop), then the reads */
D9_NOINLINE int32_t osc_warp_block(wt_voice_t *v, int o, int cubic, int32_t *l)
{
    const int n = v->o[o].n, mode = v->o[o].mode, t2 = v->o[o].t2;
    const int32_t ff = v->o[o].ff, ffh = ff >> 1, ff2 = v->o[o].ff2, morph = v->o[o].morph >> 1, wk = warp_k(mode, v->o[o].warp);
    int32_t raw = 0;
    int u, i;
    for (u = 0; u < n; u++) {
        uint32_t ph = v->ph[o][u], wp[WT_CTL];
        const uint32_t inc = v->o[o].inc[u];
        const int16_t *p0 = v->o[o].p0[u], *p1 = v->o[o].p1[u], *p2 = v->o[o].p2[u], *p3 = v->o[o].p3[u];
        const int sh = v->o[o].sh[u];
        const int32_t wl = v->o[o].wl[u], wr = v->o[o].wr[u];
        int32_t y = 0;
#define WARP(M) case M: for (i = 0; i < WT_CTL; i++) { ph += inc; wp[i] = warp_phase_k(ph, M, wk); } break
        switch (mode) {
        WARP(1); WARP(2); WARP(3); WARP(4); WARP(5); WARP(6);
        default: for (i = 0; i < WT_CTL; i++) { ph += inc; wp[i] = ph; } break;
        }
#undef WARP
        for (i = 0; i < WT_CTL; i++) {
            const uint32_t w = wp[i];
            y = rd(p0, sh, w, cubic);
            if (ff) y += ((rd(p1, sh, w, cubic) - y) * ffh) >> 15;
            if (t2) {
                int32_t y2 = rd(p2, sh, w, cubic);
                if (ff2) y2 += ((rd(p3, sh, w, cubic) - y2) * (ff2 >> 1)) >> 15;
                y += ((y2 - y) * morph) >> 14;
            }
            l[i] += (y * wl) >> 15; l[WT_CTL + i] += (y * wr) >> 15;
        }
        v->ph[o][u] = ph;
        raw += y;
    }
    return raw;
}

/* Simper's state variable filter over a block, in place. c: a1 a2 a3 k (Q24). The products are 32 x 32 -> 64: x - ic2 fits 32 bits
 * (the state is held inside +-3000000 and no bus comes near 2^31), which the old int64 difference hid from the compiler. */
#define SVF_STEP(A1, A2, A3) \
    int32_t v3 = x[i] - s1; \
    int32_t v1 = (int32_t)(((int64_t)(A1) * s0 + (int64_t)(A2) * v3) >> 24); \
    int32_t v2 = s1 + (int32_t)(((int64_t)(A2) * s0 + (int64_t)(A3) * v3) >> 24); \
    s0 = clampi(2 * v1 - s0, -3000000, 3000000); \
    s1 = clampi(2 * v2 - s1, -3000000, 3000000)
static void svf_lp_block(const int32_t *c, int32_t *st, int32_t *x)
{
    const int32_t a1 = c[0], a2 = c[1], a3 = c[2];
    int32_t s0 = st[0], s1 = st[1];
    int i;
    for (i = 0; i < WT_CTL; i++) { SVF_STEP(a1, a2, a3); x[i] = v2; }
    st[0] = s0; st[1] = s1;
}
/* A filter (Filter 1's or Filter 2's settings) on one channel of a bus, in place: drive, the filter, mix. c: a1 a2 a3 k, the second
 * formant's b1 b2 b3 kb, mix (Q15), drive (256 = none). st0 / st1: the channel's state of the first / second stage. */
static void filt_block(int type, const int32_t *c, int32_t *st0, int32_t *st1, int32_t *x)
{
    const int32_t mix = c[8], drive = c[9];
    int32_t dry[WT_CTL];                /* the input, kept only when MIX is under 100 % */
    int i;
    if (drive > 256) for (i = 0; i < WT_CTL; i++) x[i] = softclip((int32_t)(((int64_t)x[i] * drive) >> 8));
    if (mix != 32768) for (i = 0; i < WT_CTL; i++) dry[i] = x[i];
    if (type == 6) {                    /* VOWEL: the two formants side by side, the narrow band-passes made up in level */
        const int32_t a1 = c[0], a2 = c[1], a3 = c[2], k = c[3], b1 = c[4], b2 = c[5], b3 = c[6], kb = c[7];
        int32_t s0 = st0[0], s1 = st0[1], t0 = st1[0], t1 = st1[1];
        for (i = 0; i < WT_CTL; i++) {
            int32_t f1, f2;
            { SVF_STEP(a1, a2, a3); f1 = (int32_t)(((int64_t)k * v1) >> 24); }
            {   int32_t v3 = x[i] - t1;
                int32_t v1 = (int32_t)(((int64_t)b1 * t0 + (int64_t)b2 * v3) >> 24);
                int32_t v2 = t1 + (int32_t)(((int64_t)b2 * t0 + (int64_t)b3 * v3) >> 24);
                t0 = clampi(2 * v1 - t0, -3000000, 3000000);
                t1 = clampi(2 * v2 - t1, -3000000, 3000000);
                f2 = (int32_t)(((int64_t)kb * v1) >> 24);
            }
            x[i] = (f1 + (f2 * 3 >> 2)) * 3;
        }
        st0[0] = s0; st0[1] = s1; st1[0] = t0; st1[1] = t1;
    } else if (type < 3 || type > 5) {  /* low-pass (and, as before, any number that is not HP / BP / notch) */
        svf_lp_block(c, st0, x);
        if (type == 2) svf_lp_block(c, st1, x);                     /* 24 dB: the same filter again */
    } else {
        const int32_t a1 = c[0], a2 = c[1], a3 = c[2], k = c[3];
        int32_t s0 = st0[0], s1 = st0[1];
        for (i = 0; i < WT_CTL; i++) {
            int32_t xi = x[i], kv1;
            SVF_STEP(a1, a2, a3);
            kv1 = (int32_t)(((int64_t)k * v1) >> 24);
            x[i] = type == 3 ? xi - kv1 - v2 : type == 4 ? kv1 : xi - kv1;      /* HP; BP, unity at the peak; notch */
        }
        st0[0] = s0; st0[1] = s1;
    }
    if (mix != 32768) for (i = 0; i < WT_CTL; i++) x[i] = dry[i] + (int32_t)(((int64_t)(x[i] - dry[i]) * mix) >> 15);
}

/* FM / PD: an oscillator reads the other's previous sample, so the two go sample by sample: rc17's loop, kept as it was (rc18 only takes
 * the warp's constants out of it and puts each sample on the buses). Returns whether anything went on Filter 2's bus. */
D9_NOINLINE int osc_fm_block(wt_voice_t *v, int cubic, int32_t *bus)
{
    int i, o, use2 = 0;
    const int32_t wk[2] = {warp_k(v->o[0].mode, v->o[0].warp), warp_k(v->o[1].mode, v->o[1].warp)};
    for (i = 0; i < WT_CTL; i++) {
        for (o = 0; o < 2; o++) {
            int32_t oL = 0, oR = 0, raw = 0;
            int n = v->o[o].n, mode = v->o[o].mode, ff = v->o[o].ff, t2 = v->o[o].t2, u;
            int32_t fmk = 0;
            uint32_t pdoff = 0;
            if (!v->o[o].on) { v->last[o] = 0; continue; }
            if (v->o[o].fm) fmk = (int32_t)(((int64_t)v->last[1 - o] * v->o[o].fm) >> 15) * 4;     /* FM: up to +-4x the frequency (fm is Q15) */
            if (v->o[o].pd) pdoff = (uint32_t)((((int64_t)v->last[1 - o] * v->o[o].pd) >> 15) * 262144);   /* PD: up to +-2 cycles (pd is Q15) */
            for (u = 0; u < n; u++) {
                uint32_t inc = v->o[o].inc[u], ph, wp;
                int32_t y;
                if (fmk) inc += (uint32_t)(((int64_t)(int32_t)inc * fmk) >> 15);      /* thru-zero: the sum may wrap negative */
                ph = (v->ph[o][u] += inc);
                wp = warp_phase_k(ph + pdoff, mode, wk[o]);
                y = rd(v->o[o].p0[u], v->o[o].sh[u], wp, cubic);
                if (ff) y += ((rd(v->o[o].p1[u], v->o[o].sh[u], wp, cubic) - y) * (ff >> 1)) >> 15;
                if (t2) {
                    int32_t y2 = rd(v->o[o].p2[u], v->o[o].sh[u], wp, cubic);
                    if (v->o[o].ff2) y2 += ((rd(v->o[o].p3[u], v->o[o].sh[u], wp, cubic) - y2) * (v->o[o].ff2 >> 1)) >> 15;
                    y += ((y2 - y) * (v->o[o].morph >> 1)) >> 14;
                }
                raw += y;
                oL += (y * v->o[o].wl[u]) >> 15;
                oR += (y * v->o[o].wr[u]) >> 15;
            }
            v->last[o] = (raw * v->o[o].rawnorm) >> 15;
#if WT_NODRUMS
            {   int rt = v->o[o].flt;
                if (rt & 1) { bus[BUS_F + i] += oL; bus[BUS_F + WT_CTL + i] += oR; }
                if (rt & 2) { bus[BUS_2 + i] += oL; bus[BUS_2 + WT_CTL + i] += oR; use2 = 1; }
                if (!(rt & 3)) { bus[BUS_D + i] += oL; bus[BUS_D + WT_CTL + i] += oR; }
            }
#else
            { int32_t *d = bus + (v->o[o].flt ? BUS_F : BUS_D); d[i] += oL; d[WT_CTL + i] += oR; }
#endif
        }
    }
    return use2;
}

/* 16 ticks of an envelope whose level is only read between blocks */
static void env_skip(wt_env_t *e, const int16_t *p)
{
    int i;
    if (e->st == ES_IDLE) return;                                                   /* finished: a tick does nothing */
    if (e->st == ES_SUS) { e->lvl = p[E_SUS] >= 1000 ? ONE : p[E_SUS] * 1073741; return; }   /* held: every tick sets this level */
    for (i = 0; i < WT_CTL; i++) env_tick(e, p);
}

static void voice_render(wt_synth_t *s, wt_voice_t *v, int32_t *accL, int32_t *accR)
{
    const int cubic = wt_cfg.interp == 3 && s->p[P_CPUMODE] != 2;
    const int chord = s->nact > 1;
    const int fmpd = (v->o[0].on && (v->o[0].fm || v->o[0].pd)) || (v->o[1].on && (v->o[1].fm || v->o[1].pd));
    int32_t bus[BUS_N], c[10], *out = bus + BUS_F;
    int i, o, pass;
#if WT_NODRUMS
    /* A source may go to both filters (route 3). Those sources are rendered first (pass 0), onto Filter 2's bus alone, which is then
     * copied to Filter 1's (still empty) bus; the rest follow (pass 1), each onto its one bus. The sum on every bus is what it was. */
    int use2 = 0;                           /* something is on Filter 2's bus */
#define NPASS 2
#define SRC_ON(rt) ((((rt) & 3) == 3) == (pass == 0))
#define SRC_BUS(rt) (bus + (((rt) & 2) ? BUS_2 : ((rt) & 1) ? BUS_F : BUS_D))
#define SRC_USE(rt) (use2 |= (rt) & 2)
#else
#define NPASS 1
#define SRC_ON(rt) 1
#define SRC_BUS(rt) (bus + ((rt) ? BUS_F : BUS_D))
#define SRC_USE(rt) ((void)0)
#endif
    for (i = 0; i < BUS_N; i++) bus[i] = 0;
    for (pass = 0; pass < NPASS; pass++) {
        if (fmpd) {
            if (pass == NPASS - 1) {                /* (it puts each sample on its buses itself: once, in the last pass) */
#if WT_NODRUMS
                use2 |= osc_fm_block(v, cubic, bus);
#else
                osc_fm_block(v, cubic, bus);
#endif
            }
        } else {
            for (o = 0; o < 2; o++) {
                int32_t raw;
                if (!v->o[o].on) { v->last[o] = 0; continue; }
                if (!SRC_ON(v->o[o].flt)) continue;
                SRC_USE(v->o[o].flt);
                raw = v->o[o].mode == 0 && !v->o[o].t2 ? osc_block(v, o, cubic, SRC_BUS(v->o[o].flt)) : osc_warp_block(v, o, cubic, SRC_BUS(v->o[o].flt));
                v->last[o] = (raw * v->o[o].rawnorm) >> 15;
            }
        }
        if ((v->sub_wl | v->sub_wr) && SRC_ON(v->subflt)) {
            const int32_t wl = v->sub_wl, wr = v->sub_wr;
            const uint32_t inc = (uint32_t)v->subinc;
            uint32_t ph = v->phsub;
            int32_t *l, *r, y;
            SRC_USE(v->subflt);
            l = SRC_BUS(v->subflt); r = l + WT_CTL;
            if (v->subw >= 2) {
                const int16_t *p = v->subp;
                const int sh = v->subsh;
                const uint32_t thr = v->subthr;
                const int32_t sc = v->subsc;
                for (i = 0; i < WT_CTL; i++) {
                    ph += inc;
                    y = rd(p, sh, ph, cubic) - rd(p, sh, ph - thr, cubic);
                    y = (int32_t)(((int64_t)y * sc) >> 15);
                    l[i] += (y * wl) >> 15; r[i] += (y * wr) >> 15;
                }
            } else {
                const int w = v->subw;
                for (i = 0; i < WT_CTL; i++) { ph += inc; y = sub_sample(ph, w); l[i] += (y * wl) >> 15; r[i] += (y * wr) >> 15; }
            }
            v->phsub = ph;
        }
        if ((v->noi_wl | v->noi_wr) && SRC_ON(v->noiflt)) {
            const int32_t wl = v->noi_wl, wr = v->noi_wr;
            const int nt = v->ntype, nst = v->nstereo, nfilt = v->nfilt;
            int32_t *l, *r;
            SRC_USE(v->noiflt);
            l = SRC_BUS(v->noiflt); r = l + WT_CTL;
            for (i = 0; i < WT_CTL; i++) {
                int32_t nl = noise_color(s, v, 0, nt), nr = nl;
                if (nst) nr = nl + (int32_t)(((int64_t)(noise_color(s, v, 1, nt) - nl) * nst) >> 15);
                if (nfilt) {
                    v->nz_lp[0] += (int32_t)(((int64_t)(nl - v->nz_lp[0]) * v->nfa) >> 15);
                    v->nz_lp[1] += (int32_t)(((int64_t)(nr - v->nz_lp[1]) * v->nfa) >> 15);
                    if (nfilt < 0) { nl = v->nz_lp[0]; nr = v->nz_lp[1]; } else { nl -= v->nz_lp[0]; nr -= v->nz_lp[1]; }
                }
                l[i] += (nl * wl) >> 15; r[i] += (nr * wr) >> 15;
            }
        }
        if ((v->smp_wl | v->smp_wr) && SRC_ON(v->noiflt)) {
            int32_t *l, *r;
            SRC_USE(v->noiflt);
            l = SRC_BUS(v->noiflt); r = l + WT_CTL;
            for (i = 0; i < WT_CTL; i++) {
                if (v->sdone) { v->smp_wl = v->smp_wr = 0; break; }      /* a one-shot that ended: silent from here */
                {
                    uint32_t idx = v->spos >> 16, nx = idx + 1 >= (uint32_t)v->sn ? 0u : idx + 1;
                    int32_t a = v->sd[idx], b = v->sd[nx], y = a + (((b - a) * (int32_t)((v->spos & 0xFFFF) >> 1)) >> 15);
                    v->spos += v->sinc;
                    if ((v->spos >> 16) >= (uint32_t)v->sn) {
                        if (s->p[P_NOI_SMP_LOOP]) v->spos -= (uint32_t)v->sn << 16; else v->sdone = 1;
                    }
                    l[i] += (y * v->smp_wl) >> 15; r[i] += (y * v->smp_wr) >> 15;
                }
            }
        }
#if WT_NODRUMS
        if (pass == 0 && use2) for (i = 0; i < 2 * WT_CTL; i++) bus[BUS_F + i] = bus[BUS_2 + i];    /* the sources for both filters: the same sum on Filter 1's bus */
#endif
    }
    if (v->ftype) {
        c[0] = v->fa1; c[1] = v->fa2; c[2] = v->fa3; c[3] = v->fk; c[4] = v->fb1; c[5] = v->fb2; c[6] = v->fb3; c[7] = v->fkb;
        c[8] = v->fmix; c[9] = v->fdrive;
        filt_block(v->ftype, c, v->fs[0][0], v->fs[1][0], bus + BUS_F);
        filt_block(v->ftype, c, v->fs[0][1], v->fs[1][1], bus + BUS_F + WT_CTL);
    }
#if WT_NODRUMS
    if (v->f2.type || use2 || v->f1out != 1) {      /* else: Filter 2 off, nothing sent to it, Filter 1 to the output: the bus as it is */
        int32_t *b2 = bus + BUS_2, *f = bus + BUS_F;
        if (v->f1out & 2) for (i = 0; i < 2 * WT_CTL; i++) b2[i] += f[i];
        if (v->f2.type) {
            const wt_filter2_t *q = &v->f2;
            c[0] = q->a1; c[1] = q->a2; c[2] = q->a3; c[3] = q->k; c[4] = q->b1; c[5] = q->b2; c[6] = q->b3; c[7] = q->kb;
            c[8] = q->mix; c[9] = q->drive;
            filt_block(q->type, c, v->f2.fs[0][0], v->f2.fs[1][0], b2);
            filt_block(q->type, c, v->f2.fs[0][1], v->f2.fs[1][1], b2 + WT_CTL);
        }
        if (v->f1out & 1) for (i = 0; i < 2 * WT_CTL; i++) b2[i] += f[i];     /* Filter 1's output joins Filter 2's */
        out = b2;
    }
#endif
    {   /* the amp envelope, the velocity, and in a chord the soft clip that tames each voice before the sum */
        const int32_t *d = bus + BUS_D, vg = v->velgain;
#if WT_NODRUMS
        int16_t ep[E_SIZE];
        for (i = 0; i < E_SIZE; i++) ep[i] = s->p[P_ENV(0, i)];
        ep[E_ATK] = v->amp_atk; ep[E_DEC] = v->amp_dec; ep[E_REL] = v->amp_rel;
#else
        const int16_t *ep = s->p + P_ENV(0, 0);
#endif
        const int held = v->env[0].st == ES_SUS || v->env[0].st == ES_IDLE;     /* held (or finished): 16 ticks give one level, so one tick */
        int32_t a = held ? env_tick(&v->env[0], ep) : 0;
        for (i = 0; i < WT_CTL; i++) {
            int32_t sig;
            if (!held) a = env_tick(&v->env[0], ep);
            sig = (int32_t)(((int64_t)(out[i] + d[i]) * a) >> 15);
            sig = (int32_t)(((int64_t)sig * vg) >> 15);
#if WT_NODRUMS
            if (chord) sig = softclip(sig);
#endif
            accL[i] += sig >> 1;
            sig = (int32_t)(((int64_t)(out[WT_CTL + i] + d[WT_CTL + i]) * a) >> 15);
            sig = (int32_t)(((int64_t)sig * vg) >> 15);
#if WT_NODRUMS
            if (chord) sig = softclip(sig);
#endif
            accR[i] += sig >> 1;
        }
    }
#if !WT_NODRUMS
    (void)chord;
#endif
    env_skip(&v->env[1], s->p + P_ENV(1, 0));       /* ENV 2 and ENV 3 are read once per block (the matrix, Filter 2): step them the block's 16 samples */
    env_skip(&v->env[2], s->p + P_ENV(2, 0));
    s->last_subph = v->phsub;
    if (v->env[0].st == ES_IDLE || (v->env[0].st == ES_SUS && v->env[0].lvl == 0)) {
        v->active = 0; v->gate = 0;
        memset(v->fs, 0, sizeof v->fs);
#if WT_NODRUMS
        memset(v->f2.fs, 0, sizeof v->f2.fs);
#endif
        v->last[0] = v->last[1] = 0;
    }
}
#undef NPASS
#undef SRC_ON
#undef SRC_BUS
#undef SRC_USE
#undef LANE
#undef SVF_STEP

void wt_synth_load(wt_synth_t *s, uint32_t pct)
{
    int32_t full = WT_NVOICES * 2 * WT_MAXUNI;
    if (s->p[P_CPUMODE] == 0) { s->lane_budget = full; return; }          /* FULL: whatever the CPU can do (it may break up) */
    if (s->p[P_CPUMODE] == 2) full = 32;                                  /* SAVE: lean from the start */
    {   /* the budget starts at the most lanes there could be (80), so on a chord it sat far above what is in use and shedding from it took
         * many blocks to bite: pin it to what the sounding voices use first, then shed from there (an eighth, and one, a block) */
        int32_t used = s->nact * (s->p[P_OSC(0, O_UNI)] + (s->p[P_OSC(1, O_ON)] ? s->p[P_OSC(1, O_UNI)] : 0));
        if (used > full) used = full;
        if (pct >= 70u && s->lane_budget > used) s->lane_budget = used;      /* busy: no more lanes than are in use now (a new note then has to share) */
        if (pct >= 80u) { s->lane_budget -= s->lane_budget / 8 + 1; s->gov_hold = 0; }      /* nearly out of time: shed at once */
        else if (pct < 60u) { if (++s->gov_hold >= 16) { s->lane_budget += 1; s->gov_hold = 0; } }      /* room: win a lane back every 16 blocks (no pumping) */
        else s->gov_hold = 0;
    }
    if (s->lane_budget < 16) s->lane_budget = 16;
    if (s->lane_budget > full) s->lane_budget = full;
    if (s->lane_budget < 16) s->lane_budget = 16;
}

#define SDIST_QUIET 8         /* accumulator units (8192 = nominal): about -60 dB */
#define SDIST_FADE 882.0f     /* 20 ms at 44.1 kHz */
#define SDIST_HOLD 2205       /* 50 ms of silence before it counts as silence */
/* a source's own distortion: the master's characters and drive curve, applied before the source joins the mix. x is in the effects units (1.0 = the master stage's nominal level) */
static void sdist_prep(wt_sdist_t *d, int type, int pot)
{
    int16_t key = (int16_t)(type * 128 + pot);
    if (key == d->key && d->sh.k > 0.0f) return;
    d->key = key;
    d9_shape_prep(&d->sh, x0x_pot_exp[WT_EXP_DRIVE][pot], type - 1);
}
static inline float sdist_one(const wt_sdist_t *d, float x, float *st) { return d9_shape(&d->sh, x * d->sh.k, st) * 0.7f; }

uint32_t (*wt_clock)(void);
#define TICK() (wt_clock ? wt_clock() : 0u)

/* Without drums the second core is free for the voices: of the sounding voices of each control block, every other one (the
 * first, third, ...) renders there into its own accumulators, the rest here, and the two are added (integer sums: the same
 * samples as on one core, bit for bit). This core also does the sequencer, the effects and the output, so the other
 * core gets the larger share when the count is odd. */
static wt_synth_t *vjob_s;
static int32_t vjob_l[WT_CTL], vjob_r[WT_CTL];
static uint8_t vjob_v[WT_NVOICES], vjob_n;
static void voice_job(uint32_t unused)
{
    wt_synth_t *s = vjob_s;
    int k;
    (void)unused;
    for (k = 0; k < vjob_n; k++) {
        wt_voice_t *v = &s->v[vjob_v[k]];
        voice_block(s, v);
        voice_render(s, v, vjob_l, vjob_r);
    }
}

static void render_chunk(wt_synth_t *s, int16_t *out, int n, int32_t g)
{
#if !WT_NODRUMS
    wt_drums_t *D = s->dr;
    int started = 0;
#endif
    int b, i, k;
    uint32_t t0, t1;
#if WT_NODRUMS
    int blk_nact[16];
    for (k = 0; k < 16; k++) blk_nact[k] = 1;
#endif
    wt_clk_plan(s, n / WT_CTL);                                  /* the clock for this chunk: internal, or locked to the ticks that came in */
#if !WT_NODRUMS
    if (D) started = wt_drums_chunk_start(s, n);                 /* the drums, on the other core if there is one, while the voices render here */
#endif
    for (b = 0; b + WT_CTL <= n; b += WT_CTL) {
        int32_t *accL = s->chunkL + b, *accR = s->chunkR + b;
        for (k = 0; k < WT_CTL; k++) accL[k] = accR[k] = 0;      /* rc18 (card #1415): words, not the device's byte-at-a-time memset */
        s->cur_blk = b / WT_CTL;
        t0 = TICK();
        wt_seq_block(s);
        wt_arp_block(s);
        wt_chord_block(s);
        lfo_block(s);
        t1 = TICK(); s->prof[3] += t1 - t0;
        s->nact = 0;
        for (k = 0; k < WT_NVOICES; k++) s->nact += s->v[k].active != 0;
#if WT_NODRUMS
        if (s->cur_blk >= 0 && s->cur_blk < 16) blk_nact[s->cur_blk] = s->nact < 1 ? 1 : s->nact;
        wt2_alloc_lanes(s);                                     /* oldest notes keep unison; a new note is never dropped */
#endif
        {   int sp = 0, m = 0, a = 0;
            uint8_t mine[WT_NVOICES];
            vjob_n = 0;
            for (k = 0; k < WT_NVOICES; k++) {                      /* the sounding voices, alternately to the other core (first) and this one */
                if (!s->v[k].active) continue;
#if WT_NODRUMS
                if (s->nact > 1 && wt_par_run && !(a++ & 1)) vjob_v[vjob_n++] = (uint8_t)k;
#else
                if (!D && s->nact > 1 && wt_par_run && !(a++ & 1)) vjob_v[vjob_n++] = (uint8_t)k;
#endif
                else mine[m++] = (uint8_t)k;
            }
            if (vjob_n) {
                for (k = 0; k < WT_CTL; k++) vjob_l[k] = vjob_r[k] = 0;
                vjob_s = s;
                sp = wt_par_run(voice_job, 0);
                if (!sp) { for (k = 0; k < vjob_n; k++) mine[m++] = vjob_v[k]; vjob_n = 0; }    /* no second core: all here */
            }
            s->cpu_samples += WT_CTL * (m + (sp ? vjob_n : 0));
            for (k = 0; k < m; k++) {
                wt_voice_t *v = &s->v[mine[k]];
                voice_block(s, v);
                voice_render(s, v, accL, accR);
            }
            if (sp) {
#if WT_NODRUMS
                uint32_t tw0 = TICK(), waited;
#endif
                if (wt_par_wait && wt_par_wait()) voice_job(0);     /* the other core failed: here */
#if WT_NODRUMS
                waited = TICK() - tw0;
                s->prof[1] += waited;                               /* WT-2: the other core is rendering voices */
#endif
                for (k = 0; k < WT_CTL; k++) { accL[k] += vjob_l[k]; accR[k] += vjob_r[k]; }
                vjob_n = 0;
#if WT_NODRUMS
                s->prof[0] += (TICK() - t1) - waited;               /* this block's voices, without the wait just recorded */
                t1 = TICK();
#endif
            }
        }
#if WT_NODRUMS
        wt2_grab_gd(s);                                          /* after both cores have finished this block */
#endif
        s->prof[0] += TICK() - t1;
    }
#if !WT_NODRUMS
    t0 = TICK();
    if (D) wt_drums_chunk_finish(s, started);
    t1 = TICK(); s->prof[1] += t1 - t0;
#endif
#if WT_NODRUMS
    wt2_fxm_targets(s);                                          /* cards #1649 / #1650: the effects destinations, from this chunk's voices */
#endif
    if (s->p[P_CLK_SRC] && s->clk.seen && s->clk.bpm > 20.0f && s->clk.bpm < 300.0f) fxbus_set_bpm(&s->fx, s->clk.bpm);        /* the delay time follows the external tempo */
    for (b = 0; b + WT_CTL <= n; b += WT_CTL) {
        int32_t *accL = s->chunkL + b, *accR = s->chunkR + b;
#if !WT_NODRUMS
        float dr[WT_CTL], dd[WT_CTL], sm[WT_CTL];
        int dact = D && D->active;
#endif
#if WT_NODRUMS
        wt2_xm_tick(s);
        wt2_fxm_tick(s);
#endif
        {   float tg = wt_syn_audible(s) ? 1.0f : 0.0f;           /* mute / solo: the synth, with a short ramp */
            if (tg != s->mix_syn_g || tg != 1.0f) {
                float g0 = s->mix_syn_g, dg = (tg - g0) * (1.0f / WT_CTL);
                if (g0 == 0.0f && tg == 0.0f) { for (i = 0; i < WT_CTL; i++) accL[i] = accR[i] = 0; }
                else for (i = 0; i < WT_CTL; i++) { float gg = g0 + dg * (float)(i + 1); accL[i] = (int32_t)((float)accL[i] * gg); accR[i] = (int32_t)((float)accR[i] * gg); }
                s->mix_syn_g = tg;
            }
        }
#if WT_NODRUMS
        {   /* 1/sqrt(voices), then 6 dB of headroom before the chorus, the distortion and the effects. Made back up after the EQ. */
            int nv = blk_nact[(b / WT_CTL) & 15];
            int32_t tgt = wt2_vc_q15(nv), g0 = s->vc_g > 0 ? s->vc_g : 32768;
            wt2_q15_ramp(accL, accR, g0, tgt);                    /* and the >> 1 */
            s->vc_g = tgt;
        }
#endif
#if !WT_NODRUMS
#if WT_LFOSHAPES
        s->sc_env = 0.0f; s->sc_gain = 1.0f;
        if (0)
#else
        if (s->p[P_SC_AMT])
#endif
        {                                                        /* sidechain: the bass drum ducks the synth (its sends too), then it swells back */
            float amt = (float)s->p[P_SC_AMT] * 0.001f, g1;
            int blk = b / WT_CTL;
            if (D && ((D->kickmask >> blk) & 1u)) s->sc_env = 1.0f;
            g1 = 1.0f - amt * s->sc_env;
            if (g1 != 1.0f || s->sc_gain != 1.0f) {
                float g0 = s->sc_gain, dg = (g1 - g0) * (1.0f / WT_CTL);
                for (i = 0; i < WT_CTL; i++) { float gg = g0 + dg * (float)(i + 1); accL[i] = (int32_t)((float)accL[i] * gg); accR[i] = (int32_t)((float)accR[i] * gg); }
            }
            s->sc_gain = g1;
            {   float ms = 30.0f * fm_expf((float)s->p[P_SC_REL] * (3.28f / 1000.0f));       /* 30 ms .. 800 ms */
                s->sc_env *= fm_expf(-0.3628f / ms);
                if (s->sc_env < 0.0005f) s->sc_env = 0.0f;
            }
        } else { s->sc_env = 0.0f; s->sc_gain = 1.0f; }
#endif /* sidechain: not in WT-2 (no drums, and these parameters are the chorus) */
#if WT_LFOSHAPES
        {   /* the chorus: a delay of about 6 ms swept by a triangle, the right side a quarter cycle behind, mixed in */
            int32_t mix, dep = s->p[P_CH_DEPTH], dryL[WT_CTL], dryR[WT_CTL];
#if WT_NODRUMS
            int32_t chrate = s->p[P_CH_RATE];
#endif
            int ch_wrote = 0;
            float gch[WT_CTL];
            int chr = byp_ramp(&s->byp[BY_CH], s->p[P_CH_MIX] >= 0, gch);     /* negative CH_MIX: bypassed */
#if WT_NODRUMS
            mix = clampi((int32_t)iabs16(s->p[P_CH_MIX]) + s->hold_gd[2], 0, 1000);
            if (FXM(s, D_CH_RATE) != 0.0f) chrate = clampi(chrate + fxm_round(FXM(s, D_CH_RATE)), 0, 1000);     /* cards #1649 / #1650 */
            if (FXM(s, D_CH_DEPTH) != 0.0f) dep = clampi(dep + fxm_round(FXM(s, D_CH_DEPTH)), 0, 1000);
#else
            mix = iabs16(s->p[P_CH_MIX]);
#endif
            if (!chr) mix = 0;
            if (mix && chr == 2) { memcpy(dryL, accL, sizeof dryL); memcpy(dryR, accR, sizeof dryR); }
            if (mix) {
#if WT_NODRUMS
                uint32_t inc = 9739u + (uint32_t)chrate * 380u;                  /* 0.1 .. 4 Hz */
#else
                uint32_t inc = 9739u + (uint32_t)s->p[P_CH_RATE] * 380u;          /* 0.1 .. 4 Hz */
#endif
                /* rc18 (card #1415): the sweep and the mix were two 64-bit divides per channel and sample (four a sample: library calls on
                 * the device). tri x dep x 56320 / 32768000 is tri x dep x 11 / 6400 (the same fraction), under 2^31 for a DEPTH of 0..1000;
                 * the wet sample is an int16 x 2 and the mix at most 1000. A DEPTH outside its range keeps the old line. */
                const int dep32 = dep >= 0 && dep <= 1000;
                ch_wrote = 1;
                for (i = 0; i < WT_CTL; i++) {
                    int ch;
                    int32_t *acc[2];
                    acc[0] = accL + i; acc[1] = accR + i;
                    s->ch_ph += inc;
                    for (ch = 0; ch < 2; ch++) {
                        uint32_t ph = s->ch_ph + (ch ? 0x40000000u : 0u);
                        int32_t p16 = (int32_t)(ph >> 16), tri = (p16 < 32768 ? p16 : 65535 - p16) * 2 - 32768;
                        int32_t dq = 265 * 256 + (dep32 ? tri * dep * 11 / 6400 : (int32_t)(((int64_t)tri * dep * 56320) / 32768000));
                        int32_t di = dq >> 8, fr = dq & 255, x = *acc[ch], a, b2, wet;
                        int rp = (int)s->ch_w - di;
                        s->ch_buf[ch][s->ch_w] = (int16_t)clampi(x >> 1, -32768, 32767);
                        a = s->ch_buf[ch][rp & 511]; b2 = s->ch_buf[ch][(rp - 1) & 511];
                        wet = (a + (((b2 - a) * fr) >> 8)) * 2;
                        *acc[ch] = x + wet * mix / 1000;
                    }
                    s->ch_w = (uint16_t)((s->ch_w + 1) & 511);
                }
                if (chr == 2) { byp_mix(accL, dryL, gch); byp_mix(accR, dryR, gch); }
            }
#if WT_NODRUMS
            /* HYPER: a short cross-mix through the chorus lines. Cheaper than another unison stack. */
            float ghy[WT_CTL];
            int hyr = byp_ramp(&s->byp[BY_HY], s->p[P_DR_DIST] >= 0, ghy);     /* negative HYPER: bypassed */
            if (s->p[P_DR_DIST] && hyr) {
                int32_t hm = (int32_t)iabs16(s->p[P_DR_DIST]) * 1000 / 7;
                if (hyr == 2) { memcpy(dryL, accL, sizeof dryL); memcpy(dryR, accR, sizeof dryR); }
                int w = ch_wrote ? (int)((s->ch_w - (uint16_t)WT_CTL) & 511) : (int)s->ch_w;
                for (i = 0; i < WT_CTL; i++) {
                    int32_t xL = accL[i], xR = accR[i];
                    int drift, rp1, rp2, aL, aR, bL, bR;
                    if (!ch_wrote) {
                        s->ch_buf[0][w] = (int16_t)clampi(xL >> 1, -32768, 32767);
                        s->ch_buf[1][w] = (int16_t)clampi(xR >> 1, -32768, 32767);
                        s->ch_ph += 700u;                        /* the taps wander a few samples; the chorus owns ch_ph when it is on */
                    }
                    drift = (int)((s->ch_ph >> 24) & 31);
                    rp1 = w - 180 - drift;
                    rp2 = w - 320 - (drift >> 1);
                    aL = s->ch_buf[1][rp1 & 511]; bL = s->ch_buf[1][rp2 & 511];
                    aR = s->ch_buf[0][rp1 & 511]; bR = s->ch_buf[0][rp2 & 511];
                    accL[i] = xL + (aL + bL) * hm / 1000;        /* rc18 (card #1415): two int16 x at most 1000: 32-bit divides, not 64-bit ones */
                    accR[i] = xR + (aR + bR) * hm / 1000;
                    w = (w + 1) & 511;
                }
                if (!ch_wrote) s->ch_w = (uint16_t)w;
                if (hyr == 2) { byp_mix(accL, dryL, ghy); byp_mix(accR, dryR, ghy); }
            }
#else
            (void)ch_wrote;
#endif
        }
#endif
#if WT_NODRUMS
        {   int32_t lv = s->p[P_SYN_LEVEL];
            if (FXM(s, D_SYN_LEVEL) != 0.0f) lv = clampi(lv + fxm_round(FXM(s, D_SYN_LEVEL)), 0, 1000);   /* cards #1649 / #1650 */
            if (lv != 1000)                                      /* the mixer: the synth's level (the drums' levels are their own pots) */
            for (i = 0; i < WT_CTL; i++) { accL[i] = lvl1000(accL[i], lv); accR[i] = lvl1000(accR[i], lv); }
        }
#else
        if (s->p[P_SYN_LEVEL] != 1000) {                         /* the mixer: the synth's level (the drums' levels are their own pots) */
            int32_t lv = s->p[P_SYN_LEVEL];
            for (i = 0; i < WT_CTL; i++) { accL[i] = lvl1000(accL[i], lv); accR[i] = lvl1000(accR[i], lv); }
        }
#endif
        if (s->p[P_SYN_DIST] > 0 || (s->p[P_SYN_DIST] < 0 && s->sdist[0].fade > 0.0f)) {   /* the synth's own distortion, before the drums join; negative = bypassed, fading out */
            wt_sdist_t *sd = &s->sdist[0];
            const int sbyp = s->p[P_SYN_DIST] < 0;
            float tk = 1.0f, ti = 1.0f;                  /* Clip threshold (WT-2): out gain, in gain */
#if WT_NODRUMS
            int drv = wt_xm_knob(s->p[P_SYN_DRIVE]);
#else
            int drv = s->p[P_SYN_DRIVE];
#endif
#if WT_NODRUMS
            {   int nv = blk_nact[(b / WT_CTL) & 15];
                if (nv > 1) drv = (int)(((int64_t)drv * wt2_vc_q15(nv)) >> 15);   /* less drive as the chord gets bigger */
            }
#endif
#if WT_NODRUMS
            if (FXM(s, D_SYN_DRIVE) != 0.0f) {
                /* cards #1649 / #1650: the drive modulated. A fractional pot on the knob's own curve, the same chord scaling, the shaper
                 * remade each block from the glided value (so no step in the curve). The shapes are normalised (Diode by 1 / tanh(k), the
                 * others by their own gain), so more drive is more harmonics, not more level: as gain-safe as the knob itself. */
                float pot = (float)wt_xm_knob(s->p[P_SYN_DRIVE]) + FXM(s, D_SYN_DRIVE);
                int nv = blk_nact[(b / WT_CTL) & 15];
                pot = pot < 0.0f ? 0.0f : pot > 127.0f ? 127.0f : pot;
                if (nv > 1) pot = pot * (float)wt2_vc_q15(nv) * (1.0f / 32768.0f);
                d9_shape_prep(&sd->sh, fxm_drive(pot), iabs16(s->p[P_SYN_DIST]) - 1);
                sd->key = -1;                                    /* the knob's next sdist_prep remakes it */
            } else
#endif
            sdist_prep(sd, iabs16(s->p[P_SYN_DIST]), drv);
#if WT_NODRUMS
            {   /* Clip's threshold: the curve scaled down by it (in / t, then x t), so it starts clipping t lower and tops out t lower.
                 * 0 dB skips this: the old path exactly. The gain is the Clipper's own 0.5 dB table, so float or not it is the same number. */
                int th = s->p[P_DIST_THR];
                th = th < -48 ? -48 : th > 0 ? 0 : th;
                if (FXM(s, D_DIST_THR) != 0.0f) {                /* cards #1649 / #1650: between the 0.5 dB steps */
                    float t = (float)th + FXM(s, D_DIST_THR);
                    t = t < -48.0f ? -48.0f : t > 0.0f ? 0.0f : t;
                    if (iabs16(s->p[P_SYN_DIST]) == WT_DIST_CLIP && t < 0.0f) { float gq = clip_dbf(t); tk = gq * (1.0f / 65536.0f); ti = 65536.0f / gq; }
                } else
                if (iabs16(s->p[P_SYN_DIST]) == WT_DIST_CLIP && th < 0) { tk = (float)clip_db[48 + th] * (1.0f / 65536.0f); ti = 65536.0f / (float)clip_db[48 + th]; }
            }
#endif
            {   /* Onset fade. The drive's small-signal gain (up to ~64x) turns a pad's slow attack into a step at full level: the click.
                 * After SDIST_HOLD samples of silence (below about -60 dB) the distortion fades out to the dry signal; when sound comes
                 * back it fades in again over SDIST_FADE samples. A playing sound never meets this: fade stays at 1, the old path exactly. */
                int32_t pk = 0;
                for (i = 0; i < WT_CTL; i++) { int32_t a = accL[i] < 0 ? -accL[i] : accL[i], c = accR[i] < 0 ? -accR[i] : accR[i]; if (a > pk) pk = a; if (c > pk) pk = c; }
                if (pk >= SDIST_QUIET) sd->quiet = 0;
                else if (sd->quiet < SDIST_HOLD) sd->quiet += WT_CTL;
            }
            for (i = 0; i < WT_CTL; i++) {
                float xl = (float)accL[i] * (1.0f / 8192.0f), xr = (float)accR[i] * (1.0f / 8192.0f);
                float l, r, f = sd->fade;
                if (tk == 1.0f) { l = sdist_one(sd, xl, sd->st[0]); r = sdist_one(sd, xr, sd->st[1]); }
                else { l = sdist_one(sd, xl * ti, sd->st[0]) * tk; r = sdist_one(sd, xr * ti, sd->st[1]) * tk; }
                if (sbyp) { f -= 2.0f / SDIST_FADE; sd->fade = f = f < 0.0f ? 0.0f : f; }   /* switched off: 10 ms */
                else if (sd->quiet >= SDIST_HOLD) { if (f > 0.0f) { f -= 1.0f / SDIST_FADE; sd->fade = f = f < 0.0f ? 0.0f : f; } }
                else if (f < 1.0f) { f += 1.0f / SDIST_FADE; sd->fade = f = f > 1.0f ? 1.0f : f; }
                if (f < 1.0f) { l = xl + (l - xl) * f; r = xr + (r - xr) * f; }
#if WT_NODRUMS
                if (s->xm_cur > 0.0f || s->xm_prv > 0.0f) { const float m = 1.0f - (s->xm_prv + (s->xm_cur - s->xm_prv) * ((float)(i + 1) * (1.0f / WT_CTL))); l = xl + (l - xl) * m; r = xr + (r - xr) * m; }   /* card #1689, rc32: ramped over the control block */
#endif
                l *= 8192.0f; r *= 8192.0f;
                accL[i] = (int32_t)(l > 1.0e8f ? 1.0e8f : l < -1.0e8f ? -1.0e8f : l);
                accR[i] = (int32_t)(r > 1.0e8f ? 1.0e8f : r < -1.0e8f ? -1.0e8f : r);
            }
        } else { s->sdist[0].fade = 0.0f; s->sdist[0].quiet = 0; }   /* switching it on later fades in too */
#if !WT_NODRUMS
        if (dact)                                                /* the synth alone, for its own sends */
            for (i = 0; i < WT_CTL; i++) sm[i] = ((float)accL[i] * (FX_IN / 32768.0f) + (float)accR[i] * (FX_IN / 32768.0f)) * 0.5f;
        if (dact) {                                              /* the drums into the mix: their level, and their sends in the effects' units */
            float lv = (float)s->p[P_DR_LEVEL] * (16384.0f / 1000.0f), ls = (float)s->p[P_DR_LEVEL] * (2.0f / 1000.0f);
            float rs = ls * (float)s->p[P_DR_RVSEND] * (1.0f / 127.0f), ds = ls * (float)s->p[P_DR_DLSEND] * (1.0f / 127.0f);   /* the drums' own sends */
            wt_sdist_t *sd = &s->sdist[1];
            int dd_on = s->p[P_DR_DIST] != 0;
            float dtg = wt_drums_audible(s) ? 1.0f : 0.0f, dg0 = s->mix_dr_g, ddg = (dtg - dg0) * (1.0f / WT_CTL);
            s->mix_dr_g = dtg;
            if (dd_on) sdist_prep(sd, s->p[P_DR_DIST], s->p[P_DR_DRIVE]);
            for (i = 0; i < WT_CTL; i++) {
                float l = D->L[b + i], r = D->R[b + i], mg = (dg0 == 1.0f && dtg == 1.0f) ? 1.0f : dg0 + ddg * (float)(i + 1);
                if (dd_on) { l = sdist_one(sd, l, sd->st[0]); r = sdist_one(sd, r, sd->st[1]); }     /* the drums' own distortion */
                accL[i] += (int32_t)(l * lv * mg);
                accR[i] += (int32_t)(r * lv * mg);
                dr[i] = D->rev[b + i] * rs * mg; dd[i] = D->dly[b + i] * ds * mg;
            }
        }
#endif
        t0 = TICK();
#if WT_NODRUMS
        clip_pre(s, accL, accR);                                 /* rc39 (card #2494): the Clipper before the effects (delay, reverb...) */
        fx_block(s, accL, accR, 0, 0, 0);
#else
        fx_block(s, accL, accR, dact ? dr : 0, dact ? dd : 0, dact ? sm : 0);
#endif
        eq_block(s, accL, accR);
#if WT_NODRUMS
        {   int32_t mg = g;
            if (s->hold_gd[5]) {
                int32_t mv = clampi((int)s->p[P_MASTER] + s->hold_gd[5], 0, 1000);
                mg = (mv * mv / 1000) * 32768 / 1000;                /* rc18: 0..1000 squared: 32-bit */
            }
            for (i = 0; i < WT_CTL; i++) {
                int32_t L = wt2_shl(accL[i]), R = wt2_shl(accR[i]);   /* the 6 dB back, after the effects */
                L = (int32_t)(((int64_t)L * mg) >> 15);
                R = (int32_t)(((int64_t)R * mg) >> 15);
                wt2_ride(s, &L, &R);
                if (s->metro.left) { int32_t click = wt_metro_sample(s); L += click; R += click; }   /* rc18: no click sounding = no call (it returns 0) */
                if (L > 32767) L = 32767; if (L < -32768) L = -32768;
                if (R > 32767) R = 32767; if (R < -32768) R = -32768;
                out[2 * (b + i)] = (int16_t)L;
                out[2 * (b + i) + 1] = (int16_t)R;
            }
        }
#else
        for (i = 0; i < WT_CTL; i++) {
            int32_t click = s->metro.left ? wt_metro_sample(s) : 0;   /* rc18 (card #1415): no click sounding = no call */
            out[2 * (b + i)] = (int16_t)clampi(limiter((int32_t)(((int64_t)accL[i] * g) >> 15)) + click, -32768, 32767);
            out[2 * (b + i) + 1] = (int16_t)clampi(limiter((int32_t)(((int64_t)accR[i] * g) >> 15)) + click, -32768, 32767);
        }
#endif
        s->prof[2] += TICK() - t0;
    }
}

int wt_voice_lanes(const wt_synth_t *s, int i)
{
#if WT_NODRUMS
    if (!s || i < 0 || i >= WT_NVOICES || !s->v[i].active) return 0;
    return s->lane_of[i];
#else
    (void)s; (void)i;
    return 0;
#endif
}

void wt_synth_render(wt_synth_t *s, int16_t *out, int frames)
{
    int b = 0;
    int32_t g = (s->p[P_MASTER] * s->p[P_MASTER] / 1000) * 32768 / 1000;     /* rc18: MASTER is 0..1000: 32-bit */
    while (b + WT_CTL <= frames) {                              /* chunks of up to 256 frames: the drums render a chunk at a time */
        int n = frames - b < 256 ? frames - b : 256;
        n -= n % WT_CTL;
        render_chunk(s, out + 2 * b, n, g);
        b += n;
    }
}
