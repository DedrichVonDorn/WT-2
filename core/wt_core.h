/* SPDX-License-Identifier: GPL-3.0-only
 * WT-1 core: a portable wavetable synth engine. No hardware or OS dependency.
 * Audio path is integer only; tables are built at init (host libm; to be replaced by generated
 * headers for the device build). Render in multiples of WT_CTL (16) frames. */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "wt_fx.h"

#ifndef WT_N
#define WT_N 512                    /* samples per frame at mip level 0 (power of two, 256..1024) */
#endif
#if WT_N == 256
#define WT_LOGN 8
#elif WT_N == 512
#define WT_LOGN 9
#elif WT_N == 1024
#define WT_LOGN 10
#else
#error "WT_N must be 256, 512 or 1024"
#endif
#define WT_MAXLEV 8
#ifndef WT_MINLG
#define WT_MINLG 6                  /* smallest stored cycle: 64 samples */
#endif
#define WT_MAXFRAMES 64
#define WT_NTABLES 3
#if WT_NODRUMS
/* WT-2 from rc23 (cards #1457, #1459): the table numbers a patch can name. 0..2 are the first three tables (WT_NTABLES, as
 * ever), 3..31 the packed factory tables, 32..63 user tables. A number with no table loaded plays silence and is noted in
 * wt_synth_t.table_miss, so the keyboard can load it. */
#define WT_TABLE_IDS 64
#else
#define WT_TABLE_IDS WT_NTABLES
#endif
#define WT_NVOICES 8
#define WT_MAXUNI 5
#define WT_CTL 16                   /* control block, samples */
#define WT_FS 44100
#define WT_DLY_LEN 32768            /* the delay line, samples (0.74 s); on the device it lives in the pool */
#ifndef WT_POOL
#define WT_POOL
#endif

/* ---- runtime configuration (experiments; set before building tables) ---- */
typedef struct {
    int interp;                     /* 1 = linear, 3 = cubic (Catmull-Rom) */
    int morph;                      /* 1 = spectral frame morph (tables get extra in-between frames), 0 = waveform crossfade */
    int morph_cap;                  /* with morph: at most this many internal frames per table (RAM) */
    int taper;                      /* percent of each level's harmonics (the top ones) rolled off with a cos^2 slope; 0 = none */
    int bwdiv;                      /* mip level L keeps harmonics up to (N>>L)/bwdiv - 1: 2 = none above Nyquist of the table, 4, 8 = more oversampling */
} wt_cfg_t;
extern wt_cfg_t wt_cfg;

/* ---- wavetables ---- */
typedef struct {
    char name[12];
    int nframes, nlev;              /* nframes = internal frames read by WT POS (>= nsrc when morph expands) */
    int nsrc, expand, morph;        /* stored frames, in-between frames per gap + 1, spectral morph on */
    int H[WT_MAXLEV];               /* harmonics kept at each level */
    int lg[WT_MAXLEV];              /* log2 of the level's samples per frame (never below WT_MINLG: tiny tables interpolate badly) */
    int16_t *lev[WT_MAXLEV];        /* level L: nframes x (1 << lg[L]) samples, peak about 0.9 */
    int16_t *mem;
    int owned;                      /* mem was malloc'ed by wt_table_build (the host); wt_table_free frees it */
} wt_table_t;

void wt_global_init(void);          /* host: builds the shared lookup tables (the device has them as const data); safe to call twice */
/* The portable builder (wt_build.c): internal frames in, band-limited mip levels out, into memory the caller owns. */
int wt_levels_layout(wt_table_t *t, int nint);       /* returns the samples of memory the levels need */
int wt_table_build_levels(wt_table_t *t, const char *name, const int16_t *frames, int nint, int nsrc, int expand,
                          int morph, int16_t *mem, int cap);
/* frames: nframes x WT_N int16. Copies and builds the band-limited mip levels. */
int wt_table_build(wt_table_t *t, const char *name, const int16_t *frames, int nframes);   /* uses wt_cfg.morph */
int wt_table_build_ex(wt_table_t *t, const char *name, const int16_t *frames, int nframes, int morph);
void wt_table_free(wt_table_t *t);
/* rc38 (card #2463, Manish 2026-12-04: "blend = smooth spectral in-between frames"): the packer's / editor's Smooth. nsrc frames
 * (WT_N int16 each) in, nout out, spaced evenly from the first frame to the last; a frame that lands on a source frame is that frame,
 * the others are spectral blends of their two neighbours (the same blend and loudness match the factory tables' in-between frames use,
 * so nout = (nsrc - 1) * E + 1 gives exactly those frames). Host / editor only (wt_tables.c, libm). 0 ok, -1 bad counts / memory. */
int wt_smooth_frames(const int16_t *src, int nsrc, int nout, int16_t *out);
int wt_table_bytes(const wt_table_t *t);    /* RAM used by the built levels */
/* looping samples for the noise oscillator's sample layer (mono 44.1 kHz int16, at most 65535 samples) */
#define WT_NSAMPLES 4
typedef struct { char name[12]; const int16_t *d; int n; int owned; } wt_sample_t;
int wt_gen_samples(wt_sample_t out[3]);     /* CRACKLE, AIR, RUMBLE: generated, seamless loops */
void wt_sample_free(wt_sample_t *s);

/* generated tables (original shapes, not Xfer's) */
int wt_gen_basic_shapes(wt_table_t *t);     /* 16 frames, see SPEC.md section 4 */
int wt_gen_fold_sine(wt_table_t *t);        /* 16 frames */
int wt_gen_internal(int which, int morph, int16_t *out, int *nsrc, int *expand);   /* internal frames of factory table 0..3 (BASIC, FOLD, ODD-EVEN, SAW): returns their count */
int wt_gen_saw(wt_table_t *t);              /* 1 frame, used by the sub oscillator's square and pulse */
int wt_gen_odd_even(wt_table_t *t);         /* 16 frames, odd harmonics to even harmonics */

/* ---- parameters (all int16; ranges in wt_param_desc) ---- */
enum { MOD_NONE, S_LFO1, S_LFO2, S_ENV2, S_ENV3, S_VEL, S_NOTE, S_MAC1, S_MAC2, S_MAC3, S_MAC4, S_RAND, S_MOD, S_ACCENT, S_COUNT };
enum { D_NONE, D_WTPOS, D_WTPOS_B, D_WARP, D_WARP_B, D_DETUNE, D_DETUNE_B, D_LEVEL, D_LEVEL_B, D_PAN, D_PAN_B,
       D_PITCH, D_PITCH_B, D_FM, D_FM_B, D_MORPH, D_MORPH_B, D_CUTOFF, D_RESO, D_DRIVE, D_SUBPW,
#if WT_NODRUMS
       D_SUBLVL, D_NOILVL, D_AMPATK, D_AMPDEC, D_AMPREL, D_LFO1R, D_LFO2R, D_CHMIX, D_DLSEND, D_RVSEND, D_MASTER,
       /* WT-2 (cards #1649 / #1650, 2026-11-21): every effects knob is a matrix destination. Appended after MASTER, so every id
        * above keeps its number and every stored route its meaning. The effects are one chain for all voices: see wt2_fxm_targets. */
       D_SYN_DRIVE, D_FX_DRIVE, D_FX_COMP, D_FX_VOL, D_SYN_LEVEL, D_DIST_THR,
       D_CH_RATE, D_CH_DEPTH,
       D_DL_FDBK, D_DL_TONE, D_DL_LEVEL, D_DL_HPF, D_DL_WEAR,
       D_RV_DECAY, D_RV_TONE, D_RV_HPF, D_RV_LEVEL, D_RV_HICUT, D_RV_PREDLY, D_RV_LCUT,
       D_EQ_LOW, D_EQ_MID, D_EQ_HIGH, D_EQ_LOWF, D_EQ_MIDF, D_EQ_HIGHF, D_EQ_Q,
       D_CLIP_DRIVE, D_CLIP_THR, D_CLIP_MIX, D_CLIP_OUT,
#endif
       D_COUNT };
#if WT_NODRUMS
#define D_FXM0 D_SYN_DRIVE                     /* the first effects destination */
#define D_NFXM (D_COUNT - D_FXM0)
int wt_dst_span(int d);                        /* an effects destination: the knob range a matrix sum of 1000 moves it by; 0 for the others */
#endif
                                               /* osc dest = base + osc (0 = A, 1 = B) */
extern const char *const wt_src_names[S_COUNT], *const wt_dst_names[D_COUNT];

enum { O_ON, O_TABLE, O_WTPOS, O_WARPMODE, O_WARP, O_OCT, O_SEMI, O_FINE, O_PHASE, O_RAND, O_UNI, O_DETUNE,
       O_BLEND, O_SPREAD, O_LEVEL, O_PAN, O_FM, O_PD, O_TABLE2, O_MORPH, O_FLT, O_SIZE };
/* Mapped to Serum 2:
 *  O_WARPMODE 0 off, 1 bend, 2 sync, 3 mirror. WT-2 also has 4 asym, 5 quantize, 6 PWM.
 *  O_FM  frequency modulation by the OTHER oscillator (Serum "FM (B)": linear, thru-zero). The other oscillator may be
 *        turned down to LEVEL 0 and still modulates. O_PD is phase distortion from the other oscillator ("PD (B)").
 *  O_TABLE2 / O_MORPH: crossfade to a second wavetable read at the same WT POS (the same as the morph a sweep
 *        between two wavetables needs: modulate WT POS and MORPH from one source).
 *  O_FLT 1 = through the filter, 0 = straight to the output (Serum's filter routing switches). */
enum { E_DLY, E_ATK, E_HLD, E_DEC, E_SUS, E_REL, E_SIZE };
enum {
    P_MASTER, P_TUNE, P_VOICEMODE, P_GLIDE, P_BEND, P_VELAMP,
    P_OSC0,                                     /* OSC A: P_OSC0 + O_*, OSC B: P_OSC0 + O_SIZE + O_* */
    P_SUB_ON = P_OSC0 + 2 * O_SIZE, P_SUB_WAVE, P_SUB_OCT, P_SUB_CRS, P_SUB_PW, P_SUB_PHASE, P_SUB_CONT, P_SUB_LEVEL,
    P_SUB_PAN, P_SUB_FLT,                       /* SUB_WAVE 0 sine, 1 triangle, 2 square, 3 pulse (SUB_PW 0 = 50 % .. 1000 = 4 %);
                                                   SUB_CRS in cents; SUB_CONT 1 = a new note continues the previous note's phase */
    P_NOI_ON, P_NOI_TYPE, P_NOI_STEREO, P_NOI_FILTER, P_NOI_LEVEL, P_NOI_PAN, P_NOI_FLT,
                                                /* NOI_TYPE 0 white, 1 pink, 2 brown, 3 geiger, 4 off (sample layer only);
                                                   NOI_STEREO 0 = mono .. 1000 = uncorrelated; NOI_FILTER < 0 low-pass, > 0 high-pass */
    P_NOI_SMP, P_NOI_SMP_LEVEL, P_NOI_SMP_PITCH, P_NOI_SMP_FINE, P_NOI_SMP_KEY, P_NOI_SMP_START, P_NOI_SMP_RAND,
    P_NOI_SMP_LOOP,                             /* looping sample layer: NOI_SMP 0 = none, 1..WT_NSAMPLES; LOOP 1 = loop, 0 = one shot */
    P_F_TYPE, P_F_CUTOFF, P_F_RESO, P_F_DRIVE, P_F_KEYTRK, P_F_MIX,
    P_ENV0,                                     /* AMP, ENV2, ENV3: P_ENV0 + n * E_SIZE + E_* */
    P_LFO0 = P_ENV0 + 3 * E_SIZE,               /* LFO1, LFO2: P_LFO0 + n * 2 + (0 shape, 1 rate) */
    P_MAC0 = P_LFO0 + 4,                        /* 4 macros */
    P_MX0 = P_MAC0 + 4,                         /* 8 slots x (src, dst, amount) */
    P_FX0 = P_MX0 + 8 * 3,                      /* X0X's effects, as its pots: P_FX0 + FX_* (wt_fx.h): volume, distortion type and drive,
                                                   compressor, reverb (decay, tone, HPF, level), delay (time, feedback, tone, level, HPF,
                                                   type, wear, ping-pong) */
    P_FX_RVSEND = P_FX0 + FX_NPARAMS, P_FX_DLSEND,   /* how much of the synth goes to the reverb and the delay, 0..127 */
    P_BPM,                                      /* tempo for the delay time and the sequencer, 40..240 */
    P_ACCENT,                                   /* how much an accented step lifts the velocity (towards 127), 0..1000 */
    P_CPUMODE,                                  /* 0 FULL: no load governor; 1 AUTO: sheds unison lanes when the CPU runs out; 2 SAVE: always lean (linear reads, 32 lanes) */
    P_SLIDE,                                    /* the glide time of a sequencer slide (an envelope-time curve), 0..1000 */
    /* appended after the first saved patches: new parameters go at the end so stored patches keep their meaning */
    P_ARP_ON, P_ARP_MODE, P_ARP_RATE, P_ARP_OCT, P_ARP_GATE, P_ARP_SWING, P_ARP_LATCH,   /* the arpeggiator */
    P_EQ_ON, P_EQ_LOW, P_EQ_LOWF, P_EQ_MID, P_EQ_MIDF, P_EQ_Q, P_EQ_HIGH, P_EQ_HIGHF,    /* the EQ: gains in 0.1 dB, frequencies in Hz, Q in tenths */
    P_DR_KIT, P_DR_LEVEL, P_DR_SEQ, P_CORE2,
    P_SYN_DIST, P_SYN_DRIVE, P_DR_DIST, P_DR_DRIVE, P_DR_RVSEND, P_DR_DLSEND, P_SYN_LEVEL,
    P_SC_AMT, P_SC_REL,                         /* sidechain: how far the bass drum ducks the synth (0..1000) and how long it takes to come back */
    P_SCALE, P_ROOT, P_SCALE_SEQ,
    P_SYN_MUTE, P_DR_MUTE,                      /* the mixer: 0 normal, 1 muted, 2 solo (the synth; the drum machine as a whole). A drum track's own state is in wt_drums_t.mute */
    P_MIDI_CH, P_MIDI_DRCH, P_MIDI_OUTCH,       /* USB MIDI: the channel the synth listens on (0 = all), the drums' channel (0 = off, 10 default), the channel it sends played notes on (0 = off) */
    P_USB_AUDIO,                                /* the stereo mix over USB audio: 1 on, 0 off (device) */
    P_CLK_SRC, P_CLK_SS,                        /* the sequencers' clock: 0 internal, 1 MIDI (the TRS jack), 2 USB; and whether Start / Continue / Stop from it start and stop them */
    P_LFO1_SYNC, P_LFO2_SYNC,                   /* an LFO's rate as a note value of the tempo: 0 free (its RATE), 1..15 from 4 bars to 1/32 (wt_lfo_div_names) */               /* scale mode: the scale (0 off), its root note (0 = C), and whether the sequencer's playback is held to it too */        /* per source: distortion on the synth / on the drums, and the drums' own sends (the synth's are P_FX_RVSEND / _DLSEND) */                                                           /* the drums: kit (909 / 808), level, the drum sequencer follows PLAY; the second core renders them (device) */
    P_LFO1_KEY, P_LFO2_KEY,                     /* an LFO restarting at a note: 0 free-running, 1 at every note, 2 at the first note of a phrase (none held) */
    P_LFO1_POL, P_LFO2_POL,                     /* an LFO's swing: 0 both ways, 1 positive only (0 .. top), 2 negative only (bottom .. 0); each at full strength */
    P_FDR0,                                     /* the P37's faders, 4 banks x 4: P_FDR0 .. P_FDR0 + 7, two assignments each (a parameter number + 1, 0 = none; low byte, high byte) */
    P_FDR7 = P_FDR0 + 7,                        /* WT-2 (FM-1 has no faders): this slot is RV_LCUT. See WT_RV_LCUT_OFF. */
    P_DR_ACCENT,                                /* the LOUD drum accent: -127..127 = relative to the step's velocity, 128..255 = fixed velocity (value - 128) */
    P_DR_SOFT,                                  /* the SOFT drum accent, the same coding */
#if WT_NODRUMS
    P_A_INTERP, P_B_INTERP,                     /* rc38 (card #2463): WT-2 only, the 207th and 208th: how an oscillator reads between its frames (WT_INTERP_*) */
#endif
    P_COUNT
};
/* rc38 (card #2463, Manish 2026-12-04, widget t450s1736 "2b"): A_INTERP / B_INTERP, "Between frames": 0 Spectral (what every patch did before:
 * the oscillator crossfades between the table's internal frames, which for a table built with spectral in-between frames are those),
 * 1 Linear (a plain crossfade between the STORED frames, skipping the in-between ones), 2 Step (the nearest stored frame, no crossfade).
 * 0 is the default and what a patch without the words loads as, so every older patch sounds exactly as before. For a table that has no
 * in-between frames (every packed table on the keyboard but the first three factory ones) Spectral and Linear are the same.
 * The keyboard's flash records stay WT_PSTORE (206) words wide (so 9 patches still fit each of the two objects: 208-word records would
 * fit only 8); the two words ride in a per-object footer (wt_ui.c, "OIN1"). An older firmware ignores that footer and plays Spectral.
 * The patch SysEx carries P_COUNT (HELLO says 208); a COMMIT of only the first 206 (an older editor) loads the two as Spectral. */
#define WT_PSTORE 206
enum { WT_INTERP_SPECTRAL, WT_INTERP_LINEAR, WT_INTERP_STEP, WT_INTERP_N };
#if WT_NODRUMS
#define P_OSC_INTERP(o) (P_A_INTERP + (o))
#endif
#if WT_NODRUMS
/* WT-2 rc15 (card #1058): the reverb's PRE-DELAY rides in the drums' MIDI channel slot (WT-2 has no drum channel: wt_midi_in
 * sends every channel to the synth). Stored as ms + WT_RV_PRE0 (17), so every patch made before it, which holds a channel
 * 0..16 there (10 by default), loads as 0 ms: the reverb exactly as before. 17..217 = 0..200 ms. Still 206 parameters. */
#define P_RV_PRE P_MIDI_DRCH
#define WT_RV_PRE0 17
#define WT_RV_PRE_MAX 200
/* WT-2 rc16 (card #1099): REVERB 2's HI CUT shares that word. Bits 0..7: PRE-DELAY ms + WT_RV_PRE0 (17..217, as rc15);
 * bits 8..14: HI CUT 0..127, 0 = fully open (the filter is not in the path), 1..127 = 18 kHz down to 1 kHz. Every patch
 * before rc16 has 0 there (its word is 0..217), so it loads open. Bit 15 stays 0: the word is never negative.
 * Downgrade: rc15 firmware reads a word above 217 as "no pre-delay" (0 ms), and its text-patch loader clamps it to 217
 * (200 ms). So an rc16 patch with HI CUT set loses its pre-delay on rc15. */
#define WT_RV_HC_SHIFT 8
#define WT_RV_PRE_WMAX (WT_RV_PRE0 + WT_RV_PRE_MAX + (WT_RV_HC_MAX << WT_RV_HC_SHIFT))   /* 32729 */
static inline int wt_rv_pre_ms(int w)          /* the word's PRE-DELAY in ms (an old drum channel 0..16: 0) */
{
    int lo = w & 255;
    return w < 0 || lo < WT_RV_PRE0 || lo > WT_RV_PRE0 + WT_RV_PRE_MAX ? 0 : lo - WT_RV_PRE0;
}
static inline int wt_rv_hc(int w) { return w < 0 ? 0 : (w >> WT_RV_HC_SHIFT) & WT_RV_HC_MAX; }   /* the word's HI CUT, 0 = open */
static inline int wt_rv_pack(int ms, int hc)
{
    if (ms < 0) ms = 0;
    if (ms > WT_RV_PRE_MAX) ms = WT_RV_PRE_MAX;
    if (hc < 0) hc = 0;
    if (hc > WT_RV_HC_MAX) hc = WT_RV_HC_MAX;
    return (hc << WT_RV_HC_SHIFT) | (ms + WT_RV_PRE0);
}
#define P_RV_SPACE P_DR_RVSEND   /* WT-2: the reverb space rides in the drums' unused reverb send slot; still 206 parameters */
#endif
#if WT_NODRUMS
_Static_assert(P_COUNT == 208, "WT-2: 208 parameters (rc38: + A_INTERP, B_INTERP)");
#else
_Static_assert(P_COUNT == 206, "WT-1: the patch store is 206 parameters");
#endif
/* WT-2 Clipper: the last stage before the output (after the gain rider). It reuses five drum slots WT-2 never plays,
 * stored with an offset so every patch made before it (which holds the drum defaults there) loads as the default:
 * Soft, Drive 0 dB, Threshold 0 dB, Mix 100 %, Output 0 dB, which is the same as the plain clamp at full scale.
 * The patch store stays 206 parameters. */
#define P_CLIP_TYPE  P_DR_SEQ      /* 1..5 = Soft, Hard, Tube, Fold, Crush (raw - WT_CLIP_TYPE0) */
#define P_CLIP_DRIVE P_DR_DRIVE    /* 40..88: (raw - 40) x 0.5 dB = 0..+24 dB */
#define P_CLIP_THR   P_DR_DLSEND   /* 79..127: (raw - 127) x 0.5 dB = -24..0 dB */
#define P_CLIP_MIX   P_DR_ACCENT   /* 155..255: raw - 155 = 0..100 % */
#define P_CLIP_OUT   P_DR_SOFT     /* -23..37: (raw - 25) x 0.5 dB = -24..+6 dB */
#define WT_CLIP_TYPE0 1
#define WT_CLIP_DRIVE0 40
#define WT_CLIP_THR0 127
#define WT_CLIP_MIX0 155
#define WT_CLIP_OUT0 25
#define WT_CLIP_NTYPES 5
/* WT-2 synth distortion, Clip mode: its threshold, in the drum machine's DR_MUTE slot (no drums on WT-2; the drum mixer that set it
 * is not in the WT-2 firmware or editor, so every WT-2 patch holds 0 there = 0 dB = the old Clip exactly). Same steps and range as
 * the Clipper's CLIP_THR: raw x 0.5 dB, -48..0 = -24..0 dB. Firmware before it clamps the slot to 0..2, so a lower threshold is
 * simply 0 dB there. Still 206 parameters. */
#define P_DIST_THR P_DR_MUTE
#define WT_DIST_CLIP 2             /* SYN_DIST: the mode the threshold applies to (Off, Diode, Clip, ...) */
#if WT_NODRUMS
#define P_RV_LCUT P_FDR7           /* reverb low cut: high-pass on the wet return. WT_RV_LCUT_OFF (the old FDR7 word) is flat. */
#endif
#if WT_NODRUMS
/* FM-1 has no faders: seven spare words, IDs 196..202; RV_LCUT (203) is untouched.
 * CFG is tagged (0x6e00 | mode | F1 destination<<3); untagged old patches mean F2 OFF / F1 OUT.
 * Remaining words are cutoff, resonance, drive, keytrack, mix, ENV2 depth. No patch/SysEx growth. */
#define P_F2_CFG P_FDR0
#define WT_F2_TAG 0x6e00u
#define WT_F2_MASK 0xffe0u
enum { F2_TYPE, F2_CUTOFF, F2_RESO, F2_DRIVE, F2_KEYTRK, F2_MIX, F2_ENV, F2_F1OUT, F2_NFIELD };
int wt_f2_get(const int16_t *p, int field);
void wt_f2_edit(int16_t *p, int field, int value);  /* edits a parameter buffer, not a live synth */
typedef struct {
    int32_t fs[2][2][2];
    int type;
    int32_t a1, a2, a3, k, b1, b2, b3, kb, mix, drive;
    uint32_t key;                              /* rc18 (card #1415): what the coefficients were made from (see wt_voice_t.fkey) */
} wt_filter2_t;
#endif

extern const char *const wt_clip_names[WT_CLIP_NTYPES];
int32_t wt_clip_curve(const int16_t *p, int32_t x);   /* the Clipper's transfer for a patch's params: x in samples (32768 = full scale), with the final clamp */

/* Drawn LFO shapes (WT2): LFO SHAPE 7.. = user shape 0.. of a bank the editor fills. A shape is up to 16 breakpoints; the synth keeps
 * each as a 128-sample table. x 0..255 across the cycle, y -127..127, c = the bend of the segment that ends at the point (-100..100). */
#ifndef WT_LFOSHAPES
#ifdef WT_NODRUMS
#define WT_LFOSHAPES WT_NODRUMS
#else
#define WT_LFOSHAPES 0
#endif
#endif
/* WT2 has no drums, so three of the drums' parameters are the chorus's (patch storage has no room for new ones) */
#if WT_LFOSHAPES

#define P_CH_MIX P_SC_AMT
#define P_CH_RATE P_SC_REL
#define P_CH_DEPTH P_DR_LEVEL
#endif
#define WT_NUSHAPE 8
#define WT_SHP_PTS 16
#define WT_LTAB 128
typedef struct { uint8_t n; uint8_t x[WT_SHP_PTS]; int8_t y[WT_SHP_PTS], c[WT_SHP_PTS]; } wt_lfoshape_t;
void wt_lfoshape_default(int k, wt_lfoshape_t *o);
const char *wt_lfoshape_name(int k);
void wt_lfoshape_table(const wt_lfoshape_t *sh, int16_t out[WT_LTAB]);
/* rc38 (card #2464, Manish 2026-12-04): 10 built-in, read-only LFO shapes after the 8 drawn ones: LFO SHAPE 15..24 (WT_FIXSHAPE0 + k).
 * Our own drawings of generic forms (core/wt_lfofix.h), kept as constant 128-entry tables (core/wt_lfofix_tab.inc, made from the points by
 * tools/gen_lfofix.c with wt_lfoshape_table itself, so they are the same numbers a drawn shape of those points gives; tests/lfo_test.c checks it).
 * Only the range of LFO1_SHAPE / LFO2_SHAPE grows (0..14 -> 0..24); still 206 parameters, nothing else in the patch changes. Firmware before rc38
 * reads 15..24 as drawn slot (v - 7) & 7: a patch using one plays another shape there (accepted by Manish). */
#define WT_NFIXSHAPE 10
#define WT_FIXSHAPE0 (7 + WT_NUSHAPE)
const char *wt_lfofix_name(int k);                       /* k 0..WT_NFIXSHAPE-1 */
void wt_lfofix_points(int k, wt_lfoshape_t *o);          /* the points the table was made from (for editors: copy one into a drawn slot) */
const int16_t *wt_lfofix_table(int k);                   /* the constant 128-entry table */
#define P_OSC(o, f) (P_OSC0 + (o) * O_SIZE + (f))
#define P_ENV(n, f) (P_ENV0 + (n) * E_SIZE + (f))
#define P_LFO(n, f) (P_LFO0 + (n) * 2 + (f))
#define P_MX(i, f) (P_MX0 + (i) * 3 + (f))

typedef struct { const char *name; int16_t min, max, def; } wt_param_desc_t;
extern wt_param_desc_t wt_param_desc[P_COUNT];
int wt_param_find(const char *name);           /* case-insensitive; -1 if unknown */
/* WT-2 bypass: these parameters keep their amount when switched off, stored negative. wt_param_byp says whether id is one;
 * wt_param_kmin is the lowest value a knob or fader gives it (desc min is -max, the bypassed range). */
int wt_param_byp(int id);
int wt_param_kmin(int id);

/* ---- synth ---- */
typedef struct { uint8_t st; int32_t lvl; uint32_t cnt; } wt_env_t;
typedef struct {
    uint8_t active, gate, note, accent, slide;
    uint32_t age;
    int32_t pitch, target;                     /* 1/256 semitone */
    int32_t vel;                               /* Q15 */
    int32_t rnd;                               /* Q15 bipolar, per note */
    uint32_t ph[2][WT_MAXUNI], phsub;
    int32_t last[2];                           /* previous mono osc output, for FM */
    wt_env_t env[3];
    int32_t fs[2][2][2];                       /* filter state [stage][channel][ic1, ic2] */
    /* per block */
    struct {
        int n, mode, warp, fm, pd, t2, on, flt;
        uint32_t inc[WT_MAXUNI];
        int32_t wl[WT_MAXUNI], wr[WT_MAXUNI];  /* Q15 gains with level, unison weight and pan */
        const int16_t *p0[WT_MAXUNI], *p1[WT_MAXUNI], *p2[WT_MAXUNI], *p3[WT_MAXUNI];
        int sh[WT_MAXUNI];
        int32_t ff, ff2, morph, rawnorm;
        /* rc18 (card #1415): what inc[] and wl[] / wr[] were made from, so a block that asks for the same again keeps them: the pitch and
         * (bit 31 set) detune spread and lane count; (bit 31 set) blend, level and spread, and pan with the lane count. 0 = nothing yet. */
        int32_t kpitch;
        uint32_t kdet, kgain, kpan;
    } o[2];
    int32_t subinc, sub_wl, sub_wr;
    int subw, subflt, noiflt;
    uint32_t subthr;                           /* pulse: phase distance between the two saws */
    const int16_t *subp; int subsh; int32_t subsc;   /* band-limited saw (mip level), its size, pulse scale */
    int32_t noi_wl, noi_wr, smp_wl, smp_wr;
    int ntype, nstereo, nfilt;                 /* noise colour, stereo width 0..1000, filter amount -1000..1000 */
    int32_t nfa;                               /* noise filter coefficient, Q15 */
    int32_t nz_pk[2][3], nz_brown[2], nz_geig[2], nz_lp[2];
    const int16_t *sd; int sn;                 /* sample layer: data, length */
    uint32_t spos, sinc;                       /* position and step, Q16 samples */
    int sdone;
    int ftype;
    int32_t fa1, fa2, fa3, fk, fmix, fdrive;
    int32_t fb1, fb2, fb3, fkb;                /* VOWEL: the second formant's filter (the first is fa1..fk) */
    uint32_t fkey;                             /* rc18 (card #1415): the cutoff step and resonance fa1..fkb were made from (bit 31 set, bit 30 =
                                                  VOWEL; 0 = none yet): a block with the same two keeps them, and skips the 64-bit divide */
    int32_t velgain;
#if WT_NODRUMS
    wt_filter2_t f2;
    uint8_t f1out;                            /* bit 0 to Out, bit 1 to F2 */
    int16_t amp_atk, amp_dec, amp_rel;   /* amp envelope times after modulation (the patch value when nothing is routed) */
    int16_t gd[6];                       /* global destinations from this voice: LFO rates, chorus, sends, master */
#endif
} wt_voice_t;


/* ---- the step sequencer (wt_seq.c): X0X's design for a polyphonic synth ----
 * The UI edits patterns in place from the main loop while the audio code reads them: every field is a single byte, so a read
 * never sees half a write (a step changed between two of its bytes plays a little odd for one pass at worst). */
#define WT_NPAT 16
#define WT_NSTEP 64
enum { SF_ON = 1, SF_ACCENT = 2, SF_SLIDE = 4, SF_TIE = 8 };      /* a step's flags: plays, accented, glides into the next, held from the one before */
typedef struct {
    uint8_t note[4];                /* MIDI notes (a chord); 0 = unused; note[0] = 0 with SF_ON = a rest-like empty step */
    uint8_t vel;                    /* 1..127 */
    uint8_t gate;                   /* % of the step the note is held: 5..100 */
    uint8_t flags;                  /* SF_* */
    uint8_t prob;                   /* chance it plays, 5..100 % */
} wt_step_t;
enum { SR_16, SR_16T, SR_32, SR_8T, SR_N };                       /* step length: 16th, 16th triplet, 32nd, 8th triplet */
enum { SD_FWD, SD_REV, SD_PING, SD_RAND, SD_N };
typedef struct {
    wt_step_t step[WT_NSTEP];
    uint8_t len;                    /* 1..64 */
    uint8_t rate;                   /* SR_* */
    uint8_t swing;                  /* 50 = straight .. 75: the share of a pair of steps the first one takes, % */
    uint8_t dir;                    /* SD_* */
    uint8_t trans;                  /* semitones + 24 (24 = none) */
    uint8_t rsv[3];                 /* rsv[0], rsv[1]: the bar being looped (wt_pat_loop). rsv[2]: the format, 0 = v1, WT_PAT_V2 = Sequencer v2 */
} wt_pat_t;

/* ---- Sequencer v2 ("WTS2"): the base pattern above is unchanged; a pattern with no extension plays exactly as before ----
 * prob: 0..100 = chance (as before); 101..180 = a trig condition, Elektron's set (Digitakt II / Syntakt manual §"Trig
 * conditions and conditional locks"); the step then plays at 100 % when it passes. A "pass" is one play-through of the
 * pattern (its loop range); the pass counter (seq.loops, 0 = pass 1) resets on play and when another pattern takes over.
 *   101..135 A:B   plays on pass A of every B: pass n (1-based) plays when (n - 1) % B == A - 1.
 *                  1:2 = passes 1 3 5..; 2:2 = 2 4 6..; 1:4 = 1 5 9..; 4:4 = 4 8 12..; 4:7 = 4 11 18..
 *                  Order: B = 2..8, A = 1..B (1:2 2:2 1:3 2:3 3:3 1:4 .. 8:8), see wt_tc_ab().
 *   136 FILL / 137 !FILL   plays only while Fill is on / only while it is off (wt_seq_set_fill: the app's Fill button,
 *                  momentary while held or latched; the device holds PLAY).
 *   138 PRE / 139 !PRE     plays when the most recently evaluated condition on this track passed / failed. Every condition
 *                  is "evaluated" (chance %, A:B, !A:B, FILL, !FILL, 1ST, !1ST, LST, !LST) except PRE, !PRE, NEI and
 *                  !NEI, which read the result without setting it. Before any condition this pass-run: false.
 *   140 NEI / 141 !NEI     the most recently evaluated condition on the neighbour track (the track before this one).
 *                  WT-2 has one melodic track, so there is no neighbour: per Elektron, NEI is false when the neighbour has
 *                  no conditional trigs, so NEI never plays and !NEI always plays.
 *   142 1ST / 143 !1ST     plays on pass 1 only / on every pass but the first.
 *   144..178 !A:B  the inverse of A:B (same order): plays on every pass except pass A of every B.
 *   179 LST / 180 !LST     plays only on the last pass before a pattern change, i.e. while another pattern is queued
 *                  (seq.next) / plays on every pass except that one. With nothing queued LST never plays.
 * Older firmware plays 144..180 as "always" (an unknown condition plays), so patterns stay safe to load there.
 * The extension (optional, per pattern): note lengths 1..64 steps (0 = flags bits 4..7), a reserved micro byte per step,
 * and parameter locks {step, param, value} sorted by step, applied (through wt_synth_set_param) when the step plays and
 * restored when the next step fires. Locks on a step whose condition or chance fails are not applied. */
#define WT_PAT_V2 2
enum { TC_AB = 101, TC_AB_LAST = 135, TC_FILL = 136, TC_NFILL, TC_PRE, TC_NPRE, TC_NEI, TC_NNEI, TC_FIRST, TC_NFIRST,
       TC_NAB = 144, TC_NAB_LAST = 178, TC_LAST = 179, TC_NLAST, TC_END };
#define WT_LOCK_TRIGLESS 0x40
#define WT_MICRO_INCID 0x02       /* wt_patx_t.micro bit 1: an incidental, the step's notes are not snapped to the scale (SCALE_SEQ); bit 0 is the apps' rest mark */
#define WT_SLIDE_IDX(v) (440 + (v) * 21 / 100)   /* a slide's glide time (wt_coef index) from P_SLIDE 0..1000: about 30 ms .. 0.4 s to 90 %, 300 = about 60 ms (a TB-303's) */       /* wt_lock_t.step bit 6: apply even when the step has no note */
typedef struct { uint8_t step, param; int16_t value; } wt_lock_t;
typedef struct {
    uint8_t len[WT_NSTEP];          /* note length in steps 1..64; 0 = use flags bits 4..7 */
    uint8_t micro[WT_NSTEP];        /* bit 1 WT_MICRO_INCID (incidental: no scale snap); the rest reserved (gate fine / nudge), 0 = none */
    uint16_t nlock;
    const wt_lock_t *lock;          /* nlock records, sorted by step */
} wt_patx_t;
#ifndef WT_SEQ_LKSTEP
#define WT_SEQ_LKSTEP 16            /* locks applied per step at most (the device cap); the apps may raise it */
#endif
int wt_tc_ab(int a, int b);         /* the prob byte of condition A:B (1 <= a <= b, 2 <= b <= 8), 0 if out of range */
int wt_tc_nab(int a, int b);        /* the prob byte of !A:B, 0 if out of range */
const char *wt_tc_name(int c, char *b);    /* a trig condition's name as playback decodes it (101..180: "1:2", "FILL", "!1:2", "LST" ...), into b (8 bytes); "" otherwise */
typedef struct {
    wt_pat_t pat[WT_NPAT];
    volatile uint8_t run;           /* 1 = playing */
    volatile uint8_t cur;           /* the pattern playing (and the one the editor shows when stopped) */
    volatile uint8_t next;          /* queued pattern, takes over when the playing one wraps; 255 = none */
    volatile int16_t pos;           /* the step that sounded last (-1 = none yet): the playhead */
    volatile uint8_t phase8;        /* how far through that step, 0..255 (to put a live-recorded note on the nearer step) */
    int8_t pp;                      /* ping-pong direction */
    uint32_t acc_q8, len_q8, n, rng, t;     /* time in the step, the step's length (samples << 8), steps played, a random state, samples since start */
    struct { uint8_t note, used; int32_t off_in; } held[8];   /* notes the sequencer holds: samples until their note-off, -1 = until the next step */
    int16_t slide_from;             /* the note a slide starts from (the previous step had SF_SLIDE), -1 */
    /* Sequencer v2 */
    const wt_patx_t *ext[WT_NPAT];  /* each pattern's extension, or null (v1: plays as before) */
    uint16_t loops;                 /* passes completed since play / a pattern change (A:B, 1ST): 0 = pass 1. Ping-pong: one there-and-back */
    uint8_t fill, pre;              /* FILL is held; PRE: the last condition evaluated passed */
    uint8_t nlk;                    /* locks applied by the step sounding now */
    uint8_t lk_par[WT_SEQ_LKSTEP];
    int16_t lk_base[WT_SEQ_LKSTEP]; /* the values they replaced, put back when the next step fires */
} wt_seq_t;

/* ---- the arpeggiator (wt_seq.c): the keys you hold are played one at a time, in time with P_BPM ---- */
enum { AM_UP, AM_DOWN, AM_UPDOWN, AM_DOWNUP, AM_RANDOM, AM_PLAYED, AM_CHORD, AM_N };
typedef struct {
    struct { uint8_t note, vel, down; } h[16];   /* held notes in the order played; down = the key is physically down (a latched note is not) */
    uint8_t nheld, run, nsnd;
    uint8_t snd[16];                  /* notes the arpeggiator is sounding now */
    int16_t pos;                      /* index into the expanded note list */
    int8_t pp;                        /* up-down direction */
    uint32_t acc_q8, len_q8, n, rng;
    int32_t off_in;                   /* samples until the sounding notes are released */
    volatile uint8_t step;            /* counts steps, for the screen's blink */
} wt_arp_t;

/* ---- Orchid-style chord mode (wt_seq.c): a key plays a voiced chord. Settings are not patch parameters. ---- */
enum { CH_OFF, CH_DIATONIC, CH_MAJ, CH_MIN, CH_MAJ7, CH_MIN7, CH_DOM7, CH_SUS2, CH_SUS4, CH_DIM, CH_AUG, CH_ADD9, CH_MIN9, CH_MAJ9, CH_NMODE };
enum { CV_ROOT, CV_INV1, CV_INV2, CV_DROP2, CV_SPREAD, CV_BASS, CV_NVOICE };
enum { CX_NONE, CX_7, CX_MAJ7, CX_9, CX_6, CX_OCT, CX_NEXT };
#define WT_CHORD_HELD 2
#define WT_CHORD_MAXN 5
typedef struct {
    uint8_t mode, inv, strum, ext;     /* MODE, VOICING, STRUM ms 0..100, EXTENSION */
    uint8_t last, nheld, seq;          /* last root played (0 = none), held roots, age stamp */
    uint8_t pad;
    struct {
        uint8_t root, vel, n, played, seq, down;
        uint8_t notes[WT_CHORD_MAXN];
        uint16_t wait;                 /* samples until the next strummed note */
    } h[WT_CHORD_HELD];
} wt_chord_t;

/* ---- the EQ: low shelf, one peak, high shelf (RBJ biquads), on the master ---- */
typedef struct { d9_shape_t sh; float st[2][2]; float fade; int32_t quiet; int16_t key; } wt_sdist_t;     /* a distortion on one source (the synth, or the drums). fade: the onset fade after silence (0..1), quiet: samples of silence so far */
typedef struct { float b0, b1, b2, a1, a2; } eq_coef_t;
typedef struct {
    eq_coef_t c[3];
    float z[2][3][2];
    int16_t key[8];                   /* the parameters the coefficients were made from */
    uint8_t on;
} wt_eq_t;

#define WT_NSCALES 16
extern const char *const wt_scale_names[WT_NSCALES];
extern const char *const wt_lfo_div_names[16];   /* FREE, 4 BAR .. 1/32 */
int wt_scale_snap(int scale, int root, int note);                /* the nearest note of the scale (the one below on a tie); scale 0 = off: unchanged */
int wt_scale_step(int scale, int root, int note, int dir);       /* the next note of the scale above (dir > 0) or below */
/* an external MIDI clock (24 ticks to the beat): a phase-locked loop turns the ticks into a steady position, so the sequencers step smoothly
 * although the ticks reach the audio code in bursts every few milliseconds */
typedef struct {
    float pos, r, period, corr;     /* position in ticks since Start, ticks per sample, samples per tick, a phase correction to spread over the next chunk */
    uint32_t ticks, smp, mark_ticks, mark_smp, last_rx, last_plan, pending;
    uint8_t seen, started, bpm_ok;
    float bpm;
} wt_clk_t;
struct wt_drums;
typedef struct {
    int16_t p[P_COUNT];
    const wt_table_t *table[WT_TABLE_IDS];
#if WT_NODRUMS
    volatile uint32_t table_miss[2];        /* bit n: a voice asked for table n and found none (set by the audio side, cleared by the owner) */
#endif
    wt_sample_t smp[WT_NSAMPLES];
    wt_voice_t v[WT_NVOICES];
    uint32_t lfo_ph[2], lfo_rnd[2][2];
    uint8_t lfo_rst;                     /* rc39 (card #2468): bit l: LFO l was just retriggered unipolar, its next block reads the start point */
#if WT_LFOSHAPES
    int16_t ch_buf[2][512];                    /* the chorus's delay lines (WT2) */
    uint32_t ch_ph; uint16_t ch_w;
#endif
#if WT_LFOSHAPES
    int16_t lfo_tab[WT_NUSHAPE][WT_LTAB];      /* the drawn shapes, built by wt_synth_set_shape */
#endif
    int32_t lfo_val[2];
    uint32_t rng, age;
    uint32_t last_subph;                       /* for SUB_CONT */
    int bend, modwheel;                        /* bend -8192..8191, mod wheel 0..127 */
    uint8_t stack[16]; int nstack;             /* mono note stack */
    fxbus_t fx;
    wt_seq_t seq;
    /* Session/setup metronome state, never part of a patch or SysEx. 4/4 beat clock. */
    struct {
        uint8_t on, volume, countin, counting, beat, first;
        uint16_t left, phase, period;
        int32_t amp;
        uint32_t acc_q8, beat_q8, tempo;
    } metro;
    wt_arp_t arp;
    wt_chord_t chord;
#if !WT_NODRUMS
    struct wt_drums *dr;                      /* the drum machine (wt_drums.h); null = none */
#endif
    int32_t chunkL[256], chunkR[256];         /* the synth voices of one chunk, before the effects */
    wt_eq_t eq;
#if WT_NODRUMS
    wt_sdist_t sdist[1];                      /* the synth's own distortion (WT-2 has no drum distortion) */
#else
    wt_sdist_t sdist[2];                      /* 0 the synth's voices, 1 the drums */
#endif
    uint32_t prof[4];                         /* clock ticks spent: voices, the other core (drums on WT-1, the voice job on WT-2), effects / EQ / output, control */
    wt_clk_t clk;
    uint32_t blk_inc[16];                     /* per control block of this chunk: how far the sequencers' clocks move (sample << 8): 16 samples when the clock is internal */
    int cur_blk;
    float mix_syn_g;                          /* the synth's mute / solo gain as last applied (it ramps, no clicks) */
#if !WT_NODRUMS
    float mix_dr_g;                           /* the drum machine's mute / solo gain */
#endif
    uint8_t no_midi_out;                      /* set while a note from USB MIDI is played: it is not sent back out */
#if !WT_NODRUMS
    float sc_env, sc_gain;                    /* sidechain: the duck's envelope (1 = just kicked) and the gain last applied */
#endif
    uint8_t keymap[128];                      /* the note a key was played as (scale mode), so its release ends the right one */
    int32_t gov_hold;                         /* halves spent below 60 % since the last lane was won back */
    int32_t lane_budget;                      /* load governor: unison lanes (oscillator voices) the synth may run at once; the device lowers it when the CPU runs out */
    int32_t nact;                             /* voices sounding in this block */
    volatile int32_t mod_view[D_COUNT];       /* the modulation of each destination in the last voice rendered, for the screen (units of the matrix) */
    float byp[10];                              /* WT-2 bypass fades (BY_*), -1 = not yet known */
    int fx_ran;                                /* the effects ran in the last block (they idle when off and silent) */
    int32_t cpu_samples;                       /* voice-samples rendered (for benchmarks) */
#if WT_NODRUMS
    int32_t vc_g, lim_g;                   /* Q15: smoothed 1/sqrt(voices), and the output rider (32768 = unity) */
    int16_t hold_gd[6];                    /* global mods from the newest sounding voice */
    float fxm_tgt[D_NFXM], fxm_cur[D_NFXM];   /* cards #1649 / #1650: the effects destinations' modulation in knob units, aimed at and glided */
    float fxm_app[D_NFXM];                 /* what was last pushed into a stateful stage (-1 = nothing: the stage holds the knob's own value) */
    uint8_t fxm_live, fxm_idle;            /* the effects destinations: work to do (a route, or a glide / restore not finished); the matrix had no route this chunk */
    int8_t lane_of[WT_NVOICES];            /* unison lanes (both oscillators together) this voice may run */
    int16_t xdry[3];                       /* card #1689: the dry share of WT_XMIX_* in 0.1 % (what the words say; 0 = fully wet: the old path exactly) */
    float xm_prv, xm_cur;                  /* rc32: the synth distortion's dry share at the start and the end of the control block (it glides to xdry[0] about 4 ms, so a Mix turned while a note sounds does not step) */
#endif
} wt_synth_t;

#if WT_NODRUMS
/* WT-2 (card #1689, rc32): a wet/dry Mix for the effects that had none: the synth's distortion and the master distortion and compressor (reverb, delay,
 * chorus and the Clipper already have one). Manish chose to keep it inside the 206 words ("Pack into drive words"): the high bits of the effect's own amount
 * word, SYN_DRIVE (synth distortion), FX_DRIVE (master distortion) and FX_COMP (master compressor):
 *     word = knob | dry << 8      knob 0..127 in bits 0..7 (the value the word always had), dry 0..100 (% of the dry sound) in bits 8..14
 * FX_COMP is negative while bypassed: the sign goes on the whole magnitude, the amount and the mix are kept. Every value written before rc32 is 0..127 (-127..127
 * for the compressor), so its dry share is 0 = Mix 100 % = the sound as it was: old patches, presets and factory patches play bit for bit as before.
 * The parameters' ranges (wt_param_desc) are the packed ones, 0..WT_XM_WMAX (FX_COMP -WT_XM_WMAX..WT_XM_WMAX); the knob's range is wt_param_kmax / kmin (0..127).
 * Whoever writes one of the words as a KNOB (a dial, a slider, a parameter lock) calls wt_synth_set_param_knob, or builds the word with wt_xm_pack from the word it
 * replaces, so the mix is kept; whoever writes a whole word (a patch load, the Mix itself) uses wt_synth_set_param.
 * Firmware and editors from before rc32 clamp these words to 0..127: Mix 100 % reads as written, any other Mix reads as 127 (the top drive / compressor amount). */
#define WT_XM_SHIFT 8
#define WT_XM_KMAX 127
#define WT_XM_DMAX 100
#define WT_XM_WMAX (WT_XM_KMAX | (WT_XM_DMAX << WT_XM_SHIFT))      /* 25727 */
enum { WT_XMIX_SYN_DIST = 0, WT_XMIX_FX_DIST = 1, WT_XMIX_FX_COMP = 2, WT_XMIX_COUNT = 3 };
static inline int wt_xm_abs(int w) { return w < 0 ? (w < -65535 ? 65535 : -w) : (w > 65535 ? 65535 : w); }     /* the magnitude of a word (any int: no INT_MIN to negate) */
static inline int wt_xm_knob(int w)            /* the knob's value in a word (the compressor's sign kept) */
{
    int m = wt_xm_abs(w) & 255;
    if (m > WT_XM_KMAX) m = WT_XM_KMAX;
    return w < 0 ? -m : m;
}
static inline int wt_xm_dry(int w)             /* the dry share of a word, 0..100 */
{
    int m = wt_xm_abs(w) >> WT_XM_SHIFT;
    return m > WT_XM_DMAX ? WT_XM_DMAX : m;
}
static inline int wt_xm_pack(int knob, int dry)
{
    int m = wt_xm_abs(knob);
    if (m > WT_XM_KMAX) m = WT_XM_KMAX;
    if (dry < 0) dry = 0;
    if (dry > WT_XM_DMAX) dry = WT_XM_DMAX;
    m |= dry << WT_XM_SHIFT;
    return knob < 0 ? -m : m;
}
/* a knob written over a word: the Mix is kept; a bypassed compressor stays bypassed when its amount is turned to 0 (the sign is on the whole magnitude, so -(dry << 8) is a bypassed amount of 0) */
static inline int wt_xm_merge(int knob, int word)
{
    int d = wt_xm_dry(word);
    if (knob == 0 && word < 0) return -(d << WT_XM_SHIFT);
    return wt_xm_pack(knob, d);
}
/* a word with another dry share (the Mix set): the knob and the sign kept, also for a bypassed amount of 0 */
static inline int wt_xm_with_dry(int word, int dry)
{
    int w = wt_xm_pack(wt_xm_knob(word), dry);
    return word < 0 && w >= 0 ? -w : w;
}
/* a whole word made canonical: the knob 0..127, the Mix 0..100, the sign (FX_COMP bypassed) kept even for an amount of 0 */
static inline int wt_xm_norm(int word)
{
    int w = wt_xm_pack(wt_xm_knob(word), wt_xm_dry(word));
    return word < 0 && w > 0 ? -w : w;
}
int wt_xmix_pid(int which);                    /* the parameter that carries a Mix (SYN_DRIVE, FX_DRIVE, FX_COMP), -1 if no such Mix */
int wt_xmix_which(int id);                     /* the Mix a parameter carries, -1 if none */
int wt_param_kmax(int id);                     /* the highest value a knob gives it (127 for the three words, else the descriptor's max) */
void wt_synth_set_param_knob(wt_synth_t *s, int id, int knob);   /* a knob, slider or lock: the three words keep their mix; any other parameter as wt_synth_set_param */
void wt_synth_set_xmix(wt_synth_t *s, int which, int mix);       /* Mix 0..1000 in the word (whole percent: 1000 = fully wet), the knob kept */
int wt_synth_get_xmix(const wt_synth_t *s, int which);           /* 0..1000 */
#endif
void wt_synth_init(wt_synth_t *s);
void wt_synth_load(wt_synth_t *s, uint32_t pct);   /* the audio side tells the synth how busy the last block left the CPU: it sheds unison lanes when over, wins them back when idle */             /* default patch; no tables: call wt_synth_set_table */
void wt_synth_set_table(wt_synth_t *s, int slot, const wt_table_t *t);
void wt_synth_set_shape(wt_synth_t *s, int k, const wt_lfoshape_t *sh);   /* build user shape k (a no-op without WT_LFOSHAPES) */
void wt_synth_set_sample(wt_synth_t *s, int slot, const wt_sample_t *smp);   /* slot 0..WT_NSAMPLES-1; the synth does not own it */
void wt_synth_defaults(wt_synth_t *s);         /* parameters to the descriptor defaults */
void wt_synth_set_param(wt_synth_t *s, int id, int value);   /* clamps */
void wt_synth_note_on(wt_synth_t *s, int note, int vel);
void wt_synth_note_on_ex(wt_synth_t *s, int note, int vel, int accent);   /* accent: lifts the velocity by P_ACCENT and feeds the ACCENT source */
void wt_synth_slide(wt_synth_t *s, int from, int to, int vel, int accent);  /* glide a sounding note to another (no new attack); else a new note */
void wt_synth_note_off(wt_synth_t *s, int note);
/* the player's keys (keyboard, USB MIDI): through the arpeggiator when it is on, else straight to wt_synth_note_on / _off */
void wt_synth_key_on(wt_synth_t *s, int note, int vel);
void wt_synth_key_off(wt_synth_t *s, int note);
void wt_arp_block(wt_synth_t *s);              /* called by the synth every WT_CTL samples */
void wt_arp_stop(wt_synth_t *s);
void wt_chord_set(wt_synth_t *s, int field, int value);   /* 0 MODE, 1 VOICING, 2 STRUM ms, 3 EXTENSION */
void wt_chord_block(wt_synth_t *s);            /* strum stagger, every WT_CTL samples */
void wt_chord_stop(wt_synth_t *s);             /* release every held chord and cancel pending strum notes */
int wt_chord_build(const wt_synth_t *s, int root, uint8_t *out, int max);   /* voiced notes, 0..max; root is already scale-snapped */
void wt_chord_label(const wt_synth_t *s, char *b, int max);                 /* live name, e.g. Cmaj9 · 1ST INV · 25MS */
/* random patterns: notes of the scale (minor pentatonic when it is off), density % of steps, range in octaves 1..3, spice % (accents, slides, long notes) */
void wt_seq_generate(wt_synth_t *s, int pat, int density, int range, int spice);
void wt_seq_init(wt_seq_t *q);                 /* patterns empty, pattern 1 a bass line */
void wt_metro_set(wt_synth_t *s, int field, int value);
void wt_seq_count_in(wt_synth_t *s);          /* four beats, then start pattern at step 1 */
int32_t wt_metro_sample(wt_synth_t *s);       /* dry click after effects, before final clamp */
void wt_seq_play(wt_synth_t *s, int on);       /* start (from step 1) or stop; stopping releases the sequencer's notes */
void wt_seq_queue(wt_synth_t *s, int pat);     /* take pattern pat when the playing one wraps (at once when stopped) */
void wt_seq_clear(wt_pat_t *p);
void wt_seq_set_ext(wt_synth_t *s, int pat, const wt_patx_t *x);   /* null = none (v1) */
void wt_seq_set_fill(wt_synth_t *s, int on);
/* editing a pattern (a bar = 16 steps, at most 64 steps = 4 bars) */
int wt_pat_double(wt_pat_t *p);
int wt_pat_halve(wt_pat_t *p, int keep_second);
int wt_pat_remove(wt_pat_t *p, int from_bar, int nbars);
int wt_pat_loop(wt_pat_t *p, int bar);
int wt_pat_loop_bar(const wt_pat_t *p);
/* a hook for tests: every note the sequencer starts or ends (kind 1 on, 0 off, 2 slide), with the sample it happened on */
extern void (*wt_seq_log)(int kind, int note, int vel, int accent, uint32_t t);
void wt_seq_block(wt_synth_t *s);              /* called by the synth every WT_CTL samples */
void wt_synth_all_off(wt_synth_t *s);
void wt_synth_panic(wt_synth_t *s);
void wt_clk_plan(wt_synth_t *s, int nblk);     /* once per chunk: take the ticks received, fill blk_inc */
uint32_t wt_bpm_x16(const wt_synth_t *s);      /* the tempo the sequencers use, x 16: P_BPM, or the external clock's once it is locked */
void wt_seq_resume(wt_synth_t *s);             /* Continue: run on from where it stopped */
extern void (*wt_midi_out)(uint32_t pkt);      /* the device sets it: a 4-byte USB-MIDI event packet to send */
void wt_midi_in(wt_synth_t *s, uint32_t pkt);  /* a USB-MIDI event packet received: notes, bend, mod wheel, all notes off, on the channels set; the drums' channel plays the drum tracks (General MIDI drum notes) */
int wt_syn_audible(const wt_synth_t *s);       /* mute / solo: is the synth heard now */
#if !WT_NODRUMS
int wt_drums_audible(const wt_synth_t *s);
int wt_track_audible(const wt_synth_t *s, int t);
#endif
/* the second core: the device sets these (null = this core does the work). Defined with the synth so WT-2, which does not link the drums, still has them. */
extern int (*wt_par_run)(void (*fn)(uint32_t), uint32_t arg);   /* 1 = started on the other core */
extern int (*wt_par_wait)(void);                                /* 0 = done; nonzero = it failed: run the job here */
void wt_synth_bend(wt_synth_t *s, int v);
void wt_synth_modwheel(wt_synth_t *s, int v);
int wt_synth_active_voices(const wt_synth_t *s);
int wt_voice_lanes(const wt_synth_t *s, int i);   /* WT-2: unison lanes given to voice i this block (0 if it is silent). WT-1: 0 */
/* interleaved stereo int16; frames must be a multiple of WT_CTL */
extern uint32_t (*wt_clock)(void);            /* a free-running tick counter for the performance page (the device sets it; null = off) */
void wt_synth_render(wt_synth_t *s, int16_t *out, int frames);
