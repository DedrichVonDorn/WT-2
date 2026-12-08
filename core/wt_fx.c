/* SPDX-License-Identifier: GPL-3.0-only */
/* Send reverb, synced delay and master stage: a port of 9W9's er99_verb_tick,
 * er99_dly_tick, master distortion and master_glue (GPL-3.0). See fxbus.h.
 * Modified for WT-2: the reverb spaces (fxbus_set_space, fx_reverb_space); the original loop is kept as space 0. */
#define WT_FX_TABLES_DEFINE                /* this unit owns the effects' tables */
#include "wt_fx.h"
#ifndef WT_POOL
#define WT_POOL
#endif
#if WT_NODRUMS && defined(WT_DEVICE)
/* reverb lines out of wt_synth_t (the 96 KB RAM) and into the pool, which the drum machine no longer uses */
static int16_t rv_comb[FX_RV_COMB_TOTAL] WT_POOL;
static float rv_ap[FX_RV_AP_TOTAL] WT_POOL;
static float rv_apr[FX_RV_APR_TOTAL] WT_POOL;
static int16_t rv_pre[FX_RV_PRE_LEN] WT_POOL;   /* WT-2 spaces: the pre-delay */
static int16_t rv_pl[FX_PL_LEN];                 /* WT-2 rc15 PRE-DELAY: the 96 KB RAM (the pool keeps its 8 KB headroom) */
#endif

static const int32_t fx_cl[4] = { 1116, 1188, 1277, 1356 };
static const int32_t fx_al[2] = { 556, 441 };
static const int32_t fx_alr[2] = { 579, 457 };
#define FX_RV_QUIET (1356 + 8192)          /* combs silent this long: the allpass tail is < -140 dB */

/* ---- WT-2 reverb spaces (an addition to X0X / 9W9) ----
 * scale: the comb taps as a share of the lines (1 = the full 25..31 ms); rt60: decay time in seconds at the
 * default RvDec; pre: pre-delay in ms (<= 23); apg: allpass diffusion; width: stereo side gain; doff: damping
 * added to RvTone's (negative = brighter). */
typedef struct { float scale, rt60, pre, apg, width, doff; } fx_space_t;
static const fx_space_t fx_spaces[FX_RV_NSPACES] = {
    { 0 },                                          /* CLASSIC: the original reverb */
    { 0.30f, 0.45f,  0.0f, 0.45f, 0.60f, -0.10f },  /* BATHROOM: tiled, short, bright, narrow */
    { 0.45f, 0.60f,  1.5f, 0.50f, 0.80f,  0.00f },  /* SMALL ROOM */
    { 0.62f, 0.90f,  3.0f, 0.55f, 0.95f,  0.00f },  /* ROOM */
    { 0.55f, 0.70f,  2.0f, 0.55f, 1.00f,  0.12f },  /* STUDIO: a treated live room, dark and controlled */
    { 0.80f, 1.40f,  6.0f, 0.60f, 1.05f, -0.05f },  /* CHAMBER */
    { 0.50f, 2.20f,  0.0f, 0.72f, 1.25f, -0.15f },  /* PLATE: dense, bright, no pre-delay */
    { 1.00f, 2.60f, 12.0f, 0.65f, 1.25f, -0.10f },  /* HALL */
    { 1.00f, 3.80f, 16.0f, 0.68f, 1.35f, -0.12f },  /* LARGE HALL */
    { 1.00f, 5.50f, 20.0f, 0.70f, 1.45f, -0.15f },  /* CHURCH */
    { 1.00f, 8.50f, 23.0f, 0.72f, 1.55f, -0.18f },  /* CATHEDRAL */
};
const char *const wt_fx_space_names[FX_RV_NSPACES] = {
    "CLASSIC", "BATHROOM", "SMALL ROOM", "ROOM", "STUDIO", "CHAMBER", "PLATE", "HALL", "LARGE HALL", "CHURCH", "CATHEDRAL"
};

float fxbus_space_rt60(int space) { return space > 0 && space < FX_RV_NSPACES ? fx_spaces[space].rt60 : 0.0f; }

static void fx_space_prep(fxbus_t *f)
{
    if (f->rv_space <= 0) return;
    const fx_space_t *sp = &fx_spaces[f->rv_space];
    /* RvDec scales the space's time: x1 at its default (0.62), about x0.2 .. x3 over the knob */
    const float mul = fm_expf((f->rv_decay - 0.62f) * (0.69314718f / 0.18f));
    const float t = sp->rt60 * mul;
    for (int c = 0; c < 4; ++c) {
        int32_t L = (int32_t)((float)fx_cl[c] * sp->scale);
        if (L < 64) L = 64;
        if (L > fx_cl[c]) L = fx_cl[c];
        if (L != f->rv_len[c]) {                  /* a new tap: the read position must stay inside it */
            f->rv_len[c] = L;
            if (f->cpos[c] >= L) f->cpos[c] = 0;
        }
        float g = fm_expf(-6.9077553f * (float)L / (D9_SR * t));   /* -60 dB after t seconds */
        if (g > 0.985f) g = 0.985f;
        f->rv_g[c] = g;
    }
    f->rv_apg = sp->apg;
    f->rv_width = sp->width;
    f->rv_damp = sp->doff;
    f->rv_pre_d = (int32_t)(sp->pre * 0.001f * D9_SR);
    if (f->rv_pre_d >= FX_RV_PRE_LEN) f->rv_pre_d = FX_RV_PRE_LEN - 1;
    f->rv_qmax = 1356 + FX_RV_PRE_LEN + 32768;    /* the denser allpasses ring longer */
}

void fxbus_set_space(fxbus_t *f, int space)
{
    if (space < 0 || space >= FX_RV_NSPACES) space = 0;
    if (space == f->rv_space) return;
    f->rv_space = space;
    for (int c = 0; c < 4; ++c) f->rv_len[c] = fx_cl[c];
    if (space) fx_space_prep(f);
}

/* 1/32 1/16T 1/16 1/8T 1/16. 1/8 1/4T 1/8. 1/4 1/2T 1/4. 1/2 1/2. (in beats) */
static const float fx_beats[13] = {
    0.125f, 1.0f / 6.0f, 0.25f, 1.0f / 3.0f, 0.375f, 0.5f, 2.0f / 3.0f,
    0.75f, 1.0f, 4.0f / 3.0f, 1.5f, 2.0f, 3.0f
};

/* ---- parameters ---- */
enum { CV_LIN, CV_EXP, CV_SW };
typedef struct {
    wt_fxp_t ui;
    uint8_t curve, exp;
    float lo, hi;
} fx_pspec_t;

const char *const wt_fx_dist_names[8] = { "Off", "Diode", "Clip", "SAT", "BFZ", "PDIST", "Fold", "Crush" };
const char *const wt_fx_div_names[13] = {
    "1/32", "1/16T", "1/16", "1/8T", "1/16.", "1/8", "1/4T", "1/8.", "1/4", "1/2T", "1/4.", "1/2", "1/2."
};
const char *const wt_fx_type_names[2] = { "DIGI", "TAPE" };
static const char *const fx_onoff_names[2] = { "OFF", "ON" };

/* pot defaults: the positions 9W9 seeds from its defaults (the engine itself
 * starts on the exact defaults) */
static const fx_pspec_t fx_p[FX_NPARAMS] = {
    [FX_VOLUME]   = { { "Volume", 127, 127, 0 }, CV_LIN, 0, 0.0f, 1.0f },
    [FX_DIST]     = { { "Dist", 7, 0, wt_fx_dist_names }, CV_SW, 0, 0.0f, 0.0f },
    [FX_DRIVE]    = { { "Drive", 127, 41, 0 }, CV_EXP, WT_EXP_DRIVE, 0.0f, 0.0f },
    [FX_COMP]     = { { "Comp", 127, 0, 0 }, CV_LIN, 0, 0.0f, 1.0f },
    [FX_RV_DECAY] = { { "RvDec", 127, 73, 0 }, CV_LIN, 0, 0.2f, 0.93f },
    [FX_RV_TONE]  = { { "RvTone", 127, 57, 0 }, CV_LIN, 0, 0.0f, 1.0f },
    [FX_RV_HPF]   = { { "RvHPF", 127, 62, 0 }, CV_EXP, WT_EXP_FX_HPF, 0.0f, 0.0f },
    [FX_RV_LEVEL] = { { "RvLvl", 127, 85, 0 }, CV_LIN, 0, 0.0f, 1.2f },
    [FX_DL_TIME]  = { { "DlTime", 12, 7, wt_fx_div_names }, CV_SW, 0, 0.0f, 0.0f },
    [FX_DL_FDBK]  = { { "DlFdbk", 127, 52, 0 }, CV_LIN, 0, 0.0f, 0.85f },
    [FX_DL_TONE]  = { { "DlTone", 127, 51, 0 }, CV_LIN, 0, 0.0f, 1.0f },
    [FX_DL_LEVEL] = { { "DlLvl", 127, 85, 0 }, CV_LIN, 0, 0.0f, 1.2f },
    [FX_DL_HPF]   = { { "DlHPF", 127, 62, 0 }, CV_EXP, WT_EXP_FX_HPF, 0.0f, 0.0f },
    [FX_DL_TYPE]  = { { "DlType", 1, 0, wt_fx_type_names }, CV_SW, 0, 0.0f, 0.0f },
    [FX_DL_WEAR]  = { { "Wear", 127, 64, 0 }, CV_LIN, 0, 0.0f, 1.0f },
    [FX_DL_PING]  = { { "Ping", 1, 0, fx_onoff_names }, CV_SW, 0, 0.0f, 0.0f },
};

int fxbus_nparams(void) { return FX_NPARAMS; }

const wt_fxp_t *fxbus_param(int i)
{
    return i >= 0 && i < FX_NPARAMS ? &fx_p[i].ui : 0;
}

int fxbus_busy(const fxbus_t *f) { return (f->byd && f->gd > 0.0f) || (f->byc && f->gc > 0.0f); }

int fxbus_get(const fxbus_t *f, int i)
{
    return i >= 0 && i < FX_NPARAMS ? f->pots[i] : 0;
}

static void fx_retime(fxbus_t *f)
{
    int32_t i = f->dl_div;
    if (i < 0) i = 0;
    if (i > 12) i = 12;
    const float bpm = f->bpm > 20.0f ? f->bpm : 120.0f;
    float ms = fx_beats[i] * 60000.0f / bpm;
    const float max_ms = (float)(f->dlen - 256) / D9_SR * 1000.0f;
    while (ms > max_ms)                 /* longer than the line (1/2. under 90 BPM): half of it, */
        ms *= 0.5f;                     /* which is still on the beat; cutting it short is not */
    f->dl_time_ms = ms;
}

static void fx_comp_prep(fxbus_t *f)
{
    const float a = f->comp;
    const float ratio = 2.0f + 3.0f * a;
    f->c_thr = 10.0f - 18.0f * a;
    f->c_slope = 1.0f - 1.0f / ratio;
    f->c_makeup = a * 2.2f + a * a * 6.6f;
}

static void fx_apply(fxbus_t *f, int i, float v)
{
    switch (i) {
    case FX_VOLUME: f->volume = v; break;
    case FX_DIST: f->dist_mode = (int32_t)v; break;
    case FX_DRIVE: f->drive = v; break;
    case FX_COMP: f->comp = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); fx_comp_prep(f); break;
    case FX_RV_DECAY: f->rv_decay = v; fx_space_prep(f); break;
    case FX_RV_TONE: f->rv_tone = v; break;
    case FX_RV_HPF: d9_biquad_set(&f->rv_hp, D9_HP, v, 0.7071f); break;
    case FX_RV_LEVEL: f->rv_level = v; break;
    case FX_DL_TIME: f->dl_div = (int32_t)v; fx_retime(f); break;
    case FX_DL_FDBK: f->dl_fdbk = v; break;
    case FX_DL_TONE: f->dl_tone = v; break;
    case FX_DL_LEVEL: f->dl_level = v; break;
    case FX_DL_HPF: d9_biquad_set(&f->dl_hp, D9_HP, v, 0.7071f); break;
    case FX_DL_TYPE: f->dl_type = (int32_t)v; break;
    case FX_DL_WEAR: f->wear = v; break;
    case FX_DL_PING: f->dl_ping = (int32_t)v; break;
    default: break;
    }
    if (i == FX_DIST || i == FX_DRIVE)
        d9_shape_prep(&f->shape, f->drive, f->dist_mode - 1);
}

void fxbus_set(fxbus_t *f, int i, int value)
{
    if (i < 0 || i >= FX_NPARAMS)
        return;
    const fx_pspec_t *s = &fx_p[i];
    if (i == FX_DIST) f->byd = value < 0;
    if (i == FX_COMP) f->byc = value < 0;
    if ((i == FX_DIST || i == FX_COMP) && value < 0) value = -value;   /* bypassed: the amount stays */
    if (value < 0) value = 0;
    if (value > s->ui.max) value = s->ui.max;
    f->pots[i] = (uint8_t)value;
    float v;
    if (s->curve == CV_EXP)
        v = x0x_pot_exp[s->exp][value];
    else if (s->curve == CV_SW)
        v = (float)value;
    else
        v = s->lo + (s->hi - s->lo) * ((float)value / 127.0f);
    fx_apply(f, i, v);
}

#if WT_NODRUMS
void fxbus_mod(fxbus_t *f, int i, float pot)
{
    if (i < 0 || i >= FX_NPARAMS) return;
    const fx_pspec_t *s = &fx_p[i];
    if (s->curve == CV_SW) return;
    if (!(pot > 0.0f)) pot = 0.0f;                     /* also a NaN */
    if (pot > (float)s->ui.max) pot = (float)s->ui.max;
    float v;
    if (s->curve == CV_EXP) {
        int k = (int)pot;
        float fr = pot - (float)k;
        if (k >= 127) { k = 126; fr = 1.0f; }
        v = x0x_pot_exp[s->exp][k] + (x0x_pot_exp[s->exp][k + 1] - x0x_pot_exp[s->exp][k]) * fr;
    } else
        v = s->lo + (s->hi - s->lo) * (pot / 127.0f);
    fx_apply(f, i, v);
}
#endif

void fxbus_set_bpm(fxbus_t *f, float bpm)
{
    if (bpm > 20.0f && bpm != f->bpm) {
        f->bpm = bpm;
        fx_retime(f);
    }
}

void fxbus_init(fxbus_t *f, int16_t *dly_buf, int dly_len)
{
    uint8_t *p = (uint8_t *)f;
    for (unsigned i = 0; i < sizeof(*f); ++i)
        p[i] = 0;
    for (int i = 0; i < dly_len; ++i)
        dly_buf[i] = 0;
#if WT_NODRUMS && defined(WT_DEVICE)
    f->comb = rv_comb;
    f->ap = rv_ap;
    f->apr = rv_apr;
    for (int i = 0; i < FX_RV_COMB_TOTAL; ++i) rv_comb[i] = 0;
    for (int i = 0; i < FX_RV_AP_TOTAL; ++i) rv_ap[i] = 0.0f;
    for (int i = 0; i < FX_RV_APR_TOTAL; ++i) rv_apr[i] = 0.0f;
#endif
    f->dbuf = dly_buf;
    f->dlen = dly_len;
    f->gd = f->gc = -1.0f;

    f->rv_decay = 0.62f; f->rv_tone = 0.45f; f->rv_level = 0.8f;
    d9_biquad_set(&f->rv_hp, D9_HP, 150.0f, 0.7071f);
    f->rv_quiet = FX_RV_QUIET;
#if WT_NODRUMS && defined(WT_DEVICE)
    f->rv_pre = rv_pre;
    for (int i = 0; i < FX_RV_PRE_LEN; ++i) rv_pre[i] = 0;
#else
    f->rv_pre = f->rv_pre_buf;
#endif
#if WT_NODRUMS
#if defined(WT_DEVICE)
    f->pl_buf = rv_pl;
#else
    f->pl_buf = f->pl_mem;
#endif
    f->hc_on = 0; f->hc_open = 1; f->hc_a = f->hc_at = 1.0f;
    f->hc_y[0][0] = f->hc_y[0][1] = f->hc_y[1][0] = f->hc_y[1][1] = 0.0f;
#endif
    for (int c = 0; c < 4; ++c) f->rv_len[c] = fx_cl[c];
    f->rv_qmax = FX_RV_QUIET;

    f->dl_div = 7;
    f->bpm = 120.0f;
    f->dl_fdbk = 0.35f; f->dl_tone = 0.4f; f->dl_level = 0.8f;
    fx_retime(f);
    f->dcur = f->dl_time_ms * 0.001f * D9_SR;
    d9_biquad_set(&f->dl_hp, D9_HP, 150.0f, 0.7071f);
    f->dl_quiet = dly_len;
    f->dl_type = 0;
    f->wear = 64.0f / 127.0f;

    f->comp = 0.0f;
    f->drive = 2.0f;
    f->dist_mode = 0;
    f->volume = 0.35f;
    d9_shape_prep(&f->shape, f->drive, -1);
    fx_comp_prep(f);
    f->c_drel = d9_exp_small(-1.0f / (0.035f * D9_SR));
    f->c_atk = d9_exp_small(-1.0f / (0.003f * D9_SR));
    f->c_rel = d9_exp_small(-1.0f / (0.120f * D9_SR));

    for (int i = 0; i < FX_NPARAMS; ++i)
        f->pots[i] = fx_p[i].ui.def;
}

/* ===================================================================== */
/* Reverb (er99_verb_tick), adds its return into out                      */
/* ===================================================================== */
/* WT-2 low cut: Hz of the wet high-pass, or 0 when the stored word is off (the filter is not run). */
int wt_rv_lcut_hz(int raw)
{
    static uint16_t tab[WT_RV_LCUT_SPAN];
    static int ready;
    int t;
    if (!ready) {
        ready = 1;
        for (t = 0; t < WT_RV_LCUT_SPAN; t++) {
            float hz = 20.0f * fm_expf((float)t * (3.91202300543f / 127.0f));   /* 20 Hz * 50^(t/127) -> 1 kHz */
            int h = (int)(hz + 0.5f);
            if (t == WT_RV_LCUT_SPAN - 1) h = 1000;
            if (h < 20) h = 20;
            if (h > 1000) h = 1000;
            tab[t] = (uint16_t)h;
        }
    }
    t = raw - (WT_RV_LCUT_OFF + 1);
    if (t < 0 || t >= WT_RV_LCUT_SPAN) return 0;
    return tab[t];
}

void fxbus_set_lcut(fxbus_t *f, int raw)
{
    int hz = wt_rv_lcut_hz(raw);
    if (!hz) { f->rv_lc_on = 0; f->rv_lc_hz = 0.0f; return; }
    if ((int)f->rv_lc_hz != hz) {
        d9_biquad_set(&f->rv_lc[0], D9_HP, (float)hz, 0.7071f);
        d9_biquad_set(&f->rv_lc[1], D9_HP, (float)hz, 0.7071f);
        if (f->rv_lc_hz == 0.0f) { d9_biquad_reset(&f->rv_lc[0]); d9_biquad_reset(&f->rv_lc[1]); }
        f->rv_lc_hz = (float)hz;
    }
    f->rv_lc_on = 1;
}

/* the wet high-pass still has a tail after the lines have gone quiet. Off: nothing is added. */
static void rv_lc_drain(fxbus_t *f, float *out, float *out_r, int n)
{
    int i;
    if (!f->rv_lc_on) return;
    for (i = 0; i < n; ++i) {
        out[i] += d9_biquad_tick(&f->rv_lc[0], 0.0f);
        if (out_r) out_r[i] += d9_biquad_tick(&f->rv_lc[1], 0.0f);
    }
}

#if WT_NODRUMS
/* WT-2 rc15 PRE-DELAY (an addition to X0X / 9W9). See wt_fx.h. Half-rate samples: ms x 22.05. */
#define PL_MIN 2.0f                       /* the shortest read-back (half samples): it never reads a slot not yet written */
void fxbus_set_predelay(fxbus_t *f, int ms)
{
    if (ms < 0) ms = 0;
    if (ms > 200) ms = 200;
    if (ms && !f->pl_on) {                /* coming into the path: an empty line, the read point at the start of it */
        for (int i = 0; i < FX_PL_LEN; ++i) f->pl_buf[i] = 0;
        f->pl_w = 0; f->pl_ph = 0; f->pl_acc = 0.0f; f->pl_quiet = 0; f->pl_d = PL_MIN; f->pl_on = 1;
    }
    f->pl_tgt = (float)ms * (D9_SR * 0.0005f);
}
static void fx_predelay(fxbus_t *f, const float *in, float *out, int n)
{
    int16_t *buf = f->pl_buf;
    const float tgt = f->pl_tgt > PL_MIN ? f->pl_tgt : PL_MIN;
    int32_t w = f->pl_w, ph = f->pl_ph, quiet = f->pl_quiet;
    float acc = f->pl_acc, d = f->pl_d;
    for (int i = 0; i < n; ++i) {
        const float x = in[i];
        quiet = x == 0.0f ? quiet + 1 : 0;
        if (quiet > 2 * FX_PL_LEN + 8) {  /* the line is all zeros: nothing to read */
            out[i] = 0.0f; d = tgt; acc = 0.0f;
            continue;
        }
        if (!ph) { acc = x; ph = 1; }
        else {
            int32_t k = (int32_t)((acc + x) * 1024.0f);   /* the pair's mean, 12 bits like the space's pre-delay */
            if (k > 32767) k = 32767;
            if (k < -32767) k = -32767;
            buf[w] = (int16_t)k;
            w = w + 1 >= FX_PL_LEN ? 0 : w + 1;
            ph = 0;
        }
        d += (tgt - d) * 0.0008f;
        float rp = (float)w - 1.0f + 0.5f * (float)ph - d;
        while (rp < 0.0f) rp += (float)FX_PL_LEN;
        int32_t i0 = (int32_t)rp;
        const float fr = rp - (float)i0;
        if (i0 >= FX_PL_LEN) i0 -= FX_PL_LEN;
        const int32_t i1 = i0 + 1 >= FX_PL_LEN ? 0 : i0 + 1;
        const float b0 = (float)buf[i0], b1 = (float)buf[i1];
        out[i] = (b0 + (b1 - b0) * fr) * (1.0f / 2048.0f);
    }
    f->pl_w = w; f->pl_ph = ph; f->pl_quiet = quiet; f->pl_acc = acc; f->pl_d = d;
    if (f->pl_tgt <= 0.0f && d - PL_MIN < 0.01f) f->pl_on = 0;   /* back to 0 ms and settled: out of the path */
}
/* the reverb's input: through the pre-delay while it is on (in chunks: no big stack buffer in the audio code) */
static void fx_reverb(fxbus_t *f, const float *in, float *out, float *out_r, int n);
static void fx_reverb_pd(fxbus_t *f, const float *in, float *out, float *out_r, int n)
{
    if (!f->pl_on) { fx_reverb(f, in, out, out_r, n); return; }
    float t[64];
    for (int o = 0; o < n; o += 64) {
        const int m = n - o < 64 ? n - o : 64;
        fx_predelay(f, in + o, t, m);
        fx_reverb(f, t, out + o, out_r ? out_r + o : 0, m);
    }
}
/* WT-2 rc16 HI CUT (an addition to X0X / 9W9). 1 kHz x 18^((127 - hc) / 126): hc 127 = 1 kHz, hc 1 = 18 kHz. */
int fxbus_rv_hc_hz(int hc)
{
    if (hc <= 0) return 0;
    if (hc > WT_RV_HC_MAX) hc = WT_RV_HC_MAX;
    return (int)(1000.0f * fm_expf((float)(WT_RV_HC_MAX - hc) * (2.89037175790f / 126.0f)) + 0.5f);
}
#define HC_GLIDE 0.0015f                  /* the coefficient's glide per sample: ~15 ms */
#define HC_DONE 0.9999f                   /* open and this close to y = x (within -80 dB at the top): out of the path */
void fxbus_set_hicut(fxbus_t *f, int hc)
{
    if (hc <= 0) { f->hc_open = 1; f->hc_at = 1.0f; return; }
    if (!f->hc_on) {                      /* coming into the path at y = x: the first sample out is the return itself */
        f->hc_y[0][0] = f->hc_y[0][1] = f->hc_y[1][0] = f->hc_y[1][1] = 0.0f;
        f->hc_a = 1.0f; f->hc_on = 1;
    }
    f->hc_open = 0;
    f->hc_at = 1.0f - fm_expf(-6.28318531f * (float)fxbus_rv_hc_hz(hc) / D9_SR);   /* one-pole y += a (x - y) */
}
/* the reverb's return: through HI CUT while it is on (in chunks: no big stack buffer in the audio code) */
static void fx_reverb_pl(fxbus_t *f, const float *in, float *out, float *out_r, int n)
{
    if (!f->hc_on) { fx_reverb_pd(f, in, out, out_r, n); return; }
    float wl[32], wr[32];
    float a = f->hc_a, at = f->hc_at;
    float l1 = f->hc_y[0][0], l2 = f->hc_y[0][1], r1 = f->hc_y[1][0], r2 = f->hc_y[1][1];
    for (int o = 0; o < n; o += 32) {
        const int m = n - o < 32 ? n - o : 32;
        for (int i = 0; i < m; ++i) wl[i] = wr[i] = 0.0f;
        fx_reverb_pd(f, in + o, wl, out_r ? wr : 0, m);
        for (int i = 0; i < m; ++i) {
            a += (at - a) * HC_GLIDE;
            l1 += a * (wl[i] - l1); l2 += a * (l1 - l2);
            out[o + i] += l2;
            if (out_r) { r1 += a * (wr[i] - r1); r2 += a * (r1 - r2); out_r[o + i] += r2; }
        }
    }
    f->hc_a = a; f->hc_y[0][0] = l1; f->hc_y[0][1] = l2; f->hc_y[1][0] = r1; f->hc_y[1][1] = r2;
    if (f->hc_open && a >= HC_DONE) f->hc_on = 0;   /* open and settled: the return goes straight in again */
}
#else
#define fx_reverb_pl fx_reverb
#endif
#if WT_NODRUMS
int fxbus_hpf_hz(int pot)
{
    if (pot < 0) pot = 0;
    if (pot > 127) pot = 127;
    return (int)(x0x_pot_exp[WT_EXP_FX_HPF][pot] + 0.5f);
}
int fxbus_dl_tone_hz(int pot, int tape, int wear)
{
    if (pot < 0) pot = 0;
    if (pot > 127) pot = 127;
    float tc = 0.06f + ((float)pot / 127.0f) * 0.6f;                      /* fx_delay's loop coefficient */
    if (tape) tc *= 0.6f - 0.3f * ((float)(wear < 0 ? 0 : wear > 127 ? 127 : wear) / 127.0f);
    /* a one-pole y += (x - y) tc: -3 dB near fs / (2 pi) x -ln(1 - tc) */
    return (int)(-(D9_SR / 6.2831853f) * 0.69314718f * fm_log2f(1.0f - tc) + 0.5f);
}
#endif

/* WT-2 spaces (modified from er99_verb_tick): the same lines, the space's taps, feedback, pre-delay, diffusion and width */
static void fx_reverb_space(fxbus_t *f, const float *in, float *out, float *out_r, int n)
{
    if (f->rv_quiet >= f->rv_qmax) {
        int any = 0;
        for (int i = 0; i < n; ++i)
            any |= in[i] != 0.0f;
        if (!any) {
            rv_lc_drain(f, out, out_r, n);
            return;
        }
    }
    float damp = 0.75f - f->rv_tone * 0.55f + f->rv_damp;
    if (damp < 0.0f) damp = 0.0f;
    if (damp > 0.95f) damp = 0.95f;
    const float lvl = f->rv_level, apg = f->rv_apg;
    const float wm = 0.5f * lvl, ws = 0.5f * lvl * f->rv_width;
    int16_t *cb[4];
    cb[0] = f->comb;
    cb[1] = cb[0] + fx_cl[0];
    cb[2] = cb[1] + fx_cl[1];
    cb[3] = cb[2] + fx_cl[2];
    float *ab0 = f->ap, *ab1 = f->ap + fx_al[0];
    float *ar0 = f->apr, *ar1 = f->apr + fx_alr[0];
    int16_t *pre = f->rv_pre;
    const int32_t pd = f->rv_pre_d;
    int32_t quiet = f->rv_quiet, pw = f->rv_pre_w;
    /* the loop state in locals (the classic loop's cost budget) */
    int32_t pos[4], len[4], ap0 = f->apos[0], ap1 = f->apos[1], apr0 = f->aposr[0], apr1 = f->aposr[1];
    float g[4], dm[4];
    for (int c = 0; c < 4; ++c) { pos[c] = f->cpos[c]; len[c] = f->rv_len[c]; g[c] = f->rv_g[c]; dm[c] = f->cdmp[c]; }
    const float wl = wm + ws, wr_ = wm - ws;     /* mid / side folded into two gains */
    for (int i = 0; i < n; ++i) {
        float x = d9_biquad_tick(&f->rv_hp, in[i]);
        int32_t wr = 0;
        if (pd) {                                   /* pre-delay, 12 bits like the combs */
            int32_t k = (int32_t)(x * 2048.0f);
            if (k > 32767) k = 32767;
            if (k < -32767) k = -32767;
            pre[pw] = (int16_t)k;
            int32_t rp = pw - pd; if (rp < 0) rp += FX_RV_PRE_LEN;
            x = (float)pre[rp] * (1.0f / 2048.0f);
            wr |= pre[rp];
            pw = pw + 1 >= FX_RV_PRE_LEN ? 0 : pw + 1;
        }
        float acc = 0.0f, acc_r = 0.0f;
        for (int c = 0; c < 4; ++c) {
            int16_t *b = cb[c];
            const int32_t p = pos[c];
            const float y = (float)b[p] * (1.0f / 2048.0f);
            acc += y;
            acc_r += (c & 1) ? -y : y;
            dm[c] = y + (dm[c] - y) * damp;
            /* rounded while it is audible (truncation would eat the long tails), truncated near zero so the tail still ends */
            const float v = (x + dm[c] * g[c]) * 2048.0f;
            union { float f; int32_t i; } u = { v + 12582912.0f };          /* 1.5 * 2^23: rounds v to the nearest integer */
            int32_t k = u.i - 0x4b400000;                                     /* the same exponent: the bits minus 1.5 * 2^23's are the integer */
            k -= (uint32_t)(k + 2) <= 4u ? (k > 0) - (k < 0) : 0;            /* near zero, one step toward it: no limit cycle */
            if (k > 32767) k = 32767;
            if (k < -32767) k = -32767;
            b[p] = (int16_t)k;
            wr |= k;
            pos[c] = p + 1 >= len[c] ? 0 : p + 1;
        }
        float y = acc * 0.25f;
        {
            const int32_t p = ap0;
            const float bo = ab0[p];
            ab0[p] = y + bo * apg;
            y = bo - y * apg;
            ap0 = p + 1 >= fx_al[0] ? 0 : p + 1;
        }
        {
            const int32_t p = ap1;
            const float bo = ab1[p];
            ab1[p] = y + bo * apg;
            y = bo - y * apg;
            ap1 = p + 1 >= fx_al[1] ? 0 : p + 1;
        }
        if (out_r) {
            float yr = acc_r * 0.25f;
            int32_t p = apr0;
            float bo = ar0[p];
            ar0[p] = yr + bo * apg;
            yr = bo - yr * apg;
            apr0 = p + 1 >= fx_alr[0] ? 0 : p + 1;
            p = apr1;
            bo = ar1[p];
            ar1[p] = yr + bo * apg;
            yr = bo - yr * apg;
            apr1 = p + 1 >= fx_alr[1] ? 0 : p + 1;
            if (f->rv_lc_on) {                        /* high-pass on the wet return; off, the two adds below are unchanged */
                out[i] += d9_biquad_tick(&f->rv_lc[0], y * wl + yr * wr_);
                out_r[i] += d9_biquad_tick(&f->rv_lc[1], yr * wl + y * wr_);
            } else {
                out[i] += y * wl + yr * wr_;         /* mid / side: the space's width */
                out_r[i] += yr * wl + y * wr_;
            }
        } else if (f->rv_lc_on)
            out[i] += d9_biquad_tick(&f->rv_lc[0], y * lvl);
        else
            out[i] += y * lvl;
        quiet = (wr == 0 && in[i] == 0.0f) ? quiet + 1 : 0;
    }
    f->rv_quiet = quiet;
    f->rv_pre_w = pw;
    for (int c = 0; c < 4; ++c) { f->cpos[c] = pos[c]; f->cdmp[c] = dm[c]; }
    f->apos[0] = ap0; f->apos[1] = ap1; f->aposr[0] = apr0; f->aposr[1] = apr1;
}

static void fx_reverb(fxbus_t *f, const float *in, float *out, float *out_r, int n)
{
    if (f->rv_space) { fx_reverb_space(f, in, out, out_r, n); return; }
    if (f->rv_quiet >= FX_RV_QUIET) {
        int any = 0;
        for (int i = 0; i < n; ++i)
            any |= in[i] != 0.0f;
        if (!any) {
            rv_lc_drain(f, out, out_r, n);  /* silent in, silent lines: 0 out (the low cut may still be ringing) */
            return;
        }
    }
    const float damp = 0.75f - f->rv_tone * 0.55f;
    const float fb = f->rv_decay;
    const float lvl = f->rv_level;
    int16_t *cb[4];
    cb[0] = f->comb;
    cb[1] = cb[0] + fx_cl[0];
    cb[2] = cb[1] + fx_cl[1];
    cb[3] = cb[2] + fx_cl[2];
    float *ab0 = f->ap, *ab1 = f->ap + fx_al[0];
    float *ar0 = f->apr, *ar1 = f->apr + fx_alr[0];
    int32_t quiet = f->rv_quiet;
    for (int i = 0; i < n; ++i) {
        const float x = d9_biquad_tick(&f->rv_hp, in[i]);
        float acc = 0.0f, acc_r = 0.0f;
        int32_t wr = 0;
        for (int c = 0; c < 4; ++c) {
            int16_t *b = cb[c];
            const int32_t p = f->cpos[c];
            const float y = (float)b[p] * (1.0f / 2048.0f);
            acc += y;
            acc_r += (c & 1) ? -y : y;
            f->cdmp[c] = y + (f->cdmp[c] - y) * damp;
            /* the loop runs at 12 bits, truncated toward zero (no DC) */
            int32_t k = (int32_t)((x + f->cdmp[c] * fb) * 2048.0f);
            if (k > 32767) k = 32767;
            if (k < -32767) k = -32767;
            b[p] = (int16_t)k;
            wr |= k;
            f->cpos[c] = p + 1 >= fx_cl[c] ? 0 : p + 1;
        }
        float y = acc * 0.25f;
        {
            const int32_t p = f->apos[0];
            const float bo = ab0[p];
            ab0[p] = y + bo * 0.5f;
            y = bo - y * 0.5f;
            f->apos[0] = p + 1 >= fx_al[0] ? 0 : p + 1;
        }
        {
            const int32_t p = f->apos[1];
            const float bo = ab1[p];
            ab1[p] = y + bo * 0.5f;
            y = bo - y * 0.5f;
            f->apos[1] = p + 1 >= fx_al[1] ? 0 : p + 1;
        }
        if (f->rv_lc_on) out[i] += d9_biquad_tick(&f->rv_lc[0], y * lvl);
        else out[i] += y * lvl;
        if (out_r) {                        /* the right: the combs, alternate signs, its own allpasses */
            float yr = acc_r * 0.25f;
            int32_t p = f->aposr[0];
            float bo = ar0[p];
            ar0[p] = yr + bo * 0.5f;
            yr = bo - yr * 0.5f;
            f->aposr[0] = p + 1 >= fx_alr[0] ? 0 : p + 1;
            p = f->aposr[1];
            bo = ar1[p];
            ar1[p] = yr + bo * 0.5f;
            yr = bo - yr * 0.5f;
            f->aposr[1] = p + 1 >= fx_alr[1] ? 0 : p + 1;
            if (f->rv_lc_on) out_r[i] += d9_biquad_tick(&f->rv_lc[1], yr * lvl);
            else out_r[i] += yr * lvl;
        }
        quiet = (wr == 0 && in[i] == 0.0f) ? quiet + 1 : 0;
    }
    f->rv_quiet = quiet;
}

/* ===================================================================== */
/* Delay (er99_dly_tick), adds its return into out                        */
/* ===================================================================== */
static inline float fx_psin(uint32_t ph)                 /* parabolic sine of a turn */
{
    const float x = (float)(int32_t)ph * (1.0f / 2147483648.0f);
    return 4.0f * x * (1.0f - fm_fabsf(x));
}

/* the line at d samples behind w, interpolated (X0X: the ping-pong tap) */
static inline float dl_tap(const int16_t *buf, int32_t len, float flen, int32_t w, float d)
{
    float rp = (float)w - d;
    while (rp < 0.0f) rp += flen;
    int32_t i0 = (int32_t)rp;
    const float fr = rp - (float)i0;
    if (i0 >= len) i0 -= len;
    const int32_t i1 = i0 + 1 >= len ? 0 : i0 + 1;
    const float b0 = (float)buf[i0] * (1.0f / 2048.0f), b1 = (float)buf[i1] * (1.0f / 2048.0f);
    return b0 + (b1 - b0) * fr;
}

/* out_r 0: 9W9's mono delay. Else both sides get the echo, or with PING the left reads at the time and
 * the right at twice it, the loop fed from the right: echoes alternate L R L R, one time apart. The
 * line holds both, so PING needs twice the time to fit (a 2 s line: 1 s); past that it plays centred. */
static void fx_delay(fxbus_t *f, const float *in, float *out, float *out_r, int n)
{
    const float target = f->dl_time_ms * 0.001f * D9_SR;
    const int32_t len = f->dlen;
    const int tape = f->dl_type == 1;
    if (f->dl_quiet >= len) {
        int any = 0;
        for (int i = 0; i < n; ++i)
            any |= in[i] != 0.0f;
        if (!any) {
            /* the line is all zeros: nothing to read, but time moves on */
            f->w = (f->w + n) % len;
            /* the time slew, sample by sample as 9W9 runs it: in float it stalls
             * ~1 sample short of the target (the step rounds away), and that
             * stalled value is where 9W9's echoes land. It stops at once
             * when it has stalled, so an idle line costs nothing. */
            {
                float dc = f->dcur;
                for (int i = 0; i < n; ++i) {
                    const float nd = dc + (target - dc) * 0.0008f;
                    if (nd == dc)
                        break;
                    dc = nd;
                }
                f->dcur = dc;
            }
            f->wow_ph += d9_inc(0.5f) * (uint32_t)n;
            f->flut_ph += d9_inc(6.1f) * (uint32_t)n;
            return;
        }
    }
    int16_t *buf = f->dbuf;
    const float flen = (float)len;
    const int ping = out_r && f->dl_ping && 2.0f * fm_maxf(f->dcur, target) + 4.0f < flen;
    const float lvl = f->dl_level;
    int32_t quiet = f->dl_quiet;
    int32_t w = f->w;
    float dcur = f->dcur, lp = f->lp;

    if (!tape) {
        const float fdbk = f->dl_fdbk;
        const float tc = 0.06f + f->dl_tone * 0.6f;
        for (int i = 0; i < n; ++i) {
            const float x = d9_biquad_tick(&f->dl_hp, in[i]);
            dcur += (target - dcur) * 0.0008f;
            float rp = (float)w - dcur;
            while (rp < 0.0f) rp += flen;
            int32_t i0 = (int32_t)rp;
            const float fr = rp - (float)i0;
            if (i0 >= len) i0 -= len;
            const int32_t i1 = i0 + 1 >= len ? 0 : i0 + 1;
            const float b0 = (float)buf[i0] * (1.0f / 2048.0f), b1 = (float)buf[i1] * (1.0f / 2048.0f);
            const float y = b0 + (b1 - b0) * fr;
            const float y2 = ping ? dl_tap(buf, len, flen, w, 2.0f * dcur) : y;
            lp += (y2 * fdbk - lp) * tc;
            if (fm_fabsf(lp) < 1e-20f) lp = 0.0f;
            int32_t k = (int32_t)((x + lp) * 2048.0f);       /* 12-bit, toward zero */
            if (k > 32767) k = 32767;
            if (k < -32767) k = -32767;
            buf[w] = (int16_t)k;
            if (++w >= len) w = 0;
            out[i] += y * lvl;
            if (out_r)
                out_r[i] += y2 * lvl;
            quiet = (k == 0 && in[i] == 0.0f) ? quiet + 1 : 0;
        }
    } else {
        /* TAPE: wow (0.5 Hz) and flutter (6.1 Hz) on the read, a darker loop,
         * saturation and a 30 Hz DC block inside it, feedback up to 1.15 */
        const float wear = f->wear;
        const float depth = 0.1f + 1.9f * wear;                  /* x nominal; 1 at wear ~0.5 */
        const float wow_a = 1.5f * D9_MS * depth, flut_a = 0.15f * D9_MS * depth;
        const uint32_t wow_i = d9_inc(0.5f), flut_i = d9_inc(6.1f);
        const float fdbk = f->dl_fdbk * (1.15f / 0.85f);
        const float tc = (0.06f + f->dl_tone * 0.6f) * (0.6f - 0.3f * wear);
        const float g = 1.0f + 1.5f * wear, inv_g = 1.0f / g;
        uint32_t wp = f->wow_ph, fp = f->flut_ph;
        float hp = f->tape_hp;
        for (int i = 0; i < n; ++i) {
            const float x = d9_biquad_tick(&f->dl_hp, in[i]);
            dcur += (target - dcur) * 0.0008f;
            wp += wow_i;
            fp += flut_i;
            const float dmod = dcur + wow_a * fx_psin(wp) + flut_a * fx_psin(fp);
            float rp = (float)w - dmod;
            while (rp < 0.0f) rp += flen;
            int32_t i0 = (int32_t)rp;
            const float fr = rp - (float)i0;
            if (i0 >= len) i0 -= len;
            const int32_t i1 = i0 + 1 >= len ? 0 : i0 + 1;
            const float b0 = (float)buf[i0] * (1.0f / 2048.0f), b1 = (float)buf[i1] * (1.0f / 2048.0f);
            const float y = b0 + (b1 - b0) * fr;
            const float y2 = ping ? dl_tap(buf, len, flen, w, 2.0f * dmod) : y;
            lp += (y2 * fdbk - lp) * tc;
            if (fm_fabsf(lp) < 1e-20f) lp = 0.0f;
            float s = d9_tanh(lp * g) * inv_g;                   /* tape saturation holds the loop */
            hp += (s - hp) * 0.0042725f;                          /* 30 Hz: no DC latch-up past unity */
            s -= hp;
            int32_t k = (int32_t)((x + s) * 2048.0f);
            if (k > 32767) k = 32767;
            if (k < -32767) k = -32767;
            buf[w] = (int16_t)k;
            if (++w >= len) w = 0;
            out[i] += y * lvl;
            if (out_r)
                out_r[i] += y2 * lvl;
            quiet = (k == 0 && in[i] == 0.0f) ? quiet + 1 : 0;
        }
        f->wow_ph = wp;
        f->flut_ph = fp;
        f->tape_hp = fm_flush(hp);
    }
    f->w = w;
    f->dcur = dcur;
    f->lp = lp;
    f->dl_quiet = quiet;
}

/* ===================================================================== */
/* Master: distortion, glue (master_glue), volume                         */
/* ===================================================================== */
void fxbus_process(fxbus_t *f, const float *dry, const float *rev, const float *dly, float *out, int n)
{
    if (n > 256)
        n = 256;
    for (int i = 0; i < n; ++i)
        out[i] = dry[i];
    fx_reverb_pl(f, rev, out, 0, n);
    fx_delay(f, dly, out, 0, n);

    if (f->dist_mode >= 1) {
        const float k = f->drive;
#if WT_NODRUMS
        if (f->dist_dry > 0.0f) {          /* card #1689: wet/dry */
            const float m = 1.0f - f->dist_dry;
            for (int i = 0; i < n; ++i) { const float x = out[i]; out[i] = x + (d9_shape(&f->shape, x * k, f->crush_st) * 0.7f - x) * m; }
        } else
#endif
        for (int i = 0; i < n; ++i)
            out[i] = d9_shape(&f->shape, out[i] * k, f->crush_st) * 0.7f;
    }
    if (f->comp > 0.001f) {
        const float thr = f->c_thr, slope = f->c_slope, makeup = f->c_makeup;
        const float drel = f->c_drel, atk = f->c_atk, rel = f->c_rel;
        float det = f->comp_det, env = f->comp_env_db;
        for (int i = 0; i < n; ++i) {
            const float in = out[i];
            const float mag = fm_fabsf(in);
            det = mag > det ? mag : det * drel;
            const float in_db = det > 1e-9f ? 6.0205999f * fm_log2f(det) : -120.0f;
            const float over = in_db - thr;
            float gr = 0.0f;
            if (over >= 3.0f)
                gr = -over * slope;
            else if (over > -3.0f) {
                const float t = over + 3.0f;
                gr = -(t * t) * (1.0f / 12.0f) * slope;
            }
            env = gr + (env - gr) * (gr < env ? atk : rel);
#if WT_NODRUMS
            out[i] = f->comp_dry > 0.0f ? in * (1.0f + (fm_db2lin(env + makeup) - 1.0f) * (1.0f - f->comp_dry)) : in * fm_db2lin(env + makeup);   /* card #1689 */
#else
            out[i] = in * fm_db2lin(env + makeup);
#endif
        }
        f->comp_det = det;
        f->comp_env_db = env;
    }
    const float vol = f->volume;
    for (int i = 0; i < n; ++i)
        out[i] *= vol;
}

/* X0X stereo: 9W9's chain on L and R. The distortion runs on each side; the glue compressor reads
 * the louder side and moves both together, so the image holds */
void fxbus_process_st(fxbus_t *f, const float *dry_l, const float *dry_r, const float *rev, const float *dly,
                      float *out_l, float *out_r, int n)
{
    if (n > 256)
        n = 256;
    for (int i = 0; i < n; ++i) {
        out_l[i] = dry_l[i];
        out_r[i] = dry_r[i];
    }
    fx_reverb_pl(f, rev, out_l, out_r, n);
    fx_delay(f, dly, out_l, out_r, n);
    if (f->dist_mode >= 1) {
        /* WT-2 (modified from X0X / 9W9): bypass and onset fade. The drive's small-signal gain turns a slow attack out of
         * silence into a step (the same click as the synth's own distortion), so after FX_DQ_HOLD samples below about -60 dB
         * the stage fades to the dry signal and fades back in when sound returns. Bypassed (negative FX_DIST) it fades out
         * over 10 ms. Playing and on, gd stays 1: the old loop exactly. */
        const float k = f->drive;
        float pk = 0.0f, g = f->gd;
        int tgt;
        for (int i = 0; i < n; ++i) {
            const float a = fm_fabsf(out_l[i]), b = fm_fabsf(out_r[i]);
            if (a > pk) pk = a;
            if (b > pk) pk = b;
        }
        if (pk >= 0.001f) f->dq = 0;
        else if (f->dq < 2205) f->dq += n;
        tgt = !f->byd && f->dq < 2205;
        if (g < 0.0f) g = tgt ? 1.0f : 0.0f;
#if WT_NODRUMS
        if (g == 1.0f && tgt && f->dist_dry <= 0.0f && f->dist_dry_cur <= 0.0f) {
#else
        if (g == 1.0f && tgt) {
#endif
            for (int i = 0; i < n; ++i) {
                out_l[i] = d9_shape(&f->shape, out_l[i] * k, f->crush_st) * 0.7f;
                out_r[i] = d9_shape(&f->shape, out_r[i] * k, f->crush_str) * 0.7f;
            }
        } else if (g > 0.0f || tgt) {
            const float st = f->byd ? 1.0f / 441.0f : 1.0f / 882.0f;
#if WT_NODRUMS
            const float dd0 = f->dist_dry_cur, ddk = (f->dist_dry - dd0) / (float)n;      /* card #1689, rc32: the dry share, ramped over the chunk from where the last one ended (steady: as it was) */
#endif
            for (int i = 0; i < n; ++i) {
                const float xl = out_l[i], xr = out_r[i];
                const float yl = d9_shape(&f->shape, xl * k, f->crush_st) * 0.7f;
                const float yr = d9_shape(&f->shape, xr * k, f->crush_str) * 0.7f;
                g += tgt ? st : -st;
                g = g > 1.0f ? 1.0f : g < 0.0f ? 0.0f : g;
#if WT_NODRUMS
                {   const float wm = 1.0f - (dd0 + ddk * (float)(i + 1));
                    out_l[i] = xl + (yl - xl) * (wm < 1.0f ? g * wm : g);
                    out_r[i] = xr + (yr - xr) * (wm < 1.0f ? g * wm : g);
                }
#else
                out_l[i] = xl + (yl - xl) * g;
                out_r[i] = xr + (yr - xr) * g;
#endif
            }
        }
        f->gd = g;
    } else
        f->gd = 0.0f, f->dq = 0;          /* switched on later: fades in */
#if WT_NODRUMS
    f->dist_dry_cur = f->dist_dry;
#endif
    if (f->comp > 0.001f && !(f->byc && f->gc == 0.0f)) {
        float gc = f->gc;
        const int ctg = !f->byc;
#if WT_NODRUMS
        const float cd0 = f->comp_dry_cur, cdk = (f->comp_dry - cd0) / (float)n;
#endif
        if (gc < 0.0f) gc = ctg ? 1.0f : 0.0f;
        const float thr = f->c_thr, slope = f->c_slope, makeup = f->c_makeup;
        const float drel = f->c_drel, atk = f->c_atk, rel = f->c_rel;
        float det = f->comp_det, env = f->comp_env_db;
        for (int i = 0; i < n; ++i) {
            const float ml = fm_fabsf(out_l[i]), mr = fm_fabsf(out_r[i]);
            const float mag = ml > mr ? ml : mr;
            det = mag > det ? mag : det * drel;
            const float in_db = det > 1e-9f ? 6.0205999f * fm_log2f(det) : -120.0f;
            const float over = in_db - thr;
            float gr = 0.0f;
            if (over >= 3.0f)
                gr = -over * slope;
            else if (over > -3.0f) {
                const float t = over + 3.0f;
                gr = -(t * t) * (1.0f / 12.0f) * slope;
            }
            env = gr + (env - gr) * (gr < env ? atk : rel);
            float g = fm_db2lin(env + makeup);
            if (gc != 1.0f || !ctg) {                           /* WT-2 bypass: the gain moves to 1 over 10 ms */
                gc += ctg ? 1.0f / 441.0f : -1.0f / 441.0f;
                gc = gc > 1.0f ? 1.0f : gc < 0.0f ? 0.0f : gc;
                g = 1.0f + (g - 1.0f) * gc;
            }
#if WT_NODRUMS
            if (f->comp_dry > 0.0f || f->comp_dry_cur > 0.0f) g = 1.0f + (g - 1.0f) * (1.0f - (cd0 + cdk * (float)(i + 1)));   /* card #1689, rc32: parallel (wet/dry), ramped over the chunk */
#endif
            out_l[i] *= g;
            out_r[i] *= g;
        }
        f->comp_det = det;
        f->comp_env_db = env;
        f->gc = gc;
    } else if (!f->byc || f->comp <= 0.001f)
        f->gc = -1.0f;                   /* not bypassed: as before */
    else
        f->gc = 0.0f;
#if WT_NODRUMS
    f->comp_dry_cur = f->comp_dry;
#endif
    const float vol = f->volume;
    for (int i = 0; i < n; ++i) {
        out_l[i] *= vol;
        out_r[i] *= vol;
    }
}
