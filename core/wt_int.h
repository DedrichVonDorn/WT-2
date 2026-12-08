/* SPDX-License-Identifier: GPL-3.0-only
 * WT-1 core internals: shared lookup tables (built once by wt_global_init). */
#pragma once
#include "wt_core.h"

#ifdef WT_DEVICE
#define WT_TAB const                   /* the device's tables are generated const data (tools/gen_wt_data) */
#else
#define WT_TAB
#endif
extern WT_TAB int16_t wt_sin1024[1024];       /* Q15 sine, one cycle */
extern WT_TAB uint32_t wt_inc_tbl[193];       /* phase increment of MIDI note 0 raised by i/192 of an octave... see wt_pitch_inc */
extern WT_TAB uint32_t wt_g_tbl[1351];        /* SVF g = tan(pi fc / fs), Q24, index = cutoff in 0.1 semitone */
extern WT_TAB uint32_t wt_atk_step[1001];     /* env level step per sample (level is Q30) */
extern WT_TAB uint32_t wt_coef[1001];         /* exponential coefficient per sample, Q24 */
extern WT_TAB uint32_t wt_samples[1001];      /* delay / hold length in samples */
extern WT_TAB uint32_t wt_lfo_inc[1001];      /* LFO phase increment per sample */
extern WT_TAB int16_t wt_pan_l[129], wt_pan_r[129];   /* Q15 equal-power pan, index 0 (left) .. 128 (right) */

uint32_t wt_isqrt(uint64_t x);
uint32_t wt_pitch_inc(int32_t semi256);        /* phase increment (cycles/sample * 2^32) for a pitch in 1/256 semitone */

void wt_analyse(const int16_t *x, int32_t *a, int32_t *b, int kmax);
void wt_synth_cycle(int16_t *out, const int32_t *a, const int32_t *b, int H, int M, int taper_pct);

#if WT_NODRUMS
/* WT-2 from rc23 (card #1456): packed wavetables (wt_pack.c) and the builder taken a frame at a time (wt_build.c) */
#define WTP_MAGIC 0xA7
#define WTP_HDR 16
#define WTP_MAXFRAMES 16
#define WTP_MAXH 127
int wt_pack_check(const uint8_t *blob, int maxlen);      /* the blob's length if it can be unpacked, else 0 */
int wt_pack_frames(const uint8_t *blob);
void wt_pack_name(const uint8_t *blob, char name[12]);
void wt_pack_frame(const uint8_t *blob, int f, int32_t *a, int32_t *b, int kmax);
/* A table built a frame at a time, so the keyboard can do it between other work: begin, then every frame once, in any order.
 * A frame's levels are whole or not yet written: the table may be given to the synth only after the last frame. */
int wt_table_begin(wt_table_t *t, const char *name, int nint, int nsrc, int expand, int morph, int16_t *mem, int cap);
void wt_table_frame_harm(wt_table_t *t, int f, const int32_t *a, const int32_t *b);     /* harmonics 1..t->H[0] */
void wt_table_frame_wave(wt_table_t *t, int f, const int16_t *frame);                   /* WT_N samples */
int wt_table_build_packed(wt_table_t *t, const uint8_t *blob, int16_t *mem, int cap);   /* all frames at once (hosts, tests) */

/* user wavetables in the flash (wt_utab.c, card #1461): the directory. Read-only here. */
#define WTU_HDR 8
#define WTU_ENT 8
#define WTU_IDS 32
#define WTU_MARK 0xE5
#define WTU_ST_HEADER 0xFF
#define WTU_ST_BODY 0xFE
#define WTU_ST_VALID 0x7E
#define WTU_ST_GONE 0x00
typedef struct {
    const uint8_t *blob[WTU_IDS];       /* the packed table for each id, or NULL */
    uint16_t len[WTU_IDS];
    uint32_t at[WTU_IDS];               /* where its entry starts */
    uint32_t end;                       /* where the next entry would start */
    uint8_t count, damaged, present;
} wt_utab_t;
int wt_utab_scan(const uint8_t *area, uint32_t size, wt_utab_t *u);
uint32_t wt_utab_room(const wt_utab_t *u, uint32_t size);
uint32_t wt_utab_sum(const uint8_t *blob, int len);
int wt_utab_entries(const uint8_t *area, uint32_t size, int id, uint32_t *at, int max);
int wt_utab_header(uint8_t hdr[WTU_ENT], int id, const uint8_t *blob, int len);

/* the writer (card #1462): tables sent to the keyboard are appended to the area a chunk at a time and only become valid when the
 * whole table has arrived and passed its checks. All flash access goes through wt_utab_io_t (the keyboard's flash code, or a
 * simulated flash in the tests); offsets are from the start of the area. */
#define WTU_SECTOR 4096u
#define WTU_SLOT 0x14000u               /* the FM-1's user sample slots share this area: 3 of 80 KiB (firmware/src/app/slots.c) */
#define WTU_MAXLEN 4352u                /* the longest packed table that is accepted (16 frames of 127 harmonics are 4,176 bytes) */
#define WTU_ALLOFF_NONE 0
enum { WTU_OK = 0, WTU_E_NONE = 1, WTU_E_BAD = 2, WTU_E_ORDER = 3, WTU_E_ARG = 4, WTU_E_FLASH = 6, WTU_E_FULL = 7, WTU_E_DAMAGED = 9 };
typedef struct {
    int (*erase)(uint32_t off);                                         /* erase the 4 KiB sector at off; 0 = ok */
    int (*prog)(uint32_t off, const uint8_t *src, uint32_t n);          /* program n bytes (bits only go 1 to 0); 0 = ok */
    void (*idle)(void);                                                 /* between slow steps (feeds the watchdog); may be NULL */
} wt_utab_io_t;
typedef struct {
    const wt_utab_io_t *io;
    const uint8_t *area;
    uint32_t size, at, len, sum, got;
    int id, active;
} wt_utab_w_t;
int wt_utab_slots(const uint8_t *area, uint32_t size);                  /* bit k set: sample slot k ("FSMP" header) starts here */
int wt_utab_begin(wt_utab_w_t *w, const wt_utab_io_t *io, const uint8_t *area, uint32_t size, int id, uint32_t len, uint32_t sum);
int wt_utab_put(wt_utab_w_t *w, const uint8_t *p, uint32_t n);
int wt_utab_end(wt_utab_w_t *w);
int wt_utab_delete(const wt_utab_io_t *io, const uint8_t *area, uint32_t size, int id);      /* WTU_OK, WTU_E_NONE, WTU_E_FLASH */
int wt_utab_wipe(const wt_utab_io_t *io, const uint8_t *area, uint32_t size);
#endif
