/* SPDX-License-Identifier: GPL-3.0-only */
/* WT-1 effects (X0X's send FX and master, shared here by the synth and later the drums). A port of 9W9's
 * (GPL-3.0) send reverb, tempo-synced delay and master stage:
 *
 *   out = volume * glue( dist( dry + reverb(rev) + delay(dly) ) )
 *
 *  - Reverb: four combs + two allpasses, the comb loop quantised to 12 bits
 *    (the early-rack grain), damping in the loop, HPF on the send.
 *  - Delay: a note division of the tempo, slewed so time changes warp instead of
 *    clicking, feedback through a darkening one-pole, 12-bit write, HPF on the
 *    send. TYPE = DIGI is 9W9's delay exactly. TYPE = TAPE (an X0X addition, for
 *    the 303) reads the same line with wow and flutter, saturates inside the
 *    loop, darkens the loop further and lets feedback run slightly past unity
 *    into self-oscillation that the saturation holds; WEAR scales all of it.
 *  - Master: 9W9's seven distortion characters (or Off) and its one-knob glue
 *    compressor (hard bypass at 0), then volume.
 *
 * The delay line is int16 (9W9 writes it at 12 bits, so nothing is lost; values
 * past +-16 full scale saturate) and is passed in by the caller (.pool). The
 * reverb lines are int16 combs (also 12-bit in 9W9) and float allpasses, inside
 * the struct. Both effects go idle (no per-sample work) once their input and
 * their lines are silent.
 *
 * Modified for WT-2 (Dedrich): reverb spaces. A SPACE choice (BATHROOM .. CATHEDRAL) re-tunes the same
 * comb and allpass lines: shorter comb taps for small rooms, per-comb feedback set from a decay time,
 * stronger allpass diffusion, a 23 ms pre-delay line and a mid/side width. Space 0 (CLASSIC) is the
 * original X0X / 9W9 reverb, sample for sample.
 * A low cut (fxbus_set_lcut) is a high-pass on the wet return only. Off, the return is added exactly as before. */
#pragma once
#include <stdint.h>
#include "fx_dsp.h"

#define FX_RV_QUIET_LEN (1356 + 8192)   /* = the reverb's FX_RV_QUIET (wt_fx.c) */
#define FX_RV_COMB_TOTAL (1116 + 1188 + 1277 + 1356)
#define FX_RV_AP_TOTAL (556 + 441)
#define FX_RV_APR_TOTAL (579 + 457)   /* X0X: the right side's allpasses */
#define FX_RV_PRE_LEN 1024            /* WT-2 spaces: the pre-delay line (23 ms, int16 at 12 bits, 2 KB) */
#define FX_PL_LEN 4416                /* WT-2 PRE-DELAY: half-rate samples (200 ms = 4410) */
#define FX_RV_NSPACES 11              /* WT-2: 0 CLASSIC (the original reverb, bit-identical), 1 BATHROOM .. 10 CATHEDRAL */

enum { FX_VOLUME, FX_DIST, FX_DRIVE, FX_COMP,
       FX_RV_DECAY, FX_RV_TONE, FX_RV_HPF, FX_RV_LEVEL,
       FX_DL_TIME, FX_DL_FDBK, FX_DL_TONE, FX_DL_LEVEL,
       FX_DL_HPF, FX_DL_TYPE, FX_DL_WEAR, FX_DL_PING, FX_NPARAMS };

struct fxbus {
    /* reverb */
    float rv_decay, rv_tone, rv_level;
    d9_biquad_t rv_hp;
#if WT_NODRUMS && defined(WT_DEVICE)
    /* WT-2: these lines live in the pool (wt_fx.c), not in wt_synth_t. The 96 KB RAM is the tight region;
     * the drum machine used to occupy the pool space this takes. Pointers so f->comb[i] is unchanged. */
    int16_t *comb;
    float *ap, *apr;
#else
    int16_t rv_pre_buf[FX_RV_PRE_LEN];
    int16_t comb[FX_RV_COMB_TOTAL];
    float ap[FX_RV_AP_TOTAL];
    float apr[FX_RV_APR_TOTAL];       /* X0X stereo: the right side reads the combs with alternating
                                       * signs through its own allpasses (the left is 9W9's) */
#endif
    int32_t cpos[4], apos[2];
    float cdmp[4];
    int32_t rv_quiet;
    int32_t aposr[2];                 /* the right side's allpass positions */
    /* WT-2 reverb spaces (modified from X0X / 9W9: added for WT-2). Space 0 runs the original loop untouched. */
    int32_t rv_space;
    int32_t rv_len[4];                /* comb loop lengths in use (<= fx_cl: the same lines, shorter taps for small rooms) */
    float rv_g[4];                    /* per-comb feedback for the space's decay time */
    float rv_apg, rv_width, rv_damp;  /* allpass diffusion, stereo width, damping offset */
    int16_t *rv_pre;                  /* pre-delay line (pool on the device) */
    int32_t rv_pre_d, rv_pre_w, rv_qmax;
    /* WT-2 low cut: high-pass on the wet return. rv_lc_on == 0: the return is added exactly as before, and these are not ticked. */
    d9_biquad_t rv_lc[2];
    int32_t rv_lc_on;
    float rv_lc_hz;
#if WT_NODRUMS
    /* WT-2 rc15 (card #1058): the user's PRE-DELAY, 0..200 ms, ahead of the reverb (and of a space's own pre-delay). The line
     * runs at half rate (pairs averaged in, read back with linear interpolation: 8.8 KB, the 96 KB RAM has no room for a
     * full-rate 200 ms line and the pool none at all). pl_on == 0 (PRE-DELAY 0, settled): the stage is not in the path and the
     * reverb's input is exactly as before. The read point glides (28 ms) so a change warps instead of clicking. */
    int16_t *pl_buf;
    int32_t pl_on, pl_w, pl_ph, pl_quiet;
    float pl_acc, pl_d, pl_tgt;
#if !defined(WT_DEVICE)
    int16_t pl_mem[FX_PL_LEN];
#endif
    /* WT-2 rc16 (card #1099): HI CUT, a 12 dB/oct low-pass (two one-poles) on the reverb's wet return, after its low cut.
     * hc_on == 0 (HI CUT open, settled): not in the path, the return is added exactly as in rc15. The coefficient glides
     * (about 15 ms) towards its target; open is a coefficient of 1 (y = x), and the stage leaves the path once it is there. */
    int32_t hc_on, hc_open;
    float hc_a, hc_at, hc_y[2][2];
#endif
    /* delay */
    float dl_time_ms, dl_fdbk, dl_tone, dl_level, bpm, wear;
    int32_t dl_div, dl_type;
    d9_biquad_t dl_hp;
    int16_t *dbuf;
    int32_t dlen, w, dl_quiet;
    float dcur, lp, tape_hp;
    uint32_t wow_ph, flut_ph;
    int32_t dl_ping;                  /* X0X: ping-pong, a second tap at twice the time */
    /* master */
    float drive, volume, comp;
    int32_t dist_mode;
    d9_shape_t shape;
    float crush_st[2], crush_str[2];
    float comp_env_db, comp_det, c_thr, c_slope, c_makeup, c_drel, c_atk, c_rel;
    uint8_t pots[FX_NPARAMS];
    int active;                       /* WT-1: set by the synth while the effects run */
    /* WT-2 bypass (modified from X0X / 9W9): a negative FX_DIST / FX_COMP is that stage switched off, its amount kept.
     * gd / gc fade the stage in and out (-1 = not yet known: snaps); dq counts silence for the distortion's onset fade */
    float gd, gc;
    int32_t byd, byc, dq;
#if WT_NODRUMS
    /* WT-2 (card #1689): the distortion's and the compressor's dry share, 0..1 (0 = fully wet, the old path exactly; set by
     * wt_synth_set_xmix, not a pot, not in the patch's 206 values) */
    float dist_dry, comp_dry;
    float dist_dry_cur, comp_dry_cur;      /* rc32: what the last chunk ended with: a change of the dry share ramps over one chunk, so a Mix turned while a note sounds does not step */
#endif
};
typedef struct fxbus fxbus_t;

typedef struct {                    /* a pot's descriptor (X0X's x0x_param_t) */
    const char *name;
    uint8_t max;                    /* 127 = continuous; else a switch with max + 1 positions */
    uint8_t def;
    const char *const *names;       /* switch: max + 1 labels, else 0 */
} wt_fxp_t;
extern const char *const wt_fx_space_names[FX_RV_NSPACES];
/* WT-2: the reverb's space (0 CLASSIC .. 10 CATHEDRAL), re-derives the loop from the space and RvDec / RvTone */
void fxbus_set_space(fxbus_t *f, int space);
float fxbus_space_rt60(int space);   /* the space's nominal decay time (s) at the default RvDec, 0 for CLASSIC */
/* WT-2 reverb low cut. The stored word WT_RV_LCUT_OFF (the old FDR7 fader assignment, in every patch made before this)
 * is flat: the high-pass is not in the path. One step above that is about 20 Hz, and WT_RV_LCUT_SPAN steps up is 1 kHz,
 * on the reverb's wet return only. wt_rv_lcut_hz returns 0 when the filter is off. */
#define WT_RV_LCUT_OFF 8203
#define WT_RV_LCUT_SPAN 128
int wt_rv_lcut_hz(int raw);
void fxbus_set_lcut(fxbus_t *f, int raw);
/* WT-2 rc15 PRE-DELAY: ms 0..200 (0 = out of the path once the read point has glided home) */
void fxbus_set_predelay(fxbus_t *f, int ms);
/* WT-2 rc16 HI CUT: 0 = open, 1..127 = 18 kHz .. 1 kHz (wt_rv_hc of the RV_PRE word); fxbus_rv_hc_hz gives the corner (0 = open) */
#define WT_RV_HC_MAX 127
void fxbus_set_hicut(fxbus_t *f, int hc);
int fxbus_rv_hc_hz(int hc);
/* WT-2 rc15 screen helpers (no DSP change): the corner of DL_HPF / RV_HPF's high-pass and of the delay's TONE low-pass
 * (the one-pole in the feedback loop; TAPE darkens it by WEAR) for a pot value, in Hz */
int fxbus_hpf_hz(int pot);
int fxbus_dl_tone_hz(int pot, int tape, int wear);
extern const char *const wt_fx_dist_names[8], *const wt_fx_div_names[13], *const wt_fx_type_names[2];
void fxbus_init(fxbus_t *f, int16_t *dly_buf, int dly_len);
void fxbus_set_bpm(fxbus_t *f, float bpm);
void fxbus_process(fxbus_t *f, const float *dry, const float *rev, const float *dly, float *out, int n);
/* X0X stereo: dry in L / R, the sends mono; with everything centred and no reverb, out_l and out_r
 * are fxbus_process's out exactly */
void fxbus_process_st(fxbus_t *f, const float *dry_l, const float *dry_r, const float *rev, const float *dly,
                      float *out_l, float *out_r, int n);
int fxbus_nparams(void);
const wt_fxp_t *fxbus_param(int i);
void fxbus_set(fxbus_t *f, int i, int value);
/* WT-2 modulation (cards #1649 / #1650): a continuous pot at a fractional position (0..127) through the pot's own curve, the
 * exponential ones read between their table steps. pots[] keeps the knob's value; fxbus_set(i, knob) puts the stage back exactly.
 * Switches (DIST, DL_TIME, DL_TYPE, DL_PING) are not moved. */
#if WT_NODRUMS
void fxbus_mod(fxbus_t *f, int i, float pot);
#endif
int fxbus_get(const fxbus_t *f, int i);
int fxbus_busy(const fxbus_t *f);   /* a bypassed stage still fading out */
