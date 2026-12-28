/* SPDX-License-Identifier: GPL-3.0-only */
/* WT-1 app: the synth, the command queue between the main loop and the audio interrupt, a first screen.
 * Part of the unity build (wt1.c), after the HAL, usb.c, panel.c and plat_fm1.c.
 *
 * One context touches the synth: the audio ISR. The main loop (keys, knobs, screen) and USB MIDI hand it commands
 * through a small ring; the screen only reads the parameter mirror and the (read only) table data. */
#include "wt_core.h"
#include "wt_data.h"
#include "wt_patch.h"
#include "seq_live.h"
#include "wt_out.h"                           /* rc37 (card #2390): the speaker / USB split */
#if !WT_NODRUMS
#include "wt_drums.h"
#endif

extern void (*wt_idle)(void);          /* core/wt_build.c: called between frames while a table builds */

static wt_synth_t synth;
#if !WT_NODRUMS
static wt_drums_t drums __attribute__((section(".pool")));      /* both kits and the drum patterns */
#endif
#if WT_NODRUMS && !defined(WT_DATA_WT2)
#error "WT-2 needs its own wt_data (tools/gen_wt_data built with -DWT_NODRUMS=1): rc22, card #1463"
#endif
#if !WT_NODRUMS
static wt_table_t wtab[WT_NTABLES];
/* 31 internal frames x 1152 samples of mip levels each: 71 KB per table, in the pool */
#define WT_TAB_SAMPLES (WT_FAC_NINT * 1152)
static int16_t wtab_mem[WT_NTABLES][WT_TAB_SAMPLES] __attribute__((section(".pool")));
#endif
static wt_sample_t wsmp[3];

/* parameters a patch change leaves alone: the setup and the song-level settings */
#if WT_NODRUMS
static const uint8_t WT_KEEP[] = {P_SYN_MUTE, P_MIDI_CH, P_MIDI_OUTCH, P_USB_AUDIO, P_CORE2, P_SCALE, P_ROOT, P_SCALE_SEQ, P_CLK_SRC, P_CLK_SS};   /* DR_MUTE's slot is DIST_THR, MIDI_DRCH's is RV_PRE (rc15): a patch's own */
#else
static const uint8_t WT_KEEP[] = {P_SYN_MUTE, P_DR_MUTE, P_MIDI_CH, P_MIDI_DRCH, P_MIDI_OUTCH, P_USB_AUDIO, P_CORE2, P_SCALE, P_ROOT, P_SCALE_SEQ, P_CLK_SRC, P_CLK_SS};
#endif
#define WT_NKEEP ((uint32_t)sizeof WT_KEEP)

/* ---- commands: main loop and USB MIDI -> audio ISR ---- */
enum { WC_ON, WC_OFF, WC_PARAM, WC_BEND, WC_MOD, WC_ALLOFF, WC_PATCH, WC_PLAY, WC_QUEUE, WC_DHIT, WC_DQUEUE, WC_DSET, WC_DMUTE, WC_PANIC, WC_METRO, WC_COUNT, WC_TABLE
#if WT_NODRUMS
       , WC_XMIX                 /* rc32: a = WT_XMIX_*, b = the dry share 0..100 (the Mix in the high bits of SYN_DRIVE / FX_DRIVE / FX_COMP) */
       , WC_CHORD                /* Chord Mode: a = field 0..3, b = value; not a patch parameter */
#endif
};
#define WCQ 64u
static volatile uint8_t wq_t[WCQ], wq_a[WCQ];
static volatile int16_t wq_b[WCQ];
static volatile uint32_t wq_w, wq_r;
static int16_t wpatch[P_COUNT];                 /* a patch being loaded: written by the main loop, taken by the ISR */
static volatile uint8_t wpatch_pending;
static volatile uint32_t wq_dropped;

static void wq_put(uint8_t t, uint8_t a, int16_t b)
{
    uint32_t w = wq_w;
    if (w - wq_r >= WCQ) { wq_dropped++; return; }
    wq_t[w % WCQ] = t; wq_a[w % WCQ] = a; wq_b[w % WCQ] = b;
    RING_PUBLISH();
    wq_w = w + 1u;
}

#if WT_NODRUMS
/* ---- rc23 (cards #1457, #1459): the wavetables in RAM (wt_tabs.c), and what it needs from here ---- */
#define TAB_POOL __attribute__((section(".pool")))
static void tab_port_set(int id, const wt_table_t *t);
static const int16_t *tab_port_old(int i, int *nint, int *nsrc, int *expand)
{
    static const int16_t *const F[3] = {wt_fac_frames_0, wt_fac_frames_1, wt_fac_frames_2};
    *nint = wt_fac_nint[i]; *nsrc = wt_fac_nsrc[i]; *expand = wt_fac_expand[i];
    return F[i];
}
/* rc25 (cards #1461, #1462): the user tables in the flash (core/wt_utab.c), read in place through the plain XIP window, scanned at
 * power-on and again after each change (wt_usx.c) */
#include "wt_int.h"
#define USX_BASE 0xA0000u
#define USX_SIZE 0x3C000u                           /* 240 KiB: up to the panel's calibration sectors at 0xDC000 */
static wt_utab_t ut;
static const uint8_t *ut_area(void) { return flash_ok ? fm1_xip_ptr(USX_BASE) : 0; }
static void ut_scan(void)
{
    const uint8_t *a = ut_area();
    if (a) wt_utab_scan(a, USX_SIZE, &ut);
    else { uint8_t *z = (uint8_t *)&ut; uint32_t i; for (i = 0; i < sizeof ut; i++) z[i] = 0; }
}
static const uint8_t *tab_port_pack(int id, int *len)      /* 3..31: the packed factory tables; 32..63: the user tables */
{
    if (id >= 3 + WT_PACK_COUNT && id < 3 + WT_PACK_COUNT + WTU_IDS) {
        int k = id - (3 + WT_PACK_COUNT);
        if (!ut.blob[k]) return 0;
        *len = ut.len[k];
        return ut.blob[k];
    }
    if (id < 3 || id >= 3 + WT_PACK_COUNT) return 0;
    *len = (int)(wt_pack_off[id - 2] - wt_pack_off[id - 3]);
    return wt_pack_data + wt_pack_off[id - 3];
}
static uint32_t tab_port_ms(void) { return fm1_ms; }
#include "wt_tabs.c"
/* The audio interrupt changes what a table number plays, between two blocks (WC_TABLE, below). This returns when it has
 * taken every command up to that one: from then on no block reads what the number played before. Until wt_boot is done
 * the interrupt is not running and nothing is reading: the change is made here. Should the interrupt ever not answer
 * (100 ms, or a long count if the clock itself has stopped), the change is made here as well rather than hang. */
static uint8_t tab_live;
static void tab_port_set(int id, const wt_table_t *t)
{
    uint32_t t0 = fm1_ms, w, d0, spins = 0;
    int ent = 0, i;
    if (!tab_live) { wt_synth_set_table(&synth, id, t); return; }
    for (i = 0; i < TAB_UNITS; i++) if (t == &tabs.e[i].t) ent = i + 1;
    do {
        while (wq_w - wq_r >= WCQ - 1u && fm1_ms - t0 < 100u && ++spins < 4000000u) fm1_wdt_feed();
        d0 = wq_dropped;
        wq_put(WC_TABLE, (uint8_t)id, (int16_t)ent);
    } while (wq_dropped != d0 && fm1_ms - t0 < 100u && ++spins < 4000000u);
    w = wq_w;
    while ((int32_t)(wq_r - w) < 0 && fm1_ms - t0 < 100u && ++spins < 4000000u) fm1_wdt_feed();
    if ((int32_t)(wq_r - w) < 0) wt_synth_set_table(&synth, id, t);
}
#endif

static void wt_apply(uint8_t t, uint8_t a, int16_t b)
{
    switch (t) {
#if WT_NODRUMS
    case WC_TABLE: wt_synth_set_table(&synth, a, b > 0 && b <= TAB_UNITS ? &tabs.e[b - 1].t : 0); break;
#endif
    case WC_ON: wt_synth_key_on(&synth, a, b); break;
    case WC_OFF: wt_synth_key_off(&synth, a); break;
    case WC_PARAM: wt_set_param_live(&synth, a, b); break;          /* rc12: a lock on it holds until its step ends */
#if WT_NODRUMS
        case WC_XMIX: wt_set_xmix_live(&synth, a, b); break;
        case WC_CHORD: wt_chord_set(&synth, a, b); break;
#endif
    case WC_BEND: wt_synth_bend(&synth, b); break;
    case WC_MOD: wt_synth_modwheel(&synth, b); break;
    case WC_ALLOFF: wt_synth_all_off(&synth); break;
    case WC_PLAY: wt_seq_play(&synth, a);
#if !WT_NODRUMS
        wt_drums_play(&synth, a);
#endif
        break;
    case WC_METRO: wt_metro_set(&synth, a, b); break;
    case WC_COUNT: wt_seq_count_in(&synth); break;
    case WC_PANIC: wt_synth_panic(&synth); break;
#if !WT_NODRUMS
    case WC_DHIT: wt_drums_hit(&synth, a, b); break;
    case WC_DQUEUE: wt_drums_queue(&synth, a); break;
    case WC_DSET: wt_drums_set(&drums, (a >> 4) & 1, a & 15, (b >> 8) & 15, b & 127); break;      /* kit << 4 | track; i << 8 | value */
    case WC_DMUTE: if ((a & 255) < WT_DTRACKS) drums.mute[a] = (uint8_t)(b > 2 ? 2 : b); break;
#endif
    case WC_QUEUE: wt_seq_queue(&synth, a); break;
    default: {      /* WC_PATCH */
        uint32_t i;
        int16_t keep[WT_NKEEP];
        for (i = 0; i < WT_NKEEP; i++) keep[i] = synth.p[WT_KEEP[i]];
        wt_synth_all_off(&synth);
        for (i = 0; i < P_COUNT; i++) wt_synth_set_param(&synth, (int)i, wpatch[i]);
        for (i = 0; i < WT_NKEEP; i++) wt_synth_set_param(&synth, WT_KEEP[i], keep[i]);       /* the setup (MIDI, USB audio), the mixer's mute / solo and the scale outlive a patch change */
        wt_locks_rebase(&synth);                                                              /* rc12: a step's locks end on the new patch's values */
        wpatch_pending = 0;
        break; }
    }
}

static void wt_drain(void)                      /* audio ISR, before each render */
{
    uint32_t n = 0, pkt;
    while (wq_r != wq_w && n++ < WCQ) {
        uint32_t r = wq_r;
        wt_apply(wq_t[r % WCQ], wq_a[r % WCQ], wq_b[r % WCQ]);
        wq_r = r + 1u;
    }
    while (plat_midi_in(&pkt)) wt_midi_in(&synth, pkt);          /* USB MIDI: notes, bend, mod wheel on the channels set; the drums' channel plays the drum tracks */
}

/* ---- audio: n = 256 frames, the codec's 24-bit samples in int32 (X0X's default level: 6 dB under full scale) ---- */
/* rc37 (card #2390): USB audio gets the block before the MASTER pot, at the USB OUT level (wt_out.h); the pot scales the speaker's copy only */
static int16_t rbuf[2u * 256u];
static void wt_render(int32_t *o, uint32_t n, wt_tap_fn usb_tap)
{
    wt_drain();
    wt_synth_render(&synth, rbuf, (int)n);
    wt_out_block(o, rbuf, n, synth.p[P_USB_AUDIO] != 0, (int32_t)plat_master(), usb_tap);   /* USB AUDIO switch (after the drain, as before); MASTER pot 0..4096 */
}

/* the second core renders the drums while this one renders the synth (the CORE 2 switch on the LEVELS page); one core when it is off or did not start */
static int wt_par_run_fn(void (*fn)(uint32_t), uint32_t arg) { return synth.p[P_CORE2] && plat_cpu2_run(fn, arg); }

/* ---- boot: build the factory tables from the generated frames, set the synth up ---- */
static void wt_idle_hook(void) { fm1_wdt_feed(); }

static int wt_boot(void)
{
#if !WT_NODRUMS
    static const char *const NAME[3] = {"BASIC SHP", "FOLD-SINE", "ODD-EVEN"};
    const int16_t *frames[3] = {wt_fac_frames_0, wt_fac_frames_1, wt_fac_frames_2};
#endif
    const int16_t *loops[3] = {wt_loop_0, wt_loop_1, wt_loop_2};
    static const char *const LN[3] = {"CRACKLE", "AIR", "RUMBLE"};
    int i, rc = 0;
    wt_idle = wt_idle_hook;
#if WT_NODRUMS
    wt_synth_init(&synth);
    wt_tabs_init();                         /* rc23: the first three tables at power-on, as ever; the others when a patch names them */
    for (i = 0; i < WT_NTABLES; i++) rc |= wt_tabs_load_now(i);
    tab_live = 1;                           /* from here the audio interrupt switches tables (tab_port_set) */
#else
    for (i = 0; i < WT_NTABLES; i++)
        rc |= wt_table_build_levels(&wtab[i], NAME[i], frames[i], wt_fac_nint[i], wt_fac_nsrc[i], wt_fac_expand[i], 1, wtab_mem[i], WT_TAB_SAMPLES);
    wt_synth_init(&synth);
#endif
#if !WT_NODRUMS
    wt_drums_init(&drums);
    wt_synth_set_drums(&synth, &drums);
#endif
#if !WT_NODRUMS
    for (i = 0; i < WT_NTABLES; i++) wt_synth_set_table(&synth, i, &wtab[i]);
#endif
    for (i = 0; i < 3; i++) {
        str_cpy(wsmp[i].name, LN[i], sizeof wsmp[i].name);
        wsmp[i].d = loops[i]; wsmp[i].n = WT_LOOP_N; wsmp[i].owned = 0;
        wt_synth_set_sample(&synth, i, &wsmp[i]);
    }
    return rc;
}

/* ---- rc25 (card #1462): tables sent over USB (wt_usx.c) ---- */
#if WT_NODRUMS
static int usx_io_erase(uint32_t off) { return st_erase(USX_BASE + off); }
static int usx_io_prog(uint32_t off, const uint8_t *src, uint32_t n) { audio_silence(); return st_prog(USX_BASE + off, src, n); }   /* QA of rc25: a program stops the audio code like an erase does */
static void usx_io_idle(void) { fm1_wdt_feed(); }
static const wt_utab_io_t usx_io = {usx_io_erase, usx_io_prog, usx_io_idle};
static const uint8_t *usx_port_area(uint32_t *size) { *size = USX_SIZE; return ut_area(); }
static const wt_utab_io_t *usx_port_io(void) { return &usx_io; }
static void usx_port_alloff(void) { wq_put(WC_ALLOFF, 0, 0); }
static void usx_port_event(int ev, int id);
#include "wt_usx.c"
#endif

/* ---- the screens and controls (wt_ui.c: also built on the Mac by tests/ui_host.c) ---- */
#include "wt_ui.c"
#if WT_NODRUMS
static void usx_port_event(int ev, int id)
{
    char nm[12];
    nm[0] = 0;
    if (ev == USX_EV_BEGIN) { ui_toast("RECEIVING A TABLE", "KEEP POWER ON"); return; }
    if (ev == USX_EV_PIECE) { char pc[24]; fmt_int(pc, (int)(usx_w.got * 100u / usx_w.len)); str_cpy(pc + str_len(pc), " PERCENT", 10); ui_toast("RECEIVING A TABLE", pc); return; }
    ut_scan();                                  /* what the flash holds now */
    if (ev == USX_EV_WIPED) { int k; for (k = 0; k < WTU_IDS; k++) wt_tabs_forget(3 + WT_PACK_COUNT + k); ui_toast("USER TABLES ERASED", ""); return; }
    if (id >= 0 && id < WTU_IDS) wt_tabs_forget(3 + WT_PACK_COUNT + id);
    if (ev == USX_EV_SAVED && id >= 0 && ut.blob[id]) { wt_pack_name(ut.blob[id], nm); ui_toast("TABLE SAVED", nm); }
    else if (ev == USX_EV_DELETED) ui_toast("TABLE DELETED", "");
    else ui_toast("TABLE NOT SAVED", "");
}
#endif
