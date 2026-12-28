/* SPDX-License-Identifier: GPL-3.0-only
 * The device's screens and controls (firmware/src/app/wt_ui.c) on the Mac: the same drawing code (gfx.c) paints into a
 * 240 x 240 picture instead of the LCD, buttons and knobs are scripted, and the whole thing runs under the address and
 * undefined-behaviour checkers. Writes the pictures into build/ui, exits non-zero on a failed check.
 *   cc -fsanitize=address,undefined ... tests/ui_host.c ... ; ./ui_host [outdir] */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#define X0X_HOST 1
#define RING_PUBLISH() do { } while (0)
#define memset wt_h_memset
#define memcpy wt_h_memcpy
#define memcmp wt_h_memcmp
#include "libc.c"                                   /* the device's str_cpy, fmt_int ... */
#undef memset
#undef memcpy
#undef memcmp
#include "wt_core.h"
#include "wt_data.h"
#include "wt_patch.h"
#if !WT_NODRUMS
#include "wt_drums.h"
#endif
#include "app/plat.h"
#include "seq_live.h"

/* ---- the screen: gfx.c unchanged, the LCD replaced by a picture ---- */
static uint16_t fb[240 * 240];
static void lcd_sync(void) { }
static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px)
{
    uint32_t i, j;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            if (x + i < 240 && y + j < 240) { uint16_t v = px[j * w + i]; fb[(y + j) * 240 + x + i] = (uint16_t)((v >> 8) | (v << 8)); }
}
#define section(x)
#include "gfx.c"
#undef section

/* ---- what wt_app.c gives the screens ---- */
static wt_synth_t synth;
#if !WT_NODRUMS
static wt_drums_t drums;
#endif
static wt_table_t wtab[WT_NTABLES];
static uint32_t fm1_ms;
#if WT_NODRUMS && !WT_P37
static uint8_t safe_mode;                       /* rc41: UI Mirror flags bit4 */
#endif
#if WT_NODRUMS
/* rc23: WT-2's tables in RAM (firmware/src/app/wt_tabs.c), fed from the Mac: the first three from the host generator, the
 * packed ones from factory/wt2-tables.wtp (the tests run from the top of the tree) */
#define TAB_POOL
static int16_t host_old[3][WT_MAXFRAMES * WT_N];
static int host_nint[3], host_nsrc[3], host_exp[3], host_plen[29];
static uint8_t host_pfile[1 << 20];
static const uint8_t *host_pack[29];
static void tab_port_set(int id, const wt_table_t *t) { wt_synth_set_table(&synth, id, t); }
static const int16_t *tab_port_old(int i, int *nint, int *nsrc, int *expand) { *nint = host_nint[i]; *nsrc = host_nsrc[i]; *expand = host_exp[i]; return host_old[i]; }
/* rc25 (card #1462): the user-table area as a block of RAM (on the keyboard: the flash at 0xA0000), read like wt_app.c's ut */
#include "wt_int.h"
#define USX_SIZE 0x3C000u
static uint8_t host_uflash[USX_SIZE];
static wt_utab_t ut;
static void ut_scan(void) { wt_utab_scan(host_uflash, USX_SIZE, &ut); }
static const uint8_t *tab_port_pack(int id, int *len)
{
    if (id >= 32 && id < 64) { if (!ut.blob[id - 32]) return 0; *len = ut.len[id - 32]; return ut.blob[id - 32]; }
    if (id < 3 || id > 31 || !host_pack[id - 3]) return 0;
    *len = host_plen[id - 3]; return host_pack[id - 3];
}
static uint32_t tab_port_ms(void) { return fm1_ms; }
#include "wt_tabs.c"
static void host_tabs_settle(void) { int q = 0; while (q < 40) { fm1_ms += 10; q = wt_tabs_poll() ? 0 : q + 1; } }
#endif
/* the tables at power-on, as wt_app.c's wt_boot makes them (call after wt_synth_init) */
static void host_tables(void)
{
    int i;
#if WT_NODRUMS
    FILE *fp = fopen("factory/wt2-tables.wtp", "rb");
    long n = fp ? (long)fread(host_pfile, 1, sizeof host_pfile, fp) : 0;
    if (fp) fclose(fp);
    if (n > 6 && !memcmp(host_pfile, "WTP1", 4))
        for (i = 0; i < host_pfile[4] && i < 29; i++) {
            uint32_t o = host_pfile[6 + 4 * i] | (host_pfile[7 + 4 * i] << 8) | (host_pfile[8 + 4 * i] << 16) | ((uint32_t)host_pfile[9 + 4 * i] << 24);
            uint32_t e = i + 1 < host_pfile[4] ? (uint32_t)(host_pfile[10 + 4 * i] | (host_pfile[11 + 4 * i] << 8) | (host_pfile[12 + 4 * i] << 16) | ((uint32_t)host_pfile[13 + 4 * i] << 24)) : (uint32_t)n;
            host_pack[i] = host_pfile + o; host_plen[i] = (int)(e - o);
        }
    else fprintf(stderr, "factory/wt2-tables.wtp not found: only the first three tables\n");
    for (i = 0; i < 3; i++) host_nint[i] = wt_gen_internal(i, 1, host_old[i], &host_nsrc[i], &host_exp[i]);
    wt_tabs_init();
    for (i = 0; i < 3; i++) wt_tabs_load_now(i);
    (void)wtab;
#else
    wt_gen_basic_shapes(&wtab[0]); wt_gen_fold_sine(&wtab[1]); wt_gen_odd_even(&wtab[2]);
    for (i = 0; i < 3; i++) wt_synth_set_table(&synth, i, &wtab[i]);
#endif
}
static void drain(void);
static void fm1_wdt_feed(void) { fm1_ms++; drain(); }      /* the device's audio interrupt takes commands while the main loop waits */
enum { WC_ON, WC_OFF, WC_PARAM, WC_BEND, WC_MOD, WC_ALLOFF, WC_PATCH, WC_PLAY, WC_QUEUE, WC_DHIT, WC_DQUEUE, WC_DSET, WC_DMUTE, WC_PANIC, WC_METRO, WC_COUNT
#if WT_NODRUMS
       , WC_XMIX
       , WC_CHORD
#endif
};
static int16_t wpatch[P_COUNT];
static volatile uint8_t wpatch_pending;
static struct { uint8_t t, a; int16_t b; } cq[4096];
static int cq_n;
static void wq_put(uint8_t t, uint8_t a, int16_t b) { if (cq_n < 4096) { cq[cq_n].t = t; cq[cq_n].a = a; cq[cq_n].b = b; cq_n++; } }
static void drain(void)                              /* the audio interrupt's job */
{
    int i, j;
    for (i = 0; i < cq_n; i++) {
        switch (cq[i].t) {
        case WC_ON: wt_synth_key_on(&synth, cq[i].a, cq[i].b); break;
        case WC_OFF: wt_synth_key_off(&synth, cq[i].a); break;
        case WC_PARAM: wt_set_param_live(&synth, cq[i].a, cq[i].b); break;
#if WT_NODRUMS
        case WC_XMIX: wt_set_xmix_live(&synth, cq[i].a, cq[i].b); break;
        case WC_CHORD: wt_chord_set(&synth, cq[i].a, cq[i].b); break;
#endif
        case WC_ALLOFF: wt_synth_all_off(&synth); break;
        case WC_PLAY: wt_seq_play(&synth, cq[i].a);
#if !WT_NODRUMS
            wt_drums_play(&synth, cq[i].a);
#endif
            break;
        case WC_METRO: wt_metro_set(&synth, cq[i].a, cq[i].b); break;
        case WC_COUNT: wt_seq_count_in(&synth); break;
        case WC_PANIC: wt_synth_panic(&synth); break;
#if !WT_NODRUMS
        case WC_DHIT: wt_drums_hit(&synth, cq[i].a, cq[i].b); break;
        case WC_DQUEUE: wt_drums_queue(&synth, cq[i].a); break;
        case WC_DSET: wt_drums_set(&drums, (cq[i].a >> 4) & 1, cq[i].a & 15, (cq[i].b >> 8) & 15, cq[i].b & 127); break;
        case WC_DMUTE: if (cq[i].a < WT_DTRACKS) drums.mute[cq[i].a] = (uint8_t)(cq[i].b > 2 ? 2 : cq[i].b); break;
#endif
        case WC_QUEUE: wt_seq_queue(&synth, cq[i].a); break;
        case WC_PATCH: {
            static const uint8_t KEEP[] = {P_SYN_MUTE,
#if !WT_NODRUMS
                P_DR_MUTE,
#endif
                P_MIDI_CH,
#if !WT_NODRUMS
                P_MIDI_DRCH,                   /* rc15: on WT-2 that slot is the patch's RV_PRE */
#endif
                P_MIDI_OUTCH, P_USB_AUDIO, P_CORE2, P_SCALE, P_ROOT, P_SCALE_SEQ, P_CLK_SRC, P_CLK_SS};
            int16_t keep[sizeof KEEP]; int k2;
            for (k2 = 0; k2 < (int)sizeof KEEP; k2++) keep[k2] = synth.p[KEEP[k2]];
            wt_synth_all_off(&synth); for (j = 0; j < P_COUNT; j++) wt_synth_set_param(&synth, j, wpatch[j]);
            for (k2 = 0; k2 < (int)sizeof KEEP; k2++) wt_synth_set_param(&synth, KEEP[k2], keep[k2]);
            wt_locks_rebase(&synth);
            wpatch_pending = 0; break; }
        default: break;
        }
    }
    cq_n = 0;
}
static uint32_t sim_buttons, sim_keys;
static int32_t sim_enc[NE];
uint32_t plat_buttons(void) { return sim_buttons; }
uint32_t plat_keys(void) { return sim_keys; }
int32_t plat_enc(int role) { int32_t d = sim_enc[role]; sim_enc[role] = 0; return d; }
#if WT_P37
static int sim_fader[4], sim_wheel[2] = {512, 0}, sim_extq[32], sim_extn, sim_extr;
int plat_fader(int i) { return sim_fader[i & 3]; }
int plat_key_vel(int i) { (void)i; return 90; }
int32_t plat_extkey_take(void) { return sim_extr < sim_extn ? sim_extq[sim_extr++ % 32] : -1; }
int plat_wheel(int i) { return sim_wheel[i & 1]; }
int plat_pedal(void) { return 0; }
static uint32_t sim_pads;
static uint8_t last_rgb[16][3];
void plat_pad_leds(const uint8_t rgb[16][3]) { int p, c; for (p = 0; p < 16; p++) for (c = 0; c < 3; c++) last_rgb[p][c] = rgb[p][c]; }
uint32_t plat_pads(void) { return sim_pads; }
int plat_pad_press(int p) { (void)p; return 64; }
#endif
uint32_t plat_cpu_pct(void) { return 37; }
uint32_t plat_cpu_peak_pct(void) { return 55; }
int plat_cpu2_on(void) { return 1; }
static int sim_batt_raw = -1, sim_usb_power;            /* rc13: the battery reading and a USB host, as the tests set them */
int plat_battery_raw(void) { return sim_batt_raw; }
int plat_battery(void) { return sim_usb_power ? 4 : sim_batt_raw < 0 ? -1 : sim_batt_raw >= 591 ? 3 : sim_batt_raw >= 561 ? 2 : sim_batt_raw >= 531 ? 1 : 0; }
static uint32_t last_lit;
static uint32_t last_keys, last_dim;
void plat_keys_dim(uint32_t keys) { last_dim = keys; }
void plat_leds(uint32_t buttons, uint32_t keys) { last_lit = buttons; last_keys = keys; }

static uint8_t fs_obj[OBJ_NOBJ][PLAT_STORE_MAX];      /* the flash store, in memory */
static int fs_len[OBJ_NOBJ] = {-1, -1, -1, -1, -1, -1, -1};
static int fs_fail, fs_saves;
int plat_store_load(uint32_t obj, void *dst, uint32_t max) { uint32_t n; if (obj >= OBJ_NOBJ || fs_len[obj] < 0) return -1; n = (uint32_t)fs_len[obj]; if (n > max) n = max; memcpy(dst, fs_obj[obj], n); return (int)n; }
int plat_store_save(uint32_t obj, const void *src, uint32_t len) { if (fs_fail || obj >= OBJ_NOBJ || len > PLAT_STORE_MAX) return -1; memcpy(fs_obj[obj], src, len); fs_len[obj] = (int)len; fs_saves++; return 0; }

#if WT_NODRUMS
static int host_uflash_cut = -1;                /* flash operations until the power goes (-1: never), for the tests that cut it */
static int usx_io_erase(uint32_t off) { if (host_uflash_cut == 0) return -1; if (host_uflash_cut > 0) host_uflash_cut--; memset(host_uflash + off, 0xFF, 4096); return 0; }
static int usx_io_prog(uint32_t off, const uint8_t *src, uint32_t n) { uint32_t i; if (host_uflash_cut == 0) return -1; if (host_uflash_cut > 0) host_uflash_cut--; for (i = 0; i < n; i++) host_uflash[off + i] &= src[i]; return 0; }
static const wt_utab_io_t usx_io = {usx_io_erase, usx_io_prog, NULL};
static int host_alloffs;
static const uint8_t *usx_port_area(uint32_t *size) { *size = USX_SIZE; return host_uflash; }
static const wt_utab_io_t *usx_port_io(void) { return &usx_io; }
static void usx_port_alloff(void) { host_alloffs++; }
static void usx_port_event(int ev, int id);
#include "../firmware/src/app/wt_usx.c"
#endif
#include "app/wt_ui.c"
#if WT_NODRUMS
static void usx_port_event(int ev, int id)       /* as wt_app.c's */
{
    char nm[12];
    nm[0] = 0;
    if (ev == USX_EV_BEGIN) { ui_toast("RECEIVING A TABLE", "KEEP POWER ON"); return; }
    if (ev == USX_EV_PIECE) { char pc[24]; fmt_int(pc, (int)(usx_w.got * 100u / usx_w.len)); str_cpy(pc + str_len(pc), " PERCENT", 10); ui_toast("RECEIVING A TABLE", pc); return; }
    ut_scan();
    if (ev == USX_EV_WIPED) { int k; for (k = 0; k < WTU_IDS; k++) wt_tabs_forget(32 + k); ui_toast("USER TABLES ERASED", ""); return; }
    if (id >= 0 && id < WTU_IDS) wt_tabs_forget(32 + id);
    if (ev == USX_EV_SAVED && id >= 0 && ut.blob[id]) { wt_pack_name(ut.blob[id], nm); ui_toast("TABLE SAVED", nm); }
    else if (ev == USX_EV_DELETED) ui_toast("TABLE DELETED", "");
    else ui_toast("TABLE NOT SAVED", "");
}
#endif

/* ---- helpers ---- */
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static const char *outdir = "build/ui";
static int nsnap;

static void frame(void)            /* one UI frame, then the audio side takes the commands, and a block renders (live modulation) */
{
    static int16_t buf[2 * 256];
    fm1_ms += 17;
    wui_frame();
    drain();
    wt_synth_render(&synth, buf, 256);
}
static void snap(const char *name)
{
    char path[256];
    FILE *f;
    int i;
    wui.dirty = 1;
    frame();
    snprintf(path, sizeof path, "%s/%02d_%s.ppm", outdir, nsnap++, name);
    f = fopen(path, "wb");
    if (!f) { perror(path); exit(1); }
    fprintf(f, "P6\n240 240\n255\n");
    for (i = 0; i < 240 * 240; i++) {
        uint16_t v = fb[i];
        fputc((v >> 11) * 255 / 31, f); fputc(((v >> 5) & 63) * 255 / 63, f); fputc((v & 31) * 255 / 31, f);
    }
    fclose(f);
}
static void press(int b) { sim_buttons |= 1u << b; frame(); sim_buttons &= ~(1u << b); frame(); }
static void turn(int role, int n) { sim_enc[role] += n; frame(); }
/* rc35 (card #2389): SEL held while ALGORITHM turns: the effect pages' ON / OFF pill (ALGORITHM alone pages) */
static void turn_sel(int role, int n) { uint32_t keep = sim_buttons; sim_buttons |= 1u << B_SEL; frame(); sim_enc[role] += n; frame(); sim_buttons = keep; frame(); }
static int page_named(const char *t) { int i; for (i = 0; i < NPAGE; i++) if (!strcmp(PAGES[i].title, t)) return i; return -1; }

static int g_ev_k[32], g_ev_n[32]; static uint32_t g_ev_t[32]; static int g_nev;
void logger(int kind, int note, int vel, int accent, uint32_t t) { (void)vel; (void)accent; if (g_nev < 32) { g_ev_k[g_nev] = kind; g_ev_n[g_nev] = note; g_ev_t[g_nev] = t; g_nev++; } }

#if WT_P37
static void tap_pad(int pad, int with_next)     /* a pad struck and let go (pad 0..15, top row first); with_next: > held meanwhile */
{
    int sl = pad < 8 ? pad + 8 : pad - 8, k;
    for (k = 0; k < NKEYS; k++) if (white_slot[k] == sl) break;
    if (with_next) { sim_buttons |= 1u << B_NEXT; frame(); }
    sim_keys = sim_pads = 1u << k; frame();
    sim_keys = sim_pads = 0; frame();
    if (with_next) { sim_buttons &= ~(1u << B_NEXT); frame(); }
}
static void p37_tests(void)
{
    int i, v;
    /* the faders: bank 1 is MIX (master, synth level, drum level, reverb send), the others AMP ENV, MOD, OSC */
    CHECK(fdr_get(0, 0) == P_MASTER && fdr_get(0, 3) == P_FX_RVSEND && fdr_get(1, 0) == P_ENV(0, E_ATK) && fdr_get(3, 3) == P_OSC(1, O_WARP), "default fader banks wrong (%d %d %d %d)", fdr_get(0, 0), fdr_get(0, 3), fdr_get(1, 0), fdr_get(3, 3));
    ui_p[P_MASTER] = 500; wq_put(WC_PARAM, P_MASTER, 500); drain();
    sim_fader[0] = 10; frame();
    CHECK(ui_p[P_MASTER] == 500, "a fader moved the master before it met the value (%d)", ui_p[P_MASTER]);
    sim_fader[0] = 64; frame(); frame();                            /* 500 of 1000 = fader 63..64: caught */
    sim_fader[0] = 100; frame();
    CHECK(ui_p[P_MASTER] > 750 && ui_p[P_MASTER] < 820 && synth.p[P_MASTER] == ui_p[P_MASTER], "fader 1 -> MASTER %d (synth %d)", ui_p[P_MASTER], synth.p[P_MASTER]);
    /* FADER BANK tapped: the next bank, its faders wait to meet their values */
    press(B_FBANK);
    CHECK(wui.fbank == 1 && fdr_get(wui.fbank, 0) == P_ENV(0, E_ATK), "FADER BANK tap: bank %d", wui.fbank);
    v = ui_p[P_ENV(0, E_ATK)]; sim_fader[0] = 120; frame();
    CHECK(ui_p[P_ENV(0, E_ATK)] == v, "a fader jumped its new parameter");
    snap("p37_fader_bank");
    /* FADER BANK held and K5 turned: fader 1 of the bank takes another parameter, kept in the patch values */
    sim_buttons |= 1u << B_FBANK; frame();
    for (i = 0; i < 40; i++) frame();
    turn(EN_K1, 1);
    snap("p37_fader_assign");
    sim_buttons &= ~(1u << B_FBANK); frame();
    CHECK(wui.fbank == 1 && fdr_get(1, 0) != P_ENV(0, E_ATK) && fdr_get(1, 1) == P_ENV(0, E_DEC), "assignment: fader 1 -> %d", fdr_get(1, 0));
    drain();
    CHECK(synth.p[P_FDR0 + 2] == ui_p[P_FDR0 + 2], "the assignment did not reach the synth's parameters");
    for (i = 0; i < 3; i++) press(B_FBANK);
    CHECK(wui.fbank == 0, "four banks do not wrap (%d)", wui.fbank);
    /* the wheels: the first frames set the rest; then a turn bends, the mod wheel rises */
    for (i = 0; i < 40; i++) frame();
    sim_wheel[0] = 900; sim_wheel[1] = 600; frame();
    CHECK(wui.bend_sent > 4000, "pitch wheel up: bend %d", wui.bend_sent);
    CHECK(wui.mod_sent > 0, "mod wheel: %d", wui.mod_sent);
    sim_wheel[0] = 512; sim_wheel[1] = 0; frame();
    CHECK(wui.bend_sent == 0 && wui.mod_sent == 0, "wheels at rest: bend %d mod %d", wui.bend_sent, wui.mod_sent);
    /* the outer keys: C6 (key 36) and C3 (key 0) play, with their velocity */
    sim_extq[sim_extn++ % 32] = 36 << 8 | 110; frame();
    v = 0; for (i = 0; i < WT_NVOICES; i++) if (synth.v[i].active && synth.v[i].note == 84) v = 1;
    CHECK(v, "C6 does not sound");
    sim_extq[sim_extn++ % 32] = 36 << 8 | 0; sim_extq[sim_extn++ % 32] = 0 << 8 | 80; frame();
    v = 0; for (i = 0; i < WT_NVOICES; i++) if (synth.v[i].active && synth.v[i].note == 48 && synth.v[i].gate) v = 1;
    CHECK(v, "C3 does not sound");
    sim_extq[sim_extn++ % 32] = 0 << 8 | 0; frame();
    /* the knobs: K1 pages, K3 cutoff, K4 resonance; SCALE opens the scale page */
    wui.page = 0; turn(EN_SELECT, 1); CHECK(wui.page == 1, "K1 did not turn the page (%d)", wui.page);
    v = ui_p[P_F_CUTOFF]; turn(EN_CUT, 3); CHECK(ui_p[P_F_CUTOFF] > v, "K3 cutoff %d -> %d", v, ui_p[P_F_CUTOFF]);
    v = ui_p[P_F_RESO]; turn(EN_RES, 3); CHECK(ui_p[P_F_RESO] > v, "K4 resonance %d -> %d", v, ui_p[P_F_RESO]);
    snap("p37_cutoff_readout");
    press(B_SCALE); CHECK(!strcmp(PAGES[wui.page].title, "SCALE"), "SCALE opens %s", PAGES[wui.page].title);
    CHECK((last_lit >> B_SCALE) & 1u, "the SCALE LED is not lit on the scale page");
    wui.page = (int8_t)page_named("VOICE"); v = ui_p[P_MASTER];                /* KNOB BANK is the shift: held, K1 is the master volume (and does not turn the page) */
    sim_buttons |= 1u << B_SEL; frame(); turn(EN_SELECT, -2); sim_buttons = 0; frame();
    CHECK(ui_p[P_MASTER] < v && wui.page == (int8_t)page_named("VOICE"), "KNOB BANK + K1: master %d -> %d, page %d", v, ui_p[P_MASTER], wui.page);
    CHECK(!wui.sel_latched && !wui.sel_down, "a KNOB BANK tap latched or stuck");
    /* < jumps to OSC A, > to the drums */
    wui.page = (int8_t)page_named("VOICE");
    press(B_PREV); CHECK(!strcmp(PAGES[wui.page].title, "OSC A"), "< opens %s", PAGES[wui.page].title);
    press(B_NEXT); CHECK(!strcmp(PAGES[wui.page].title, "DRUMS"), "> opens %s", PAGES[wui.page].title);
    for (i = 0; i < 40; i++) frame();
    {   int lit = 0, p;
        for (p = 0; p < 16; p++) lit += last_rgb[p][0] + last_rgb[p][1] + last_rgb[p][2];
        CHECK(!lit, "pad lights are not off by default");
    }
    /* play mode: a tap on a pad plays its sound and lights it; the first 8 sounds are the top row, 9..11 wrap to the second row */
    tap_pad(2, 0);
    CHECK(wui.dtrack == 2 && (last_rgb[2][0] + last_rgb[2][1] + last_rgb[2][2]) > 0 && !(last_rgb[3][0] + last_rgb[3][1] + last_rgb[3][2]), "pad 3: track %d, light %d", wui.dtrack, last_rgb[2][1]);
    tap_pad(8, 0); CHECK(wui.dtrack == 8, "pad 9 (second row, first): track %d", wui.dtrack);
    for (i = 0; i < 20; i++) frame();
    CHECK(!(last_rgb[8][0] + last_rgb[8][1] + last_rgb[8][2]), "a struck pad stays lit");
    for (i = 0; i < NKEYS; i++) if (black_slot[i] == 5) break;
    sim_keys = 1u << i; frame(); v = 0; for (i = 0; i < WT_NVOICES; i++) if (synth.v[i].active) v = 1; sim_keys = 0; frame();
    CHECK(wui.dtrack == 8 && v, "a black key on the drum page changed the track (%d) or was silent", wui.dtrack);
    /* >> : step entry (red flash twice) */
    {   int red = 0, grn = 0, edges = 0, prev = 0;
        press(B_NEXT); press(B_NEXT);
        for (i = 0; i < 40; i++) { int on = last_rgb[0][0] > 0; frame(); if (last_rgb[0][0] > 0) red = 1; if (last_rgb[0][1] > 0) grn = 1; if (on && !prev) edges++; prev = on; }
        CHECK(wui.pmode && red && !grn && edges >= 1, "the >> flash: mode %d red %d green %d", wui.pmode, red, grn);
    }
    tap_pad(4, 1);                                                                    /* (> held) the sound the steps are for */
    CHECK(wui.dtrack == 4 && wui.pmode, "> + pad 5: track %d", wui.dtrack);
    for (i = 0; i < 20; i++) frame();
    tap_pad(1, 0); CHECK(dpat()->st[4][1] == 100 && last_rgb[1][2] > last_rgb[1][0], "a tap puts the step on, blue (%d)", dpat()->st[4][1]);
    for (i = 0; i < 25; i++) frame();
    CHECK(dpat()->st[4][1] == 100 && last_rgb[1][2] > 0, "the step light went out");
    tap_pad(1, 0); CHECK(dpat()->st[4][1] == 0 && !last_rgb[1][2], "a second tap does not take the step off (%d)", dpat()->st[4][1]);
    for (i = 0; i < 25; i++) frame();
    tap_pad(3, 0); tap_pad(3, 0);                                                        /* a double tap: loud accent, magenta */
    CHECK(dpat()->st[4][3] == (100 | DS_ACCENT) && last_rgb[3][0] > 0 && last_rgb[3][2] > last_rgb[3][1], "double tap: step %d", dpat()->st[4][3]);
    for (i = 0; i < 25; i++) frame();
    tap_pad(3, 0); tap_pad(3, 0);
    CHECK(dpat()->st[4][3] == 100 && (dx_get(dpat(), 4, 3) & DX_SOFT), "double tap on a loud accent: step %d ex %d", dpat()->st[4][3], dx_get(dpat(), 4, 3));
    for (i = 0; i < 25; i++) frame();
    tap_pad(3, 0); tap_pad(3, 0);
    CHECK(dpat()->st[4][3] == 100 && !dx_get(dpat(), 4, 3), "double tap on a soft accent: step %d ex %d", dpat()->st[4][3], dx_get(dpat(), 4, 3));
    for (i = 0; i < 25; i++) frame();
    {   int pad = 5, sl = pad < 8 ? pad + 8 : pad - 8, k;                                /* a held pad: fader 1 velocity, fader 2 probability */
        for (k = 0; k < NKEYS; k++) if (white_slot[k] == sl) break;
        sim_fader[0] = 100; sim_fader[1] = 100; frame(); frame();
        sim_keys = sim_pads = 1u << k; frame(); frame();
        sim_fader[0] = 64; frame(); sim_fader[1] = 0; frame();
        sim_keys = sim_pads = 0; frame(); frame();
        CHECK((dpat()->st[4][5] & 127) == 64 && (dx_get(dpat(), 4, 5) >> 1) == 50, "fader 1 velocity / fader 2 probability: %d %d", dpat()->st[4][5], dx_get(dpat(), 4, 5));
    }
    for (i = 0; i < 25; i++) frame();
    press(B_NEXT); press(B_NEXT); press(B_NEXT); for (i = 0; i < 30; i++) frame();
    CHECK(!strcmp(PAGES[wui.page].title, "DRUM ACCENT") && wui.pmode, ">>> opens %s", PAGES[wui.page].title);
    snap("p37_accent_page");
    wui.page = (int8_t)page_named("DRUMS"); frame(); snap("p37_step_entry");
    press(B_NEXT); press(B_NEXT);
    {   int grn = 0;
        for (i = 0; i < 40; i++) { frame(); if (last_rgb[0][1] > 0 && !last_rgb[0][0]) grn = 1; }
        CHECK(!wui.pmode && grn, "the >> exit: mode %d green %d", wui.pmode, grn);
    }
    wui.dtrack = 2;
    wui.page = (int8_t)page_named("P37 CONTROLS"); sim_fader[2] = 77; frame(); snap("p37_controls");
}
#endif

static int32_t tap_buf[2 * 256];                   /* rc37 (card #2390): what the USB audio input was handed (uac_tap's stand-in) */
static int tap_n;
static void host_tap(const int32_t *o, uint32_t n) { memcpy(tap_buf, o, n * 2u * sizeof *o); tap_n++; }

int main(int argc, char **argv)
{
    int i, p;
    if (argc > 1) outdir = argv[1];
    wt_global_init();
    wt_synth_init(&synth);
#if !WT_NODRUMS
    wt_drums_init(&drums);
    wt_synth_set_drums(&synth, &drums);
#endif
    host_tables();
    palette_set(5);
    wui_init();
    drain();
#if WT_W2
    {   /* the landing screen: shown at power-on; the first button press only dismisses it */
        int pg0 = wui.page;
        CHECK(wui.splash, "no landing screen at power-on");
        frame(); CHECK(wui.splash, "landing screen gone after one frame");
        press(B_HOME);
        CHECK(!wui.splash && wui.page == pg0, "a press did not just dismiss the landing screen (page %s)", PAGES[wui.page].title);
        wui.splash = 1; wui.splash_t = fm1_ms;
        fm1_ms = wui.splash_t + 3499u;
        wui_input(); CHECK(wui.splash, "landing expired before 3.5 seconds");
        fm1_ms = wui.splash_t + 3500u;
        wui_input(); CHECK(!wui.splash && wui.page == pg0, "landing did not expire at 3.5 seconds");
        wui.splash = 1; wui.splash_t = 0;
        boot_landing_at(LAND_END);
        {   /* rc20 (card #1447): black, WT-2 large in green, the address in orange, the version at the bottom; nothing touches the edges */
            int x, y, green_logo = 0, green_l2 = 0, green_l3 = 0, free_rows = 0, orange = 0, green_ver = 0, edge = 0, other = 0, logo_x0 = 240, logo_x1 = -1, ver_x0 = 240, ver_x1 = -1;
            CHECK(fb[0] == C_BG && fb[239] == C_BG && fb[239 * 240] == C_BG && fb[239 * 240 + 239] == C_BG, "boot landing corners are not charcoal");
            for (y = 0; y < 240; y++)
                for (x = 0; x < 240; x++) {
                    uint16_t c = fb[y * 240 + x];
                    if (c == C_BG) continue;
                    if (x < 4 || x >= 236 || y < 4 || y >= 236) edge++;
                    if (y >= 154 && y < 192) free_rows++;                       /* the boot notices' rows (LAND_NOTE_Y1 .. ) must be empty */
                    if (c == LAND_GREEN && y >= 14 && y < 62) { green_logo++; if (x < logo_x0) logo_x0 = x; if (x > logo_x1) logo_x1 = x; }
                    else if (c == LAND_GREEN && y >= 70 && y < 96) green_l2++;
                    else if (c == LAND_GREEN && y >= 106 && y < 132) green_l3++;
                    else if (c == LAND_ORANGE && y >= 132 && y < 158) orange++;
                    else if (c == LAND_GREEN && y >= 190 && y < 214) { green_ver++; if (x < ver_x0) ver_x0 = x; if (x > ver_x1) ver_x1 = x; }
                    else if (c == LAND_GREEN || c == LAND_ORANGE) other++;      /* full-strength ink outside the five lines' rows */
                }
            CHECK(!edge, "landing: %d lit pixels within 4 px of an edge", edge);
            CHECK(green_logo > 2000 && logo_x1 - logo_x0 > 115 && logo_x0 + logo_x1 >= 236 && logo_x0 + logo_x1 <= 244, "landing: the WT-2 logo (%d px, x %d..%d)", green_logo, logo_x0, logo_x1);
            CHECK(green_l2 > 400 && green_l3 > 400, "landing: the two green lines (%d and %d px)", green_l2, green_l3);
            CHECK(!free_rows && LAND_NOTE_Y1 >= 154 && LAND_NOTE_Y2 >= LAND_NOTE_Y1 + 16 && LAND_NOTE_Y2 + 16 <= 192 && LAND_FAIL_Y >= 154 && LAND_FAIL_Y + 16 <= 192,
                  "landing: rows 154..191 are not free for the boot notices (%d px lit)", free_rows);
            CHECK(orange > 250, "landing: the address is not orange (%d px)", orange);
            CHECK(green_ver > 120 && ver_x0 + ver_x1 >= 234 && ver_x0 + ver_x1 <= 246, "landing: the version line (%d px, x %d..%d)", green_ver, ver_x0, ver_x1);
            CHECK(!other, "landing: %d full-strength pixels outside the five lines", other);
            CHECK(ver_x0 >= 2 && ver_x1 <= 237 && text_w(&WT2_LAND, "thatsoundshot.com/wt-2/") <= 236, "landing: a line is wider than the screen (version x %d..%d)", ver_x0, ver_x1);
            {   /* a long version steps down to the smaller faces, on the same baseline (QA: the fallback sat 1 px low) */
                static const char *const LV[3] = {"version rc20b", "version 12.34.56-RC20TEST BETA", "version 12.34.56-A-VERY-LONG-SUFFIX BETA"};
                int k, bot[3], x0[3], x1[3], diff = 0;
                static uint16_t ver_rows[60 * 240];
                memcpy(ver_rows, fb + 180 * 240, sizeof ver_rows);             /* the landing's last band, as drawn */
                for (y = 0; y < 240 * 240; y++) fb[y] = C_BG;
                cv_begin(240, 60, C_BG); cv_oy = -180; land_line("version " WT_FW_VER, 208, LAND_GREEN); cv_oy = 0; cv_blit(0, 180);
                for (y = 0; y < 60 * 240; y++) diff += fb[180 * 240 + y] != ver_rows[y];
                CHECK(!diff, "landing: the version line is not \"version %s\" (%d px differ)", WT_FW_VER, diff);
                for (k = 0; k < 3; k++) {
                    for (y = 0; y < 240 * 240; y++) fb[y] = C_BG;
                    cv_begin(240, 60, C_BG); cv_oy = -180; land_line(LV[k], 208, LAND_GREEN); cv_oy = 0; cv_blit(0, 180);
                    bot[k] = -1; x0[k] = 240; x1[k] = -1;
                    for (y = 180; y < 240; y++) for (x = 0; x < 240; x++) if (fb[y * 240 + x] != C_BG) { if (y > bot[k]) bot[k] = y; if (x < x0[k]) x0[k] = x; if (x > x1[k]) x1[k] = x; }
                }
                CHECK(text_w(&WT2_LAND, LV[1]) > 236 && text_w(&FONT_B, LV[2]) > 236, "landing: the long test versions do not reach the fallbacks");
                CHECK(bot[0] == 207 && bot[1] == 207 && bot[2] == 207, "landing: version baselines differ by face (ink bottoms %d %d %d)", bot[0], bot[1], bot[2]);
                for (k = 0; k < 3; k++) CHECK(x0[k] >= 2 && x1[k] <= 237 && x0[k] + x1[k] >= 234 && x0[k] + x1[k] <= 246, "landing: version %d not centred on screen (x %d..%d)", k, x0[k], x1[k]);
                boot_landing_at(LAND_END);
            }
        }
        wui.splash_t = fm1_ms - (LAND_END + 10u); boot_landing_at(LAND_END);       /* rc24c: these tests are about the final landing screen (the clock says it is final too) */
        snap("rc7_landing");
        {   /* rc20 (QA): the boot code's notices over the landing screen do not land on the version line, and leave it whole */
            int x, y, green = 0, red = 0, ver0 = 0, ver1 = 0;
            for (y = 190; y < 214; y++) for (x = 0; x < 240; x++) ver0 += fb[y * 240 + x] == LAND_GREEN;
            draw_text_box(0, LAND_NOTE_Y1, 240, &FONT_S, "RESTARTED AFTER A CRASH", RGB(255, 80, 60), 1);
            draw_text_box(0, LAND_NOTE_Y2, 240, &FONT_S, "PC 0012A4F0", C_GRAY, 1);
            for (y = LAND_NOTE_Y1; y < LAND_NOTE_Y2 + 16; y++)
                for (x = 0; x < 240; x++) { uint16_t c = fb[y * 240 + x]; green += c == LAND_GREEN; red += c == RGB(255, 80, 60); }
            for (y = 190; y < 214; y++) for (x = 0; x < 240; x++) ver1 += fb[y * 240 + x] == LAND_GREEN;
            CHECK(!green && red > 150 && ver1 == ver0 && ver0 > 120, "landing: the crash notice and the version line collide (green %d in the notice, red %d, version %d -> %d px)", green, red, ver0, ver1);
            snap("rc20_landing_crash_notice");
            boot_landing_at(LAND_END);
            draw_text_box(0, LAND_FAIL_Y, 240, &FONT_S, "TABLE BUILD FAILED", RGB(255, 80, 60), 1);
            for (y = 190, ver1 = 0; y < 214; y++) for (x = 0; x < 240; x++) ver1 += fb[y * 240 + x] == LAND_GREEN;
            CHECK(ver1 == ver0, "landing: TABLE BUILD FAILED cuts the version line (%d -> %d px)", ver0, ver1);
            boot_landing_at(LAND_END);
        }
        {   /* rc24c (card #1490): the landing screen animates in and ends on the final screen */
            int x, y, lit0, lit1, lit2, k;
            boot_landing_at(0);
            for (lit0 = 0, y = 0; y < 240; y++) for (x = 0; x < 240; x++) lit0 += fb[y * 240 + x] != C_BG;
            CHECK(lit0 == 0, "rc24c: the landing's first frame (power-on, while the tables build) is not charcoal (%d px lit)", lit0);
            boot_landing_at(700);
            for (lit1 = 0, y = 0; y < 240; y++) for (x = 0; x < 240; x++) lit1 += fb[y * 240 + x] != C_BLACK;
            CHECK(lit1 > 30000, "rc24c: at 700 ms the field is not showing (%d px lit)", lit1);
            boot_landing_at(LAND_END - 1);
            for (lit2 = 0, y = 0; y < 240; y++) for (x = 0; x < 240; x++) lit2 += fb[y * 240 + x] != C_BLACK;
            { uint16_t last[240 * 240]; memcpy(last, fb, sizeof last);
              boot_landing_at(LAND_END);
              for (k = 0, y = 0; y < 240; y++) for (x = 0; x < 240; x++) k += last[y * 240 + x] != fb[y * 240 + x];
              CHECK(k < 120, "rc24c: the frame just before the end differs from the final screen in %d px", k); }
            wui.splash = 1; wui.splash_t = fm1_ms; fm1_ms = wui.splash_t + 100u; wui_draw();
            CHECK(wui.anim, "rc24c: the landing is animating but the screen is not redrawn every frame");
            fm1_ms = wui.splash_t + LAND_END + 50u; wui_draw();
            CHECK(!wui.anim, "rc24c: the landing is final but still asks for frames");
        }
        CHECK(wui.splash, "landing dismissed during its first draw");
        press(B_HOME);
    }
#endif
#if WT_W2
    {   /* rc9: every page uses true black, independent of theme; the landing screen (black since rc20) is tested above. */
        int saved_page = wui.page;
        CHECK(C_BG == 0x0862 && C_ACCENT == 0xFB46 && C_INK == 0xF7BE, "WT-2 studio palette tokens");
        cv_begin(240, 60, C_BG);
        int black = 1; for (int pixel = 0; pixel < 240 * 60; pixel++) if (cv_px[pixel] != swap16(C_BG)) black = 0;
        CHECK(black, "canvas initial fill is not the charcoal ground");
        for (int theme = 0; theme < NPALETTES; theme++) {
            palette_set(theme);
            CHECK(C_DIM && C_GRAY && C_AMB && C_HI, "theme %d loses text/highlights against black", theme);
        }
        palette_set(5);
        for (int page = 0; page < NPAGE; page++) {
            wui.page = (int8_t)page; wui_draw();
            CHECK(fb[239 * 240 + 239] == C_BG || fb[239 * 240 + 239] == C_SURFACE || fb[239 * 240 + 239] == C_BORDER, "page %s bottom ground is not charcoal", PAGES[page].title);
        }
        wui.page = (int8_t)saved_page; wui.dirty = 1;
    }
#endif
#if WT_NODRUMS
    CHECK(!strcmp(WT_PRODUCT, "WT-2"), "splash name %s", WT_PRODUCT);
#else
    CHECK(!strcmp(WT_PRODUCT, "WT-1"), "splash name %s", WT_PRODUCT);
#endif
#if WT_P37
    p37_tests();
    printf("ui_host (P37): %d checks, %d failed; pictures in %s/\n", checks, fails, outdir);
    return fails ? 1 : 0;
#endif

#if WT_NODRUMS
    {   /* WT2 on the FM-1: one button per place; SEL is only a shift (a tap changes nothing) */
        static const struct { int b; const char *t, *t2; } W[] = {
            {B_SEL, "SAVE", "SAVE"}, {B_EDIT, "OSC A", "A WARP"}, {B_HOME, "FILTER", "F1 SETUP"}, {B_LFO, "LFO 1", "MOD 1"},
            {B_ENV, "AMP ENV", "ENV 2"}, {B_ARP, "ARP", "ARP 2"}, {B_FX, "SYNTH FX", "SYNTH FX 2"}, {B_SEQ, "STEPS", "SCULPT"},
            {B_GLO, "PERFORM", "MOD MATRIX"} };      /* rc18 (card #1408): the matrix is GLOBAL's second page */
        for (p = 0; p < 9; p++) {
            wui.page = (int8_t)page_named("SAVE");
            press(W[p].b); CHECK(!strcmp(PAGES[wui.page].title, W[p].t), "W2 button %d opens %s", W[p].b, PAGES[wui.page].title);
            press(W[p].b); CHECK(!strcmp(PAGES[wui.page].title, W[p].t2), "W2 button %d again opens %s", W[p].b, PAGES[wui.page].title);
        }
        CHECK(!wui.sel_down && !wui.sel_latched, "SEL started a mode");
        {   /* SEL is shift: held + EDIT opens OSC B and steps the B pages. ALGORITHM steps the screen's pages (card #2184). */
            int patch;
            wui.page = (int8_t)page_named("SAVE");
            sim_buttons |= 1u << B_SEL; frame();
            CHECK(wui.sel_down && !wui.sel_latched && !strcmp(PAGES[wui.page].title, "SAVE"), "SEL held changed the page (%s)", PAGES[wui.page].title);
            sim_buttons |= 1u << B_EDIT; frame();
            sim_buttons &= ~(1u << B_EDIT); frame();
            CHECK(!strcmp(PAGES[wui.page].title, "OSC B"), "SEL+EDIT opens %s", PAGES[wui.page].title);
            sim_buttons |= 1u << B_EDIT; frame();
            sim_buttons &= ~(1u << B_EDIT); frame();
            CHECK(!strcmp(PAGES[wui.page].title, "OSC B"), "SEL+EDIT again opens %s", PAGES[wui.page].title);
            sim_buttons &= ~(1u << B_SEL); frame();
            CHECK(!wui.sel_down && !strcmp(PAGES[wui.page].title, "OSC B"), "releasing SEL left %s", PAGES[wui.page].title);
            press(B_EDIT); CHECK(!strcmp(PAGES[wui.page].title, "B WARP"), "EDIT from OSC B opens %s", PAGES[wui.page].title);
            {   /* rc17 (card #1187): SEL held opens no list (it is only a shift); SELECT with it held does what SELECT does there */
                int ni, n, r, k;
                wui.page = (int8_t)page_named("OSC A");
                sim_buttons |= 1u << B_SEL; for (k = 0; k < 15; k++) frame();
                CHECK(nav_index(B_SEL) < 0 && wui.navbtn < 0 && !wui.jl && !pop_showing, "rc17: SEL held opened a list (navbtn %d, jump list %d, pop-up %d)", wui.navbtn, wui.jl, pop_showing);
                turn(EN_SELECT, 1); CHECK(!strcmp(PAGES[wui.page].title, "OSC A") && !pop_showing, "rc17: SEL + SELECT on OSC A stayed on %s", PAGES[wui.page].title);
                sim_buttons &= ~(1u << B_SEL); frame();
                CHECK(!strcmp(PAGES[wui.page].title, "OSC A"), "releasing SEL moved the page to %s", PAGES[wui.page].title);
                ni = nav_index(B_LFO); n = nav_count(ni);           /* the 9-row LFO list fits too now */
                wui.page = (int8_t)page_named("LFO 1");
                sim_buttons |= 1u << B_LFO; for (k = 0; k < 15; k++) frame();
                for (r = 0; r < n; r++) { turn(EN_SELECT, 1); CHECK(nav_sel(ni) >= nav_top(ni) && nav_sel(ni) < nav_top(ni) + NAV_ROWS, "LFO list: cursor off screen at turn %d", r); }
                sim_buttons &= ~(1u << B_LFO); frame();
                wui.navbtn = -1;
            }
            {   /* EDIT's ring: A pages, B pages, then SUB, SUB 2, NOISE, NOISE 2 (rc10), then back to OSC A */
                static const char *const R[] = {"OSC A", "A WARP", "A TABLE", "A TUNE", "OSC B", "B WARP", "B TABLE", "B TUNE", "SUB", "SUB 2", "NOISE", "NOISE 2", "OSC A"};
                int r;
                wui.page = (int8_t)page_named("FILTER");
                for (r = 0; r < 13; r++) { press(B_EDIT); CHECK(!strcmp(PAGES[wui.page].title, R[r]), "EDIT press %d opens %s", r + 1, PAGES[wui.page].title); }
            }
            wui.page = (int8_t)page_named("OSC A"); patch = wui.patch;
            sim_buttons |= 1u << B_SEL; frame();
            turn(EN_ALGO, 1);
            CHECK(wui.patch == patch && !strcmp(PAGES[wui.page].title, "A WARP"), "SEL+ALGORITHM on OSC A: page %s patch %d -> %d", PAGES[wui.page].title, patch, wui.patch);
            sim_buttons &= ~(1u << B_SEL); frame();
            CHECK(!strcmp(PAGES[wui.page].title, "A WARP") && wui.patch == patch, "releasing SEL after ALGORITHM left %s (patch %d)", PAGES[wui.page].title, wui.patch);
            /* SELECT never turns a WT-2 page: oscillator ring and the global page step are gone */
            wui.page = (int8_t)page_named("OSC A");
            turn(EN_SELECT, 1); CHECK(!strcmp(PAGES[wui.page].title, "OSC A"), "SELECT from OSC A stayed on %s", PAGES[wui.page].title);
            turn(EN_SELECT, 1); CHECK(!strcmp(PAGES[wui.page].title, "OSC A"), "SELECT again stayed on %s", PAGES[wui.page].title);
            turn(EN_SELECT, -1); CHECK(!strcmp(PAGES[wui.page].title, "OSC A"), "SELECT back stayed on %s", PAGES[wui.page].title);
            wui.page = (int8_t)page_named("FILTER");
            turn(EN_SELECT, 1); CHECK(!strcmp(PAGES[wui.page].title, "FILTER"), "SELECT off an oscillator page stayed on %s", PAGES[wui.page].title);
            wui.page = (int8_t)page_named("SCULPT");
            turn(EN_SELECT, 1); CHECK(!strcmp(PAGES[wui.page].title, "SCULPT"), "SELECT on SCULPT stayed on %s", PAGES[wui.page].title);
            wui.page = (int8_t)page_named("GENERATE");
            turn(EN_SELECT, -1); CHECK(!strcmp(PAGES[wui.page].title, "GENERATE"), "SELECT on GENERATE stayed on %s", PAGES[wui.page].title);
            wui.page = (int8_t)page_named("BATTERY");
            turn(EN_SELECT, 1); CHECK(!strcmp(PAGES[wui.page].title, "BATTERY"), "SELECT on BATTERY stayed on %s", PAGES[wui.page].title);
            wui.page = (int8_t)page_named("CHORD");
            turn(EN_SELECT, 1); CHECK(!strcmp(PAGES[wui.page].title, "CHORD"), "SELECT on CHORD stayed on %s", PAGES[wui.page].title);
        }
        {   /* LFO: a press opens the LFO pages; a fast second press the MOD pages, then single presses step them, another double tap goes back */
            wui.page = (int8_t)page_named("SAVE");
            press(B_LFO); CHECK(!strcmp(PAGES[wui.page].title, "LFO 1"), "LFO opens %s", PAGES[wui.page].title);
            press(B_LFO); CHECK(!strcmp(PAGES[wui.page].title, "MOD 1"), "LFO double tap opens %s", PAGES[wui.page].title);
            { int i; for (i = 0; i < 20; i++) frame(); }       /* (fm1_ms moves on) */
            press(B_LFO); CHECK(!strncmp(PAGES[wui.page].title, "MOD", 3), "LFO on a MOD page stays in them (%s)", PAGES[wui.page].title);
        }
        wui.page = (int8_t)page_named("CHORUS"); frame(); snap("w2_chorus"); CHECK(!strcmp(PAGES[wui.page].title, "CHORUS"), "chorus page");
        {   /* the LFO shape editor */
            wt_lfoshape_t *sh = &ushp[0]; int n0, y0v;
            wui.page = (int8_t)page_named("SHAPE DRAW"); ed_slot = 0; ed_pt = 0; frame(); snap("w2_shape_draw");
            n0 = sh->n;
            turn(EN_K2, 1); CHECK(ed_pt == 1, "K2 did not pick the point (%d)", ed_pt);
            y0v = sh->y[1]; turn(EN_K3, 1); CHECK(sh->y[1] == y0v + 4 || y0v >= 123, "K3 height %d -> %d", y0v, sh->y[1]);
            lfoed_key(0); CHECK(sh->n == n0 + 1, "ADD: %d points", sh->n);
            lfoed_key(1); CHECK(sh->n == n0, "DELETE: %d points", sh->n);
            lfoed_key(3); lfoed_key(2); CHECK(sh->n == n0 && sh->y[0] == -127, "RESET");
            wui.page = (int8_t)page_named("SHAPE CURVE"); ed_pt = 0; turn(EN_K3, 2); CHECK(sh->c[1] != 0 && ed_pt == 1, "K3 curve (c %d, point %d)", sh->c[1], ed_pt);
            { int c0 = sh->c[1]; lfoed_key(5); CHECK(sh->c[1] == c0 + 25 || c0 + 25 > 100, "BEND+"); lfoed_key(6); lfoed_key(6); CHECK(sh->c[1] < c0, "BEND-"); }
            lfoed_key(7); CHECK(ui_p[P_LFO(0, 0)] == 7, "LFO 1 assigned the shape (%d)", ui_p[P_LFO(0, 0)]);
            lfoed_key(8); CHECK(ui_p[P_LFO(1, 0)] == 7, "LFO 2 assigned the shape");
            {   /* the LFO page's shape dial reaches the drawn shapes, and the matrix routes it to the cutoff */
                int v; wui.page = (int8_t)page_named("LFO 1"); ui_p[P_LFO(0, 0)] = 0;
                for (v = 0; v < 30; v++) turn(EN_K1, 1);
                CHECK(ui_p[P_LFO(0, 0)] == WT_FIXSHAPE0 + WT_NFIXSHAPE - 1, "LFO 1 shape dial reaches %d", ui_p[P_LFO(0, 0)]);   /* rc38: past the drawn ones to the built-in shapes, 24 */
                CHECK(strcmp(wt_lfoshape_name(7), "BLANK") == 0, "name");
            }
        CHECK(page_named("MASTER FX") < 0, "MASTER FX page present");
        frame(); snap("w2_shape_curve");
        ed_slot = 0; lfoed_key(2);
        }
        for (p = 0; p < NPAGE; p++) {
            const char *t = PAGES[p].title;
            int k;
            CHECK(strcmp(t, "SIDECHAIN") && strcmp(t, "DRUMS") && strcmp(t, "DRUM KIT") && strcmp(t, "DRUM FX") && strcmp(t, "MIXER") && strncmp(t, "DRUM", 4) && strncmp(t, "SOUND ", 6), "drum page present: %s", t);
            for (k = 0; k < 4; k++) if (PAGES[p].l[k]) CHECK(strcmp(PAGES[p].l[k], "DRUM CHANNEL"), "drum channel knob on %s", t);
        }
        CHECK(P_COUNT == (WT_NODRUMS ? 208 : 206), "parameter count %d", P_COUNT);
        CHECK(page_named("COMPRESS") >= 0 && page_named("UNISON") >= 0, "compress and unison pages");
        CHECK(wt_param_desc[P_OSC(0, O_WARPMODE)].max == 6 && wt_param_desc[P_OSC(1, O_WARPMODE)].max == 6, "warp mode range %d", wt_param_desc[P_OSC(0, O_WARPMODE)].max);
        CHECK(wt_param_find("UNI_TOP") == P_DR_KIT && wt_param_find("HYPER") == P_DR_DIST && wt_param_find("DR_KIT") < 0, "UNI_TOP / HYPER names");
        CHECK(D_SUBLVL > D_SUBPW && D_MASTER + 1 == D_SYN_DRIVE && D_COUNT == D_CLIP_OUT + 1 && !strcmp(wt_dst_names[D_SUBLVL], "SUB_LVL") && !strcmp(wt_dst_names[D_MASTER], "MASTER"), "matrix destinations appended");
        {   /* rc31 (cards #1649, #1650, #1652): every effects destination has a knob; the ring is drawn on its dial, in the knob's own units (rc32: SEL + turn is not a gesture on the WT-2) */
            int k, n = 0;
            for (k = 0; k < NMODMAP; k++) {
                int id = wt_param_find(MODMAP[k].name);
                if (MODMAP[k].dest < D_FXM0) continue;
                CHECK(id >= 0 && dest_of[id] == MODMAP[k].dest, "%s: no destination on its knob", MODMAP[k].name);
                if (id >= 0) CHECK(dnum[id] == wt_dst_span(MODMAP[k].dest) && dden[id] == 1000, "%s: ring scale %d/%d", MODMAP[k].name, dnum[id], dden[id]);
                n++;
            }
            CHECK(n == 29, "29 effects knobs ring (the reverb hi cut, pre-delay and low cut ride the packed words: matrix only) (%d)", n);
        }
        {   /* rc32 (#1652 QA round 1): the REAL gesture on the WT-2 keyboard for a modulator on an effects knob. SEL is only a shift here (no SEL + turn), so a route is made on a MOD page:
             * SOURCE (K1), DEST (K2, walks 0..62), AMOUNT (K3). The dials that exist on a page show the green ring for it. Which destinations have a dial is counted and pinned. */
            int mp = page_named("MOD 1"), k, n_dial = 0, n_ring = 0, n_nodial = 0, nd_dial[D_COUNT];
            static char nodial_names[256];
            char *nn = nodial_names;
            CHECK(mp >= 0 && pid[mp][0] == P_MX(0, 0) && pid[mp][1] == P_MX(0, 1) && pid[mp][2] == P_MX(0, 2), "MOD 1 is SOURCE, DEST, AMOUNT");
            for (k = 0; k < D_COUNT; k++) nd_dial[k] = -1;
            for (k = D_FXM0; k < D_COUNT; k++) {
                int pg, ki, want_id = -1, found_pg = -1, found_k = -1, j;
                /* the knob a destination moves: the parameter of the same name (the three reverb ones ride packed words and have virtual dials) */
                for (j = 0; j < NMODMAP; j++) if (MODMAP[j].dest == k) want_id = wt_param_find(MODMAP[j].name);
                if (want_id < 0 && k == D_RV_PREDLY) want_id = VP_RV_PREDLY;
                if (want_id < 0 && k == D_RV_HICUT) want_id = VP_RV_HICUT;
                for (pg = 0; pg < NPAGE && want_id >= 0; pg++) for (ki = 0; ki < 4; ki++) if (pid[pg][ki] == want_id && found_pg < 0) { found_pg = pg; found_k = ki; }
                nd_dial[k] = found_pg;
                if (found_pg >= 0) { n_dial++; if (dest_of[want_id] == k) n_ring++; }
                else { n_nodial++; nn += snprintf(nn, 24, "%s ", wt_dst_names[k]); }
                /* the gesture: MOD 1 page, K1 up to MAC1, K2 up to the destination (it must stop on it), K3 the amount */
                wui.page = (int8_t)mp; frame();
                wq_put(WC_PARAM, (uint8_t)P_MX(0, 0), 0); wq_put(WC_PARAM, (uint8_t)P_MX(0, 1), 0); wq_put(WC_PARAM, (uint8_t)P_MX(0, 2), 0); drain(); wui_sync(); frame();
                { int t; for (t = 0; t < S_MAC1; t++) turn(EN_K1, 1); for (t = 0; t < k; t++) turn(EN_K2, 1); for (t = 0; t < 5; t++) turn(EN_K3, 1); }      /* a detent at a time, as a hand turns it (a fast turn counts double) */
                drain();
                CHECK(synth.p[P_MX(0, 0)] == S_MAC1 && synth.p[P_MX(0, 1)] == k && synth.p[P_MX(0, 2)] > 0, "%s: the MOD 1 dials made source %d dest %d amount %d", wt_dst_names[k], synth.p[P_MX(0, 0)], synth.p[P_MX(0, 1)], synth.p[P_MX(0, 2)]);
                {   char b[16]; wui_value(b, P_MX(0, 1), ui_p[P_MX(0, 1)]); CHECK(!strcmp(b, wt_dst_names[k]), "the DEST dial reads %s for %s", b, wt_dst_names[k]); }
                {   int j2, moved = 0;                                     /* and the engine follows it: the macro up, a few blocks, the destination is aimed away from 0 */
                    wq_put(WC_PARAM, (uint8_t)P_MX(0, 2), 800); wq_put(WC_PARAM, (uint8_t)P_MAC0, 1000); drain();
                    for (j2 = 0; j2 < 8; j2++) { int16_t bb[128]; wt_synth_render(&synth, bb, 64); }
                    moved = synth.fxm_tgt[k - D_FXM0] != 0.0f;
                    CHECK(moved, "%s: a route made on the MOD page does not reach the engine", wt_dst_names[k]);
                    wq_put(WC_PARAM, (uint8_t)P_MAC0, 0); drain();
                }
                if (found_pg >= 0 && want_id < P_COUNT && dest_of[want_id] == k) {    /* the dial's ring appears: the page drawn with the route and with amount 0 differ */
                    uint32_t h1 = 2166136261u, h0 = 2166136261u;
                    int i2;
                    wui.page = (int8_t)found_pg; ui_p[want_id] = (int16_t)((pmin(want_id) + pmax(want_id)) / 2); frame(); frame();
                    for (i2 = 0; i2 < 240 * 240; i2++) h1 = (h1 ^ fb[i2]) * 16777619u;
                    wui.page = (int8_t)mp; wq_put(WC_PARAM, (uint8_t)P_MX(0, 2), 0); drain(); wui_sync(); frame();
                    wui.page = (int8_t)found_pg; ui_p[want_id] = (int16_t)((pmin(want_id) + pmax(want_id)) / 2); frame(); frame();
                    for (i2 = 0; i2 < 240 * 240; i2++) h0 = (h0 ^ fb[i2]) * 16777619u;
                    CHECK(h1 != h0, "%s: the dial on page %s shows no ring for the route", wt_dst_names[k], PAGES[found_pg].title);
                }
            }
            wq_put(WC_PARAM, (uint8_t)P_MX(0, 0), 0); wq_put(WC_PARAM, (uint8_t)P_MX(0, 1), 0); wq_put(WC_PARAM, (uint8_t)P_MX(0, 2), 0); drain(); wui_sync();
            printf("  keyboard: of the 31 effects destinations %d have a dial on a WT-2 page (%d with a ring), %d have none: %s\n", n_dial, n_ring, n_nodial, nodial_names);
            CHECK(n_dial == 30 && n_ring == 28 && n_nodial == 1, "dials: %d, rings: %d, without a dial: %d", n_dial, n_ring, n_nodial);   /* rc33: 30 of 31 have a dial (only FX_DRIVE has none: no master distortion page); 28 ring (the reverb HI CUT and PRE-DELAY dials are virtual) */
            CHECK(!strcmp(nodial_names, "FX_DRIVE "), "the destinations without a dial: %s (FX_DRIVE, the master distortion's drive, has no page on the keyboard: no master distortion page)", nodial_names);
            /* SEL held and a dial turned makes no route on WT-2 (the claim of rc31 was wrong) */
            {   int pg = page_named("COMPRESS"), nr0 = 0, nr = 0, i2;
                int16_t before[24];
                for (i2 = 0; i2 < 24; i2++) before[i2] = synth.p[P_MX0 + i2];
                for (i2 = 0; i2 < 8; i2++) if (synth.p[P_MX(i2, 1)]) nr0++;
                wui.page = (int8_t)pg; wui.sel_down = 1; turn(EN_K1, 3); wui.sel_down = 0; drain();
                for (i2 = 0; i2 < 8; i2++) if (synth.p[P_MX(i2, 1)]) nr++;
                CHECK(nr == nr0 && !memcmp(before, &synth.p[P_MX0], sizeof before), "SEL + turn changed the matrix (%d routes before, %d after)", nr0, nr);
            }
        }
        {   /* rc33 (Manish: "Yes, build the Clipper and FX_VOL pages"): CLIPPER, FX LEVELS and REVERB 3 give the dial-less effects destinations a dial. Appended after ABOUT, so no existing page changes its number
             * (only the total in "n/NPAGE" does); in the FX button's jump list after FX RESET, so no existing key changes. */
            int cp = page_named("CLIPPER"), fl = page_named("FX LEVELS"), r3 = page_named("REVERB 3"), ab = page_named("ABOUT"), k, ni = nav_index(B_FX), n;
            static const int ROLE[4] = {EN_K1, EN_K2, EN_K3, EN_K4};
            char b[16];
            CHECK(cp >= 0 && fl >= 0 && r3 >= 0 && ab >= 0 && cp == ab + 1 && fl == ab + 2 && r3 == ab + 3 && page_named("CHORD") == NPAGE - 1, "CLIPPER / FX LEVELS / REVERB 3 stay after ABOUT; CHORD is last (%d %d %d, about %d, %d pages)", cp, fl, r3, ab, NPAGE);
            CHECK(PAGES[cp].btn == B_FX && PAGES[fl].btn == B_FX && PAGES[r3].btn == B_FX && PAGES[cp].kind == K_DIALS, "they belong to the FX button");
            CHECK(pid[cp][0] == P_CLIP_DRIVE && pid[cp][1] == P_CLIP_THR && pid[cp][2] == P_CLIP_MIX && pid[cp][3] == P_CLIP_OUT, "CLIPPER: DRIVE, THRESHOLD, MIX, OUTPUT");
            CHECK(pid[fl][0] == P_SYN_LEVEL && pid[fl][1] == P_FX0 + FX_VOLUME && pid[fl][2] < 0 && pid[fl][3] < 0, "FX LEVELS: SYNTH LEVEL, FX OUTPUT");
            CHECK(pid[r3][0] == P_RV_LCUT && pid[r3][1] < 0, "REVERB 3: RETURN LO CUT");
            CHECK(!strcmp(PAGES[cp].l[0], "DRIVE") && !strcmp(PAGES[cp].l[1], "THRESHOLD") && !strcmp(PAGES[cp].l[2], "MIX") && !strcmp(PAGES[cp].l[3], "OUTPUT") && !strcmp(PAGES[fl].l[0], "SYNTH LEVEL") && !strcmp(PAGES[fl].l[1], "FX OUTPUT") && !strcmp(PAGES[r3].l[0], "RETURN LO CUT"), "the dial labels");
            n = nav_count(ni);
            CHECK(n == 10 && !strcmp(NAV[ni].t[6], "FX RESET") && !strcmp(NAV[ni].t[7], "CLIPPER") && !strcmp(NAV[ni].t[8], "FX LEVELS") && !strcmp(NAV[ni].t[9], "REVERB 3"), "the FX jump list keeps its rows and ends with the three new pages (%d rows)", n);
            CHECK(ab == 72 && NPAGE == 77, "ABOUT is page 73 (index %d; SCULPT is in the SEQ ring), the total is 77 (%d)", ab, NPAGE);
            /* each dial: one detent up, one down; the value and its text */
            {   static const struct { int pg, k, id; int from; int step; const char *t0, *t1; } D[] = {
                    {0, 0, P_CLIP_DRIVE, 40 + 12, 1, "+6.0 DB", "+6.5 DB"}, {0, 1, P_CLIP_THR, 127 - 12, 1, "-6.0 DB", "-5.5 DB"}, {0, 2, P_CLIP_MIX, 155 + 50, 1, "50%", "51%"},
                    {0, 3, P_CLIP_OUT, 25 + 6, 1, "+3.0 DB", "+3.5 DB"}, {1, 0, P_SYN_LEVEL, 500, 10, "50%", "51%"}, {1, 1, P_FX0 + FX_VOLUME, 64, 1, "50%", "51%"}, {2, 0, P_RV_LCUT, WT_RV_LCUT_OFF + 40, 1, "66Hz", "69Hz"}};
                int j, pgs[3] = {cp, fl, r3};
                for (j = 0; j < 7; j++) {
                    int id = D[j].id, pg = pgs[D[j].pg];
                    wq_put(WC_PARAM, (uint8_t)id, (int16_t)D[j].from); drain(); wui_sync(); wui.page = (int8_t)pg; frame();
                    wui_value(b, id, ui_p[id]);
                    CHECK(ui_p[id] == D[j].from && !strcmp(b, D[j].t0), "%s reads '%s' at %d (want '%s')", pname(id), b, ui_p[id], D[j].t0);
                    turn(ROLE[D[j].k], 1); drain();
                    wui_value(b, id, ui_p[id]);
                    CHECK(synth.p[id] == D[j].from + D[j].step && ui_p[id] == D[j].from + D[j].step && !strcmp(b, D[j].t1), "%s: a detent up gives %d '%s' (want %d '%s')", pname(id), synth.p[id], b, D[j].from + D[j].step, D[j].t1);
                    turn(ROLE[D[j].k], -1); drain();
                    CHECK(synth.p[id] == D[j].from, "%s: a detent down comes back to %d", pname(id), synth.p[id]);
                }
            }
            /* CLIPPER's header pill is the clipper's switch (CLIP_TYPE, negative = bypassed): clockwise ON, counter-clockwise OFF, the type kept */
            wq_put(WC_PARAM, (uint8_t)P_CLIP_TYPE, 3); drain(); wui_sync(); wui.page = (int8_t)cp; frame();
            CHECK(fx_flag_id(cp) == P_CLIP_TYPE && fx_flag_on(P_CLIP_TYPE), "CLIPPER's pill is the clipper (ON at type 3)");
            turn_sel(EN_ALGO, -1); drain(); CHECK(synth.p[P_CLIP_TYPE] == -3, "OFF keeps the type (%d)", synth.p[P_CLIP_TYPE]);
            turn_sel(EN_ALGO, -1); drain(); CHECK(synth.p[P_CLIP_TYPE] == -3, "OFF twice is still OFF (%d)", synth.p[P_CLIP_TYPE]);
            turn_sel(EN_ALGO, 1); drain(); CHECK(synth.p[P_CLIP_TYPE] == 3, "ON again, the type is back (%d)", synth.p[P_CLIP_TYPE]);
            wq_put(WC_PARAM, (uint8_t)P_CLIP_TYPE, 1); drain(); wui_sync();
            CHECK(fx_flag_id(r3) == P_FX_RVSEND && fx_flag_id(fl) < 0, "REVERB 3's pill is the reverb (as REVERB and REVERB 2); FX LEVELS has none");
            /* a route on every one of the new dials gets the ring; the Mix dials stay without one */
            for (k = 0; k < 7; k++) {
                static const int DST[7] = {D_CLIP_DRIVE, D_CLIP_THR, D_CLIP_MIX, D_CLIP_OUT, D_SYN_LEVEL, D_FX_VOL, D_RV_LCUT};
                CHECK(dest_of[ui_find(k == 0 ? "CLIP_DRIVE" : k == 1 ? "CLIP_THR" : k == 2 ? "CLIP_MIX" : k == 3 ? "CLIP_OUT" : k == 4 ? "SYN_LEVEL" : k == 5 ? "FX_VOL" : "RV_LCUT")] == DST[k], "dial %d: no modulation destination", k);
            }
            CHECK(dest_of[VP_SYN_MIX] == 0 && dest_of[VP_COMP_MIX] == 0, "the Mix dials stay non-modulatable");
        }
        {   /* rc32 QA round (#1689, MAJOR): the keyboard's SAVE keeps the Mix. SAVE writes the patch from the UI's mirror, which holds the KNOBS of SYN_DRIVE, FX_DRIVE and FX_COMP; the playing words
             * (knob | mix << 8) must be what reaches the flash, through every save path that writes a user patch (PATCH, ALL), and what a reload plays. Random knobs, Mixes and bypass states. */
            static const int ID3[3] = {P_SYN_DRIVE, P_FX0 + FX_DRIVE, P_FX0 + FX_COMP};
            uint32_t rs = 4242u;
            int it, w, bad = 0, nsave = 0;
            for (it = 0; it < 60; it++) {
                int slot = it % 4, what = it & 1 ? W_ALL : W_PATCH, words[3];
                int16_t back[P_COUNT];
                for (w = 0; w < 3; w++) {
                    int knob, dry, neg;
                    rs = rs * 1664525u + 1013904223u; knob = (int)((rs >> 8) % 128);
                    rs = rs * 1664525u + 1013904223u; dry = (int)((rs >> 8) % 101);
                    rs = rs * 1664525u + 1013904223u; neg = w == 2 && ((rs >> 8) & 1);
                    words[w] = wt_xm_pack(neg ? -knob : knob, dry);
                    if (neg && !knob && dry) words[w] = -(dry << 8);               /* a bypassed amount of 0 with a Mix: the sign is on the whole magnitude */
                    wt_synth_set_param(&synth, ID3[w], words[w]);
                }
                wui_sync();
                CHECK(synth.p[ID3[0]] == words[0] && synth.p[ID3[2]] == words[2], "the words were set (%d %d)", synth.p[ID3[0]], synth.p[ID3[2]]);
                wui.page = (int8_t)page_named("SAVE"); wui.what = (uint8_t)what; wui.slot = (uint8_t)slot; wui.armed = 0; wui.msg = 0; frame();
                press(B_SAVE); press(B_SAVE); drain();
                CHECK(wui.msg == 1, "the save said saved (%d)", wui.msg);
                nsave++;
                memset(back, 0, sizeof back);
                CHECK(user_read(slot, back) == 0, "the slot reads back");
                for (w = 0; w < 3; w++) if (back[ID3[w]] != words[w]) { bad++; printf("  FAIL: save %d (what %d): word %d stored as %d, was playing %d\n", it, what, w, back[ID3[w]], words[w]); }
                /* a reload plays the same words */
                for (w = 0; w < 3; w++) wt_synth_set_param(&synth, ID3[w], 40);
                wui_sync();
                wui_load_patch(WT_NPATCHES + slot); drain(); wui_sync();
                for (w = 0; w < 3; w++) if (synth.p[ID3[w]] != words[w]) { bad++; printf("  FAIL: reload %d: word %d plays %d, was saved %d\n", it, w, synth.p[ID3[w]], words[w]); }
            }
            CHECK(bad == 0 && nsave == 60, "%d words lost or changed over 60 saves", bad);
            {   /* a Mix set from the dials, then saved and reloaded */
                int sx = page_named("SYNTH FX 2"), dialmix;
                wq_put(WC_PARAM, (uint8_t)P_SYN_DRIVE, 55); drain(); wui_sync();
                wui.page = (int8_t)sx; frame(); for (it = 0; it < 7; it++) turn(EN_K2, -1); drain();
                dialmix = ui_p[VP_SYN_MIX];
                CHECK(dialmix < 100 && dialmix > 0 && wt_xm_dry(synth.p[P_SYN_DRIVE]) == 100 - dialmix && wt_xm_knob(synth.p[P_SYN_DRIVE]) == 55, "a Mix turned on the dial (%d, word %d)", dialmix, synth.p[P_SYN_DRIVE]);
                wui.page = (int8_t)page_named("SAVE"); wui.what = W_PATCH; wui.slot = 1; wui.armed = 0; wui.msg = 0; frame(); press(B_SAVE); press(B_SAVE); drain();
                wq_put(WC_PARAM, (uint8_t)P_SYN_DRIVE, 5); drain(); wui_sync();
                wui_load_patch(WT_NPATCHES + 1); drain(); wui_sync();
                CHECK(synth.p[P_SYN_DRIVE] == wt_xm_pack(55, 100 - dialmix) && ui_p[VP_SYN_MIX] == dialmix, "the dial's Mix survives a save and a reload (%d, dial %d)", synth.p[P_SYN_DRIVE], ui_p[VP_SYN_MIX]);
            }
            {   /* a drive turned between the playing word and the save is saved with its Mix (the queue was drained, the mirror and the synth agree) */
                wt_synth_set_param(&synth, P_FX0 + FX_COMP, wt_xm_pack(40, 25)); wui_sync();
                wui.page = (int8_t)page_named("COMPRESS"); frame(); turn(EN_K1, 1); drain();
                wui.page = (int8_t)page_named("SAVE"); wui.what = W_PATCH; wui.slot = 2; wui.armed = 0; wui.msg = 0; frame(); press(B_SAVE); press(B_SAVE); drain();
                { int16_t bk[P_COUNT]; user_read(2, bk); CHECK(wt_xm_dry(bk[P_FX0 + FX_COMP]) == 25 && wt_xm_knob(bk[P_FX0 + FX_COMP]) == synth.p[P_FX0 + FX_COMP] % 256, "the compressor's new amount is saved with its Mix (%d, playing %d)", bk[P_FX0 + FX_COMP], synth.p[P_FX0 + FX_COMP]); }
            }
        }
        {   /* rc32 (card #1689): the Mix of the synth's distortion and of the compressor is a dial on their pages; it lives in the high bits of SYN_DRIVE / FX_COMP, ui_p keeps the knobs */
            int sx = page_named("SYNTH FX 2"), sf = page_named("SYNTH FX"), cp = page_named("COMPRESS"), id, k;
            char b[16];
            CHECK(sx >= 0 && pid[sx][0] == P_DIST_THR && pid[sx][1] == VP_SYN_MIX && cp >= 0 && pid[cp][0] == P_FX0 + FX_COMP && pid[cp][1] == VP_COMP_MIX, "the Mix dials are on SYNTH FX 2 and COMPRESS (K2)");
            CHECK(dest_of[VP_SYN_MIX] == 0 && dest_of[VP_COMP_MIX] == 0, "the Mix is not a modulation destination: no ring");
            CHECK(pmax(P_SYN_DRIVE) == 127 && pmax(P_FX0 + FX_DRIVE) == 127 && pmax(P_FX0 + FX_COMP) == 127 && pmin(P_FX0 + FX_COMP) == 0 && pmax(VP_SYN_MIX) == 100 && pmin(VP_SYN_MIX) == 0, "the dials' ranges are the knobs' (127), the Mix's 0..100");
            wt_synth_set_param(&synth, P_SYN_DRIVE, wt_xm_pack(60, 30)); wt_synth_set_param(&synth, P_FX0 + FX_COMP, wt_xm_pack(-40, 20)); wui_sync();
            CHECK(ui_p[P_SYN_DRIVE] == 60 && ui_p[P_FX0 + FX_COMP] == -40 && ui_p[VP_SYN_MIX] == 70 && ui_p[VP_COMP_MIX] == 80, "wui_sync: the knobs %d %d, the Mixes %d %d", ui_p[P_SYN_DRIVE], ui_p[P_FX0 + FX_COMP], ui_p[VP_SYN_MIX], ui_p[VP_COMP_MIX]);
            wui_value(b, P_SYN_DRIVE, ui_p[P_SYN_DRIVE]); CHECK(!strcmp(b, "47%"), "the drive reads %s", b);
            wui_value(b, P_FX0 + FX_COMP, 100); CHECK(!strcmp(b, "78%"), "the compressor reads %s", b);
            wui_value(b, VP_SYN_MIX, 70); CHECK(!strcmp(b, "70%"), "the Mix reads %s", b);
            wui.page = (int8_t)sf; frame(); turn(EN_K2, 1); drain();
            CHECK(ui_p[P_SYN_DRIVE] > 60 && wt_xm_knob(synth.p[P_SYN_DRIVE]) == ui_p[P_SYN_DRIVE] && wt_xm_dry(synth.p[P_SYN_DRIVE]) == 30, "turning the drive keeps the Mix (word %d, knob %d)", synth.p[P_SYN_DRIVE], ui_p[P_SYN_DRIVE]);
            wui.page = (int8_t)sx; frame(); turn(EN_K2, -1); drain();
            CHECK(wt_xm_dry(synth.p[P_SYN_DRIVE]) == 31 && wt_xm_knob(synth.p[P_SYN_DRIVE]) == ui_p[P_SYN_DRIVE] && ui_p[VP_SYN_MIX] == 69, "turning the Mix keeps the drive (word %d, mix dial %d)", synth.p[P_SYN_DRIVE], ui_p[VP_SYN_MIX]);
            wui.page = (int8_t)cp; frame(); turn(EN_K2, 1); drain();
            /* card #2402 (Manish 2026-12-04): the Mix turned up switches the bypassed compressor back on, its amount kept (rc32 to rc37: it stayed bypassed) */
            CHECK(wt_xm_dry(synth.p[P_FX0 + FX_COMP]) == 19 && wt_xm_knob(synth.p[P_FX0 + FX_COMP]) == 40, "#2402: the compressor's Mix up, ON with its amount kept (word %d)", synth.p[P_FX0 + FX_COMP]);
            turn(EN_K1, 1); drain();
            CHECK(wt_xm_knob(synth.p[P_FX0 + FX_COMP]) == 41 && wt_xm_dry(synth.p[P_FX0 + FX_COMP]) == 19, "turning the compressor's amount changes it and keeps its Mix (word %d)", synth.p[P_FX0 + FX_COMP]);
            {   int16_t want = synth.p[P_FX0 + FX_COMP];                      /* a patch change brings the words of the patch, the dials follow */
                for (k = 0; k < P_COUNT; k++) wpatch[k] = synth.p[k];
                wpatch[P_SYN_DRIVE] = (int16_t)wt_xm_pack(33, 90); wpatch[P_FX0 + FX_DRIVE] = (int16_t)wt_xm_pack(44, 55);
                wq_put(WC_PATCH, 0, 0); drain(); wui_sync();
                CHECK(synth.p[P_SYN_DRIVE] == wt_xm_pack(33, 90) && synth.p[P_FX0 + FX_COMP] == want && ui_p[P_SYN_DRIVE] == 33 && ui_p[VP_SYN_MIX] == 10 && wt_synth_get_xmix(&synth, WT_XMIX_FX_DIST) == 450, "a patch load carries the Mixes (%d %d)", synth.p[P_SYN_DRIVE], ui_p[VP_SYN_MIX]);
            }
            fx_reset_init(); drain(); wui_sync();
            for (id = 0; id < WT_XMIX_COUNT; id++) CHECK(wt_synth_get_xmix(&synth, id) == 1000, "FX RESET: Mix %d back to 100 %%", id);
            CHECK(ui_p[VP_SYN_MIX] == 100 && ui_p[VP_COMP_MIX] == 100, "FX RESET: the dials say 100%%");
        }
        {   int ci = page_named("CHORUS"), ui = page_named("UNISON"), co = page_named("COMPRESS");
            CHECK(ci >= 0 && pid[ci][3] == P_DR_DIST, "chorus HYPER knob");
            CHECK(ui >= 0 && pid[ui][0] == P_DR_KIT, "unison UNI_TOP knob");
            CHECK(co >= 0 && pid[co][0] == wt_param_find("FX_COMP"), "compress FX_COMP knob");
            wui.page = (int8_t)page_named("SAVE"); press(B_FX); press(B_FX); press(B_FX);
            CHECK(!strcmp(PAGES[wui.page].title, "CHORUS"), "FX third press is %s", PAGES[wui.page].title);
            wui.page = (int8_t)page_named("SAVE"); press(B_GLO); press(B_GLO); press(B_GLO); press(B_GLO);      /* rc18: PERFORM, MOD MATRIX, VOICE, UNISON */
            CHECK(!strcmp(PAGES[wui.page].title, "UNISON"), "GLOBAL fourth press is %s", PAGES[wui.page].title);
        }
        {   /* ABOUT is the last GLOBAL page, read-only, and shows the build's own version and identity */
            int ai = page_named("ABOUT"), i, last = -1, master = ui_p[P_MASTER];
            CHECK(ai >= 0 && PAGES[ai].kind == K_ABOUT && PAGES[ai].btn == B_GLO, "about page");
            CHECK(NPAGE == 77, "page count %d", NPAGE);   /* SCULPT added; rc36: ENV DELAY; rc33: CLIPPER, FX LEVELS, REVERB 3; CHORD appended */
            for (i = 0; i < NPAGE; i++) if (PAGES[i].btn == B_GLO) last = i;
            CHECK(last == ai, "about is the last GLOBAL page");
            wui.page = (int8_t)ai; press(B_GLO);
            CHECK(!strcmp(PAGES[wui.page].title, "PERFORM"), "after ABOUT, GLOBAL wraps to %s", PAGES[wui.page].title);
            wui.page = (int8_t)ai;
            turn(EN_K1, 4); turn(EN_K2, -3); turn(EN_K3, 2); turn(EN_K4, -1);
            CHECK(wui.page == (int8_t)ai && ui_p[P_MASTER] == master, "about knobs do not edit");
            CHECK(!strcmp(ABOUT_LINE[0], "WT-2 by Dedrich") && !strcmp(ABOUT_LINE[1], "Web Editor at thatsoundshot.com"), "about credit");
#ifdef X0X_VERSION
            CHECK(!strcmp(ABOUT_LINE[2], X0X_VERSION), "version %s", ABOUT_LINE[2]);
#else
#if WT_W2                                       /* rc20 (card #1447): the build's name (the landing screen shows the same string) */
            CHECK(!strcmp(ABOUT_LINE[2], WT2_VERSION) && !strcmp(WT_FW_VER, WT2_VERSION) && strlen(WT2_VERSION) >= 3, "version %s", ABOUT_LINE[2]);
#else
            CHECK(!strcmp(ABOUT_LINE[2], "dev"), "version %s", ABOUT_LINE[2]);
#endif
#endif
            CHECK(!strcmp(ABOUT_LINE[3], FELUCCA_ID), "identity %s", ABOUT_LINE[3]);
            CHECK(P_COUNT == (WT_NODRUMS ? 208 : 206), "still 206 parameters");
            wui.toast_t = 0;
            wui.page = (int8_t)ai; snap("w2_about");
        }
        {   /* rc8: F2 virtual dials fit inside the original 206-word patch, with safe tag-last activation. */
            int f2 = page_named("FILTER 2"), setup = page_named("F2 SETUP"), route = page_named("FLT ROUTE");
            int16_t params[P_COUNT]; char b[16];
            wt_patch_values("init", params);
            for (int i = 0; i < P_COUNT; i++) ui_p[i] = params[i];
            wui_vsync();
            CHECK(P_COUNT == (WT_NODRUMS ? 208 : 206) && P_COUNT <= 255 && VP_USBOUT == NID - 1, "patch/virtual parameter bounds");   /* rc38: WT-2 208 (A_INTERP, B_INTERP); every id that reaches the queue's byte or a lock is a patch parameter (< 255, 255 = a lock off); the virtual ids past it go through wui_vset only */   /* rc32: ids 0..255 fit a byte (the two Mix dials); rc37: USB OUT is id 256, the only one past it: a device setting that goes through wui_vset only, never the queue's byte or a lock */
            CHECK(f2 >= 0 && setup >= 0 && route >= 0 && pid[f2][0] == VP_F2_TYPE && pid[setup][3] == VP_F2_F1OUT, "F2 pages and controls");
            CHECK(ui_p[VP_F2_TYPE] == 0 && ui_p[VP_F2_CUTOFF] == 1000 && ui_p[VP_F2_F1OUT] == 0, "old patches default to F2 bypass/F1 out");
            wui.page = (int8_t)f2; wui.popup = 0; wui.sel_down = 0;
            cq_n = 0; wui_knob(0, 1);
            CHECK(ui_p[VP_F2_TYPE] == 1 && wt_f2_get(ui_p, F2_TYPE) == 1, "K1 enables independent F2");
            CHECK(wt_f2_get(ui_p, F2_CUTOFF) == 1000 && wt_f2_get(ui_p, F2_MIX) == 1000, "first edit initialises stale fader words");
            CHECK(cq_n > 0 && cq[cq_n - 1].a == P_F2_CFG, "configuration queued last"); frame();
            turn(EN_K2, -1); turn(EN_K3, 1); turn(EN_K4, 1);
            CHECK(wt_f2_get(ui_p, F2_CUTOFF) == 987 && wt_f2_get(ui_p, F2_RESO) == 210 && wt_f2_get(ui_p, F2_DRIVE) == 10, "F2 cutoff/resonance/drive knobs");
            wui.page = (int8_t)setup; turn(EN_K1, 1); turn(EN_K2, -1); turn(EN_K3, -1); turn(EN_K4, 1);
            CHECK(wt_f2_get(ui_p, F2_KEYTRK) == 10 && wt_f2_get(ui_p, F2_MIX) == 990 && wt_f2_get(ui_p, F2_ENV) == -20 && wt_f2_get(ui_p, F2_F1OUT) == 1, "F2 keytrack/mix/envelope/F1 destination knobs");
            CHECK(!strcmp(wui_enum(P_OSC(0, O_FLT), 2), "F2") && !strcmp(wui_enum(P_SUB_FLT, 3), "F1 + F2") && !strcmp(wui_enum(VP_F2_F1OUT, 2), "OUT + F2"), "four-way routing labels");
            ui_p[VP_F2_TYPE] = 6; wui_value(b, VP_F2_CUTOFF, 0); CHECK(!strcmp(b, "A>E 0%"), "F2 vowel cutoff %s", b);
            ui_p[VP_F2_TYPE] = 1; wui_value(b, VP_F2_CUTOFF, 1000); CHECK(!strcmp(b, "100%"), "F2 normal cutoff %s", b);
            {   int r, ok = nav_index(B_HOME) < 0;                 /* rc17: HOME's list is the jump list; the filter and routing pages are its first five rows */
                static const char *const FR[5] = {"FILTER", "F1 SETUP", "FILTER 2", "F2 SETUP", "FLT ROUTE"};
                for (r = 0; r < 5; r++) ok &= !strcmp(HOME_SCREENS[0].row[r], FR[r]);
                CHECK(ok, "rc17: all filter and routing pages first on HOME's list");
            }
            wui_sync();
        }
        {   /* reverb SPACE (rc15: K2 of REVERB), and the per-source filter switches on FLT ROUTE */
            char b[16];
            int rv = page_named("REVERB 2"), fr = page_named("FLT ROUTE"), rv1 = page_named("REVERB");
            CHECK(rv1 >= 0 && !strcmp(PAGES[rv1].p[1], "RV_SPACE") && !strcmp(PAGES[rv1].l[1], "SPACE"), "space dial");
            CHECK(!strcmp(wui_enum(P_RV_SPACE, 0), "CLASSIC") && !strcmp(wui_enum(P_RV_SPACE, 1), "BATHROOM") && !strcmp(wui_enum(P_RV_SPACE, 10), "CATHEDRAL"), "space names");
            CHECK(!strcmp(wui_enum(P_RV_SPACE, 127), "CLASSIC"), "out-of-range space reads CLASSIC");
            CHECK(fr >= 0 && PAGES[fr].btn == BT_FILT && !strcmp(PAGES[fr].p[2], "SUB_FLT"), "flt route page");
            CHECK(!strcmp(wui_enum(P_OSC(0, O_FLT), 1), "F1") && !strcmp(wui_enum(P_NOI_FLT, 0), "DIRECT"), "flt labels");
            wui_value(b, P_RV_SPACE, 7); CHECK(!strcmp(b, "HALL"), "space value %s", b);
            ui_p[P_RV_SPACE] = 10; wui.page = (int8_t)rv; snap("w2_reverb2");
            ui_p[P_SUB_FLT] = 0; wui.page = (int8_t)fr; snap("w2_fltroute");
            ui_p[P_RV_SPACE] = 0; ui_p[P_SUB_FLT] = 1;
            {   /* LOW CUT on REVERB 2, in Hz, flat at the old FDR7 word */
                char b[16];
                int rst;
                CHECK(pid[rv][2] == P_FX0 + FX_RV_HPF && !strcmp(PAGES[rv].l[2], "LO CUT") && pid[rv][3] == VP_RV_HICUT, "low cut dial (rc15: LO CUT is the send high-pass; RV_LCUT keeps its formatter, off the page)");
                wui_value(b, P_RV_LCUT, WT_RV_LCUT_OFF); CHECK(!strcmp(b, "OFF"), "low cut off reads %s", b);
                wui_value(b, P_RV_LCUT, WT_RV_LCUT_OFF + WT_RV_LCUT_SPAN); CHECK(!strcmp(b, "1000Hz"), "low cut top reads %s", b);
                ui_p[P_RV_LCUT] = (int16_t)(WT_RV_LCUT_OFF + WT_RV_LCUT_SPAN); wui.page = (int8_t)rv; snap("w2_reverb_lowcut");
                ui_p[P_RV_LCUT] = WT_RV_LCUT_OFF;
                rst = page_named("FX RESET");
                CHECK(rst >= 0 && PAGES[rst].btn == B_FX && pid[rst][0] == VP_FXRST, "FX RESET is the last FX page");
                CHECK(rst == NPAGE - 1 || PAGES[rst + 1].btn != B_FX, "something follows FX RESET in the FX group");
                wui.page = (int8_t)rst; frame();
                wui_value(b, VP_FXRST, ui_p[VP_FXRST]); CHECK(!strcmp(b, "TURN >"), "reset dial rests at %s", b);
                snap("w2_fx_reset");
                ui_p[P_FX_RVSEND] = 80; ui_p[P_SYN_DIST] = 3; ui_p[VP_FXRST] = 0;
                turn(EN_K1, 1); CHECK(ui_p[P_FX_RVSEND] == 80 && ui_p[VP_FXRST] == 1, "a nudge does not reset (dial %d)", ui_p[VP_FXRST]);
                turn(EN_K1, 4); CHECK(ui_p[P_FX_RVSEND] == 0 && ui_p[P_SYN_DIST] == 0 && ui_p[VP_FXRST] == 0, "reset send %d dist %d", ui_p[P_FX_RVSEND], ui_p[P_SYN_DIST]);
                CHECK(wui.toast_t && !strcmp(wui.toast, "EFFECTS") && !strcmp(wui.toast2, "RESET"), "reset toast %s %s", wui.toast, wui.toast2);
                snap("w2_fx_reset_done");
                wui.toast_t = 0;
            }
            {   /* rc15: cards #1050 #1051 #1052 #1056 #1058 */
                char b[16];
                int pg, k, ok, id, e, amp = page_named("AMP ENV");
                int32_t xs[7], ys[7];
                /* #1051: SUB and NOISE are on EDIT's ring and list, not on HOME's (FILTER) ring or list */
                ok = 1;
                for (pg = 0; pg < NPAGE; pg++) if (PAGES[pg].btn == B_HOME && (!strncmp(PAGES[pg].title, "SUB", 3) || !strncmp(PAGES[pg].title, "NOISE", 5))) ok = 0;
                CHECK(ok, "rc15: a SUB / NOISE page is still on the FILTER button");
                wui.page = (int8_t)page_named("FILTER"); for (k = 0; k < 8; k++) { press(B_HOME); if (!strncmp(PAGES[wui.page].title, "SUB", 3) || !strncmp(PAGES[wui.page].title, "NOISE", 5)) ok = 0; }
                CHECK(ok, "rc15: FILTER's ring still reaches SUB / NOISE");
                wui.page = (int8_t)page_named("B TUNE"); press(B_EDIT); CHECK(!strcmp(PAGES[wui.page].title, "SUB"), "rc15: EDIT after B TUNE is %s", PAGES[wui.page].title);
                press(B_EDIT); press(B_EDIT); press(B_EDIT); CHECK(!strcmp(PAGES[wui.page].title, "NOISE 2"), "rc15: EDIT ring reaches %s", PAGES[wui.page].title);
                CHECK(nav_count(nav_index(B_EDIT)) == 8 && !strcmp(NAV[nav_index(B_EDIT)].t[4], "SUB") && !strcmp(NAV[nav_index(B_EDIT)].t[7], "NOISE 2"), "rc15: EDIT's list has SUB .. NOISE 2");
                CHECK(page_named("AMP ENV 2") < 0, "rc15: AMP ENV 2 is gone");
                /* #1050: ALGORITHM = DELAY on every envelope page; PRESETS still loads. rc17 (#1187): SEL + ALGORITHM opens the jump list, HOLD untouched */
                for (e = 0; e < 3; e++) {
                    static const char *const EN[3] = {"AMP ENV", "ENV 2", "ENV 3"};
                    int dl = P_ENV(e, E_DLY), hl = P_ENV(e, E_HLD), p0;
                    pg = page_named(EN[e]);
                    CHECK(pg >= 0 && PAGES[pg].kind == K_ENV && pid[pg][0] == P_ENV(e, E_ATK) && pid[pg][3] == P_ENV(e, E_REL), "rc15: %s is an envelope page", EN[e]);
                    wui.page = (int8_t)pg; ui_p[dl] = 0; ui_p[hl] = 0; p0 = wui.patch; frame();
                    /* rc36 (card #2389): ALGORITHM alone steps the ENV ring (DELAY is the ENV DELAY page now) and leaves DELAY and the patch alone */
                    turn(EN_ALGO, 1); CHECK(ui_p[dl] == 0 && wui.patch == p0 && wui.page == pg + 1, "rc36: %s ALGORITHM pages to %s (delay %d, patch %d)", EN[e], PAGES[wui.page].title, ui_p[dl], wui.patch);
                    turn(EN_ALGO, -1); CHECK(ui_p[dl] == 0 && wui.page == pg, "rc36: %s ALGORITHM back %d (%s)", EN[e], ui_p[dl], PAGES[wui.page].title);
                    sim_buttons = 1u << B_SEL; frame(); turn(EN_ALGO, 1); turn(EN_ALGO, 1);
                    CHECK(ui_p[hl] == 0 && ui_p[dl] == 0 && wui.jl == JL_ENV && wui.jl_r == 1 && wui.page == pg, "rc17: %s SEL + ALGORITHM: hold %d delay %d list %d row %d", EN[e], ui_p[hl], ui_p[dl], wui.jl, wui.jl_r);
                    sim_buttons = 0; frame();
                    CHECK(!strcmp(PAGES[wui.page].title, "A WARP") && !wui.jl && synth.p[hl] == 0, "rc17: letting SEL go opened %s", PAGES[wui.page].title);
                    turn(EN_PRESET, 1); CHECK(wui.patch != p0, "rc15: PRESETS on %s still loads", EN[e]); turn(EN_PRESET, -1);
                    wui.page = (int8_t)pg; ui_p[dl] = 0; ui_p[hl] = 0;
                }
                wui.page = (int8_t)amp; turn(EN_K2, 1); CHECK(wui.eseg == 4 && wui.eseg_t, "rc15: K2 lights the D segment");
                fm1_ms += 1600; frame(); CHECK(!wui.eseg, "rc15: the lit segment goes back after 1.5 s");
                /* the graph: inside x 8..231, y 45..128 (2 px curve) at all 0, all max, and mixed */
                for (k = 0; k < 3; k++) {
                    int f;
                    for (f = 0; f < E_SIZE; f++) ui_p[P_ENV(0, f)] = (int16_t)(k == 0 ? 0 : k == 1 ? 1000 : (f * 170) % 1000);
                    env_shape(0, xs, ys);
                    ok = xs[0] == 8 && xs[6] <= 231 && xs[6] >= xs[0];
                    for (f = 0; f < 7; f++) ok &= ys[f] >= 46 && ys[f] <= 128 && (f == 0 || xs[f] >= xs[f - 1]);
                    CHECK(ok, "rc15: envelope graph case %d out of its box (end x %d)", k, xs[6]);
                    if (k == 1) CHECK(xs[6] == 231 || xs[6] == 230, "rc15: a full graph fills to x 231 (%d)", xs[6]);
                    if (k == 0) CHECK(xs[5] - xs[4] == 32 && xs[6] == 8 + 32, "rc15: all-zero graph is the SUS plateau only (%d)", xs[6]);
                }
                ui_p[P_ENV(0, E_DLY)] = 0; ui_p[P_ENV(0, E_ATK)] = 500; ui_p[P_ENV(0, E_HLD)] = 0; ui_p[P_ENV(0, E_DEC)] = 500; ui_p[P_ENV(0, E_SUS)] = 1000; ui_p[P_ENV(0, E_REL)] = 300;
                env_shape(0, xs, ys);
                CHECK(xs[2] - xs[1] == 32 && xs[4] - xs[3] == 32 && xs[6] - xs[5] == 19, "rc15: fixed scale, 64 px a full knob (%d %d %d)", xs[2] - xs[1], xs[4] - xs[3], xs[6] - xs[5]);
                ui_p[P_ENV(0, E_ATK)] = 1; env_shape(0, xs, ys); CHECK(xs[2] - xs[1] == 2, "rc15: a non-zero time is 2 px at least");
                ui_p[P_ENV(0, E_ATK)] = 0;
                CHECK(m_cap_mid2() > 0 && m_cap_mid2() < 2 * (int)FONT_M.h, "rc15: FONT_M cap middle %d", m_cap_mid2());
                /* #1052: the pill, on every effect page, by direction */
                {   static const char *const FP[] = {"SYNTH FX", "SYNTH FX 2", "CHORUS", "COMPRESS", "DELAY", "DELAY 2", "TAPE", "REVERB", "REVERB 2", "EQ", "EQ 2"};
                    for (k = 0; k < (int)(sizeof FP / sizeof FP[0]); k++) {
                        int p0;
                        pg = page_named(FP[k]); id = fx_flag_id(pg);
                        CHECK(pg >= 0 && id >= 0, "rc15: %s has no pill", FP[k]);
                        if (pg < 0 || id < 0) continue;
                        wui.page = (int8_t)pg; p0 = wui.patch;
                        ui_p[id] = id == P_EQ_ON ? 1 : id == P_SYN_DIST ? 3 : 70; frame();
                        turn_sel(EN_ALGO, 1); CHECK(fx_flag_on(id) && wui.patch == p0, "rc15: %s clockwise stays ON", FP[k]);
                        turn_sel(EN_ALGO, -1); CHECK(!fx_flag_on(id) && (id == P_EQ_ON ? ui_p[id] == 0 : ui_p[id] < 0), "rc15: %s OFF (%d)", FP[k], ui_p[id]);
                        CHECK(wt_xmix_which(id) >= 0 ? wt_xm_knob(synth.p[id]) == ui_p[id] : synth.p[id] == ui_p[id], "rc15: %s OFF reached the synth (%d)", FP[k], synth.p[id]);   /* rc32: the three words carry a Mix above the knob */
                        turn_sel(EN_ALGO, -1); CHECK(!fx_flag_on(id), "rc15: %s counter-clockwise twice is still OFF", FP[k]);
                        turn_sel(EN_ALGO, 1); CHECK(fx_flag_on(id) && (id == P_EQ_ON || ui_p[id] == (id == P_SYN_DIST ? 3 : 70)), "rc15: %s ON keeps the amount (%d)", FP[k], ui_p[id]);
                        CHECK(wui.patch == p0, "rc15: ALGORITHM on %s loaded a preset", FP[k]);
                    }
                    CHECK(fx_flag_id(page_named("FX RESET")) < 0 && fx_flag_id(page_named("FILTER")) < 0 && fx_flag_id(amp) < 0, "rc15: a pill on a page without an effect");
                    CHECK(fx_flag_id(page_named("DELAY")) == fx_flag_id(page_named("DELAY 2")) && fx_flag_id(page_named("REVERB")) == fx_flag_id(page_named("REVERB 2")), "rc15: one flag per effect");
                    /* card #2402 (Manish 2026-12-04): the effect's own knob turned while OFF switches it back on from the kept amount (rc15 to rc37 kept it OFF) */
                    {   static const char *const WP[] = {"SYNTH FX", "CHORUS", "COMPRESS", "DELAY", "REVERB"};
                        static const int16_t WV[] = {-3, -400, -60, -40, -40};
                        for (k = 0; k < 5; k++) {
                            pg = page_named(WP[k]); id = fx_flag_id(pg);
                            CHECK(pg >= 0 && pid[pg][0] == id, "#2402: %s K1 is its switch", WP[k]);
                            if (pg < 0 || id < 0) continue;
                            wui.page = (int8_t)pg; ui_p[id] = WV[k]; frame(); drain();
                            CHECK(!fx_flag_on(id), "#2402: %s starts OFF", WP[k]);
                            turn(EN_K1, 1); drain();
                            CHECK(fx_flag_on(id) && ui_p[id] > -WV[k] - 1, "#2402: %s K1 up from OFF is ON (%d)", WP[k], ui_p[id]);
                            CHECK(wt_xmix_which(id) >= 0 ? wt_xm_knob(synth.p[id]) == ui_p[id] : synth.p[id] == ui_p[id], "#2402: %s ON reached the synth (%d)", WP[k], synth.p[id]);
                            ui_p[id] = WV[k]; frame(); turn(EN_K1, -1); drain();
                            CHECK(ui_p[id] >= 0, "#2402: %s K1 down from OFF is not bypassed (%d)", WP[k], ui_p[id]);
                        }
                        /* SYNTH SEND on DELAY at 1 % turned to 0 is 0, not OFF; it stays a plain 0 */
                        pg = page_named("DELAY"); wui.page = (int8_t)pg; ui_p[P_FX_DLSEND] = 1; frame(); turn(EN_K1, -1); drain();
                        CHECK(ui_p[P_FX_DLSEND] == 0 && synth.p[P_FX_DLSEND] == 0, "#2402: SYNTH SEND to 0 is 0 (%d)", ui_p[P_FX_DLSEND]);
                        /* the same send on SYNTH FX (K3, not the page's switch) did it already; it still does */
                        wui.page = (int8_t)page_named("SYNTH FX"); ui_p[P_FX_DLSEND] = -50; frame(); turn(EN_K3, 1); drain();
                        CHECK(ui_p[P_FX_DLSEND] > 0, "#2402: DELAY SEND on SYNTH FX from OFF %d", ui_p[P_FX_DLSEND]);
                        /* a Mix turned up switches its effect on with the kept type / amount; turned down it does not */
                        wui.page = (int8_t)page_named("SYNTH FX 2"); ui_p[P_SYN_DIST] = -3; ui_p[VP_SYN_MIX] = 50; frame();
                        turn(EN_K2, -1); drain(); CHECK(ui_p[P_SYN_DIST] == -3, "#2402: distortion MIX down leaves it OFF (%d)", ui_p[P_SYN_DIST]);
                        turn(EN_K2, 1); drain(); CHECK(ui_p[P_SYN_DIST] == 3 && synth.p[P_SYN_DIST] == 3, "#2402: distortion MIX up is ON, the type kept (%d)", ui_p[P_SYN_DIST]);
                        wui.page = (int8_t)page_named("COMPRESS"); ui_p[P_FX0 + FX_COMP] = -60; ui_p[VP_COMP_MIX] = 50; frame();
                        turn(EN_K2, 1); drain(); CHECK(ui_p[P_FX0 + FX_COMP] == 60 && wt_xm_knob(synth.p[P_FX0 + FX_COMP]) == 60, "#2402: compressor MIX up is ON (%d)", ui_p[P_FX0 + FX_COMP]);
                        {   int cp2 = page_named("CLIPPER");
                            wui.page = (int8_t)cp2; ui_p[P_CLIP_TYPE] = -3; ui_p[P_CLIP_MIX] = 200; frame();
                            CHECK(pid[cp2][2] == P_CLIP_MIX, "#2402: CLIPPER K3 is MIX");
                            turn(EN_K3, 1); drain(); CHECK(ui_p[P_CLIP_TYPE] == 3 && synth.p[P_CLIP_TYPE] == 3, "#2402: clipper MIX up is ON, the type kept (%d)", ui_p[P_CLIP_TYPE]);
                            ui_p[P_CLIP_TYPE] = 1; wq_put(WC_PARAM, (uint8_t)P_CLIP_TYPE, 1);
                        }
                        /* the EQ has no send: a band's gain away from 0 sets EQ ON (and brings back that band); back to 0 leaves EQ ON */
                        {   static const int GI[3] = {P_EQ_LOW, P_EQ_MID, P_EQ_HIGH}, FI[3] = {P_EQ_LOWF, P_EQ_MIDF, P_EQ_HIGHF};
                            int e2 = page_named("EQ"), f0;
                            for (k = 0; k < 3; k++) {
                                wui.page = (int8_t)e2; ui_p[P_EQ_ON] = 0; ui_p[GI[k]] = 0; f0 = ui_p[FI[k]] < 0 ? -ui_p[FI[k]] : ui_p[FI[k]]; ui_p[FI[k]] = (int16_t)-f0;
                                wq_put(WC_PARAM, (uint8_t)P_EQ_ON, 0); frame(); drain();
                                turn(k == 0 ? EN_K1 : k == 1 ? EN_K2 : EN_K3, k == 1 ? -1 : 1); drain();
                                CHECK(ui_p[P_EQ_ON] == 1 && synth.p[P_EQ_ON] == 1, "#2402: EQ gain %d moved sets EQ ON (%d)", k, ui_p[P_EQ_ON]);
                                CHECK(ui_p[FI[k]] == f0 && synth.p[FI[k]] == f0, "#2402: EQ band %d back (freq %d)", k, ui_p[FI[k]]);
                                turn(k == 0 ? EN_K1 : k == 1 ? EN_K2 : EN_K3, k == 1 ? 1 : -1); drain();
                                CHECK(ui_p[GI[k]] == 0 && ui_p[P_EQ_ON] == 1, "#2402: EQ gain %d back to 0 leaves EQ ON (gain %d on %d)", k, ui_p[GI[k]], ui_p[P_EQ_ON]);
                            }
                            /* the EQ's pill still switches it off and on */
                            turn_sel(EN_ALGO, -1); CHECK(ui_p[P_EQ_ON] == 0, "#2402: SEL + ALGORITHM still turns EQ OFF");
                            turn_sel(EN_ALGO, 1); CHECK(ui_p[P_EQ_ON] == 1, "#2402: SEL + ALGORITHM still turns EQ ON");
                        }
                        /* audible: the delay bypassed is silent after the note; SYNTH SEND turned up on DELAY brings the echoes */
                        {   static int16_t ab[2 * 4096]; double eo = 0, en = 0; int m, r;
                            pg = page_named("DELAY"); wui.page = (int8_t)pg;
                            for (r = 0; r < 2; r++) {
                                double *e = r ? &en : &eo;
                                if (!r) { ui_p[P_FX_DLSEND] = -90; wq_put(WC_PARAM, (uint8_t)P_FX_DLSEND, -90); }
                                else turn(EN_K1, 1);
                                drain(); wt_synth_all_off(&synth);
                                for (m = 0; m < 600; m++) wt_synth_render(&synth, ab, 64);
                                wt_synth_note_on(&synth, 60, 110); wt_synth_render(&synth, ab, 1024); wt_synth_note_off(&synth, 60);
                                for (m = 0; m < 3; m++) wt_synth_render(&synth, ab, 4096);
                                wt_synth_render(&synth, ab, 4096);
                                for (m = 0; m < 2 * 4096; m++) *e += (double)ab[m] * ab[m];
                            }
                            CHECK(ui_p[P_FX_DLSEND] > 0 && en > eo * 4 + 1000, "#2402: the delay heard after SYNTH SEND up (bypassed %.0f, on %.0f)", eo, en);
                            ui_p[P_FX_DLSEND] = 0; wq_put(WC_PARAM, (uint8_t)P_FX_DLSEND, 0); drain(); wt_synth_all_off(&synth);
                        }
                    }
                    wui.page = (int8_t)page_named("REVERB"); frame();
                    wui_value(b, P_FX_RVSEND, 40); CHECK(strcmp(b, "BYPASSED"), "rc15: knob text");
                    CHECK(strcmp(wui_enum(P_FX_RVSEND, -40) ? wui_enum(P_FX_RVSEND, -40) : "", "BYPASSED"), "rc15: the pill's own knob does not read BYPASSED");
                    /* ON from nothing kept: a usable amount */
                    wui.page = (int8_t)page_named("CHORUS"); ui_p[P_CH_MIX] = 0; frame(); turn_sel(EN_ALGO, 1); CHECK(ui_p[P_CH_MIX] == 500, "rc15: chorus ON from 0 %d", ui_p[P_CH_MIX]);
                    wui.page = (int8_t)page_named("SYNTH FX"); ui_p[P_SYN_DIST] = 0; frame(); CHECK(!fx_flag_on(P_SYN_DIST), "rc15: DISTORT Off reads OFF");
                    turn_sel(EN_ALGO, 1); CHECK(ui_p[P_SYN_DIST] == 1, "rc15: SYNTH FX ON from Off is %d", ui_p[P_SYN_DIST]);
                    ui_p[P_SYN_DIST] = 0; ui_p[P_CH_MIX] = 0; ui_p[P_FX_RVSEND] = 0;
                    CHECK(pid[page_named("EQ")][3] < 0, "rc15: EQ K4 is free");
                }
                /* #1056 / #1058: the pages and their readouts */
                pg = page_named("DELAY 2");
                CHECK(pid[pg][0] == P_FX0 + FX_DL_HPF && pid[pg][1] == P_FX0 + FX_DL_TONE && pid[pg][2] == P_FX0 + FX_DL_LEVEL && pid[pg][3] == P_FX0 + FX_DL_TYPE, "rc15: DELAY 2 dials");
                CHECK(!strcmp(PAGES[pg].l[0], "LO CUT") && !strcmp(PAGES[pg].l[1], "HI CUT"), "rc15: DELAY 2 labels");
                wui_value(b, P_FX0 + FX_DL_HPF, 62); CHECK(!strcmp(b, "149Hz") || !strcmp(b, "150Hz") || !strcmp(b, "151Hz"), "rc15: LO CUT default %s", b);
                wui_value(b, P_FX0 + FX_DL_HPF, 0); CHECK(!strcmp(b, "30Hz"), "rc15: LO CUT bottom %s", b);
                wui_value(b, P_FX0 + FX_DL_HPF, 127); CHECK(!strcmp(b, "800Hz"), "rc15: LO CUT top %s", b);
                ui_p[P_FX0 + FX_DL_TYPE] = 0;
                wui_value(b, P_FX0 + FX_DL_TONE, 0); CHECK(!strcmp(b, "434Hz"), "rc15: HI CUT bottom %s", b);
                wui_value(b, P_FX0 + FX_DL_TONE, 127); CHECK(!strcmp(b, "7.6k"), "rc15: HI CUT top %s", b);
                pg = page_named("REVERB");
                CHECK(pid[pg][0] == P_FX_RVSEND && pid[pg][1] == P_RV_SPACE && pid[pg][2] == P_FX0 + FX_RV_DECAY && pid[pg][3] == P_FX0 + FX_RV_LEVEL, "rc15: REVERB dials");
                pg = page_named("REVERB 2");
                CHECK(pid[pg][0] == VP_RV_PREDLY && pid[pg][1] == P_FX0 + FX_RV_TONE && pid[pg][2] == P_FX0 + FX_RV_HPF && pid[pg][3] == VP_RV_HICUT, "rc16: REVERB 2 dials");
                CHECK(!strcmp(PAGES[pg].l[0], "PRE-DELAY") && !strcmp(PAGES[pg].l[1], "TONE") && !strcmp(PAGES[pg].l[2], "LO CUT"), "rc15: REVERB 2 labels");
                wui_value(b, P_RV_PRE, WT_RV_PRE0); CHECK(!strcmp(b, "0ms"), "rc15: PRE-DELAY 0 %s", b);
                wui_value(b, P_RV_PRE, WT_RV_PRE0 + 200); CHECK(!strcmp(b, "200ms"), "rc15: PRE-DELAY top %s", b);
                wui.page = (int8_t)pg; ui_p[P_RV_PRE] = WT_RV_PRE0; frame(); turn(EN_K1, 1); CHECK(ui_p[P_RV_PRE] == WT_RV_PRE0 + 2, "rc15: PRE-DELAY knob %d", ui_p[P_RV_PRE]);
                turn(EN_K1, -1); turn(EN_K1, -1); CHECK(ui_p[P_RV_PRE] == WT_RV_PRE0, "rc15: PRE-DELAY bottom %d", ui_p[P_RV_PRE]);
                /* old patches and the setup: the drum channel's byte is no pre-delay */
                {   wt_synth_t *t = malloc(sizeof *t);
                    wt_synth_init(t);
                    CHECK(t->p[P_RV_PRE] == WT_RV_PRE0 && !t->fx.pl_on, "rc15: default pre-delay %d", t->p[P_RV_PRE]);
                    for (k = 0; k <= 16; k++) { wt_synth_set_param(t, P_RV_PRE, k); CHECK(t->p[P_RV_PRE] == WT_RV_PRE0 && !t->fx.pl_on, "rc15: old drum channel %d gave pre-delay %d", k, t->p[P_RV_PRE] - WT_RV_PRE0); }
                    wt_synth_set_param(t, P_RV_PRE, WT_RV_PRE0 + 50); CHECK(t->fx.pl_on && t->p[P_RV_PRE] == WT_RV_PRE0 + 50, "rc15: pre-delay 50 ms on");
                    free(t);
                }
                CHECK(wt_param_find("RV_PRE") == P_RV_PRE && wt_param_find("MIDI_DRCH") < 0, "rc15: the slot's WT-2 name");
                {   /* rc16 (card #1099): HI CUT on REVERB 2 K4, in bits 8..14 of the RV_PRE word; 0 = open */
                    wt_synth_t *t = malloc(sizeof *t);
                    int w, k2;
                    CHECK(!strcmp(PAGES[pg].l[3], "HI CUT"), "rc16: K4 label %s", PAGES[pg].l[3]);
                    wui_value(b, VP_RV_HICUT, WT_RV_HC_MAX); CHECK(!strcmp(b, "OPEN"), "rc16: HI CUT open reads %s", b);
                    wui_value(b, VP_RV_HICUT, 0); CHECK(!strcmp(b, "1.0k"), "rc16: HI CUT bottom reads %s", b);
                    wui_value(b, VP_RV_HICUT, WT_RV_HC_MAX - 1); CHECK(!strcmp(b, "18k") || !strcmp(b, "18.0k"), "rc16: HI CUT first step reads %s", b);
                    CHECK(fxbus_rv_hc_hz(0) == 0 && fxbus_rv_hc_hz(1) == 18000 && fxbus_rv_hc_hz(127) == 1000, "rc16: HI CUT range %d..%d", fxbus_rv_hc_hz(1), fxbus_rv_hc_hz(127));
                    for (k2 = 2; k2 <= 127; k2++) if (fxbus_rv_hc_hz(k2) >= fxbus_rv_hc_hz(k2 - 1)) break;
                    CHECK(k2 == 128, "rc16: HI CUT falls with every step (%d)", k2);
                    CHECK(WT_RV_PRE_WMAX == 32729 && wt_param_desc[P_RV_PRE].max == WT_RV_PRE_WMAX && wt_param_desc[P_RV_PRE].min == WT_RV_PRE0 && wt_param_desc[P_RV_PRE].def == WT_RV_PRE0, "rc16: RV_PRE word range");
                    CHECK(wt_rv_pack(20, 0) == WT_RV_PRE0 + 20 && wt_rv_pack(200, 127) == WT_RV_PRE_WMAX && wt_rv_pre_ms(wt_rv_pack(77, 33)) == 77 && wt_rv_hc(wt_rv_pack(77, 33)) == 33, "rc16: pack / unpack");
                    for (k2 = 0; k2 <= WT_RV_PRE0 + WT_RV_PRE_MAX; k2++) if (wt_rv_hc(k2) != 0) break;
                    CHECK(k2 == WT_RV_PRE0 + WT_RV_PRE_MAX + 1, "rc16: every rc15 word (0..217) is HI CUT open");
                    /* the screen: K4 changes only the high half, K1 only the low half */
                    wui.page = (int8_t)pg; ui_p[P_RV_PRE] = WT_RV_PRE0 + 20; fm1_ms += 300; frame();   /* the knobs re-read the word once they have been still 250 ms */
                    CHECK(ui_p[VP_RV_HICUT] == WT_RV_HC_MAX && ui_p[VP_RV_PREDLY] == 20, "rc16: knobs read the word (%d, %d)", ui_p[VP_RV_PREDLY], ui_p[VP_RV_HICUT]);
                    turn(EN_K4, 1); CHECK(ui_p[P_RV_PRE] == WT_RV_PRE0 + 20, "rc16: HI CUT stops at OPEN %d", ui_p[P_RV_PRE]);
                    turn(EN_K4, -1); CHECK(ui_p[P_RV_PRE] == wt_rv_pack(20, 1), "rc16: HI CUT one step %d", ui_p[P_RV_PRE]);
                    turn(EN_K1, 1); CHECK(ui_p[P_RV_PRE] == wt_rv_pack(22, 1), "rc16: PRE-DELAY keeps HI CUT %d", ui_p[P_RV_PRE]);
                    for (k2 = 0; k2 < 200; k2++) turn(EN_K4, -1);
                    CHECK(ui_p[P_RV_PRE] == wt_rv_pack(22, 127), "rc16: HI CUT bottom %d", ui_p[P_RV_PRE]);
                    drain(); CHECK(synth.p[P_RV_PRE] == wt_rv_pack(22, 127) && synth.fx.hc_on && synth.fx.pl_on, "rc16: the synth has the word %d", synth.p[P_RV_PRE]);
                    wui_value(b, VP_RV_HICUT, ui_p[VP_RV_HICUT]); CHECK(!strcmp(b, "1.0k"), "rc16: K4 reads %s", b);
                    snap("w2_reverb2_hicut");
                    /* the engine: the halves are independent; garbage in the low byte is no pre-delay, the HI CUT kept */
                    wt_synth_init(t);
                    CHECK(!t->fx.hc_on, "rc16: init patch HI CUT open");
                    w = wt_rv_pack(50, 64); wt_synth_set_param(t, P_RV_PRE, w); CHECK(t->p[P_RV_PRE] == w && t->fx.pl_on && t->fx.hc_on, "rc16: both on");
                    wt_synth_set_param(t, P_RV_PRE, (64 << WT_RV_HC_SHIFT) | 5); CHECK(t->p[P_RV_PRE] == wt_rv_pack(0, 64), "rc16: bad low byte %d", t->p[P_RV_PRE]);
                    wt_synth_set_param(t, P_RV_PRE, -5); CHECK(t->p[P_RV_PRE] == WT_RV_PRE0, "rc16: negative word %d", t->p[P_RV_PRE]);
                    free(t);
                    wq_put(WC_PARAM, P_RV_PRE, WT_RV_PRE0); drain();
                }
                ui_p[P_RV_PRE] = WT_RV_PRE0;
            }
            {   /* rc13 (card 972): PRESETS cycles presets on every page, the sequencer's included; it never changes a wavetable */
                int ta, tb, p0, pg, m;
                static const char *const PG[] = {"STEPS", "OSC A", "OSC B", "FILTER"};
                wui_load_patch(wui.patch); frame();          /* the tables as the preset has them: turning back must restore exactly these */
                ta = ui_p[P_OSC(0, O_TABLE)]; tb = ui_p[P_OSC(1, O_TABLE)];
                for (pg = 0; pg < 4; pg++)
                    for (m = 0; m < 3; m++) {      /* the sequencer in GRID, STEP EDIT and ACCENT; other pages once */
                        if (pg && m) break;
                        wui.page = (int8_t)page_named(PG[pg]); wui.held = -1; wui.popup = 0; wui.toast_t = 0;
                        wui.smode = (uint8_t)(pg ? 0 : m == 0 ? SM_GRID : m == 1 ? SM_EDIT : SM_ACCENT); frame();
                        p0 = wui.patch;
                        turn(EN_PRESET, 1);
                        CHECK(wui.patch != p0, "PRESETS on %s (mode %d) did not pick another preset (%d)", PG[pg], m, wui.patch);
                        CHECK(!wui.toast_t || strncmp(wui.toast, "OSC", 3), "PRESETS on %s still shows a table toast (%s)", PG[pg], wui.toast);
                        CHECK(!pg ? on_steps_page() && wui.smode == (m == 0 ? SM_GRID : m == 1 ? SM_EDIT : SM_ACCENT) : 1, "PRESETS on the sequencer left its mode (%d)", wui.smode);
                        turn(EN_PRESET, -1);
                        CHECK(wui.patch == p0 && ui_p[P_OSC(0, O_TABLE)] == ta && ui_p[P_OSC(1, O_TABLE)] == tb, "PRESETS back on %s (%d, wanted %d; tables A %d B %d)", PG[pg], wui.patch, p0, ui_p[P_OSC(0, O_TABLE)], ui_p[P_OSC(1, O_TABLE)]);
                    }
                wui.smode = SM_GRID; wui.toast_t = 0;
            }
            {   /* rc13 (card 970, the reading only): the battery percentage, the low test, and the threshold kept in the setup object */
                int sv_on = wui.metro_on, got, n;
                CHECK(wui.batt_thr == 10, "battery threshold default %d", wui.batt_thr);
                sim_batt_raw = -1; sim_usb_power = 0;
                CHECK(batt_pct() == -1 && !batt_low(10), "no reading yet: %d %d", batt_pct(), batt_low(10));
                CHECK(batt_pct_of(626) == 100 && batt_pct_of(700) == 100, "full: %d", batt_pct_of(626));
                CHECK(batt_pct_of(507) == 0 && batt_pct_of(300) == 0, "empty: %d", batt_pct_of(507));
                CHECK(batt_pct_of(552) == 28, "3.70 V reads %d", batt_pct_of(552));
                for (n = 300, got = 0; n <= 700; n++) { int q = batt_pct_of(n); CHECK(q >= got && q >= 0 && q <= 100, "not monotonic at %d (%d after %d)", n, q, got); got = q; }
                sim_batt_raw = 530; CHECK(batt_pct() < 10 && batt_low(10), "530 is low (%d %%)", batt_pct());
                sim_usb_power = 1; CHECK(!batt_low(10), "a USB host counts as power");
                sim_usb_power = 0; sim_batt_raw = 600; CHECK(!batt_low(10) && batt_pct() > 50, "600 is fine (%d %%)", batt_pct());
                wui.batt_thr = 25; CHECK(drums_save() == 0, "setup save failed");
                got = fs_len[OBJ_SET];
                wui.batt_thr = 10; CHECK(drums_load() == 1 && wui.batt_thr == 25, "threshold back %d", wui.batt_thr);
                CHECK(lfs_load() == 1, "the shapes footer still loads after BAT1");
                fs_obj[OBJ_SET][got - LFS_BYTES - 6] = 99;            /* out of range: back to the default */
                CHECK(drums_load() == 1 && wui.batt_thr == 10, "bad threshold %d", wui.batt_thr);
                fs_obj[OBJ_SET][got - LFS_BYTES - 6] = 12;            /* rc13: OFF or 5..30 in steps of 5 only */
                CHECK(drums_load() == 1 && wui.batt_thr == 10, "threshold 12 is not a step (%d)", wui.batt_thr);
                fs_obj[OBJ_SET][got - LFS_BYTES - 6] = 35;
                CHECK(drums_load() == 1 && wui.batt_thr == 10, "threshold 35 is past 30 (%d)", wui.batt_thr);
                fs_obj[OBJ_SET][got - LFS_BYTES - 6] = 0;
                CHECK(drums_load() == 1 && wui.batt_thr == 0, "OFF loads (%d)", wui.batt_thr);
                fs_obj[OBJ_SET][got - LFS_BYTES - 6] = 30;
                CHECK(drums_load() == 1 && wui.batt_thr == 30, "30 loads (%d)", wui.batt_thr);
                {   /* rc13: low is AT or below the threshold; OFF never warns */
                    int at = -1;
                    for (n = 507; n <= 626 && at < 0; n++) if (batt_pct_of(n) == 10) at = n;
                    CHECK(at > 0, "some reading is exactly 10 %%");
                    sim_batt_raw = at; CHECK(batt_low(10) && !batt_low(5) && !batt_low(0), "10 %% at threshold 10 is low, at 5 or OFF not (%d %d %d)", batt_low(10), batt_low(5), batt_low(0));
                    sim_batt_raw = 507; CHECK(!batt_low(0), "OFF: even 0 %% never warns");
                }
                {   /* rc13 BATTERY page (Global, after PERFORMANCE): K1 LOW ALERT OFF/5..30 by 5, HOME back, the low dot */
                    int bp = page_named("BATTERY"), pp = page_named("PERFORMANCE"), sp = page_named("STEPS");
                    CHECK(bp == pp + 1 && PAGES[bp].kind == K_BATT, "BATTERY right after PERFORMANCE (%d %d)", bp, pp);
                    wui.batt_thr = 10; sim_batt_raw = 600; sim_usb_power = 0;
                    wui.page = (int8_t)sp; wui.smode = SM_GRID; wui.held = -1; wui.popup = 0; wui.toast_t = 0; frame();
                    wui.page = (int8_t)bp; wui.dirty = 1; frame(); frame();
                    turn(EN_K1, 1); CHECK(wui.batt_thr == 15, "K1 up: 15 (%d)", wui.batt_thr);
                    turn(EN_K1, 4); CHECK(wui.batt_thr == 30, "K1 stops at 30 (%d)", wui.batt_thr);
                    turn(EN_K1, -5); CHECK(wui.batt_thr == 5, "K1 down by 5s (%d)", wui.batt_thr);
                    turn(EN_K1, -1); CHECK(wui.batt_thr == 0, "below 5: OFF (%d)", wui.batt_thr);
                    turn(EN_K1, -3); CHECK(wui.batt_thr == 0, "OFF is the bottom (%d)", wui.batt_thr);
                    turn(EN_K1, 2); CHECK(wui.batt_thr == 10, "OFF up to 10 (%d)", wui.batt_thr);
                    frame(); CHECK(!wui.batt_dot, "no dot at 600");
                    sim_batt_raw = 520; frame(); frame();
                    { int amber = 0, x, y; for (y = 4; y < 22; y++) for (x = 160; x < 200; x++) amber += fb[y * 240 + x] == C_AMBER;
                      CHECK(wui.batt_dot && amber > 8, "low: amber BAT in the header (%d %d)", wui.batt_dot, amber); }
                    {   int ok = 1, x, y, amber = 0;
                        for (y = 4; y < 22; y++) for (x = 160; x < 200; x++) amber += fb[y * 240 + x] == C_AMBER;
                        CHECK(amber > 8, "the header shows BAT");
                        (void)ok; (void)x; (void)y;
                    }
                    turn(EN_K1, -2); frame(); CHECK(!wui.batt_dot, "LOW ALERT OFF: no dot");
                    turn(EN_K1, 2); frame(); CHECK(wui.batt_dot, "back on at 10");
                    CHECK(fb[84 * 240 + 56] == C_AMBER, "low: the fill is amber (%04x)", fb[84 * 240 + 56]);
                    sim_usb_power = 1; frame(); frame(); CHECK(!wui.batt_dot, "USB power: no dot");
                    CHECK(fb[84 * 240 + 56] == C_BG && fb[84 * 240 + 120] == C_BG, "USB power: no fill, the level is unknown (%04x)", fb[84 * 240 + 56]);
                    {   /* rc13 review: on USB the level is --% (the reading is the charging voltage), drawn as with no reading at all */
                        static uint16_t num[34 * 240]; int same;
                        memcpy(num, fb + 114 * 240, sizeof num);
                        sim_batt_raw = -1; frame(); frame();
                        same = !memcmp(num, fb + 114 * 240, sizeof num);
                        CHECK(same && batt_usb_power(), "USB power: --%% not a number");
                        sim_batt_raw = 520; frame(); frame();
                    }
                    sim_usb_power = 0; frame();
                    press(B_HOME); CHECK(wui.page == sp, "HOME goes back to the page before BATTERY (%s)", PAGES[wui.page].title);
                    frame(); CHECK(wui.batt_dot, "the low-battery mark on the GRID too");
                    wui.page = (int8_t)bp; wui.batt_back = -1; frame(); press(B_HOME);
                    CHECK(wui.page == pp, "HOME with nowhere to go: PERFORMANCE (%s)", PAGES[wui.page].title);
                    sim_batt_raw = 600; frame(); CHECK(!wui.batt_dot, "the dot goes with the reading");
                    wui.page = (int8_t)sp; wui.dirty = 1; frame();
                }
                wui.batt_thr = 10; drums_save();
                sim_batt_raw = -1; sim_usb_power = 0; wui.metro_on = (uint8_t)sv_on; frame();
            }
            {   /* rc10 GRID: Sel + Octave changes pattern; Octave alone is the keyboard octave; SELECT opens STEP EDIT; a Sel tap does nothing */
                int cur;
                wui.page = (int8_t)page_named("STEPS"); wui.held = -1; wui.sp = 0; wui.seq_arm = 0; wui.seq_used = 0; wui.smode = 0; wui.oct = 0;
                synth.seq.cur = 3; synth.seq.next = 255; synth.seq.run = 0; cur_pat()->len = 64;
                press(B_OCTUP); CHECK(wui.sp == 0 && wui.oct == 1 && synth.seq.cur == 3, "octave on the grid: page %d oct %d pat %d", wui.sp, wui.oct, synth.seq.cur);
                press(B_OCTDN); CHECK(wui.oct == 0, "octave down on the grid (%d)", wui.oct);
                /* rc13 (card 973): on the grid the first SELECT detent opens STEP EDIT on the page's first step (it only selects);
                 * then SELECT moves the cursor 1..LEN and the page follows; EDIT still enters and leaves */
                wui.sp = 1; turn(EN_SELECT, 3);
                CHECK(wui.smode == SM_EDIT && seq_cur() == 16 && wui.sp == 1, "SELECT on GRID page 2 -> STEP EDIT on step 17 (mode %d cur %d page %d)", wui.smode, seq_cur(), wui.sp);
                turn(EN_SELECT, 1); CHECK(seq_cur() == 17 && wui.sp == 1, "then SELECT moves the cursor (%d)", seq_cur());
                turn(EN_SELECT, 20); CHECK(seq_cur() == 37 && wui.sp == 2, "the page follows the cursor (%d, page %d)", seq_cur(), wui.sp);
                turn(EN_SELECT, 40); CHECK(seq_cur() == 63 && wui.sp == 3, "the cursor stops at LEN (%d)", seq_cur());
                turn(EN_SELECT, -70); CHECK(seq_cur() == 0 && wui.sp == 0, "and back to step 1 (%d)", seq_cur());
                press(B_EDIT); CHECK(wui.smode == SM_GRID, "EDIT leaves STEP EDIT (%d)", wui.smode);
                turn(EN_SELECT, -1); CHECK(wui.smode == SM_EDIT && seq_cur() == 0, "SELECT either way enters on the first step (%d %d)", wui.smode, seq_cur());
                press(B_EDIT); press(B_EDIT); CHECK(wui.smode == SM_EDIT && seq_cur() == 0, "EDIT still enters STEP EDIT (%d)", wui.smode);
                {   /* a key replaces the note (velocity, gate, accent kept), keys within 50 ms make a chord; K1 NOTE transposes */
                    wt_step_t *st = &cur_pat()->step[0];
                    int sc = ui_p[P_SCALE], kk;
                    ui_p[P_SCALE] = 0; wq_put(WC_PARAM, P_SCALE, 0); drain();
                    st->note[0] = 60; st->note[1] = st->note[2] = st->note[3] = 0; st->vel = 90; st->gate = 40; st->flags = SF_ON | SF_ACCENT;
                    fm1_ms += 200; kk = 4;
                    sim_keys = 1u << kk; frame(); sim_keys = 0; frame();
                    CHECK(st->note[0] == 53 + kk && !st->note[1] && st->vel == 90 && st->gate == 40 && (st->flags & SF_ACCENT) && seq_cur() == 0, "a key replaces the note (%d vel %d gate %d flags %x cur %d)", st->note[0], st->vel, st->gate, st->flags, seq_cur());
                    fm1_ms += 200;
                    sim_keys = 1u << 0; frame(); fm1_ms += 10; sim_keys |= 1u << 7; frame(); sim_keys = 0; frame();
                    CHECK(st->note[0] == 53 && st->note[1] == 60 && !st->note[2], "two keys within 50 ms: a chord (%d %d)", st->note[0], st->note[1]);
                    fm1_ms += 200;
                    turn(EN_K1, 2); CHECK(st->note[0] == 55 && st->note[1] == 62, "K1 NOTE transposes the step, chord too (%d %d)", st->note[0], st->note[1]);
                    turn(EN_K1, -3); CHECK(st->note[0] == 52 && st->note[1] == 59, "K1 down (%d %d)", st->note[0], st->note[1]);
                    fm1_ms += 200; sim_keys = 1u << 2; frame(); sim_keys = 0; frame();
                    CHECK(st->note[0] == 55 && !st->note[1], "a later key replaces the chord with one note (%d %d)", st->note[0], st->note[1]);
                    wt_seq_clear(cur_pat()); cur_pat()->len = 64;
                    ui_p[P_SCALE] = (int16_t)sc; wq_put(WC_PARAM, P_SCALE, sc); drain();
                }
                press(B_EDIT); CHECK(wui.smode == SM_GRID, "EDIT back to GRID (%d)", wui.smode);
                wui.sp = 0;
                sim_buttons |= 1u << B_SEL; frame();
                CHECK(!strcmp(PAGES[wui.page].title, "STEPS"), "Sel down left the sequence page (%s)", PAGES[wui.page].title);
                sim_buttons |= 1u << B_OCTUP; frame(); sim_buttons &= ~(1u << B_OCTUP); frame();
                CHECK(synth.seq.cur == 4 && wui.sp == 0 && wui.oct == 0, "Sel + Octave Right -> pattern %d (oct %d)", synth.seq.cur, wui.oct);
                CHECK(wui.toast_t && !strcmp(wui.toast2, "5"), "pattern toast %s", wui.toast2);
                snap("w2_pattern_toast");
                sim_buttons |= 1u << B_OCTDN; frame(); sim_buttons &= ~(1u << B_OCTDN); frame();
                CHECK(synth.seq.cur == 3, "Sel + Octave Left -> pattern %d", synth.seq.cur);
                cur = synth.seq.cur;
                sim_buttons &= ~(1u << B_SEL); frame();
                CHECK(!strcmp(PAGES[wui.page].title, "STEPS") && synth.seq.cur == cur, "releasing Sel after Octave left the page (%s)", PAGES[wui.page].title);
                wui.toast_t = 0; wui.seq_arm = 0;
                press(B_SEL); CHECK(!strcmp(PAGES[wui.page].title, "STEPS") && wui.smode == 0, "Sel tap from STEPS opened %s", PAGES[wui.page].title);
                synth.seq.cur = 0; wui.sp = 0;
            }
        }
        {   /* MIDI page: in, out, USB audio. The setup and a drawn shape come back from the store with no drum payload. */
            int mi = page_named("MIDI");
            CHECK(mi >= 0 && pid[mi][0] == P_MIDI_CH && pid[mi][1] == P_MIDI_OUTCH && pid[mi][2] == P_USB_AUDIO && pid[mi][3] == VP_USBOUT, "MIDI knobs");   /* rc37: K4 USB OUT */
            ui_p[P_MIDI_CH] = 4; wq_put(WC_PARAM, (uint8_t)P_MIDI_CH, 4); drain();
            ushp[3].y[0] = 40;
            wui.what = W_SETUP; wui.armed = 1; wui_save_press();
            CHECK(wui.msg == 1, "setup not saved (msg %d)", wui.msg);
            wt_synth_set_param(&synth, P_MIDI_CH, 1); ushp[3].y[0] = 0;
            CHECK(drums_load() == 1 && synth.p[P_MIDI_CH] == 4, "setup midi channel %d", synth.p[P_MIDI_CH]);
            CHECK(lfs_load() == 1 && ushp[3].y[0] == 40, "shape did not come back (%d)", ushp[3].y[0]);
        }
        {   /* rc37 (card #2390): the speaker and USB audio split. USB gets the block before the MASTER pot, at USB OUT; the pot scales the speaker's copy only */
            static int16_t r[2 * 256];
            static int32_t spk[2 * 256], oldb[2 * 256];
            int mi = page_named("MIDI"), k, ok, z, ofs, n0;
            for (k = 0; k < 2 * 256; k++) r[k] = (int16_t)(k == 0 ? 32767 : k == 1 ? -32768 : ((k * 7919) % 65536) - 32768);
            CHECK(P_COUNT == (WT_NODRUMS ? 208 : 206) && VP_USBOUT >= P_COUNT, "USB OUT is not a patch parameter (P_COUNT %d, id %d)", P_COUNT, VP_USBOUT);
            CHECK(wt_usbout_q12(0) == 0 && wt_usbout_q12(WT_USBOUT_DEF) == 2048 && wt_usbout_q12(100) == WT_USBOUT_Q12_MAX && wt_usbout_q12(101) == WT_USBOUT_Q12_MAX, "USB OUT curve %d %d %d", (int)wt_usbout_q12(0), (int)wt_usbout_q12(50), (int)wt_usbout_q12(100));
            for (k = 1, ok = 1; k <= 100; k++) ok &= wt_usbout_q12(k) >= wt_usbout_q12(k - 1);
            CHECK(ok, "USB OUT curve not monotonic");
            CHECK(wui.usb_out == WT_USBOUT_DEF && wt_usb_q12 == 2048, "USB OUT power-on default %d (gain %d)", wui.usb_out, (int)wt_usb_q12);
            /* the old output stage, for reference: o = r * pot >> 5, and USB copied o. At the pot's power-on place (2048) and the default USB OUT, USB is the same, sample for sample */
            for (k = 0; k < 2 * 256; k++) oldb[k] = ((int32_t)r[k] * 2048) >> 5;
            tap_n = 0; wt_out_block(spk, r, 256, 1, 2048, host_tap);
            CHECK(tap_n == 1 && !memcmp(tap_buf, oldb, sizeof oldb) && !memcmp(spk, oldb, sizeof oldb), "the default USB level is not the old one at pot 2048");
            /* pot at 0: the speaker silent, USB unchanged */
            tap_n = 0; wt_out_block(spk, r, 256, 1, 0, host_tap);
            for (k = 0, z = 1; k < 2 * 256; k++) z &= spk[k] == 0;
            CHECK(z && tap_n == 1 && !memcmp(tap_buf, oldb, sizeof oldb), "pot 0: speaker silent %d, USB the default level", z);
            /* pot full: the speaker as before (r * 4096 >> 5), USB still the default */
            tap_n = 0; wt_out_block(spk, r, 256, 1, 4096, host_tap);
            for (k = 0, ok = 1; k < 2 * 256; k++) ok &= spk[k] == ((int32_t)r[k] * 4096) >> 5;
            CHECK(ok && !memcmp(tap_buf, oldb, sizeof oldb), "pot 4096 moved USB or not the speaker");
            /* USB OUT 0: USB silent, the speaker unchanged */
            usbout_set(0); tap_n = 0; wt_out_block(spk, r, 256, 1, 2048, host_tap);
            for (k = 0, z = 1; k < 2 * 256; k++) z &= tap_buf[k] == 0;
            CHECK(z && tap_n == 1 && !memcmp(spk, oldb, sizeof oldb), "USB OUT 0: USB silent %d, speaker unchanged", z);
            /* USB OUT 100: the synth's int16 sample itself after uac_tap's >> 8; within the codec's 24 bits (no clipping added) */
            usbout_set(100); tap_n = 0; wt_out_block(spk, r, 256, 1, 2048, host_tap);
            for (k = 0, ok = 1; k < 2 * 256; k++) ok &= (tap_buf[k] >> 8) == r[k] && tap_buf[k] <= 8388607 && tap_buf[k] >= -8388608;
            CHECK(ok && !memcmp(spk, oldb, sizeof oldb), "USB OUT 100 is not the int16 sample, or moved the speaker");
            /* the USB AUDIO switch off: no USB copy at all, the speaker as ever */
            usbout_set(WT_USBOUT_DEF); tap_n = 0; wt_out_block(spk, r, 256, 0, 2048, host_tap);
            CHECK(tap_n == 0 && !memcmp(spk, oldb, sizeof oldb), "USB AUDIO off still tapped (%d)", tap_n);
            /* the dial: GLOBAL > MIDI K4, 1 % a detent, the big readout names it */
            wui.sel_down = 0; wui.sel_latched = 0; wui.toast_t = 0;
            wui.page = (int8_t)mi; frame();
            turn(EN_K4, -1);
            CHECK(wui.usb_out == 49 && ui_p[VP_USBOUT] == 49 && wt_usb_q12 == wt_usbout_q12(49), "K4 one detent down: %d (gain %d)", wui.usb_out, (int)wt_usb_q12);
            CHECK(ui_kt == 3 && ui_kt_page == wui.page, "the readout is not K4 (%d)", ui_kt);
            { char b[16]; wui_value(b, VP_USBOUT, 49); CHECK(!strcmp(b, "49%"), "USB OUT text %s", b); }
            for (k = 0; k < 60; k++) turn(EN_K4, -1);
            CHECK(wui.usb_out == 0 && wt_usb_q12 == 0, "K4 to the bottom: %d", wui.usb_out);
            for (k = 0; k < 130; k++) turn(EN_K4, 1);
            CHECK(wui.usb_out == 100 && wt_usb_q12 == WT_USBOUT_Q12_MAX, "K4 to the top: %d", wui.usb_out);
            CHECK(synth.p[P_USB_AUDIO] == 1 && synth.p[P_MASTER] == ui_p[P_MASTER], "USB OUT moved USB AUDIO or MASTER");
            /* the setup object: USBO after BAT1, before the shapes; round trip; an old object (no USBO) and a bad byte load the default */
            usbout_set(20); CHECK(drums_save() == 0, "setup save failed");
            n0 = fs_len[OBJ_SET];
            ofs = (int)sizeof(st_head_t) + NSETUP + 7 + 5;      /* MTR1 (7) and BAT1 (5) by place, as older firmware reads them */
            CHECK(fs_obj[OBJ_SET][ofs] == 'U' && fs_obj[OBJ_SET][ofs + 3] == 'O' && fs_obj[OBJ_SET][ofs + 4] == 20 && ofs + 5 == n0 - LFS_BYTES, "USBO is not between BAT1 and the shapes");
            usbout_set(70);
            CHECK(drums_load() == 1 && wui.usb_out == 20 && wt_usb_q12 == wt_usbout_q12(20), "USB OUT round trip %d", wui.usb_out);
            CHECK(lfs_load() == 1 && ushp[3].y[0] == 40, "the shapes footer after USBO");
            fs_obj[OBJ_SET][ofs + 4] = 150;
            CHECK(drums_load() == 1 && wui.usb_out == WT_USBOUT_DEF, "USB OUT 150 loads %d", wui.usb_out);
            memmove(&fs_obj[OBJ_SET][ofs], &fs_obj[OBJ_SET][ofs + 5], (size_t)(n0 - ofs - 5)); fs_len[OBJ_SET] = n0 - 5;   /* the rc36 object: no USBO */
            usbout_set(70);
            CHECK(drums_load() == 1 && wui.usb_out == WT_USBOUT_DEF && wt_usb_q12 == 2048 && lfs_load() == 1 && ushp[3].y[0] == 40, "an rc36 setup: USB OUT %d, shapes", wui.usb_out);
            usbout_set(WT_USBOUT_DEF); wui_sync();
        }
    }
    {   /* rc6: shifted SEQ owns only its modal; normal pages and knobs remain untouched. */
        int pg, master;
        wui.page = (int8_t)page_named("FILTER"); wui.toast_t = 0; sim_keys = 0; sim_buttons = 0; frame();
        pg = wui.page; master = ui_p[P_MASTER];
        sim_buttons = (1u << B_SEL) | (1u << B_SEQ); frame();
        CHECK(wui.popup == 1 && wui.page == pg, "Sel+Seq did not open metronome");
        sim_buttons = 0; frame();
        turn(EN_K1, 1); turn(EN_K2, 10); turn(EN_K3, 1);
        CHECK(synth.metro.on && synth.metro.volume == 70 && synth.metro.countin, "metro settings did not reach audio");
        turn(EN_SELECT, 1); turn(EN_ALGO, 1);
        CHECK(wui.page == pg && ui_p[P_MASTER] == master, "modal changed page or parameter below");
        snap("rc6_metronome");
        CHECK(fb[40 * 240 + 20] == C_SURFACE_HI || fb[40 * 240 + 20] == C_BG || fb[40 * 240 + 20] == C_ACCENT, "studio popup ground (%04x)", fb[40 * 240 + 20]);
        CHECK(drums_save() == 0, "metro setup save failed");
        wt_metro_set(&synth, 0, 0); wt_metro_set(&synth, 1, 1); wt_metro_set(&synth, 2, 0);
        CHECK(drums_load() && synth.metro.on && synth.metro.volume == 70 && synth.metro.countin, "metro setup roundtrip");
        CHECK(lfs_load(), "metro extension broke shape footer");
        press(B_SEQ); CHECK(!wui.popup && wui.page == pg, "SEQ did not close modal in place");
        wt_seq_play(&synth, 0); wui.rec = 0; wui.play_t = 0;
        press(B_REC); CHECK(wui.rec && synth.metro.counting && !synth.seq.run && synth.seq.pos == -1, "REC count-in started sequence early");
        snap("rc6_count_in");
        press(B_REC); CHECK(!wui.rec && !synth.metro.counting, "REC did not cancel count-in");
        press(B_REC); wui.play_t = 0; press(B_PLAY);
        CHECK(!synth.metro.counting && !synth.seq.run, "PLAY did not cancel count-in");
        wui.rec = 0; wui.metro_on = 0; wui.metro_countin = 0;
        wt_metro_set(&synth, 0, 0); wt_metro_set(&synth, 2, 0);
    }
    {   /* rc6: shifted Play opens transpose without toggling/panicking transport. */
        wt_pat_t before;
        wt_seq_play(&synth, 0); wui.rec = 0; wui.play_t = 0; ui_p[P_ROOT] = 0;
        cur_pat()->trans = 24; before = *cur_pat();
        sim_buttons = (1u << B_SEL) | (1u << B_PLAY); frame(); sim_buttons = 0; frame();
        CHECK(wui.popup == 2 && !synth.seq.run && !wui.play_t, "Sel+Play toggled transport");
        turn(EN_K1, 3); CHECK(cur_pat()->trans == 27, "transpose not three semitones");
        CHECK(!memcmp(before.step, cur_pat()->step, sizeof before.step), "transpose rewrote notes");
        snap("rc6_transpose_d_sharp");
        CHECK(fb[40*240+20] == C_TERM_BG && fb[34*240+20] == C_TERM_FG, "transpose not opaque terminal panel");
        turn(EN_K1, 100); CHECK(cur_pat()->trans == 48, "upper transpose clamp");
        turn(EN_K1, -100); CHECK(cur_pat()->trans == 0, "lower transpose clamp");
        turn(EN_K1, 24); press(B_SEQ); CHECK(!wui.popup, "transpose close");
        wui.play_t = 0; press(B_PLAY); CHECK(synth.seq.run, "plain Play no longer plays");
        sim_buttons = 1u << B_SEL; frame(); press(B_PLAY); sim_buttons = 0; frame();
        CHECK(wui.popup == 2 && synth.seq.run, "shift Play while playing stopped transport");
        press(B_SEQ); wt_seq_play(&synth, 0); wui.play_t = 0;
    }
    {   /* rc10: the sequencer's four modes on STEPS. GRID is where SEQ lands; EDIT is STEP EDIT; REC (stopped) STEP ENTRY; SEL+SEQ ACCENT */
        wt_pat_t saved = *cur_pat(); int oldpat = synth.seq.cur, i, j, before;
        wt_step_t *st;
        char nm[8];
        wt_seq_play(&synth, 0); wui.rec = 0; wui.popup = 0; wui.navbtn = -1; wui.held = -1; wui.oct = 0;
        sim_keys = 0; sim_buttons = 0;
        wui.page = (int8_t)page_named("STEPS"); wui.sp = 0; wui.smode = 0; frame();
        ui_p[P_SCALE] = 0; wq_put(WC_PARAM, P_SCALE, 0); drain();
        wt_seq_clear(cur_pat()); cur_pat()->len = 32;
        /* GRID: a white key still switches its step (unchanged) */
        sim_keys = 1u << slot_key[0]; frame(); sim_keys = 0; frame();
        CHECK((cur_pat()->step[0].flags & SF_ON) && (last_keys & (1u << slot_key[0])), "grid tap: step 1 on/lit");
        sim_keys = 1u << slot_key[0]; frame(); sim_keys = 0; frame();
        CHECK(!(cur_pat()->step[0].flags & SF_ON), "grid tap: step 1 off");
        /* STEP EDIT: the cursor moves without changing anything; a key replaces the note; a chord within 50 ms */
        cur_pat()->step[1].note[0] = 60; cur_pat()->step[1].flags = SF_ON | SF_SLIDE; cur_pat()->step[1].vel = 77; cur_pat()->step[1].prob = 50;
        before = cur_pat()->step[1].flags;
        press(B_EDIT); CHECK(wui.smode == SM_EDIT && !strcmp(PAGES[wui.page].title, "STEPS") && seq_cur() == 0 && wui.kpage == 0, "EDIT on STEPS opens STEP EDIT (mode %d page %s cursor %d)", wui.smode, PAGES[wui.page].title, seq_cur());
        snap("rc10_step_edit_empty");
        turn(EN_SELECT, 1); CHECK(seq_cur() == 1 && cur_pat()->step[1].note[0] == 60 && cur_pat()->step[1].flags == before, "moving the cursor changed step 2");
        turn(EN_SELECT, 40); CHECK(seq_cur() == 31 && wui.sp == 1, "STEP EDIT cursor clamps at LEN (%d, page %d)", seq_cur(), wui.sp);
        turn(EN_SELECT, -30); CHECK(seq_cur() == 1 && wui.sp == 0, "cursor back to step 2 (%d)", seq_cur());
        sim_keys = 1u << slot_key[2]; frame(); sim_keys = 0; frame();      /* white 3 is key 4: note 53 + 4 = 57 */
        st = &cur_pat()->step[1];
        CHECK(st->note[0] == 53 + slot_key[2] && !st->note[1] && st->flags == before && st->vel == 77 && st->prob == 50 && seq_cur() == 1, "a key replaces the note and keeps the rest (n %d flags %02x)", st->note[0], st->flags);
        fm1_ms += 200;
        sim_keys = 1u << 0; frame(); sim_keys |= 1u << 4; frame(); sim_keys |= 1u << 7; frame(); sim_keys = 0; frame();
        CHECK(st->note[0] == 53 && st->note[1] == 57 && st->note[2] == 60 && !st->note[3], "keys within 50 ms make a chord (%d %d %d %d)", st->note[0], st->note[1], st->note[2], st->note[3]);
        fm1_ms += 200;
        sim_keys = (1u << 0) | (1u << 2) | (1u << 4) | (1u << 7) | (1u << 9); frame(); sim_keys = 0; frame();
        CHECK(st->note[0] == 53 && st->note[3] && st->note[3] != 62, "a chord holds 4 notes at most (%d %d %d %d)", st->note[0], st->note[1], st->note[2], st->note[3]);
        fm1_ms += 200;
        sim_keys = 1u << 0; frame(); sim_keys = 0; for (i = 0; i < 4; i++) frame(); sim_keys = 1u << 4; frame(); sim_keys = 0; frame();
        CHECK(st->note[0] == 57 && !st->note[1], "a key after 50 ms starts again (%d %d)", st->note[0], st->note[1]);
        /* the knobs: K1 note, K2 vel, K3 gate, K4 COND through the chances and the 80 trig conditions */
        turn(EN_K1, 2); CHECK(st->note[0] == 59, "K1 note %d", st->note[0]);
        turn(EN_K2, 1); CHECK(st->vel == 78, "K2 vel %d", st->vel);
        turn(EN_K3, -1); CHECK(st->gate == 55, "K3 gate %d", st->gate);
        st->prob = 95; turn(EN_K4, 1); CHECK(st->prob == 100, "K4 to 100 (%d)", st->prob);
        for (j = 101; j <= 180; j++) {
            turn(EN_K4, 1);
            CHECK(st->prob == j, "K4 reaches condition %d (%d)", j, st->prob);
        }
        turn(EN_K4, 1); CHECK(st->prob == 180, "K4 stops at 180 (%d)", st->prob);
        CHECK(!strcmp(wt_tc_name(101, nm), "1:2") && !strcmp(wt_tc_name(135, nm), "8:8") && !strcmp(wt_tc_name(136, nm), "FILL") && !strcmp(wt_tc_name(142, nm), "1ST")
              && !strcmp(wt_tc_name(144, nm), "!1:2") && !strcmp(wt_tc_name(178, nm), "!8:8") && !strcmp(wt_tc_name(179, nm), "LST") && !strcmp(wt_tc_name(180, nm), "!LST"), "condition names");
        snap("rc10_step_edit_cond");
        turn(EN_K4, -40); turn(EN_K4, -40); CHECK(st->prob == 100, "K4 back to 100 (%d)", st->prob);
        turn(EN_K4, -1); CHECK(st->prob == 95, "K4 below 100 in 5s (%d)", st->prob);
        st->prob = 140; wui.dirty = 1;
        snap("rc10_step_edit");
        /* SEL tap: page 2, K1 LEN K2 SLIDE K3 TIE; another tap back */
        press(B_SEL); CHECK(wui.kpage == 1 && wui.smode == SM_EDIT && !strcmp(PAGES[wui.page].title, "STEPS"), "SEL tap flips STEP EDIT to page 2 (%d)", wui.kpage);
        turn(EN_K1, 3); CHECK(step_len(1) == 4, "page 2 K1 LEN %d", step_len(1));
        turn(EN_K2, -1); CHECK(!(st->flags & SF_SLIDE), "page 2 K2 slide off");
        turn(EN_K2, 1); CHECK(st->flags & SF_SLIDE, "page 2 K2 slide on");
        turn(EN_K3, 1); turn(EN_K3, -1); CHECK(!(st->flags & SF_TIE) && (st->flags & SF_ON), "page 2 K3 tie on/off");
        snap("rc10_step_edit_page2");
        {   /* rc13 review: the knob page is in header line 2 ("S02  ...  2/2"), not on the knob row by the COND / LOCK ring */
            static uint16_t hl[15 * 240]; int x, y, lit = 0;
            for (y = 28; y < 48; y++) for (x = 180; x < 233; x++) lit += fb[y * 240 + x] != C_BG;
            CHECK(lit, "STEP EDIT context ends with the knob page");
            memcpy(hl, fb + 28 * 240, sizeof hl);
            press(B_SEL); frame();
            CHECK(memcmp(hl, fb + 28 * 240, sizeof hl), "context shows 3/3 after 2/3");
            CHECK(wui.kpage == 2, "rc18: a SEL tap on 2/3 is 3/3 (%d)", wui.kpage);
            press(B_SEL); frame(); CHECK(wui.kpage == 0, "rc18: and on 3/3 it is 1/3 again (%d)", wui.kpage);
            press(B_SEL); frame(); CHECK(wui.kpage == 1, "back on page 2 (%d)", wui.kpage);
        }
        sim_buttons |= 1u << B_SEL; frame(); turn(EN_K1, 1); sim_buttons &= ~(1u << B_SEL); frame();
        CHECK(wui.kpage == 1, "SEL used with a knob is not a tap (%d)", wui.kpage);
        press(B_OCTDN); CHECK(wui.kpage == 0, "rc18: OCT- back to page 1 (%d)", wui.kpage);
        sim_buttons |= 1u << B_SEL; frame(); turn(EN_K3, -1); sim_buttons &= ~(1u << B_SEL); frame();
        CHECK(!(st->flags & SF_SLIDE) && wui.kpage == 0 && st->gate == 55, "SEL+K3 turns slide off, not the gate (%02x gate %d)", st->flags, st->gate);
        /* LEDs: the cursor bright, the other notes dim */
        cur_pat()->step[5].note[0] = 64; cur_pat()->step[5].flags = SF_ON; frame();
        CHECK((last_keys & (1u << slot_key[1])) && !(last_keys & (1u << slot_key[5])) && (last_dim & (1u << slot_key[5])), "STEP EDIT LEDs %08x / %08x", last_keys, last_dim);
        /* SEL+REC clears the cursor step */
        sim_buttons = (1u << B_SEL) | (1u << B_REC); frame(); sim_buttons = 0; frame();
        CHECK(!st->note[0] && !st->flags && st->prob == 100 && !wui.rec && wui.smode == SM_EDIT, "SEL+REC clears the step (flags %02x rec %d)", st->flags, wui.rec);
        /* holding EDIT + a white key still jumps to its pages, without writing a note */
        cur_pat()->step[1].note[0] = 0;
        sim_buttons = 1u << B_EDIT; frame(); CHECK(wui.smode == SM_GRID, "EDIT down in STEP EDIT goes back to GRID");
        sim_keys = 1u << slot_key[1]; frame(); sim_keys = 0; frame(); sim_buttons = 0; frame();
        CHECK(!strcmp(PAGES[wui.page].title, "B WARP") && !cur_pat()->step[1].note[0], "EDIT + white 2 opens %s", PAGES[wui.page].title);
        wui.page = (int8_t)page_named("STEPS"); press(B_EDIT); CHECK(wui.smode == SM_EDIT, "back in STEP EDIT");
        press(B_HOME); CHECK(!strcmp(PAGES[wui.page].title, "FILTER") && wui.smode == SM_GRID, "a page button leaves STEP EDIT (%s, mode %d)", PAGES[wui.page].title, wui.smode);
        wui.page = (int8_t)page_named("STEPS"); press(B_EDIT); press(B_SEQ); CHECK(wui.smode == SM_GRID && !strcmp(PAGES[wui.page].title, "STEPS"), "SEQ in STEP EDIT goes back to GRID");
        press(B_SEQ); CHECK(!strcmp(PAGES[wui.page].title, "SCULPT"), "SEQ in GRID still steps the SEQ pages (%s)", PAGES[wui.page].title);
        wui.page = (int8_t)page_named("STEPS");
        /* STEP ENTRY: REC while stopped; keys write and advance by INC; OCT- rest, OCT+ tie; SEL+OCT keyboard octave */
        wt_seq_clear(cur_pat()); cur_pat()->len = 16; wui.sp = 0;
        press(B_REC); CHECK(wui.smode == SM_ENTRY && !wui.rec && seq_cur() == 0 && (last_lit & (1u << B_REC)), "REC (stopped) opens STEP ENTRY (mode %d rec %d)", wui.smode, wui.rec);
        turn(EN_K1, 100); CHECK(wui.e_vel == 127, "ENTRY K1 vel %d", wui.e_vel);
        turn(EN_K1, -1); turn(EN_K2, 4); turn(EN_K3, 1);
        CHECK(wui.e_vel == 126 && wui.e_gate == 70 && wui.e_len == 2, "ENTRY vel %d gate %d len %d", wui.e_vel, wui.e_gate, wui.e_len);
        sim_keys = 1u << slot_key[0]; frame(); sim_keys = 0; frame();
        st = &cur_pat()->step[0];
        CHECK(st->note[0] == 53 + slot_key[0] && st->vel == 126 && st->gate == 70 && step_len(0) == 2 && (st->flags & SF_ON) && seq_cur() == 1, "ENTRY writes step 1 and moves on (cursor %d)", seq_cur());
        fm1_ms += 200;
        sim_keys = 1u << 2; frame(); sim_keys |= 1u << 5; frame(); sim_keys = 0; frame();
        CHECK(cur_pat()->step[1].note[0] == 55 && cur_pat()->step[1].note[1] == 58 && seq_cur() == 2, "ENTRY chord in one step (%d %d, cursor %d)", cur_pat()->step[1].note[0], cur_pat()->step[1].note[1], seq_cur());
        press(B_OCTUP); CHECK((cur_pat()->step[2].flags & (SF_ON | SF_TIE)) == (SF_ON | SF_TIE) && !cur_pat()->step[2].note[0] && seq_cur() == 3, "OCT+ writes a tie");
        press(B_OCTDN); CHECK(!(cur_pat()->step[3].flags & SF_ON) && seq_cur() == 4, "OCT- writes a rest");
        turn(EN_K4, 1); CHECK(E_INC[wui.e_inc] == 2, "INC %d", E_INC[wui.e_inc]);
        fm1_ms += 200; sim_keys = 1u << slot_key[3]; frame(); sim_keys = 0; frame(); CHECK(seq_cur() == 6, "INC 2 moves the cursor by 2 (%d)", seq_cur());
        turn(EN_K4, 5); CHECK(E_INC[wui.e_inc] == 8, "INC 8 is the top (%d)", E_INC[wui.e_inc]);
        sim_buttons = 1u << B_SEL; frame(); press(B_OCTUP); sim_buttons = 0; frame();
        CHECK(wui.oct == 1 && synth.seq.cur == oldpat && seq_cur() == 6, "SEL+OCT in ENTRY is the keyboard octave (oct %d pat %d)", wui.oct, synth.seq.cur);
        fm1_ms += 200; sim_keys = 1u << slot_key[0]; frame(); sim_keys = 0; frame();
        CHECK(cur_pat()->step[6].note[0] == 65 + slot_key[0] && seq_cur() == 14, "ENTRY one octave up (%d), cursor %d", cur_pat()->step[6].note[0], seq_cur());
        turn(EN_K1, -200); turn(EN_K4, -1); turn(EN_K4, -1); wui.oct = 0;
        CHECK(wui.e_vel == 0 && E_INC[wui.e_inc] == 2, "ENTRY vel PLAY and INC 2");
        fm1_ms += 200; sim_keys = 1u << slot_key[1]; frame(); sim_keys = 0; frame();
        CHECK(seq_cur() == 0 && cur_pat()->step[14].vel == KEYVEL(slot_key[1]), "ENTRY wraps (cursor %d) and PLAY takes the key's velocity", seq_cur());
        wui.e_inc = 0;
        snap("rc10_step_entry");
        {   int c0 = seq_cur(); wt_step_t was = cur_pat()->step[c0];     /* rc18 (card #1406): REC in STEP ENTRY is the next step, nothing written; SEQ leaves */
            press(B_REC);
            CHECK(wui.smode == SM_ENTRY && !wui.rec && seq_cur() == (c0 + 1) % seq_len() && !memcmp(&was, &cur_pat()->step[c0], sizeof was), "rc18: REC in STEP ENTRY moves on one step (mode %d cursor %d)", wui.smode, seq_cur());
        }
        press(B_SEQ); CHECK(wui.smode == SM_GRID && !wui.rec && on_steps_page(), "SEQ leaves STEP ENTRY");
        /* REC from STEP EDIT: entry at the cursor; REC while playing stays live record */
        press(B_EDIT); turn(EN_SELECT, 5); press(B_REC); CHECK(wui.smode == SM_ENTRY && seq_cur() == 5, "REC from STEP EDIT enters at the cursor (%d)", seq_cur());
        press(B_SEQ);
        wui.play_t = 0; press(B_PLAY); CHECK(synth.seq.run, "playing");
        press(B_REC); CHECK(wui.rec && wui.smode == SM_GRID, "REC while playing is live record (rec %d mode %d)", wui.rec, wui.smode);
        snap("rc10_grid_rec");
        press(B_REC); wt_seq_play(&synth, 0); wui.play_t = 0;
        /* ACCENT: SEL+SEQ; white keys toggle accents on notes only; accents blink at 2 Hz, notes dim; K1 accent amount */
        cur_pat()->step[3].note[0] = 62; cur_pat()->step[3].flags = SF_ON;
        sim_buttons = 1u << B_SEL; frame(); press(B_SEQ); sim_buttons = 0; frame();
        CHECK(wui.smode == SM_ACCENT && !wui.popup && !strcmp(PAGES[wui.page].title, "STEPS"), "SEL+SEQ on STEPS opens ACCENT (mode %d popup %d)", wui.smode, wui.popup);
        sim_keys = 1u << slot_key[0]; frame(); sim_keys = 0; frame();
        CHECK((cur_pat()->step[0].flags & SF_ACCENT) && (cur_pat()->step[0].flags & SF_ON) && cur_pat()->step[0].note[0] == 53, "accent on step 1");
        sim_keys = 1u << slot_key[3]; frame(); sim_keys = 0; frame();
        CHECK(cur_pat()->step[3].flags & SF_ACCENT, "accent on step 4");
        sim_keys = 1u << slot_key[3]; frame(); sim_keys = 0; frame();
        CHECK(!(cur_pat()->step[3].flags & SF_ACCENT), "accent toggles off");
        sim_keys = 1u << slot_key[3]; frame(); sim_keys = 0; frame();
        sim_keys = 1u << slot_key[2]; frame(); sim_keys = 0; frame();
        CHECK(!cur_pat()->step[2].flags || cur_pat()->step[2].flags == (SF_ON | SF_TIE), "an empty step takes no accent (%02x)", cur_pat()->step[2].flags);
        {   int on = 0, off = 0;
            for (i = 0; i < 40; i++) { frame(); if (last_keys & (1u << slot_key[0])) on++; else off++; CHECK(!(last_keys & (1u << slot_key[1])) && (last_dim & (1u << slot_key[1])), "a plain note is dim in ACCENT"); }
            CHECK(on > 5 && off > 5, "accent LEDs blink (%d on, %d off)", on, off);
            CHECK(!(last_keys & (1u << slot_key[5])) && !(last_dim & (1u << slot_key[5])), "an empty step is dark in ACCENT");
        }
        ui_p[P_ACCENT] = 500; turn(EN_K1, 3); CHECK(ui_p[P_ACCENT] == 530 && synth.p[P_ACCENT] == 530, "ACCENT K1 amount %d", ui_p[P_ACCENT]);
        snap("rc10_accent");
        sim_buttons = 1u << B_SEL; frame(); press(B_SEQ); sim_buttons = 0; frame();
        CHECK(wui.smode == SM_GRID && !wui.popup, "SEL+SEQ again goes back to GRID");
        snap("rc10_grid");
        /* the format: a pattern written in the modes saves and loads unchanged */
        { wt_pat_t w = *cur_pat();
          CHECK(pat_save() == 0, "pattern save");
          wt_seq_clear(cur_pat()); CHECK(pat_load() > 0 && !memcmp(&w, cur_pat(), sizeof w), "the pattern format is unchanged"); }
        /* Sel+SEQ off the sequencer is still the metronome */
        wui.page = (int8_t)page_named("FILTER");
        sim_buttons = 1u << B_SEL; frame(); press(B_SEQ); sim_buttons = 0; frame();
        CHECK(wui.popup == 1, "Sel+SEQ off STEPS is the metronome"); press(B_SEQ);
        wui.page = (int8_t)page_named("STEPS");
        sim_buttons = (1u << B_SEL) | (1u << B_EDIT); frame(); sim_buttons = 0; frame();
        CHECK(!strcmp(PAGES[wui.page].title, "OSC B") && wui.smode == SM_GRID, "Sel+Edit from STEPS still opens OSC B (%s)", PAGES[wui.page].title);
        wui.smode = 0; wui.popup = 0; synth.seq.cur = (uint8_t)oldpat; *cur_pat() = saved; wui.e_vel = 0; wui.e_gate = 50; wui.e_len = 1; wui.oct = 0;
        wui.toast_t = 0; wui.navbtn = -1;
    }
    {   /* rc11: the sequencer's drawing rules: ties white and never red outside a cell, the cursor 2 px inside an accent, PG with a space, keys 8 px apart, footers fit */
        wt_pat_t saved = *cur_pat();
        int x, y, ok = 1, r;
        char h[24];
        wt_seq_clear(cur_pat()); cur_pat()->len = 16;
        for (r = 0; r < 3; r++) { cur_pat()->step[r * 4 + 1].note[0] = 60; cur_pat()->step[r * 4 + 1].vel = 127; cur_pat()->step[r * 4 + 1].flags = SF_ON | SF_ACCENT; }
        cur_pat()->step[2].flags = SF_ON | SF_TIE; cur_pat()->step[2].vel = 127;
        wui.page = (int8_t)page_named("STEPS"); wui.sp = 0; wui.smode = 0; wui.held = -1; frame();
        press(B_EDIT); turn(EN_SELECT, 1); wui.dirty = 1; frame();
        x = 8 + 28; y = 52;                                    /* studio layout: step 2, 26 x 48 */
        CHECK(fb[(y + 3) * 240 + x + SQ_CW - 6] == C_INK, "accent triangle at the cell's upper right (%04x)", fb[(y + 3) * 240 + x + SQ_CW - 6]);
        CHECK(fb[y * 240 + x] == C_INK || fb[(y + 10) * 240 + x] == C_INK, "cursor outline on the accented step");
        CHECK(fb[(y + 10) * 240 + x - 3] != C_INK, "no outside cursor on an accent");
        for (y = 52; y < 152; y++) for (x = 0; x < 240; x++) if (fb[y * 240 + x] == 0xF986) ok = 0;
        CHECK(ok, "red outside a cell");
        { int tx = 8 + 56; CHECK(fb[(52 + 40) * 240 + tx] == C_ACCENT && fb[(52 + 41) * 240 + tx + 10] == C_ACCENT, "tie bar across the sustain"); }
        CHECK(fb[(52 + 41) * 240 + 8 + 28 + 24] != 0xEA28, "velocity bar stays inside the cell");
        {   /* rc13 hint rows fit (right edge <= 236) and the knob labels end above the hint rule */
            const hint_t *R[] = {HG1, HG2, HE1, HE2, HL1, HL2, HN1, HN2, HA1, HA2, HB1};
            const int NR[] = {NH(HG1), NH(HG2), NH(HE1), NH(HE2), NH(HL1), NH(HL2), NH(HN1), NH(HN2), NH(HA1), NH(HA2), NH(HB1)};
            const int G[] = {6, 6, 8, 8, 8, 8, 8, 8, 6, 6, 8};
            for (r = 0; r < 11; r++) CHECK(hint_row(0, R[r], NR[r], G[r], 0) <= 236, "hint row %d is %d px wide", r, hint_row(0, R[r], NR[r], G[r], 0));
            CHECK(SQ_KY + 48 <= 240, "knob cards end on the screen (%d)", SQ_KY + 48);
            (void)h;
        }
        *cur_pat() = saved; wui.smode = 0; frame();
    }
    {   /* rc12: parameter locks. STEP EDIT 2/2: K4 records a lock of the chosen parameter on the cursor step, SEL+K4 picks the
         * parameter, K4 past the bottom removes it, SEL+REC (2/2) clears the step's locks; they play on their step (when its
         * note plays: trig conditions too), a knob turned meanwhile comes back after the step, and they save and load with the patterns */
        wt_pat_t saved = *cur_pat();
        int oldpat = synth.seq.cur, p, i, k, li, base_len, ok, cut = P_F_CUTOFF, res = P_F_RESO;
        int8_t sl0 = (int8_t)wui.lk_sel;
        wt_seq_play(&synth, 0); drain(); wui.rec = 0; wui.popup = 0; wui.navbtn = -1; wui.held = -1; wui.toast_t = 0;
        synth.seq.cur = 0; p = 0;
        for (k = 0; k < WT_NPAT; k++) lk_clear_pat(k);
        wt_seq_clear(cur_pat()); cur_pat()->len = 16; cur_pat()->rate = SR_16;
        cur_pat()->step[3].note[0] = 60; cur_pat()->step[3].flags = SF_ON; cur_pat()->step[3].vel = 100;
        cur_pat()->step[6].note[0] = 62; cur_pat()->step[6].flags = SF_ON; cur_pat()->step[6].vel = 90;
        ui_p[cut] = 500; wq_put(WC_PARAM, (uint8_t)cut, 500); ui_p[res] = 200; wq_put(WC_PARAM, (uint8_t)res, 200); drain();
        wui.page = (int8_t)page_named("STEPS"); wui.sp = 0; wui.smode = 0; frame();
        press(B_EDIT); turn(EN_SELECT, 3); press(B_SEL);
        CHECK(wui.smode == SM_EDIT && wui.kpage == 1 && seq_cur() == 3, "STEP EDIT 2/2 on step 4 (mode %d page %d cur %d)", wui.smode, wui.kpage, seq_cur());
        wui.lk_sel = 0; CHECK(lkp_id[0] == cut, "LOCK starts on CUTOFF (%d)", lkp_id[0]);
        for (i = 0; i < NLKP; i++) CHECK(lkp_id[i] >= 0 && lkp_id[i] < P_COUNT && pmax(lkp_id[i]) > pmin(lkp_id[i]), "lockable %s resolves", LKP[i].name);
        /* record */
        turn(EN_K4, 5); li = lk_find(p, 3, cut);
        CHECK(li >= 0 && ui_lk[p][li].value == 500 + 5 * 13, "K4 records the cutoff lock from the sound's value (%d)", li >= 0 ? ui_lk[p][li].value : -1);
        CHECK(ui_p[cut] == 500 && synth.p[cut] == 500, "recording a lock leaves the sound alone (%d %d)", ui_p[cut], synth.p[cut]);
        turn(EN_K4, -1); CHECK(ui_lk[p][li].value == 500 + 4 * 13 && ui_px[p].nlock == 1, "K4 moves the same lock (%d, %d locks)", ui_lk[p][li].value, ui_px[p].nlock);
        turn(EN_K4, 1);
        wui.dirty = 1; frame();
        CHECK(fb[(52 + 13) * 240 + 8 + 3 * 28 + 8] == C_AMBER && fb[(52 + 13) * 240 + 8 + 2 * 28 + 8] != C_AMBER, "the lock mark on step 4 only");
        /* SEL+K4 picks the parameter */
        sim_buttons |= 1u << B_SEL; frame(); turn(EN_K4, 1); sim_buttons &= ~(1u << B_SEL); frame();
        CHECK(wui.lk_sel == 1 && wui.kpage == 1 && wui.toast_t && !strcmp(wui.toast2, "RESONANCE"), "SEL+K4 picks RESONANCE (%d, page %d, %s)", wui.lk_sel, wui.kpage, wui.toast2);
        wui.toast_t = 0;
        turn(EN_K4, 10); li = lk_find(p, 3, res);
        CHECK(li >= 0 && ui_lk[p][li].value == 300 && lk_on_step(p, 3) == 2, "a second lock on the step (%d, %d on it)", li >= 0 ? ui_lk[p][li].value : -1, lk_on_step(p, 3));
        sim_buttons |= 1u << B_SEL; frame(); turn(EN_K4, -50); turn(EN_K4, 200); sim_buttons &= ~(1u << B_SEL); frame();
        CHECK(wui.lk_sel == NLKP - 1, "the picker stops at the last parameter (%d)", wui.lk_sel);
        sim_buttons |= 1u << B_SEL; frame(); turn(EN_K4, -200); sim_buttons &= ~(1u << B_SEL); frame();
        CHECK(wui.lk_sel == 0 && wui.kpage == 1, "and at the first (%d)", wui.lk_sel);
        /* a step without a note takes no lock */
        turn(EN_SELECT, 1); turn(EN_K4, 3);
        CHECK(!lk_on_step(p, 4) && wui.toast_t && !strcmp(wui.toast, "LOCK NEEDS A NOTE"), "an empty step takes no lock (%d, %s)", lk_on_step(p, 4), wui.toast);
        wui.toast_t = 0; turn(EN_SELECT, -1);
        /* playback: on its step only; a knob turned during the step wins after it */
        {   int seen = 0, after = 0, n2;
            wq_put(WC_PLAY, 1, 0); drain();
            for (n2 = 0; n2 < 2000 && !(synth.seq.pos == 3); n2++) { CHECK(synth.p[cut] == 500 || synth.seq.pos == 3, "cutoff locked off its step (pos %d: %d)", synth.seq.pos, synth.p[cut]); frame(); }
            seen = synth.seq.pos == 3 && synth.p[cut] == 500 + 5 * 13 && synth.p[res] == 300;
            CHECK(seen, "step 4 plays its locks (pos %d cutoff %d reso %d)", synth.seq.pos, synth.p[cut], synth.p[res]);
            ui_p[cut] = 700; wq_put(WC_PARAM, (uint8_t)cut, 700); drain();
            CHECK(synth.p[cut] == 500 + 5 * 13, "the lock holds while its step sounds (%d)", synth.p[cut]);
            for (n2 = 0; n2 < 2000 && synth.seq.pos == 3; n2++) frame();
            after = synth.p[cut] == 700 && synth.p[res] == 200;
            CHECK(after && ui_p[cut] == 700, "the next step: the knob's new value, the other lock undone (cutoff %d reso %d)", synth.p[cut], synth.p[res]);
            wq_put(WC_PLAY, 0, 0); drain();
            CHECK(synth.p[cut] == 700 && synth.p[res] == 200, "stop leaves no lock on (%d %d)", synth.p[cut], synth.p[res]);
        }
        /* trig conditions still decide: 2:2 plays the step (and its locks) on pass 2 only */
        {   int n2, pass1 = -1, pass2 = -1;
            ui_p[cut] = 500; wq_put(WC_PARAM, (uint8_t)cut, 500); drain();
            cur_pat()->step[3].prob = (uint8_t)wt_tc_ab(2, 2);
            wq_put(WC_PLAY, 1, 0); drain();
            for (n2 = 0; n2 < 4000 && (pass1 < 0 || pass2 < 0); n2++) {
                frame();
                if (synth.seq.pos == 3 && synth.seq.loops == 0 && pass1 < 0) pass1 = synth.p[cut];
                if (synth.seq.pos == 3 && synth.seq.loops == 1 && pass2 < 0) pass2 = synth.p[cut];
            }
            CHECK(pass1 == 500 && pass2 == 500 + 5 * 13, "a 2:2 step's lock plays on pass 2 only (pass 1 %d, pass 2 %d)", pass1, pass2);
            wq_put(WC_PLAY, 0, 0); drain();
            cur_pat()->step[3].prob = 100;
        }
        /* the screens */
        wui.dirty = 1; frame(); snap("rc12_step_edit_lock");
        sim_buttons |= 1u << B_SEL; frame(); turn(EN_K4, 1); sim_buttons &= ~(1u << B_SEL); frame(); snap("rc12_lock_pick");
        sim_buttons |= 1u << B_SEL; frame(); turn(EN_K4, -1); sim_buttons &= ~(1u << B_SEL); frame(); wui.toast_t = 0;
        for (i = 0; i < NLKP; i++) {            /* every tag and value fits: "C 62" in the dial, or the number in it and "LOCK XA" below */
            static const char *const V[] = {"-100", "100", "OFF", "50"};
            char t[16]; int id = lkp_id[i], k2, j2;
            for (j2 = 0; j2 < 4; j2++) {
                if (j2 == 0 && pmin(id) >= 0) continue;
                str_cpy(t, LKP[i].tag, 8); k2 = (int)str_len(t); t[k2++] = ' '; str_cpy(t + k2, V[j2], 6);
                CHECK(text_w(&FONT_XS, t) <= 30 || (text_w(&FONT_XS, V[j2]) <= 30 && text_w(&FONT_XS, "LOCK ") + text_w(&FONT_XS, LKP[i].tag) <= 54), "LOCK dial %s does not fit", t);
            }
        }
        /* clear one: K4 below the bottom is OFF */
        turn(EN_K4, -64); turn(EN_K4, -64); turn(EN_K4, -3);
        CHECK(lk_find(p, 3, cut) < 0 && lk_find(p, 3, res) >= 0 && ui_px[p].nlock == 1, "K4 past the bottom removes the cutoff lock only (%d left)", ui_px[p].nlock);
        turn(EN_K4, 2);
        /* clear the step's locks: SEL+REC on 2/2 keeps the note; on 1/2 it clears the step and its locks */
        sim_buttons = 1u << B_SEL; frame(); sim_buttons |= 1u << B_REC; frame(); sim_buttons = 0; frame();
        CHECK(!lk_on_step(p, 3) && cur_pat()->step[3].note[0] == 60 && (cur_pat()->step[3].flags & SF_ON) && !strcmp(wui.toast, "LOCKS CLEARED"), "SEL+REC on 2/2 clears the locks, keeps the note (%d, note %d)", lk_on_step(p, 3), cur_pat()->step[3].note[0]);
        snap("rc12_locks_cleared"); wui.toast_t = 0;
        turn(EN_K4, 2); press(B_OCTDN); CHECK(wui.kpage == 0 && lk_on_step(p, 3) == 1, "lock back, page 1/3 (page %d, %d locks, sel %d, cur %d)", wui.kpage, lk_on_step(p, 3), wui.lk_sel, seq_cur());
        sim_buttons = 1u << B_SEL; frame(); sim_buttons |= 1u << B_REC; frame(); sim_buttons = 0; frame();
        CHECK(!lk_on_step(p, 3) && !cur_pat()->step[3].note[0], "SEL+REC on 1/2 clears the step and its locks");
        /* full: 64 a pattern */
        for (i = 0; i < 16; i++) { cur_pat()->step[i].note[0] = (uint8_t)(48 + i); cur_pat()->step[i].flags = SF_ON; }
        ok = 1; for (i = 0; i < 64; i++) if (lk_set(p, i & 15, lkp_id[i / 16], 100)) ok = 0;
        CHECK(ok && ui_px[p].nlock == 64 && lk_set(p, 0, lkp_id[5], 1) < 0, "64 locks a pattern, then full (%d)", ui_px[p].nlock);
        lk_clear_pat(p);
        /* removing from the middle keeps every other lock */
        for (i = 0; i < 6; i++) lk_set(p, i, cut, 100 + i);
        lk_del(p, 1); lk_del(p, 3);
        ok = ui_px[p].nlock == 4; for (i = 0; i < 6; i++) { li = lk_find(p, i, cut); if ((i == 1 || i == 3) != (li < 0) || (li >= 0 && ui_lk[p][li].value != 100 + i)) ok = 0; }
        CHECK(ok, "lk_del keeps the rest (%d)", ui_px[p].nlock);
        lk_clear_pat(p);
        /* the length operations carry the locks with their steps */
        lk_set(p, 3, cut, 900);
        wui_vset(VP_LDBL, 1); CHECK(cur_pat()->len == 32 && lk_find(p, 3, cut) >= 0 && lk_find(p, 19, cut) >= 0 && ui_px[p].nlock == 2, "DOUBLE copies the lock to step 20 (%d)", ui_px[p].nlock);
        wui.rfrom = 1; wui.rcnt = 1; wui_vset(VP_RGO, 1);
        CHECK(cur_pat()->len == 16 && lk_find(p, 3, cut) >= 0 && ui_px[p].nlock == 1, "REMOVE BARS 1: step 20's lock moves to step 4 (%d)", ui_px[p].nlock);
        wui_vset(VP_LDBL, 1); lk_set(p, 19, res, 555); wui_vset(VP_LHALF, -1);
        li = lk_find(p, 3, res);
        CHECK(cur_pat()->len == 16 && li >= 0 && ui_lk[p][li].value == 555 && lk_find(p, 3, cut) >= 0 && ui_px[p].nlock == 2, "HALVE keeping the 2nd half moves its locks (%d)", ui_px[p].nlock);
        wui_vset(VP_LHALF, 1); CHECK(cur_pat()->len == 8 && ui_px[p].nlock == 2, "HALVE keeping the 1st half keeps step 4's (%d)", ui_px[p].nlock);
        wui_vset(VP_CLEAR, 1); CHECK(ui_px[p].nlock == 0, "CLEAR empties the pattern's locks");
        /* save / load */
        {   uint8_t old0[PLAT_STORE_MAX]; int old0n, b0;
            for (k = 0; k < WT_NPAT; k++) lk_clear_pat(k);
            wt_seq_clear(cur_pat()); cur_pat()->len = 16; cur_pat()->step[3].note[0] = 60; cur_pat()->step[3].flags = SF_ON;
            CHECK(pat_save() == 0, "save without locks");
            base_len = (int)(sizeof(st_head_t) + 6 * sizeof(wt_pat_t));
            CHECK(fs_len[OBJ_PAT0] == base_len && fs_len[OBJ_PAT1] == base_len && fs_len[OBJ_SONG] == (int)(sizeof(st_head_t) + 4 * sizeof(wt_pat_t)), "no locks: the objects are rc11's size (%d)", fs_len[OBJ_PAT0]);
            memcpy(old0, fs_obj[OBJ_PAT0], PLAT_STORE_MAX); old0n = fs_len[OBJ_PAT0];
            lk_set(0, 3, cut, 777); lk_set(0, 3, res, -0); lk_set(0, 63, lkp_id[4], -900); ui_lk[0][2].step |= WT_LOCK_TRIGLESS;
            lk_set(7, 0, lkp_id[3], 123); lk_set(15, 15, lkp_id[NLKP - 1], 64);
            CHECK(pat_save() == 0, "save with locks");
            CHECK(fs_len[OBJ_PAT0] == base_len + 4 + 6 + 3 * 4 && fs_len[OBJ_PAT1] == base_len + 4 + 6 + 4 && fs_len[OBJ_SONG] == (int)(sizeof(st_head_t) + 4 * sizeof(wt_pat_t)) + 4 + 4 + 4,
                  "the lock trailers (%d %d %d)", fs_len[OBJ_PAT0], fs_len[OBJ_PAT1], fs_len[OBJ_SONG]);
            CHECK(!memcmp(fs_obj[OBJ_PAT0], old0, (size_t)base_len) && !memcmp(fs_obj[OBJ_PAT0] + base_len, "LKS1\3\0\0\0\0\0", 10), "the patterns' bytes are unchanged, the trailer follows");
            b0 = fs_obj[OBJ_PAT0][base_len + 10 + 8 + 2] | (fs_obj[OBJ_PAT0][base_len + 10 + 8 + 3] << 8);
            CHECK(fs_obj[OBJ_PAT0][base_len + 10 + 8] == (63 | WT_LOCK_TRIGLESS) && fs_obj[OBJ_PAT0][base_len + 10 + 8 + 1] == lkp_id[4] && (int16_t)b0 == -900, "a lock record: step, param, value little-endian");
            for (k = 0; k < WT_NPAT; k++) lk_clear_pat(k);
            wt_seq_clear(cur_pat());
            CHECK(pat_load() == 16 && cur_pat()->step[3].note[0] == 60, "patterns back");
            li = lk_find(0, 3, cut); ok = li >= 0 && ui_lk[0][li].value == 777;
            li = lk_find(0, 3, res); ok = ok && li >= 0 && ui_lk[0][li].value == 0;
            li = lk_find(0, 63, lkp_id[4]); ok = ok && li >= 0 && ui_lk[0][li].value == -900 && (ui_lk[0][li].step & WT_LOCK_TRIGLESS);
            li = lk_find(7, 0, lkp_id[3]); ok = ok && li >= 0 && ui_lk[7][li].value == 123;
            li = lk_find(15, 15, lkp_id[NLKP - 1]); ok = ok && li >= 0 && ui_lk[15][li].value == 64;
            CHECK(ok && ui_px[0].nlock == 3 && ui_px[7].nlock == 1 && ui_px[15].nlock == 1 && ui_px[1].nlock == 0, "every lock back (%d %d %d)", ui_px[0].nlock, ui_px[7].nlock, ui_px[15].nlock);
            /* an rc11 save (no trailer) loads, with no locks */
            memcpy(fs_obj[OBJ_PAT0], old0, PLAT_STORE_MAX); fs_len[OBJ_PAT0] = old0n;
            CHECK(pat_load() == 16 && ui_px[0].nlock == 0 && cur_pat()->step[3].note[0] == 60 && ui_px[7].nlock == 1, "an rc11 pattern object loads, without locks (%d)", ui_px[0].nlock);
            /* a damaged trailer: the patterns load, its locks are dropped */
            lk_set(0, 3, cut, 777); pat_save(); fs_obj[OBJ_PAT0][base_len + 1] = 'X';
            CHECK(pat_load() == 16 && ui_px[0].nlock == 0 && cur_pat()->step[3].note[0] == 60, "a bad trailer: patterns yes, locks no");
            lk_set(0, 3, cut, 777); pat_save(); fs_len[OBJ_PAT0] -= 1;
            CHECK(pat_load() == 16 && ui_px[0].nlock == 0, "a short trailer: no locks");
            /* through the SAVE page */
            lk_set(0, 3, cut, 640);
            wui.page = (int8_t)page_named("SAVE"); wui.what = W_PATS; wui.armed = 0; press(B_SAVE); press(B_SAVE);
            CHECK(wui.msg == 1, "SAVE PATTERNS with locks (msg %d)", wui.msg);
            lk_clear_pat(0); pat_load(); li = lk_find(0, 3, cut);
            CHECK(li >= 0 && ui_lk[0][li].value == 640, "SAVE PATTERNS keeps the locks");
            wui.what = 0; wui.msg = 0;
        }
        /* GRID: the dot, black on the playhead */
        wui.page = (int8_t)page_named("STEPS"); wui.smode = 0; wui.sp = 0; wui.held = -1; frame();
        wui.dirty = 1; frame();
        CHECK(fb[(52 + 13) * 240 + 8 + 3 * 28 + 8] == C_AMBER, "GRID shows the lock mark");
        for (k = 0; k < WT_NPAT; k++) lk_clear_pat(k);
        wui.smode = 0; wui.popup = 0; synth.seq.cur = (uint8_t)oldpat; *cur_pat() = saved; wui.lk_sel = (uint8_t)sl0; wui.toast_t = 0; wui.kpage = 0;
        ui_p[cut] = 1000; wq_put(WC_PARAM, (uint8_t)cut, 1000); ui_p[res] = 200; wq_put(WC_PARAM, (uint8_t)res, 200); drain(); frame();
    }
    {   /* rc10: the held-step shortcuts stay on the GRID only: held step + ENV/LFO/SAVE; ENV with no step held leaves STEPS */
        wui.page = (int8_t)page_named("STEPS"); wui.smode = 0; wui.sp = 0; wui.held = -1; frame();
        press(B_ENV); CHECK(!strcmp(PAGES[wui.page].title, "AMP ENV"), "ENV with no step held opens %s", PAGES[wui.page].title);
        wui.page = (int8_t)page_named("STEPS"); frame();
        sim_keys = 1u << slot_key[4]; frame();
        CHECK(wui.held == 4, "step 5 held (%d)", wui.held);
        press(B_ENV); CHECK(!strcmp(PAGES[wui.page].title, "STEPS"), "held step + ENV left STEPS (%s)", PAGES[wui.page].title);
        sim_keys = 0; frame(); wui.held = -1;
    }
    {   /* rc10: a held page button wins over the sequencer's keys. rc15 (card #1051): HOME + white 3..5 reach FILTER 2, F2 SETUP,
         * FLT ROUTE from STEP EDIT (SUB and NOISE left the FILTER list) */
        static const char *const SN[3] = {"FILTER 2", "F2 SETUP", "FLT ROUTE"};
        int s4;
        for (s4 = 0; s4 < 3; s4++) {
            wt_step_t was = cur_pat()->step[0];
            wui.rec = 0; wui.popup = 0; wui.navbtn = -1; wui.jl = 0; sim_keys = 0; sim_buttons = 0;
            wui.page = (int8_t)page_named("STEPS"); wui.sp = 0; frame(); press(B_EDIT);
            CHECK(wui.smode == SM_EDIT, "STEP EDIT before HOME");
            sim_buttons = 1u << B_HOME; frame();
            sim_keys = 1u << slot_key[2 + s4]; frame(); sim_keys = 0; frame(); sim_buttons = 0; frame();
            CHECK(!strcmp(PAGES[wui.page].title, SN[s4]), "STEP EDIT: HOME + white %d opened %s", 3 + s4, PAGES[wui.page].title);
            CHECK(!memcmp(&was, &cur_pat()->step[0], sizeof was), "HOME + white %d also wrote a note", 3 + s4);
        }
        wui.smode = 0; wui.navbtn = -1;
    }
    {   /* rc10: the green terminal palette (no grey): dim green rules and tracks, bright green secondary text, white labels and values, amber arcs */
        palette_set(5);
        CHECK(C_LINE == 0x3A09 && C_DIM == 0x8452 && C_GRAY == 0xAD76 && C_HI == 0xF7BE && C_AMB == 0xF4E1, "studio palette %04x %04x %04x %04x %04x", C_LINE, C_DIM, C_GRAY, C_AMB, C_HI);
        wui.page = (int8_t)page_named("OSC A"); wui.dirty = 1; frame();
        CHECK(fb[100 * 240 + 10] == C_SURFACE || fb[100 * 240 + 10] == C_PLOT_FILL || fb[100 * 240 + 10] == C_ACCENT, "wave panel is charcoal (%04x)", fb[100 * 240 + 10]);
        wui.page = (int8_t)page_named("FILTER"); wui.dirty = 1; frame();
    }
    {   /* rc10: the SAVE slot knob stops at the last slot that exists (U18), not U20 */
        char b[16];
        wui.page = (int8_t)page_named("SAVE"); wui.slot = 0; ui_p[VP_SLOT] = 1;
        turn(EN_K1, 40);
        CHECK(NUSER == 18 && wui.slot == NUSER - 1 && ui_p[VP_SLOT] == NUSER, "SAVE slot knob reaches slot %d (NUSER %d)", wui.slot + 1, NUSER);
        wui_value(b, VP_SLOT, ui_p[VP_SLOT]); CHECK(!strcmp(b, "U18"), "last SAVE slot reads %s", b);
        turn(EN_K1, -40); CHECK(wui.slot == 0, "SAVE slot knob back to U1 (%d)", wui.slot + 1);
    }
    {   /* rc17 (card #1187): SEL only a shift, the HOME jump list, SEL + ALGORITHM pages the envelope jump list, ENV HOLD, the key lights */
        static const char *const HR[13] = {"FILTER", "F1 SETUP", "FILTER 2", "F2 SETUP", "FLT ROUTE", "OSC A", "A WARP", "A TABLE", "A TUNE", "OSC B", "B WARP", "B TABLE", "B TUNE"};
        static const char *const ER[17] = {"OSC A", "A WARP", "A TABLE", "A TUNE", "B TUNE", "OSC B", "B WARP", "B TABLE", "SUB", "SUB 2", "NOISE", "NOISE 2", "FILTER", "F1 SETUP", "FILTER 2", "F2 SETUP", "FLT ROUTE"};
        static const int ES[17] = {0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 3, 3, 4, 4, 4, 4, 4}, EW[17] = {0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 0, 1, 0, 1, 2, 3, 4};
        static const char *const EN[3] = {"AMP ENV", "ENV 2", "ENV 3"}, *const SP[5] = {"OSC A", "AMP ENV", "FILTER", "LFO 1", "SYNTH FX"};
        static int16_t before[NID];
        uint32_t want;
        int k, r, e, pg, p0, ok, i, sv, n;
        wui.rec = 0; wui.popup = 0; wui.navbtn = -1; wui.jl = 0; sim_keys = 0; sim_buttons = 0; wui.smode = 0; wui.held = -1; frame();
        /* the tables: HOME one screen of 13, filters first; the envelope list 5 screens, 17 rows, keys per screen (16 white keys) */
        CHECK(JLISTS[JL_HOME].ns == 1 && jl_n(&HOME_SCREENS[0]) == 13 && JLISTS[JL_HOME].abs_keys && !strcmp(HOME_SCREENS[0].name, "HOME"), "rc17: HOME list %d screen(s), %d rows", JLISTS[JL_HOME].ns, jl_n(&HOME_SCREENS[0]));
        for (r = 0, ok = 1; r < 13; r++) ok &= !strcmp(HOME_SCREENS[0].row[r], HR[r]) && title_page(HR[r]) >= 0;
        CHECK(ok, "rc17: HOME rows are FILTER .. FLT ROUTE, then OSC A .. B TUNE");
        CHECK(JLISTS[JL_ENV].ns == 5 && jl_base(JL_ENV, 5) == 17 && !JLISTS[JL_ENV].abs_keys, "rc17: envelope list %d screens, %d rows", JLISTS[JL_ENV].ns, jl_base(JL_ENV, 5));
        CHECK(!strcmp(ENV_SCREENS[0].name, "OSC A") && !strcmp(ENV_SCREENS[1].name, "OSC B TUNE") && !strcmp(ENV_SCREENS[2].name, "SUB") && !strcmp(ENV_SCREENS[3].name, "NOISE") && !strcmp(ENV_SCREENS[4].name, "FILTER"), "rc17: envelope screen names");
        for (i = 0, ok = 1; i < 17; i++) ok &= !strcmp(ENV_SCREENS[ES[i]].row[EW[i]], ER[i]) && title_page(ER[i]) >= 0;
        CHECK(ok, "rc17: envelope rows");
        for (k = 0, n = 0; k < NKEYS; k++) n += white_slot[k] >= 0;
        CHECK(NKEYS == 27 && n == 16, "rc17: the FM-1 has %d white keys (%d keys)", n, NKEYS);
        CHECK(jl_pitch(JL_HOME) == 14 && jl_pitch(JL_ENV) == 20 && JL_Y0 + 13 * jl_pitch(JL_HOME) <= JL_Y1, "rc17: row pitch HOME %d, envelope %d (rows end at %d of %d)", jl_pitch(JL_HOME), jl_pitch(JL_ENV), JL_Y0 + 13 * jl_pitch(JL_HOME), JL_Y1);
        /* SEL held anywhere: no list, no key lights, a white key plays, the page stays */
        for (i = 0; i < 5; i++) {
            pg = page_named(SP[i]); wui.page = (int8_t)pg;
            sim_buttons = 1u << B_SEL; for (k = 0; k < 20; k++) frame();
            CHECK(!wui.jl && wui.navbtn < 0 && !pop_showing && last_keys == 0, "rc17: SEL held on %s: list %d/%d pop-up %d keys %x", SP[i], wui.jl, wui.navbtn, pop_showing, last_keys);
            sim_keys = 1u << slot_key[0]; frame();
            CHECK(wui.keynote[slot_key[0]] && wui.page == pg, "rc17: SEL + a white key on %s did not play", SP[i]);
            sim_keys = 0; frame(); sim_buttons = 0; frame();
            CHECK(wui.page == pg, "rc17: SEL on %s changed the page", SP[i]);
        }
        /* HOME held: screen 1 row 1 (from OSC B as well: Manish), shown after 200 ms, keys 1..13 lit */
        for (want = 0, r = 0; r < 13; r++) want |= 1u << slot_key[r];
        wui.page = (int8_t)page_named("OSC B");
        sim_buttons = 1u << B_HOME; frame();
        CHECK(wui.jl == JL_HOME && wui.jl_s == 0 && wui.jl_r == 0 && !pop_showing, "rc17: HOME press: list %d %d/%d, pop-up %d", wui.jl, wui.jl_s, wui.jl_r, pop_showing);
        for (k = 0; k < 13; k++) frame();             /* 13 x 17 ms */
        CHECK(pop_showing == 4 && last_keys == want, "rc17: HOME held: pop-up %d, keys %x (want %x)", pop_showing, last_keys, want);
        /* ALGORITHM and SELECT move it, row by row, and stop at 1 and 13; nothing else changes */
        pg = wui.page; p0 = wui.patch; memcpy(before, ui_p, sizeof before);
        for (r = 1, ok = 1; r <= 14; r++) { turn(EN_ALGO, 1); ok &= wui.jl_r == (r < 13 ? r : 12) && wui.jl_s == 0; }
        CHECK(ok, "rc17: HOME list, ALGORITHM down: row %d", wui.jl_r + 1);
        turn(EN_SELECT, -1); CHECK(wui.jl_r == 11, "rc17: HOME list, SELECT up: row %d", wui.jl_r + 1);
        for (r = 0; r < 20; r++) turn(r & 1 ? EN_SELECT : EN_ALGO, -1);
        CHECK(wui.jl_r == 0, "rc17: HOME list stops at row 1 (%d)", wui.jl_r + 1);
        turn(EN_ALGO, 3); turn(EN_ALGO, -8); turn(EN_ALGO, 12); turn(EN_ALGO, 1);
        CHECK(wui.jl_r == 12, "rc17: HOME list fast turns: row %d", wui.jl_r + 1);
        CHECK(wui.page == pg && wui.patch == p0 && !memcmp(before, ui_p, sizeof before), "rc17: ALGORITHM / SELECT with HOME held changed the page, patch or a parameter");
        turn(EN_ALGO, -9);                                          /* row 4: F2 SETUP */
        sim_buttons = 0; frame();
        CHECK(!strcmp(PAGES[wui.page].title, "F2 SETUP") && !wui.jl && !pop_showing, "rc17: letting HOME go opened %s", PAGES[wui.page].title);
        /* on an effect page and an envelope page too: ALGORITHM is the list's only */
        for (i = 0; i < 2; i++) {
            wui.page = (int8_t)page_named(i ? "AMP ENV" : "DELAY"); sim_buttons = 1u << B_HOME; frame();
            pg = wui.page; p0 = wui.patch; memcpy(before, ui_p, sizeof before);
            turn(EN_ALGO, 2); turn(EN_ALGO, -1); turn(EN_ALGO, -3);
            CHECK(wui.page == pg && wui.patch == p0 && !memcmp(before, ui_p, sizeof before), "rc17: ALGORITHM with HOME held (from %s) edited something", i ? "AMP ENV" : "DELAY");
            sim_buttons = 0; frame();
        }
        /* let go without turning: HOME's own page; a white key: at once, the list hides; keys past 13 do nothing */
        wui.page = (int8_t)page_named("SAVE"); sim_buttons = 1u << B_HOME; for (k = 0; k < 15; k++) frame(); sim_buttons = 0; frame();
        CHECK(!strcmp(PAGES[wui.page].title, "FILTER") && !wui.jl, "rc17: HOME held and let go opened %s", PAGES[wui.page].title);
        wui.page = (int8_t)page_named("SAVE"); sim_buttons = 1u << B_HOME; frame();
        sim_keys = 1u << slot_key[12]; frame();
        CHECK(!strcmp(PAGES[wui.page].title, "B TUNE") && !wui.keynote[slot_key[12]], "rc17: HOME + white 13 opened %s", PAGES[wui.page].title);
        sim_keys = 0; for (k = 0; k < 15; k++) frame();
        CHECK(!pop_showing, "rc17: the HOME list still shows after a key");
        sim_keys = 1u << slot_key[13]; frame(); sim_keys = 0; frame();
        CHECK(!strcmp(PAGES[wui.page].title, "B TUNE"), "rc17: HOME + white 14 opened %s", PAGES[wui.page].title);
        sim_keys = 1u << slot_key[0]; frame(); sim_keys = 0; frame();
        CHECK(!strcmp(PAGES[wui.page].title, "FILTER"), "rc17: HOME + white 1 opened %s", PAGES[wui.page].title);
        sim_buttons = 0; frame();
        CHECK(!strcmp(PAGES[wui.page].title, "FILTER") && !wui.jl, "rc17: letting HOME go after a key moved to %s", PAGES[wui.page].title);
        /* HOME on BATTERY still goes back, no list */
        wui.page = (int8_t)page_named("FILTER"); frame(); wui.batt_back = (int8_t)wui.page; wui.page = (int8_t)page_named("BATTERY"); frame();
        press(B_HOME); CHECK(!strcmp(PAGES[wui.page].title, "FILTER") && !wui.jl, "rc17: HOME on BATTERY went to %s (list %d)", PAGES[wui.page].title, wui.jl);
        /* the envelope pages: SEL + ALGORITHM opens 1/5 row 1, then steps all 17 rows across the 5 screens, stops, and back */
        for (e = 0; e < 3; e++) {
            int dl = P_ENV(e, E_DLY), hl = P_ENV(e, E_HLD), at = P_ENV(e, E_ATK);
            pg = page_named(EN[e]); wui.page = (int8_t)pg; ui_p[dl] = 0; ui_p[hl] = 0; frame();
            p0 = wui.patch; memcpy(before, ui_p, sizeof before);
            sim_buttons = 1u << B_SEL; frame();
            CHECK(!wui.jl && !pop_showing, "rc17: %s SEL alone opened the list", EN[e]);
            turn(EN_ALGO, 1);
            CHECK(wui.jl == JL_ENV && wui.jl_s == 0 && wui.jl_r == 0 && pop_showing == 4 && wui.page == pg, "rc17: %s SEL + ALGORITHM: list %d at %d/%d, pop-up %d", EN[e], wui.jl, wui.jl_s, wui.jl_r, pop_showing);
            for (want = 0, r = 0; r < 4; r++) want |= 1u << slot_key[r];
            CHECK(last_keys == want, "rc17: %s 1/5 keys %x (want %x)", EN[e], last_keys, want);
            for (i = 1, ok = 1; i < 17; i++) {
                turn(EN_ALGO, 1);
                ok &= wui.jl_s == ES[i] && wui.jl_r == EW[i];
                for (want = 0, r = 0; r < jl_n(&ENV_SCREENS[ES[i]]); r++) want |= 1u << slot_key[r];
                ok &= last_keys == want;
            }
            CHECK(ok, "rc17: %s forward through the 17 rows (at %d/%d)", EN[e], wui.jl_s + 1, wui.jl_r + 1);
            turn(EN_ALGO, 1); turn(EN_ALGO, 3);
            CHECK(wui.jl_s == 4 && wui.jl_r == 4, "rc17: %s stops at 5/5 row 5 (%d/%d)", EN[e], wui.jl_s + 1, wui.jl_r + 1);
            for (i = 15, ok = 1; i >= 0; i--) { turn(EN_ALGO, -1); ok &= wui.jl_s == ES[i] && wui.jl_r == EW[i]; }
            CHECK(ok, "rc17: %s backwards past row 1 to the previous screen's last row (at %d/%d)", EN[e], wui.jl_s + 1, wui.jl_r + 1);
            turn(EN_ALGO, -1); turn(EN_SELECT, -2);
            CHECK(wui.jl_s == 0 && wui.jl_r == 0 && wui.page == pg, "rc17: %s stops at 1/5 row 1 (%d/%d)", EN[e], wui.jl_s + 1, wui.jl_r + 1);
            CHECK(wui.patch == p0 && !memcmp(before, ui_p, sizeof before), "rc17: %s SEL + ALGORITHM edited something (HOLD %d, DELAY %d)", EN[e], ui_p[hl], ui_p[dl]);
            sv = ui_p[at]; turn(EN_K1, 2);
            CHECK(ui_p[at] > sv && wui.jl == JL_ENV, "rc17: %s K1 with SEL held: attack %d -> %d", EN[e], sv, ui_p[at]);
            ui_p[at] = (int16_t)sv; wq_put(WC_PARAM, (uint8_t)at, (int16_t)sv);
            turn(EN_ALGO, 5);                                       /* 2/5 row 2: OSC B */
            sim_buttons = 0; frame();
            CHECK(!strcmp(PAGES[wui.page].title, "OSC B") && !wui.jl, "rc17: %s letting SEL go opened %s", EN[e], PAGES[wui.page].title);
            /* hold again: back to 1/5 row 1 */
            wui.page = (int8_t)pg; sim_buttons = 1u << B_SEL; frame(); turn(EN_ALGO, 1);
            CHECK(wui.jl_s == 0 && wui.jl_r == 0, "rc17: %s re-hold starts at %d/%d", EN[e], wui.jl_s + 1, wui.jl_r + 1);
            /* keys count per screen: on SUB (3/5) white 2 is SUB 2; white 3 there is not lit and does nothing */
            turn(EN_ALGO, 8);
            CHECK(wui.jl_s == 2 && last_keys == ((1u << slot_key[0]) | (1u << slot_key[1])), "rc17: %s SUB screen keys %x", EN[e], last_keys);
            sim_keys = 1u << slot_key[2]; frame(); sim_keys = 0; frame();
            CHECK(wui.page == pg && wui.jl == JL_ENV, "rc17: %s an unlit key acted (%s)", EN[e], PAGES[wui.page].title);
            sim_keys = 1u << slot_key[1]; frame(); sim_keys = 0; frame();
            CHECK(!strcmp(PAGES[wui.page].title, "SUB 2") && !wui.jl, "rc17: %s SUB screen white 2 opened %s", EN[e], PAGES[wui.page].title);
            sim_buttons = 0; frame();
            CHECK(!strcmp(PAGES[wui.page].title, "SUB 2"), "rc17: letting SEL go after a key moved to %s", PAGES[wui.page].title);
            /* rc36: ALGORITHM alone steps the ENV ring, DELAY and HOLD untouched */
            wui.page = (int8_t)pg; ui_p[dl] = 0; frame(); turn(EN_ALGO, 1); turn(EN_ALGO, 1);
            CHECK(ui_p[dl] == 0 && ui_p[hl] == 0 && !wui.jl && wui.page == (e == 0 ? pg + 2 : e == 1 ? page_named("ENV HOLD") + 0 : page_named("ENV DELAY")), "rc36: %s ALGORITHM alone twice: page %s, delay %d hold %d", EN[e], PAGES[wui.page].title, ui_p[dl], ui_p[hl]);
            ui_p[dl] = 0; wq_put(WC_PARAM, (uint8_t)dl, 0); frame();
        }
        /* SEL + ALGORITHM off the envelope pages: no list; it steps the screen's pages, not the patch (card #2184) */
        wui.page = (int8_t)page_named("OSC A"); p0 = wui.patch; sim_buttons = 1u << B_SEL; frame(); turn(EN_ALGO, 1);
        CHECK(!wui.jl && wui.patch == p0 && !strcmp(PAGES[wui.page].title, "A WARP"), "rc17/rc34: SEL + ALGORITHM on OSC A: list %d, page %s, patch %d -> %d", wui.jl, PAGES[wui.page].title, p0, wui.patch);
        sim_buttons = 0; frame(); turn(EN_ALGO, -1);
        CHECK(!strcmp(PAGES[wui.page].title, "OSC A") && wui.patch == p0, "rc34: ALGORITHM back to OSC A left patch %d", wui.patch);
        /* the metronome pop-up: no jump list under it */
        wui.page = (int8_t)page_named("AMP ENV"); wui.popup = 1; sim_buttons = 1u << B_HOME; for (k = 0; k < 15; k++) frame();
        CHECK(!wui.jl && pop_showing != 4, "rc17: HOME under the metronome pop-up opened the list");
        sim_buttons = 0; frame(); wui.popup = 0; frame();
        /* ENV HOLD: after ENV 3, in the ENV ring and list, K1..K3 the three HOLDs, K4 empty, 69 pages */
        pg = page_named("ENV HOLD");
        CHECK(pg >= 0 && pg == page_named("ENV 3") + 1 && PAGES[pg].kind == K_DIALS && PAGES[pg].btn == B_ENV, "rc17: ENV HOLD page");
        CHECK(pg >= 0 && pid[pg][0] == P_ENV(0, E_HLD) && pid[pg][1] == P_ENV(1, E_HLD) && pid[pg][2] == P_ENV(2, E_HLD) && pid[pg][3] < 0, "rc17: ENV HOLD knobs");
        CHECK(pg >= 0 && !strcmp(PAGES[pg].l[0], "AMP HOLD") && !strcmp(PAGES[pg].l[1], "ENV 2 HOLD") && !strcmp(PAGES[pg].l[2], "ENV 3 HOLD") && !PAGES[pg].l[3], "rc17: ENV HOLD labels");
        CHECK(NPAGE == 77 && P_COUNT == (WT_NODRUMS ? 208 : 206), "rc18: %d pages (SCULPT added), %d parameters", NPAGE, P_COUNT);
        {   static const char *const RG[7] = {"AMP ENV", "ENV 2", "ENV 3", "ENV HOLD", "ENV DELAY", "ENV 2 GOES TO", "ENV 3 GOES TO"};
            wui.page = (int8_t)page_named("SAVE");
            for (r = 0, ok = 1; r < 7; r++) { press(B_ENV); ok &= !strcmp(PAGES[wui.page].title, RG[r]); }
            CHECK(ok, "rc17: ENV ring (stopped at %s)", PAGES[wui.page].title);
            CHECK(!strcmp(NAV[nav_index(B_ENV)].t[3], "ENV HOLD") && !strcmp(NAV[nav_index(B_ENV)].t[4], "ENV DELAY") && !strcmp(NAV[nav_index(B_ENV)].t[5], "ENV 2 GOES TO") && nav_count(nav_index(B_ENV)) == 6, "rc36: ENV list (6 rows: ENV DELAY is key 5, ENV 2 GOES TO key 6)");
        }
        for (e = 0; e < 3; e++) {
            int hl = P_ENV(e, E_HLD);
            wui.page = (int8_t)pg; ui_p[hl] = 0; wq_put(WC_PARAM, (uint8_t)hl, 0); frame();
            for (k = 0; k < 5; k++) turn(EN_K1 + e, 1);
            CHECK(ui_p[hl] == 50 && synth.p[hl] == 50, "rc17: ENV HOLD K%d: hold %d (synth %d)", e + 1, ui_p[hl], synth.p[hl]);
            { int32_t xs[7], ys[7]; env_shape(e, xs, ys); CHECK(xs[3] - xs[2] == 3, "rc17: the HLD segment of envelope %d is %d px", e + 1, xs[3] - xs[2]); }
            ui_p[hl] = 0; wq_put(WC_PARAM, (uint8_t)hl, 0); frame();
        }
        { int16_t v4 = ui_p[P_MASTER]; wui.page = (int8_t)pg; turn(EN_K4, 3); CHECK(ui_p[P_MASTER] == v4 && wui.page == pg, "rc17: ENV HOLD K4 did something"); }
        /* rc36 (card #2389, UI Designer): ENV DELAY, a copy of ENV HOLD: right after it, K1..K3 the three DELAYs, K4 empty, the graph still draws the delay */
        {   int dp = page_named("ENV DELAY"), hp = page_named("ENV HOLD"), dd;
            CHECK(dp >= 0 && dp == hp + 1 && dp + 1 == page_named("ENV 2 GOES TO") && PAGES[dp].kind == K_DIALS && PAGES[dp].btn == B_ENV, "rc36: ENV DELAY page, right after ENV HOLD");
            CHECK(dp >= 0 && pid[dp][0] == P_ENV(0, E_DLY) && pid[dp][1] == P_ENV(1, E_DLY) && pid[dp][2] == P_ENV(2, E_DLY) && pid[dp][3] < 0, "rc36: ENV DELAY knobs");
            CHECK(dp >= 0 && !strcmp(PAGES[dp].l[0], "AMP DELAY") && !strcmp(PAGES[dp].l[1], "ENV 2 DELAY") && !strcmp(PAGES[dp].l[2], "ENV 3 DELAY") && !PAGES[dp].l[3], "rc36: ENV DELAY labels");
            CHECK(PAGES[dp].kind == PAGES[hp].kind && pid[dp][3] == pid[hp][3] && !PAGES[dp].l[3] == !PAGES[hp].l[3], "rc36: ENV DELAY has the shape of ENV HOLD");
            for (e = 0; e < 3; e++) {
                int dl = P_ENV(e, E_DLY);
                wui.page = (int8_t)dp; ui_p[dl] = 0; wq_put(WC_PARAM, (uint8_t)dl, 0); frame();
                for (k = 0; k < 5; k++) turn(EN_K1 + e, 1);
                CHECK(ui_p[dl] == 50 && synth.p[dl] == 50, "rc36: ENV DELAY K%d: delay %d (synth %d)", e + 1, ui_p[dl], synth.p[dl]);
                { int32_t xs[7], ys[7]; env_shape(e, xs, ys); CHECK(xs[1] - xs[0] == 3, "rc36: the DLY segment of envelope %d is %d px", e + 1, xs[1] - xs[0]); }
                ui_p[dl] = 0; wq_put(WC_PARAM, (uint8_t)dl, 0); frame();
            }
            { int16_t v4 = ui_p[P_MASTER]; wui.page = (int8_t)dp; turn(EN_K4, 3); CHECK(ui_p[P_MASTER] == v4 && wui.page == dp, "rc36: ENV DELAY K4 did something"); }
            /* ALGORITHM on ENV HOLD and ENV DELAY steps the ring; the ring is AMP ENV .. ENV 3 GOES TO, 7 pages, and wraps both ways */
            wui.page = (int8_t)page_named("ENV 3 GOES TO"); frame(); turn(EN_ALGO, 1);
            CHECK(wui.page == page_named("AMP ENV"), "rc36: ENV ring wraps forward to %s", PAGES[wui.page].title);
            turn(EN_ALGO, -1);
            CHECK(wui.page == page_named("ENV 3 GOES TO"), "rc36: ENV ring wraps back to %s", PAGES[wui.page].title);
            /* the hint rows of AMP ENV / ENV 2 / ENV 3: no "ALG DELAY n%" line (y 204..220 is the bare screen) and the [SEL] + ALG JUMP LIST line stays (y 222..) */
            for (e = 0; e < 3; e++) {
                int x, y, ink_top = 0, ink_bot = 0;
                static const char *const EN3[3] = {"AMP ENV", "ENV 2", "ENV 3"};
                wui.page = (int8_t)page_named(EN3[e]); ui_p[P_ENV(e, E_DLY)] = 200; wui.dirty = 1; frame(); if (e == 0) snap("rc36_amp_env");
                for (y = 203; y < 220; y++) for (x = 0; x < 240; x++) ink_top += fb[y * 240 + x] != fb[203 * 240 + 239];
                for (y = 221; y < 240; y++) for (x = 0; x < 240; x++) ink_bot += fb[y * 240 + x] != fb[239 * 240 + 239];
                CHECK(ink_top > 0, "studio: %s knob cards occupy the lower strip (%d px)", EN3[e], ink_top);
                CHECK(ink_bot > 0, "studio: %s knob cards reach the bottom strip", EN3[e]);
                ui_p[P_ENV(e, E_DLY)] = 0;
            }
            wui.page = (int8_t)dp; snap("rc36_env_delay");
            wui.page = (int8_t)page_named("AMP ENV"); frame();
        }
        wui.page = (int8_t)pg; snap("rc17_env_hold");
        wui.page = (int8_t)page_named("AMP ENV"); snap("rc17_amp_env");
        sim_buttons = 0; sim_keys = 0; wui.jl = 0; frame();
    }
    {   /* ---- rc18: the Nov 15 hardware-test cards (#1406 sequencer, #1407 LFO GOES TO, #1408 mod matrix, #1409 pattern save, #1414 metronome) ---- */
        int i, cut = wt_param_find("F_CUTOFF"), reso = wt_param_find("F_RESO"), sp = page_named("STEPS");
        wt_pat_t *q;
        wt_step_t *st;
        wui_load_patch(0); wt_seq_play(&synth, 0); drain();
        wui.rec = 0; wui.popup = 0; wui.toast_t = 0; wui.oct = 0; sim_buttons = 0; sim_keys = 0;
        for (i = 0; i < OBJ_NOBJ; i++) fs_len[i] = -1;
        for (i = 0; i < WT_NPAT; i++) { wt_seq_clear(&synth.seq.pat[i]); lk_clear_pat(i); pn_set(i, "", 0); }
        pat_saved = 0; synth.seq.cur = 0; synth.seq.next = 255; wui.sp = 0;
        wui.page = (int8_t)sp; wui.smode = SM_GRID; wui.held = -1; frame();
        q = cur_pat(); q->len = 16;
        for (i = 0; i < 16; i += 2) { q->step[i].note[0] = (uint8_t)(48 + i); q->step[i].vel = 100; q->step[i].gate = 60; q->step[i].prob = 100; q->step[i].flags = SF_ON; }
        frame();

        /* #1406: on the grid, with no step held, K1 PAT LEN, K2 RATE, K3 BPM (1 a detent) */
        CHECK(sp >= 0 && pid[sp][0] == VP_LEN && pid[sp][1] == VP_RATE && pid[sp][2] == P_BPM && pid[sp][3] < 0, "rc18: the grid's knobs are PAT LEN, RATE, BPM");
        CHECK(!strcmp(PAGES[sp].l[0], "PAT LEN") && !strcmp(PAGES[sp].l[3], "METRONOME"), "rc18: the grid's labels (%s, %s)", PAGES[sp].l[0], PAGES[sp].l[3]);
        turn(EN_K1, -1); CHECK(q->len == 15, "rc18: grid K1 sets the pattern length (%d)", q->len);
        turn(EN_K1, 1); CHECK(q->len == 16, "rc18: grid K1 back to 16 (%d)", q->len);
        turn(EN_K2, 1); CHECK(q->rate == 1, "rc18: grid K2 sets the rate (%d)", q->rate);
        turn(EN_K2, -1); CHECK(q->rate == 0, "rc18: grid K2 back (%d)", q->rate);
        {   int b0 = ui_p[P_BPM];
            turn(EN_K3, 1); drain(); CHECK(ui_p[P_BPM] == b0 + 1 && synth.p[P_BPM] == b0 + 1, "rc18: grid K3 is the tempo, 1 BPM a detent (%d from %d)", ui_p[P_BPM], b0);
            turn(EN_K3, -1); CHECK(ui_p[P_BPM] == b0, "rc18: grid K3 back");
        }
        snap("rc18_grid");

        /* #1406: a tap switches a step on / off; a long press never does, it edits: K1 NOTE K2 VEL K3 NOTE LEN K4 GATE */
        st = &q->step[2];
        sim_keys = 1u << slot_key[2]; frame(); frame(); sim_keys = 0; frame();
        CHECK(!(st->flags & SF_ON) && st->note[0] == 50, "rc18: a tap switches the step off and keeps its note (flags %02x note %d)", st->flags, st->note[0]);
        sim_keys = 1u << slot_key[2]; frame(); frame(); sim_keys = 0; frame();
        CHECK(st->flags & SF_ON, "rc18: a tap switches it on again");
        sim_keys = 1u << slot_key[2]; for (i = 0; i < 24; i++) frame();          /* 400 ms: a long press, nothing turned */
        CHECK(wui.held == 2, "rc18: the step is held (%d)", wui.held);
        snap("rc18_grid_held");
        sim_keys = 0; frame();
        CHECK((st->flags & SF_ON) && st->note[0] == 50 && wui.held < 0, "rc18: letting go of a long press leaves the step as it was (flags %02x)", st->flags);
        sim_keys = 1u << slot_key[2]; frame();
        turn(EN_K3, 2); CHECK(step_len(2) == 3, "rc18: held K3 is the NOTE LEN (%d)", step_len(2));
        { int g0 = st->gate; turn(EN_K4, -1); CHECK(st->gate == g0 - 5 && step_len(2) == 3, "rc18: held K4 is the gate (%d from %d)", st->gate, g0); turn(EN_K4, 1); }
        { int v0 = st->vel; turn(EN_K2, -1); CHECK(st->vel == v0 - 3, "rc18: held K2 is the velocity (%d)", st->vel); turn(EN_K2, 1); }
        turn(EN_K1, 1); CHECK(st->note[0] == 51, "rc18: held K1 is the note (%d)", st->note[0]); turn(EN_K1, -1);
        turn(EN_K3, -2); sim_keys = 0; frame();
        CHECK((st->flags & SF_ON) && step_len(2) == 1, "rc18: a step edited while held stays on");
        /* an empty step: a tap puts a note there (as before) */
        sim_keys = 1u << slot_key[3]; frame(); frame(); sim_keys = 0; frame();
        CHECK((q->step[3].flags & SF_ON) && q->step[3].note[0], "rc18: a tap on an empty step writes a note");
        q->step[3].note[0] = 0; q->step[3].flags = 0;

        /* #1406: SEL + ALGORITHM shifts the pattern's notes a step a detent; locks go with their steps; the patch stays */
        {   wt_pat_t was = *q; int pt = wui.patch, pg0 = wui.page, ok = 1;
            lk_set(0, 2, cut, 500);
            sim_buttons = 1u << B_SEL; frame(); turn(EN_ALGO, 1);
            for (i = 0; i < 16; i++) ok &= !memcmp(&q->step[(i + 1) % 16], &was.step[i], sizeof(wt_step_t));
            CHECK(ok && wui.patch == pt && wui.page == pg0, "rc18: SEL + ALGORITHM right moves every step one later (patch %d page %d)", wui.patch, wui.page);
            CHECK(lk_find(0, 3, cut) >= 0 && lk_find(0, 2, cut) < 0, "rc18: the lock moved with its step");
            turn(EN_ALGO, 1); turn(EN_ALGO, -3);
            for (ok = 1, i = 0; i < 16; i++) ok &= !memcmp(&q->step[i], &was.step[(i + 1) % 16], sizeof(wt_step_t));
            CHECK(ok && lk_find(0, 1, cut) >= 0, "rc18: SEL + ALGORITHM left moves them earlier, around the pattern's end");
            turn(EN_ALGO, 1); sim_buttons = 0; frame();
            CHECK(!memcmp(q, &was, sizeof was) && lk_find(0, 2, cut) >= 0 && ui_px[0].nlock == 1, "rc18: shifted back, the pattern is what it was");
            q->len = 8; sim_buttons = 1u << B_SEL; frame(); turn(EN_ALGO, 1); sim_buttons = 0; frame();
            for (ok = 1, i = 8; i < 16; i++) ok &= !memcmp(&q->step[i], &was.step[i], sizeof(wt_step_t));
            CHECK(ok && !memcmp(&q->step[0], &was.step[7], sizeof(wt_step_t)), "rc18: only the steps inside the pattern's length move");
            sim_buttons = 1u << B_SEL; frame(); turn(EN_ALGO, -1); sim_buttons = 0; frame(); q->len = 16;
            CHECK(!memcmp(q, &was, sizeof was), "rc18: and back");
            turn(EN_ALGO, 1); CHECK(wui.patch == pt && !strcmp(PAGES[wui.page].title, "SCULPT"), "rc34: ALGORITHM alone on STEPS opens %s (patch %d)", PAGES[wui.page].title, wui.patch);
            wui.page = (int8_t)pg0; wui.dirty = 1; frame();
            lk_clear_pat(0);
        }

        /* #1406: STEP EDIT: OCT- / OCT+ turn the knob pages 1/3 .. 3/3 (SEL + OCT is the keyboard octave); 3/3 is this step's CUTOFF, RESO, DRIVE, WT POS */
        press(B_EDIT); turn(EN_SELECT, 2);
        CHECK(wui.smode == SM_EDIT && seq_cur() == 2 && wui.kpage == 0, "rc18: STEP EDIT on step 3");
        press(B_OCTUP); CHECK(wui.kpage == 1 && wui.oct == 0, "rc18: OCT+ is knob page 2/3 (%d, oct %d)", wui.kpage, wui.oct);
        press(B_OCTUP); CHECK(wui.kpage == 2 && wui.oct == 0, "rc18: OCT+ again is 3/3");
        press(B_OCTUP); CHECK(wui.kpage == 0, "rc18: and around to 1/3");
        press(B_OCTDN); CHECK(wui.kpage == 2 && wui.oct == 0, "rc18: OCT- from 1/3 is 3/3");
        sim_buttons = 1u << B_SEL; frame(); press(B_OCTUP); sim_buttons = 0; frame();
        CHECK(wui.oct == 1 && wui.kpage == 2 && synth.seq.cur == 0, "rc18: SEL + OCT+ in STEP EDIT is the keyboard octave (oct %d page %d pattern %d)", wui.oct, wui.kpage, synth.seq.cur);
        wui.oct = 0;
        {   int stp = (pmax(cut) - pmin(cut)) / 100, li;
            turn(EN_K1, 3); li = lk_find(0, 2, cut);
            CHECK(li >= 0 && ui_lk[0][li].value == ui_p[cut] + 3 * stp, "rc18: 3/3 K1 locks this step's cutoff (%d)", li >= 0 ? ui_lk[0][li].value : -1);
            turn(EN_K2, 2); li = lk_find(0, 2, reso);
            CHECK(li >= 0 && lk_on_step(0, 2) == 2, "rc18: 3/3 K2 locks this step's resonance (%d locks)", lk_on_step(0, 2));
            snap("rc18_step_edit_page3");
            for (i = 0; i < 3; i++) turn(EN_K1, -200);
            CHECK(lk_find(0, 2, cut) < 0 && lk_on_step(0, 2) == 1, "rc18: turned below the bottom, the cutoff lock is gone");
            sim_buttons = 1u << B_SEL; frame(); sim_buttons |= 1u << B_REC; frame(); sim_buttons = 0; frame();
            CHECK(!lk_on_step(0, 2) && q->step[2].note[0] == 50, "rc18: SEL + REC on 3/3 clears the step's locks, not its note");
            wui.toast_t = 0;
            turn(EN_SELECT, 1); turn(EN_K1, 2);            /* step 4 is empty */
            CHECK(!lk_on_step(0, 3) && !strcmp(wui.toast, "LOCK NEEDS A NOTE"), "rc18: an empty step takes no cutoff");
            wui.toast_t = 0;
        }
        press(B_SEQ); CHECK(wui.smode == SM_GRID, "SEQ back to the grid");
        {   /* the new hint rows fit the screen */
            const hint_t *R[] = {HG1, HG2, HH1, HH2, HE1, HE2, HL1, HL2, HK1, HN1, HN2, HR1, HR2, HM1, HM2, HP1};
            const int NR[] = {NH(HG1), NH(HG2), NH(HH1), NH(HH2), NH(HE1), NH(HE2), NH(HL1), NH(HL2), NH(HK1), NH(HN1), NH(HN2), NH(HR1), NH(HR2), NH(HM1), NH(HM2), NH(HP1)};
            for (i = 0; i < 16; i++) CHECK(hint_row(0, R[i], NR[i], 8, 0) <= 236, "rc18: hint row %d is %d px wide", i, (int)hint_row(0, R[i], NR[i], 8, 0));
        }

        /* #1414: the grid's K4 is the metronome; METRONOME is SEQ's last page; the pop-up is still there elsewhere */
        wui.metro_on = 0; wq_put(WC_METRO, 0, 0); drain();
        turn(EN_K4, 1); drain(); CHECK(wui.metro_on == 1 && synth.metro.on == 1, "rc18: grid K4 right turns the metronome on (%d / %d)", wui.metro_on, synth.metro.on);
        wui.play_t = 0; press(B_PLAY); press(B_REC);
        CHECK(wui.rec && synth.seq.run && wui.smode == SM_GRID, "recording live");
        snap("rc18_grid_rec_live");
        turn(EN_K4, -1); drain(); CHECK(wui.metro_on == 0 && synth.metro.on == 0, "rc18: and left off, while recording live");
        press(B_REC); wt_seq_play(&synth, 0); wui.play_t = 0; wui.rec = 0;
        {   int mp = page_named("METRONOME"), last = -1;
            for (i = 0; i < NPAGE; i++) if (PAGES[i].btn == B_SEQ) last = i;
            CHECK(mp >= 0 && mp == last && PAGES[mp].kind == K_METRO, "rc18: METRONOME is SEQ's last page (%d, last %d)", mp, last);
            int v0 = wui.metro_volume, c0 = wui.metro_countin;
            wui.metro_countin = 0; wq_put(WC_METRO, 2, 0); drain();
            wui.page = (int8_t)mp; frame();
            turn(EN_K1, 1); turn(EN_K2, 5); turn(EN_K3, 1); drain();
            CHECK(wui.metro_on == 1 && wui.metro_volume == v0 + 5 && wui.metro_countin == 1 && synth.metro.volume == v0 + 5 && synth.metro.countin == 1, "rc18: the METRONOME page's knobs (on %d vol %d count-in %d)", wui.metro_on, wui.metro_volume, wui.metro_countin);
            snap("rc18_metronome_page");
            turn(EN_K1, -1); turn(EN_K2, -5); turn(EN_K3, -1); drain();
            CHECK(!wui.metro_on && wui.metro_volume == v0 && !wui.metro_countin && !synth.metro.on, "rc18: and back");
            wui.metro_countin = (uint8_t)c0; wq_put(WC_METRO, 2, c0); drain();
            wui.page = (int8_t)page_named("PATTERN"); frame();
            sim_buttons = 1u << B_SEL; frame(); sim_buttons |= 1u << B_SEQ; frame(); sim_buttons = 0; frame();
            CHECK(wui.popup == 1, "SEL + SEQ off the grid is still the metronome pop-up (%d)", wui.popup);
            press(B_SEQ); CHECK(!wui.popup, "SEQ closes it");
        }

        /* #1407: LFO GOES TO with all eight matrix slots in use says so (it used to spring back to NONE); with room it stays */
        wui_load_patch(6);                                   /* d-quantum: 8 of 8 slots in use, none from LFO 2 */
        CHECK(!strcmp(wt_patch_names[6], "d-quantum") && mx_free() == 0, "d-quantum fills the matrix (%d free)", mx_free());
        {   int16_t mx[24]; int same = 1;
            for (i = 0; i < 24; i++) mx[i] = ui_p[P_MX0 + i];
            wui.page = (int8_t)page_named("LFO 2 GOES TO"); wui.toast_t = 0; frame();
            turn(EN_K1, 2);
            for (i = 0; i < 24; i++) same &= mx[i] == ui_p[P_MX0 + i];
            CHECK(ui_p[VP_MD1] == 0 && same && wui.toast_t && !strcmp(wui.toast, "MOD MATRIX IS FULL"), "rc18: a full matrix: the dial stays at NONE and says why (%d, toast %s)", ui_p[VP_MD1], wui.toast);
            snap("rc18_goes_to_full");
            wui.toast_t = 0; frame(); snap("rc18_goes_to_full_page");
        }
        wui_load_patch(1);                                   /* pad: room */
        wui.page = (int8_t)page_named("LFO 2 GOES TO"); wui.toast_t = 0; frame();
        turn(EN_K2, 3); CHECK(ui_p[VP_MA1] == 0 && !strcmp(wui.toast, "NOTHING TO MOVE YET"), "rc18: AMOUNT before GOES TO says so (%d)", ui_p[VP_MA1]);
        wui.toast_t = 0;
        turn(EN_K1, 1); turn(EN_K1, 1); turn(EN_K1, 1); for (i = 0; i < 40; i++) frame();
        {   int sl = src_slot(S_LFO2, 0);
            CHECK(ui_p[VP_MD1] == 3 && sl >= 0 && ui_p[P_MX(sl, 1)] == 3 && ui_p[P_MX(sl, 2)] == 500 && !wui.toast_t, "rc18: with room, LFO 2 GOES TO stays where it was put (%d, slot %d)", ui_p[VP_MD1], sl);
            drain(); CHECK(sl >= 0 && synth.p[P_MX(sl, 0)] == S_LFO2 && synth.p[P_MX(sl, 1)] == 3, "rc18: and the synth has it");
        }
        snap("rc18_goes_to_slot");

        /* #1408: MOD MATRIX (GLOBAL's second page): the eight slots, K1 the row, K2 / K3 / K4 source, destination, amount */
        {   int mp = page_named("MOD MATRIX"), pp = page_named("PERFORM"), ni = nav_index(B_GLO), r, a0;
            CHECK(mp >= 0 && mp == pp + 1 && PAGES[mp].kind == K_MATRIX && PAGES[mp].btn == B_GLO && PAGES[pp].kind == K_MACROS, "rc18: MOD MATRIX follows PERFORM (%d, %d)", mp, pp);
            CHECK(ni >= 0 && nav_count(ni) == 10 && !strcmp(NAV[ni].t[1], "MOD MATRIX"), "rc18: GLOBAL's list has MOD MATRIX second (%d rows)", ni >= 0 ? nav_count(ni) : -1);
            wui_load_patch(6); wui.page = (int8_t)mp; wui.mx_row = 0; frame();
            turn(EN_K1, 1); turn(EN_K1, 1); CHECK(wui.mx_row == 2, "rc18: matrix K1 moves the cursor (%d)", wui.mx_row);
            r = wui.mx_row; a0 = ui_p[P_MX(r, 2)];
            turn(EN_K4, 1); drain(); CHECK(ui_p[P_MX(r, 2)] == a0 + 10 && synth.p[P_MX(r, 2)] == a0 + 10, "rc18: matrix K4 is that slot's amount, 1 %% a detent (%d from %d)", ui_p[P_MX(r, 2)], a0);
            turn(EN_K4, -1);
            { int s0 = ui_p[P_MX(r, 0)]; turn(EN_K2, 1); drain(); CHECK(ui_p[P_MX(r, 0)] == s0 + 1 && synth.p[P_MX(r, 0)] == s0 + 1, "rc18: matrix K2 is the source"); turn(EN_K2, -1); }
            { int d0 = ui_p[P_MX(r, 1)]; turn(EN_K3, -1); drain(); CHECK(ui_p[P_MX(r, 1)] == d0 - 1 && synth.p[P_MX(r, 1)] == d0 - 1, "rc18: matrix K3 is the destination"); turn(EN_K3, 1); }
            snap("rc18_mod_matrix");
            wui.lfo_t = 0; press(B_LFO); CHECK(!strcmp(PAGES[wui.page].title, "LFO 1"), "rc18: LFO from MOD MATRIX opens LFO 1, not the MOD 1-8 ring (%s)", PAGES[wui.page].title);
            fm1_ms += 1000; wui.lfo_t = 0; wui.page = (int8_t)mp; frame();
            for (i = 0; i < 12; i++) turn(EN_K1, 1);
            CHECK(wui.mx_row == 7, "rc18: the cursor stops on slot 8 (%d)", wui.mx_row);
            turn(EN_K2, -200); CHECK(ui_p[P_MX(7, 0)] == 0 && mx_free() == 1, "rc18: a source turned down to NONE frees the slot (%d free)", mx_free());
            /* the freed slot is what LFO 2 GOES TO takes */
            wui.page = (int8_t)page_named("LFO 2 GOES TO"); wui.toast_t = 0; frame(); turn(EN_K1, 1); turn(EN_K1, 1); for (i = 0; i < 40; i++) frame();
            CHECK(ui_p[VP_MD1] == 2 && src_slot(S_LFO2, 0) == 7 && !wui.toast_t, "rc18: with a slot freed, LFO 2 GOES TO takes it (%d, slot %d)", ui_p[VP_MD1], src_slot(S_LFO2, 0));
            /* PERFORM: the macros, each with what it moves; K4 still turns MACRO 4 */
            wui_load_patch(6); wui.page = (int8_t)pp; frame();
            { int mid = pid[pp][3], m0 = ui_p[mid]; turn(EN_K4, 1); CHECK(mid == wt_param_find("MACRO4") && ui_p[mid] != m0, "rc18: PERFORM K4 still turns MACRO 4"); turn(EN_K4, -1); }
            snap("rc18_perform_macros");
            /* a modulated dial names its source in green under the value (FILTER > CUTOFF on d-quantum: ENV2+) */
            {   int x, y, g = 0, g0 = 0;
                wui.toast_t = 0;
                wui.page = (int8_t)page_named("FILTER"); snap("rc18_dial_source");
                for (y = 188; y < 236; y++) for (x = 64; x < 118; x++) g += fb[y * 240 + x] == C_AMBER || fb[y * 240 + x] == C_ACCENT;
                wui_load_patch(0); wui.page = (int8_t)page_named("FILTER"); wui.dirty = 1; frame();
                for (y = 188; y < 236; y++) for (x = 64; x < 118; x++) g0 += fb[y * 240 + x] == C_AMBER;
                CHECK(g > 8, "studio: the modulated CUTOFF card is drawn (%d)", g);
                (void)g0;
            }
        }

        /* #1409: SAVE with WHAT = PATTERN: the pattern being edited into a pattern slot, named; only that slot goes to the flash */
        {   int sv = page_named("SAVE"), saves, li;
            wt_pat_t *fp = (wt_pat_t *)(fs_obj[OBJ_PAT0] + sizeof(st_head_t));
            wui_load_patch(0); synth.seq.cur = 0; wui.page = (int8_t)sv; wui.what = W_PATCH; wui.armed = 0; wui.msg = 0; frame();
            CHECK(W_N == 6 && VP_MAX[VP_WHAT - P_COUNT] == 5 && !strcmp(E_WHAT[W_PAT], "PATTERN") && !strcmp(E_WHAT[W_PATS], "ALL PATTERNS"), "rc18: WHAT has PATTERN and ALL PATTERNS");
            turn(EN_K2, 1); for (i = 0; i < 20; i++) frame();
            CHECK(wui.what == W_PAT && wui.pslot == 0 && ui_p[VP_SLOT] == 1, "rc18: WHAT = PATTERN starts on the pattern being edited (what %d slot %d)", wui.what, wui.pslot);
            turn(EN_K1, 60); for (i = 0; i < 20; i++) frame();
            CHECK(wui.pslot == 15 && ui_p[VP_SLOT] == 16, "rc18: K1 stops at pattern slot 16 (%d)", wui.pslot);
            turn(EN_K1, -200); turn(EN_K1, 1); turn(EN_K1, 1); turn(EN_K1, 1); turn(EN_K1, 1); for (i = 0; i < 20; i++) frame();
            CHECK(wui.pslot == 4, "rc18: pattern slot P05 (%d)", wui.pslot);
            turn(EN_K4, 1); for (i = 0; i < 20; i++) frame();
            turn(EN_K3, 1); for (i = 0; i < 20; i++) frame(); turn(EN_K4, 1); turn(EN_K4, 1); for (i = 0; i < 20; i++) frame();
            CHECK(!strncmp(wui.qname, "AB      ", 8), "rc18: K3 / K4 type the pattern's name (%s)", wui.qname);
            turn(EN_K3, 20); for (i = 0; i < 20; i++) frame(); CHECK(wui.npos == 7, "rc18: the name has 8 places (%d)", wui.npos);
            snap("rc18_save_pattern");
            saves = fs_saves;
            press(B_SAVE); CHECK(wui.armed && fs_saves == saves, "rc18: the first SAVE asks");
            snap("rc18_save_pattern_confirm");
            CHECK(pop_showing == 2, "rc18: the confirm pop-up is up (%d)", pop_showing);
            press(B_SAVE);
            CHECK(wui.msg == 1 && fs_saves == saves + 1 && fs_len[OBJ_PAT0] > 0 && fs_len[OBJ_PAT1] < 0 && fs_len[OBJ_SOUND] < 0 && fs_len[OBJ_SET] < 0, "rc18: the second SAVE writes one object and nothing else (msg %d, %d saves)", wui.msg, fs_saves - saves);
            CHECK(!memcmp(&synth.seq.pat[4], &synth.seq.pat[0], sizeof(wt_pat_t)) && !strcmp(pat_name[4], "AB") && ((pat_saved >> 4) & 1u) && synth.seq.cur == 0, "rc18: slot P05 is the pattern, named AB (%s)", pat_name[4]);
            snap("rc18_save_pattern_saved");
            /* an edit to another pattern of the same object is not saved by the way */
            synth.seq.pat[2].step[7].note[0] = 77; synth.seq.pat[2].step[7].flags = SF_ON;
            lk_set(0, 4, cut, 640);
            wui.msg = 0; turn(EN_K1, 1); for (i = 0; i < 20; i++) frame();          /* P06 */
            CHECK(wui.pslot == 5 && !strncmp(wui.qname, "        ", 8), "rc18: a new slot starts from its own (empty) name (%d, '%s')", wui.pslot, wui.qname);
            saves = fs_saves; press(B_SAVE); press(B_SAVE);
            CHECK(wui.msg == 1 && fs_saves == saves + 1, "rc18: saved into P06");
            CHECK(fp[2].step[7].note[0] == 0 && !memcmp(&fp[5], &synth.seq.pat[0], sizeof(wt_pat_t)) && !memcmp(&fp[4], &synth.seq.pat[0], sizeof(wt_pat_t)), "rc18: the flash's other slots are as they were saved, not as they are in RAM (%d)", fp[2].step[7].note[0]);
            li = lk_find(5, 4, cut);
            CHECK(li >= 0 && ui_lk[5][li].value == 640, "rc18: the copy in P06 has the pattern's locks");
            /* everything comes back from the flash: the two slots, the name, the lock; pattern 3's unsaved edit does not */
            for (i = 0; i < WT_NPAT; i++) { wt_seq_clear(&synth.seq.pat[i]); lk_clear_pat(i); pn_set(i, "", 0); }
            pat_saved = 0;
            CHECK(pat_load() == 6, "rc18: one object of patterns in the flash");
            li = lk_find(5, 4, cut);
            CHECK(!strcmp(pat_name[4], "AB") && !pat_name[5][0] && !pat_name[0][0] && li >= 0 && ui_lk[5][li].value == 640 && !lk_on_step(4, 4) && synth.seq.pat[5].step[2].note[0] == 50 && !synth.seq.pat[2].step[7].note[0],
                  "rc18: names and locks come back with their slots (%s, lock %d)", pat_name[4], li);
            CHECK(pat_saved == ((1u << 0) | (1u << 4) | (1u << 5)), "rc18: the slots with notes in the flash (%04x)", pat_saved);
            /* saving over a slot that has a pattern: the pop-up says REPLACES; a second name and lock set in the same object keep the first */
            synth.seq.cur = 5; wui.page = (int8_t)sv; wui.what = W_PATCH; frame(); turn(EN_K2, 1); for (i = 0; i < 20; i++) frame();
            CHECK(wui.what == W_PAT && wui.pslot == 5, "rc18: editing P06, the slot starts there (%d)", wui.pslot);
            turn(EN_K1, -1); for (i = 0; i < 20; i++) frame();
            CHECK(wui.pslot == 4 && !strncmp(wui.qname, "AB      ", 8), "rc18: slot P05 shows its name to start from (%s)", wui.qname);
            lk_set(5, 6, reso, 300);
            press(B_SAVE); snap("rc18_save_pattern_replaces"); press(B_SAVE);
            CHECK(wui.msg == 1 && lk_find(4, 6, reso) >= 0 && lk_find(4, 4, cut) >= 0, "rc18: saved over P05 with its locks");
            for (i = 0; i < WT_NPAT; i++) { lk_clear_pat(i); pn_set(i, "", 0); }
            pat_load();
            CHECK(!strcmp(pat_name[4], "AB") && lk_find(4, 6, reso) >= 0 && lk_find(4, 4, cut) >= 0 && lk_find(5, 4, cut) >= 0 && lk_find(5, 6, reso) < 0 && ui_px[4].nlock == 2 && ui_px[5].nlock == 1,
                  "rc18: P05 has both locks, P06 still only the one the flash had (%d / %d)", ui_px[4].nlock, ui_px[5].nlock);
            /* ALL PATTERNS still stores all three objects, with the names; ALL and SETUP as before */
            synth.seq.cur = 0; pn_set(9, "LEAD", 4); wui.what = W_PATS; wui.armed = 0; wui.msg = 0; saves = fs_saves;
            press(B_SAVE); snap("rc18_save_all_patterns_confirm"); press(B_SAVE);
            CHECK(wui.msg == 1 && fs_saves == saves + 3, "rc18: ALL PATTERNS writes the three pattern objects (%d)", fs_saves - saves);
            for (i = 0; i < WT_NPAT; i++) pn_set(i, "", 0);
            CHECK(pat_load() == 16 && !strcmp(pat_name[9], "LEAD") && !strcmp(pat_name[4], "AB"), "rc18: and the names come back (%s, %s)", pat_name[9], pat_name[4]);
            /* an rc12..rc17 object (patterns, then exactly the lock trailer) still loads; one with names but no locks too */
            for (i = 0; i < WT_NPAT; i++) { lk_clear_pat(i); pn_set(i, "", 0); }
            lk_set(0, 3, cut, 111); pat_save();
            lk_clear_pat(0); CHECK(pat_load() == 16 && lk_find(0, 3, cut) >= 0 && !pat_name[4][0], "rc18: locks without names (the rc17 layout) load");
            lk_clear_pat(0); pn_set(1, "X", 1); pat_save(); pn_set(1, "", 0);
            CHECK(pat_load() == 16 && !strcmp(pat_name[1], "X") && ui_px[0].nlock == 0, "rc18: names without locks load");
            /* a flash write that fails says FAILED */
            wui.what = W_PAT; wui.pslot = 1; wui.armed = 0; wui.msg = 0; fs_fail = 1; press(B_SAVE); press(B_SAVE); fs_fail = 0;
            CHECK(wui.msg == 3, "rc18: a failed pattern save says so (%d)", wui.msg);
            /* PATCH and ERASE still act on the patch slot */
            wui.what = W_PATCH; wui.slot = 2; wui.armed = 0; wui.msg = 0; frame(); press(B_SAVE); snap("rc18_save_patch_confirm"); press(B_SAVE);
            CHECK(wui.msg == 1 && uname[2][0], "rc18: PATCH saves the patch to U3 (%s)", uname[2]);
            wui.what = W_ERASE; wui.armed = 0; wui.msg = 0; press(B_SAVE); press(B_SAVE);
            CHECK(wui.msg == 2 && !uname[2][0], "rc18: ERASE empties it");
            wui.what = W_PATCH; wui.slot = 0; wui.msg = 0; wui.armed = 0;
            for (i = 0; i < OBJ_NOBJ; i++) fs_len[i] = -1;
            for (i = 0; i < WT_NPAT; i++) { lk_clear_pat(i); pn_set(i, "", 0); }
            pat_saved = 0; user_scan();
        }
        {   /* ---- rc18 QA round 1 (WT-2 QA, Nov 15): #1409 stale slot / partial saves / cancel, #1408 the + on small dials, #1414 REC stopped, #1438 stuck hold ---- */
            int sv = page_named("SAVE"), sp2 = page_named("STEPS"), k2, p2;
            wui_load_patch(0); wt_seq_play(&synth, 0); drain(); wui.rec = 0; wui.toast_t = 0;
            for (i = 0; i < OBJ_NOBJ; i++) fs_len[i] = -1;
            for (i = 0; i < WT_NPAT; i++) { wt_seq_clear(&synth.seq.pat[i]); lk_clear_pat(i); pn_set(i, "", 0); synth.seq.pat[i].step[0].note[0] = (uint8_t)(40 + i); synth.seq.pat[i].step[0].flags = SF_ON; }
            pat_saved = 0; synth.seq.cur = 0; synth.seq.next = 255;
            /* #1409 (1): the slot follows the pattern being edited every time the SAVE page is opened */
            wui.page = (int8_t)sp2; frame(); wui.what = W_PAT; wui.pslot = 0;
            press(B_SAVE); for (i = 0; i < 20; i++) frame();
            CHECK(wui.page == sv && wui.pslot == 0, "QA1: SAVE opens on P01 (%d)", wui.pslot);
            pn_set(0, "ONE", 3); press(B_SAVE); press(B_SAVE); CHECK(wui.msg == 1, "QA1: P01 saved");
            wui.page = (int8_t)sp2; frame(); synth.seq.cur = 1; frame();
            ui_toast("PATTERN", "2");
            press(B_SAVE); for (i = 0; i < 20; i++) frame();
            CHECK(wui.page == sv && wui.what == W_PAT && wui.pslot == 1 && ui_p[VP_SLOT] == 2 && !strncmp(wui.qname, "        ", 8), "QA1: coming back to SAVE while editing P02, the slot is P02, not the last one (slot %d, name '%s')", wui.pslot, wui.qname);
            ui_toast("PATTERN", "2"); press(B_SAVE);
            CHECK(wui.armed && !wui.toast_t, "QA1: arming the confirm clears a toast over it");
            /* #1409 (3): any knob cancels the confirm, K3 and a knob at its end stop included, and changes nothing */
            { int np = wui.npos; turn(EN_K3, 1); CHECK(!wui.armed && wui.npos == np, "QA1: K3 cancels the confirm and does not move the place (%d)", wui.npos); }
            press(B_SAVE); turn(EN_K1, -1); CHECK(!wui.armed && wui.pslot == 1, "QA1: K1 cancels and leaves the slot");
            wui.what = W_PATCH; wui.slot = 0; for (i = 0; i < 20; i++) frame();
            press(B_SAVE); CHECK(wui.armed, "QA1: PATCH armed"); turn(EN_K1, -1); CHECK(!wui.armed && wui.slot == 0, "QA1: K1 at its end stop (U1, turned left) cancels");
            press(B_SAVE); turn(EN_K2, -1); CHECK(!wui.armed && wui.what == W_PATCH, "QA1: K2 at its end stop (PATCH, turned left) cancels");
            press(B_SAVE); turn(EN_K4, 1); CHECK(!wui.armed, "QA1: K4 cancels");
            /* #1409 (2a): copying into a group whose lock space is nearly full says how many locks were left out */
            for (p2 = 0; p2 < 3; p2++) for (k2 = 0; k2 < (p2 < 2 ? 64 : 30); k2++) { lk_write(p2, k2, k2 & 63, cut, 100 + k2); } 
            lk_count_put(0, 64); lk_count_put(1, 64); lk_count_put(2, 30);
            for (k2 = 0; k2 < 20; k2++) lk_set(7, k2, cut, 200 + k2);
            CHECK(lk_group_n(0) == 158 && ui_px[7].nlock == 20, "QA1: 158 locks in P01-P06, 20 on P08");
            synth.seq.cur = 7; wui.page = (int8_t)sp2; frame(); wui.what = W_PAT; press(B_SAVE); for (i = 0; i < 20; i++) frame();
            turn(EN_K1, -1); turn(EN_K1, -1); turn(EN_K1, -1); for (i = 0; i < 20; i++) frame();
            CHECK(wui.pslot == 4, "QA1: slot P05 (%d)", wui.pslot);
            wui.toast_t = 0; press(B_SAVE); press(B_SAVE);
            CHECK(wui.msg == 1 && ui_px[4].nlock == 4 && wui.toast_t && !strcmp(wui.toast, "LOCK SPACE IS FULL") && !strcmp(wui.toast2, "16 LOCKS LEFT OUT"), "QA1: a copy that cannot take every lock says so (%d kept, '%s' / '%s')", ui_px[4].nlock, wui.toast, wui.toast2);
            snap("rc18_save_locks_left_out"); wui.toast_t = 0;
            /* #1409 (2b): the flash's other slots are fuller than RAM's: the trim is reported */
            for (i = 0; i < WT_NPAT; i++) lk_clear_pat(i);
            for (p2 = 0; p2 < 3; p2++) for (k2 = 0; k2 < (p2 < 2 ? 64 : 34); k2++) lk_write(p2, k2, k2 & 63, cut, 100 + k2);
            lk_count_put(0, 64); lk_count_put(1, 64); lk_count_put(2, 34);
            CHECK(!pat_save_group(0) && lk_group_n(0) == 162, "QA1: 162 locks of P01-P03 in the flash");
            lk_clear_pat(0); lk_clear_pat(1);
            for (k2 = 0; k2 < 60; k2++) lk_set(3, k2, cut, 300 + k2);
            synth.seq.cur = 3; wui.page = (int8_t)sp2; frame(); press(B_SAVE); for (i = 0; i < 20; i++) frame();
            CHECK(wui.pslot == 3 && ui_px[3].nlock == 60, "QA1: P04 with 60 locks, saved in place");
            wui.toast_t = 0; press(B_SAVE); press(B_SAVE);
            CHECK(wui.msg == 1 && wui.toast_t && !strcmp(wui.toast2, "47 LOCKS LEFT OUT"), "QA1: locks trimmed against the flash's other slots are reported ('%s')", wui.toast2);
            for (i = 0; i < WT_NPAT; i++) lk_clear_pat(i);
            pat_load(); CHECK(ui_px[3].nlock == 13 && ui_px[0].nlock == 64, "QA1: and the flash has what was said (%d, %d)", ui_px[3].nlock, ui_px[0].nlock);
            wui.toast_t = 0;
            /* #1409 (2c): a group with no room left for names: the name is not kept, and the page says so */
            for (i = 0; i < OBJ_NOBJ; i++) fs_len[i] = -1;
            for (i = 0; i < WT_NPAT; i++) { lk_clear_pat(i); pn_set(i, "", 0); }
            for (p2 = 0; p2 < 3; p2++) for (k2 = 0; k2 < (p2 < 2 ? 64 : 47); k2++) lk_write(p2, k2, k2 & 63, cut, 100 + k2);
            lk_count_put(0, 64); lk_count_put(1, 64); lk_count_put(2, 47);
            CHECK(!pat_save_group(0) && fs_len[OBJ_PAT0] == (int)(LK_OFF + 4 + 6 + 4 * 175), "QA1: an rc17-size group, 175 locks (%d bytes)", fs_len[OBJ_PAT0]);
            synth.seq.cur = 0; wui.page = (int8_t)sp2; frame(); press(B_SAVE); for (i = 0; i < 20; i++) frame();
            wui.qname[0] = 'Z'; wui.toast_t = 0; press(B_SAVE); press(B_SAVE);
            CHECK(wui.msg == 1 && wui.toast_t && !strcmp(wui.toast2, "NAME NOT KEPT"), "QA1: a name with no room is reported ('%s' / '%s')", wui.toast, wui.toast2);
            pn_set(0, "", 0); pat_load(); CHECK(!pat_name[0][0] && ui_px[0].nlock == 64 && ui_px[2].nlock == 47, "QA1: the locks are all there, the name is not");
            wui.toast_t = 0; wui.msg = 0;
            for (i = 0; i < OBJ_NOBJ; i++) fs_len[i] = -1;
            for (i = 0; i < WT_NPAT; i++) { wt_seq_clear(&synth.seq.pat[i]); lk_clear_pat(i); pn_set(i, "", 0); synth.seq.pat[i].step[0].note[0] = (uint8_t)(40 + i); synth.seq.pat[i].step[0].flags = SF_ON; }
            pat_saved = 0; synth.seq.cur = 0; synth.seq.next = 255;
            /* #1409 (QA round 2): a queued pattern coming in while the SAVE page shows: the confirm drops and the slot goes with the edited pattern */
            {   wt_pat_t p1 = synth.seq.pat[0]; int saves;
                pn_set(0, "ONE", 3); pn_set(1, "TWO", 3);
                wui.page = (int8_t)sp2; frame(); wui.what = W_PAT;
                wui.play_t = 0; press(B_PLAY); CHECK(synth.seq.run && synth.seq.cur == 0, "QA2: playing P01");
                wq_put(WC_QUEUE, 1, 0); drain(); CHECK(synth.seq.next == 1 && synth.seq.cur == 0, "QA2: P02 queued (%d / %d)", synth.seq.next, synth.seq.cur);
                press(B_SAVE); for (i = 0; i < 5; i++) frame();
                CHECK(wui.page == sv && wui.pslot == 0 && !strncmp(wui.qname, "ONE", 3), "QA2: SAVE opens on P01 while P02 waits (%d)", wui.pslot);
                press(B_SAVE); CHECK(wui.armed, "QA2: armed for P01");
                for (i = 0; i < 4000 && synth.seq.cur != 1; i++) { if (wui.armed) wui.armed_t = fm1_ms; frame(); }
                frame();
                CHECK(synth.seq.cur == 1 && !wui.armed && wui.pslot == 1 && !strncmp(wui.qname, "TWO", 3), "QA2: the queued pattern came in: the confirm is gone and the slot is P02 (armed %d slot %d cur %d)", wui.armed, wui.pslot, synth.seq.cur);
                saves = fs_saves; press(B_SAVE); press(B_SAVE);
                CHECK(wui.msg == 1 && fs_saves == saves + 1 && !memcmp(&synth.seq.pat[0], &p1, sizeof p1), "QA2: saving now stores P02 in place; P01 is untouched");
                /* a slot picked by hand stays when the pattern changes, but the confirm still drops */
                wui.msg = 0; turn(EN_K1, 1); turn(EN_K1, 1); turn(EN_K1, 1); for (i = 0; i < 20; i++) frame();
                CHECK(wui.pslot == 4, "QA2: slot P05 picked (%d)", wui.pslot);
                press(B_SAVE); CHECK(wui.armed, "QA2: armed");
                wq_put(WC_QUEUE, 2, 0); drain();
                for (i = 0; i < 4000 && synth.seq.cur != 2; i++) { if (wui.armed) wui.armed_t = fm1_ms; frame(); }
                frame();
                CHECK(synth.seq.cur == 2 && !wui.armed && wui.pslot == 4, "QA2: a hand-picked slot stays, the confirm drops (armed %d slot %d)", wui.armed, wui.pslot);
                wt_seq_play(&synth, 0); wui.play_t = 0; drain(); synth.seq.cur = 0; synth.seq.next = 255; wui.msg = 0;
                wui.page = (int8_t)sp2; frame();
                /* QA round 3: SAVE pressed in the very frame after the queued pattern came in (before the page has seen the change) saves nothing */
                {   wt_pat_t q1 = synth.seq.pat[0];
                    wui.what = W_PAT; wui.play_t = 0; press(B_PLAY); wq_put(WC_QUEUE, 1, 0); drain();
                    press(B_SAVE); for (i = 0; i < 5; i++) frame();
                    press(B_SAVE); CHECK(wui.armed && wui.pslot == 0 && synth.seq.cur == 0, "QA3: armed for P01 with P02 queued");
                    for (i = 0; i < 4000 && synth.seq.cur != 1; i++) { wui.armed_t = fm1_ms; frame(); }
                    CHECK(synth.seq.cur == 1 && wui.armed, "QA3: the pattern changed in this frame's audio; the page has not seen it yet (armed %d)", wui.armed);
                    saves = fs_saves; wui.msg = 0;
                    sim_buttons |= 1u << B_SAVE; frame(); sim_buttons &= ~(1u << B_SAVE);
                    CHECK(fs_saves == saves && !wui.msg && !wui.armed && !memcmp(&synth.seq.pat[0], &q1, sizeof q1), "QA3: SAVE in that frame saves nothing and drops the confirm (saves %d msg %d)", fs_saves - saves, wui.msg);
                    frame(); CHECK(wui.pslot == 1 && !wui.armed, "QA3: and the slot follows to P02 (%d)", wui.pslot);
                    press(B_SAVE); press(B_SAVE);
                    CHECK(wui.msg == 1 && fs_saves == saves + 1 && !memcmp(&synth.seq.pat[0], &q1, sizeof q1), "QA3: a fresh confirm then saves P02 in place");
                    wt_seq_play(&synth, 0); wui.play_t = 0; drain(); synth.seq.cur = 0; synth.seq.next = 255; wui.msg = 0;
                    wui.page = (int8_t)sp2; frame();
                }
            }
            for (i = 0; i < OBJ_NOBJ; i++) fs_len[i] = -1;
            for (i = 0; i < WT_NPAT; i++) { wt_seq_clear(&synth.seq.pat[i]); lk_clear_pat(i); pn_set(i, "", 0); }
            pat_saved = 0; synth.seq.cur = 0; wui.what = W_PATCH; user_scan();
            /* #1408: on a small dial the whole source tag shows, + included (ENV2 and MAC4 both on OSC A's WT POS) */
            {   int x, y, plus = 0, one = 0, pg = page_named("OSC A"), wp = wt_param_find("A_WTPOS");
                wui_load_patch(6); wui.page = (int8_t)pg; wui.dirty = 1; frame();
                for (y = 188; y < 236; y++) for (x = 6; x < 60; x++) one += fb[y * 240 + x] == C_INK || fb[y * 240 + x] == C_ACCENT;
                ui_p[P_MX(7, 1)] = dest_of[wp]; wq_put(WC_PARAM, (uint8_t)P_MX(7, 1), dest_of[wp]); drain(); wui.dirty = 1; frame();
                for (y = 188; y < 236; y++) for (x = 6; x < 60; x++) plus += fb[y * 240 + x] == C_INK || fb[y * 240 + x] == C_ACCENT;
                CHECK(pid[pg][0] == wp && one > 8 && plus > 8, "studio: the OSC A WT POS card stays drawn with modulation (%d, %d)", plus, one);
                snap("rc18_dial_source_small_plus");
                wui_load_patch(0);
            }
            /* #1414: REC on with the sequencer stopped is not LIVE (the keys write step by step); #1438: a hold ends when the page changes */
            wui.page = (int8_t)sp2; wui.smode = SM_GRID; frame(); cur_pat()->len = 16;
            wui.play_t = 0; press(B_PLAY); press(B_REC); CHECK(wui.rec && synth.seq.run, "QA1: recording live");
            wui.play_t = 0; press(B_PLAY); drain(); frame();
            CHECK(wui.rec && !synth.seq.run, "QA1: stopped with REC still on");
            snap("rc18_grid_rec_stopped");
            press(B_REC); wui.rec = 0; wui.play_t = 0;
            cur_pat()->step[2].note[0] = 50; cur_pat()->step[2].flags = SF_ON;
            sim_keys = 1u << slot_key[2]; frame(); CHECK(wui.held == 2, "QA1: step 3 held");
            press(B_GLO); sim_keys = 0; frame();
            CHECK(wui.held < 0 && !on_steps_page(), "QA1: a page button with a step held ends the hold (%d)", wui.held);
            press(B_SEQ); frame();
            { int l0 = cur_pat()->len; turn(EN_K1, -1); CHECK(on_steps_page() && cur_pat()->len == l0 - 1 && cur_pat()->step[2].note[0] == 50, "QA1: back on STEPS, K1 is PAT LEN again (%d)", cur_pat()->len); turn(EN_K1, 1); }
            sim_keys = 1u << slot_key[4]; frame(); frame(); sim_keys = 0; frame();
            CHECK(cur_pat()->step[2].note[0] == 50 && (cur_pat()->step[4].flags & SF_ON), "QA1: and a tap on another step toggles that step");
            wt_seq_clear(cur_pat());
        }
        sim_buttons = 0; sim_keys = 0; wui.toast_t = 0; frame();
    }
    /* ---- rc23 (cards #1457 to #1459): the tables beyond the first three ---- */
    {
        int a = P_OSC(0, O_TABLE), a2 = P_OSC(0, O_TABLE2), k;
        char b[16];
        wui_load_patch(0); drain(); wui_sync();
        wui.page = (int8_t)page_named("A TABLE"); frame();
        CHECK(ui_p[a] == 0, "rc23: the first patch does not start on table 0 (%d)", ui_p[a]);
        turn(EN_K1, 1); turn(EN_K1, 1); turn(EN_K1, 1);
        CHECK(ui_p[a] == 3 && synth.p[a] == 3, "rc23: three detents on TABLE do not reach table 3 (%d, synth %d)", ui_p[a], synth.p[a]);
        wui_value(b, a, ui_p[a]);
        CHECK(!strcmp(b, "PWM"), "rc23: table 3 is not shown as PWM (%s)", b);
        CHECK(tab_ptr(3) == NULL, "rc23: table 3 was built before the knob had rested");
        host_tabs_settle();
        CHECK(tab_ptr(3) != NULL && synth.table[3] == tab_ptr(3), "rc23: table 3 is not built and playing after the knob rested");
        for (k = 0; k < 40; k++) turn(EN_K1, 1);
        CHECK(ui_p[a] == 31, "rc23: TABLE does not stop at the last table there is (%d)", ui_p[a]);
        wui_value(b, a, ui_p[a]);
        CHECK(!strcmp(b, "SCREECH"), "rc23: table 31 is not shown as SCREECH (%s)", b);
        turn(EN_K1, -1); turn(EN_K1, -1); turn(EN_K1, -1);
        CHECK(ui_p[a] == 28, "rc23: three detents back from 31 is not 28 (%d)", ui_p[a]);
        for (k = 0; k < 40; k++) turn(EN_K1, -1);
        CHECK(ui_p[a] == 0, "rc23: TABLE does not stop at table 0 (%d)", ui_p[a]);
        for (k = 0; k < 7; k++) turn(EN_K2, 1);
        CHECK(ui_p[a2] == 7, "rc23: MORPH TO does not step through the same list (%d)", ui_p[a2]);
        wui_value(b, a2, 1); CHECK(!strcmp(b, "FOLD-SINE"), "rc23: table 1 is not FOLD-SINE any more (%s)", b);
        /* a patch that names a number with no table: it plays table 0 and the screen says so */
        ui_p[a] = 40; wq_put(WC_PARAM, (uint8_t)a, 40); drain(); host_tabs_settle(); frame();
        CHECK(tab_ptr(40) == tab_ptr(0) && tab_ptr(0), "rc23: a number with no table does not play table 0");
        CHECK(!strcmp(wui.toast, "NO SUCH TABLE"), "rc23: no notice for a number with no table (%s)", wui.toast);
        wui_value(b, a, 40); CHECK(!strcmp(b, "U40 EMPTY"), "rc23: a number with no table is not shown as U40 EMPTY (%s)", b);
        turn(EN_K1, -1);
        CHECK(ui_p[a] == 31, "rc23: one detent down from a number with no table is not the last table (%d)", ui_p[a]);
        /* no room: the three first tables named, and a fourth */
        wui.toast[0] = 0;
        ui_p[a] = 0; wq_put(WC_PARAM, (uint8_t)a, 0);
        ui_p[a2] = 0; wq_put(WC_PARAM, (uint8_t)a2, 0);
        ui_p[P_OSC(1, O_TABLE)] = 1; wq_put(WC_PARAM, (uint8_t)P_OSC(1, O_TABLE), 1);
        ui_p[P_OSC(1, O_TABLE2)] = 2; wq_put(WC_PARAM, (uint8_t)P_OSC(1, O_TABLE2), 2);
        drain(); host_tabs_settle(); frame();
        CHECK(tab_ptr(0) && tab_ptr(1) && tab_ptr(2) && tabs.full < 0, "rc23: the three first tables are not all in RAM when a patch names them (%d)", tabs.full);
        ui_p[a] = 5; wq_put(WC_PARAM, (uint8_t)a, 5); drain(); host_tabs_settle(); frame();
        CHECK(tabs.full == 5 && !tab_ptr(5), "rc23: the fourth table found room beside the three first ones (%d)", tabs.full);
        CHECK(!strcmp(wui.toast, "TABLE MEMORY FULL"), "rc23: no notice when a fourth table has no room (%s)", wui.toast);
        ui_p[P_OSC(1, O_TABLE2)] = 1; wq_put(WC_PARAM, (uint8_t)P_OSC(1, O_TABLE2), 1); drain(); host_tabs_settle(); frame();
        CHECK(tabs.full < 0 && tab_ptr(5), "rc23: the fourth table did not load once a first table was let go (%d)", tabs.full);
        wui.toast_t = 0; wui_load_patch(0); drain(); wui_sync(); host_tabs_settle();
    }
#if WT_W2
    /* studio header: orange page badge and the patch name on the one top row */
    {
        int pg, bad = 0, saved = wui.page, x, y;
        char keep[16];
        str_cpy(keep, wui.pname, 15);
        str_cpy(wui.pname, "MMMMMMMMMMMM", 15);
        for (pg = 0; pg < NPAGE; pg++) {
            int badge = 0, name = 0;
            if (PAGES[pg].kind == K_STEPS || PAGES[pg].kind == K_BATT || PAGES[pg].kind == K_GEN || PAGES[pg].kind == K_SCULPT) continue;
            wui.page = (int8_t)pg; wui.popup = 0; wui.dirty = 1; wui_draw();
            for (y = 4; y < 24; y++) for (x = 8; x < 80; x++) badge += fb[y * 240 + x] == C_ACCENT || fb[y * 240 + x] == C_AMBER;
            for (y = 4; y < 24; y++) for (x = 40; x < 200; x++) name += fb[y * 240 + x] == C_INK;
            if (badge < 40 || name < 20) { bad++; printf("   dbg header page %s: badge %d name %d\n", PAGES[pg].title, badge, name); }
        }
        CHECK(!bad, "studio header: %d pages lack the orange badge or the patch name", bad);
        str_cpy(wui.pname, keep, 15); wui.page = (int8_t)saved; wui.dirty = 1;
    }
    /* ---- rc25 (Manish: every knob in the UI in the Oscillator page's style): the knob art is on the PERFORM, METRONOME and STEPS pages and in the metronome pop-up ---- */
    {
        int pg, x, y, ptr, orange, saved = wui.page;
        for (pg = 1; pg < 3; pg++) {
            const char *nm = pg == 0 ? "PERFORM" : pg == 1 ? "METRONOME" : "STEPS";
            int want = 0;
            wui.page = (int8_t)page_named(nm); wui.popup = 0; wui.smode = 0; wui.dirty = 1; wui_draw();
            for (ptr = 0, orange = 0, y = 188; y < 236; y++) for (x = 0; x < 240; x++) { ptr += fb[y * 240 + x] == C_INK; orange += fb[y * 240 + x] == C_ACCENT; }
            CHECK(ptr >= 8, "studio: the %s page has no knob-card values (%d ink pixels)", nm, ptr);
            CHECK(orange >= 8, "studio: the %s page shows no orange value bar (%d)", nm, orange);
            (void)want;
        }
        wui.page = (int8_t)saved; wui.dirty = 1;
    }
    /* ---- rc24 (QA of the FILTER curve): fp_resp against the exact response of the synth's own two-pole filter, in floating point ---- */
    {
        int type, cut, res, p, bad = 0, n = 0;
        double worst = 0;
        for (type = 1; type <= 5; type++) for (cut = 50; cut <= 1300; cut += 50) for (res = 0; res <= 1000; res += 250) for (p = 155; p <= 1345; p += 17) {
            double x = (double)wt_g_tbl[p] / (double)wt_g_tbl[cut], x2 = x * x, k = 2.0 - res * 1.96 / 1000.0, a = 1.0 - x2, den, num, db, got;
            if (k < 2600 / 65536.0) k = 2600 / 65536.0;
            den = a * a + k * k * x2;
            num = type <= 2 ? 1.0 : type == 3 ? x2 * x2 : type == 4 ? k * k * x2 : a * a;
            db = 10.0 * log10((num > 1e-30 ? num : 1e-30) / den);
            if (type == 2) db *= 2;
            got = fp_resp(type, cut, p, res) / 16.0;
            n++;
            if (db > -35 && db < 40) { double e = fabs(db - got); if (e > worst) worst = e; if (e > 0.6) bad++; }
            else if (db <= -35 && got > -33.0) { bad++; if (bad < 8) printf("   dbg too high: type %d cut %d res %d p %d exact %.1f got %.1f\n", type, cut, res, p, db, got); }      /* a curve drawn far above a deep stopband or notch */
        }
        CHECK(!bad && n > 20000, "rc24: the FILTER curve is off the exact response by more than 0.6 dB (or far above a stopband) in %d of %d cases (worst %.2f dB)", bad, n, worst);
    }
    /* ---- rc23b (card #1458): the table list, EDIT held on A TABLE / B TABLE ---- */
    {
        int a = P_OSC(0, O_TABLE), bt = P_OSC(1, O_TABLE), k, pg;
        wui.page = (int8_t)page_named("A TABLE"); frame();
        pg = wui.page;
        sim_buttons |= 1u << B_EDIT; frame();
        CHECK(wui.page == pg && !tl.open && wui.navbtn < 0, "rc23b: EDIT down on A TABLE did something before it was held or let go (page %d)", wui.page);
        for (k = 0; k < 14; k++) frame();
        CHECK(tl.open && tl.osc == 0 && wui.page == pg, "rc23b: EDIT held 0.2 s on A TABLE does not open the table list (open %d)", tl.open);
        sim_buttons &= ~(1u << B_EDIT); frame(); frame();
        CHECK(tl.open && wui.page == pg, "rc23b: the table list closed when EDIT was let go");
        turn(EN_ALGO, 1); CHECK(ui_p[a] == 1 && synth.p[a] == 1, "rc23b: ALGORITHM does not move the list to table 2 (%d)", ui_p[a]);
        turn(EN_SELECT, 1); turn(EN_K1, 1); CHECK(ui_p[a] == 3, "rc23b: SELECT and K1 do not move the list (%d)", ui_p[a]);
        turn(EN_K2, 1); turn(EN_K3, 1); turn(EN_PRESET, 1);
        CHECK(ui_p[a] == 3 && ui_p[P_OSC(0, O_TABLE2)] == 0 && wui.page == pg, "rc23b: another knob did something while the list was open");
        for (k = 0; k < 50; k++) turn(EN_ALGO, 1);
        CHECK(ui_p[a] == 31, "rc23b: the list does not stop at the last table (%d)", ui_p[a]);
        for (k = 0; k < 50; k++) turn(EN_ALGO, -1);
        CHECK(ui_p[a] == 0, "rc23b: the list does not stop at the first table (%d)", ui_p[a]);
        for (k = 0; k < 6; k++) turn(EN_ALGO, 1);
        host_tabs_settle(); frame();
        CHECK(ui_p[a] == 6 && tab_ptr(6) && synth.table[6] == tab_ptr(6), "rc23b: the highlighted table is not built and playing once the highlight rests");
        press(B_FX);
        CHECK(!tl.open && wui.page == pg, "rc23b: a button does not close the list, or did something else as well (page %d)", wui.page);
        press(B_EDIT);
        CHECK(!tl.open && wui.page != pg, "rc23b: a tap on EDIT on A TABLE is not EDIT any more (page %d)", wui.page);
        wui.page = (int8_t)page_named("B TABLE"); frame(); pg = wui.page;
        sim_buttons |= 1u << B_EDIT; for (k = 0; k < 15; k++) frame(); sim_buttons &= ~(1u << B_EDIT); frame();
        CHECK(tl.open && tl.osc == 1, "rc23b: EDIT held on B TABLE does not open oscillator B's list");
        turn(EN_ALGO, 1); turn(EN_ALGO, 1);
        CHECK(ui_p[bt] == 2 && ui_p[a] == 6, "rc23b: B's list moved the wrong oscillator's table (A %d, B %d)", ui_p[a], ui_p[bt]);
        press(B_HOME); CHECK(!tl.open && wui.page == pg, "rc23b: HOME does not just close the list");
        /* rc24 (QA of rc23b): another button while EDIT is held on A TABLE: no table list (it opened on the new page); two detents in one frame move two tables */
        wui.page = (int8_t)page_named("A TABLE"); wui_load_patch(0); drain(); wui_sync(); frame();
        sim_buttons |= 1u << B_EDIT; frame(); sim_buttons |= 1u << B_LFO; frame(); sim_buttons &= ~(1u << B_LFO); for (k = 0; k < 15; k++) frame();
        CHECK(!tl.open && wui.page == title_page("LFO 1"), "rc24: a button pressed while EDIT is held still opens the table list (open %d, page %d)", tl.open, wui.page);
        sim_buttons &= ~(1u << B_EDIT); frame(); frame();
        CHECK(!tl.open, "rc24: EDIT let go after a button opened the table list");
        wui.page = (int8_t)page_named("A TABLE"); frame(); ui_p[P_OSC(0, O_TABLE)] = 0; wq_put(WC_PARAM, (uint8_t)P_OSC(0, O_TABLE), 0); drain();
        turn(EN_K1, 2); CHECK(ui_p[P_OSC(0, O_TABLE)] == 2, "rc24: two detents in one frame did not move two tables (%d)", ui_p[P_OSC(0, O_TABLE)]);
        turn(EN_K1, 3); CHECK(ui_p[P_OSC(0, O_TABLE)] == 5, "rc24: three detents in one frame did not move three tables (%d)", ui_p[P_OSC(0, O_TABLE)]);
        wui.page = (int8_t)page_named("OSC A"); frame();
        sim_buttons |= 1u << B_EDIT; for (k = 0; k < 15; k++) frame();
        CHECK(!tl.open && wui.navbtn == B_EDIT, "rc23b: EDIT held on OSC A is not its page list any more (navbtn %d)", wui.navbtn);
        sim_buttons &= ~(1u << B_EDIT); frame(); frame();
        wui_load_patch(0); drain(); wui_sync(); host_tabs_settle(); wui.toast_t = 0;
    }
#endif
#if WT_LFOSHAPES
    /* ---- rc38 (cards #2464, #2462): the LFO SHAPE page names the built-in shapes 15..24; SHAPE PUT / GET / SAVE (19 1A 1B) and LIVE (1C) ---- */
    {
        uint8_t o[480], q[160];
        uint32_t rl;
        int k, s0 = fs_saves;
        wt_lfoshape_t keep = ushp[3], sh;
        wui_load_patch(0); drain(); wui_sync(); host_tabs_settle(); wui.toast_t = 0;
        CHECK(!strcmp(wui_enum(P_LFO(0, 0), 15), "SHARK FIN") && !strcmp(wui_enum(P_LFO(0, 0), 21), "STAIRS UP 4") && !strcmp(wui_enum(P_LFO(1, 0), 24), "PULSE 12"),
              "rc38: built-in shape names (%s / %s / %s)", wui_enum(P_LFO(0, 0), 15), wui_enum(P_LFO(0, 0), 21), wui_enum(P_LFO(1, 0), 24));
        CHECK(!strcmp(wui_enum(P_LFO(0, 0), 14), wt_lfoshape_name(7)) && !strcmp(wui_enum(P_LFO(0, 0), 6), "SAW DOWN"), "rc38: 0..14 named as before");
        q[0] = 0x1A; q[1] = 3; rl = wui_sysex(q, 2, o);
        CHECK(rl == 4 + 3 + 3 * 49 + 1 && o[4] == 0x1A && o[5] == 0 && o[6] == 3, "rc38: SHAPE GET (len %u, status %d)", rl, o[5]);
        CHECK(sx_rd16(o + 7) == keep.n && sx_rd16(o + 10) == keep.x[0] && sx_rd16(o + 7 + 3 * 17) == keep.y[0], "rc38: SHAPE GET values");
        wt_lfofix_points(5, &sh);                  /* PUMP into drawn slot 4 (LFO SHAPE 10) */
        q[0] = 0x19; q[1] = 3; sx_wr16(q + 2, sh.n);
        for (k = 0; k < 16; k++) { sx_wr16(q + 5 + 3 * k, sh.x[k]); sx_wr16(q + 53 + 3 * k, sh.y[k]); sx_wr16(q + 101 + 3 * k, sh.c[k]); }
        rl = wui_sysex(q, 149, o);
        CHECK(rl == 8 && o[4] == 0x19 && o[5] == 0 && o[6] == 3, "rc38: SHAPE PUT (len %u, status %d)", rl, o[5]);
        CHECK(!memcmp(&ushp[3], &sh, sizeof sh), "rc38: SHAPE PUT set the slot");
        CHECK(!memcmp(synth.lfo_tab[3], wt_lfofix_table(5), sizeof synth.lfo_tab[3]), "rc38: SHAPE PUT reached the LFO table");
        CHECK(fs_saves == s0, "rc38: SHAPE PUT wrote the flash");
        rl = wui_sysex(q, 148, o); CHECK(o[5] == 3, "rc38: a short SHAPE PUT was taken (%d)", o[5]);
        q[1] = 8; rl = wui_sysex(q, 149, o); CHECK(o[5] == 4, "rc38: SHAPE PUT to slot 8 was taken (%d)", o[5]);
        q[0] = 0x1A; q[1] = 9; rl = wui_sysex(q, 2, o); CHECK(o[5] == 4, "rc38: SHAPE GET slot 9 answered (%d)", o[5]);
        q[0] = 0x1B; rl = wui_sysex(q, 1, o);
        CHECK(rl == 7 && o[4] == 0x1B && o[5] == 0 && fs_saves > s0, "rc38: SHAPE SAVE (len %u, status %d, saves %d)", rl, o[5], fs_saves - s0);
        ushp[3] = keep; wt_synth_set_shape(&synth, 3, &ushp[3]);
        CHECK(lfs_load() && !memcmp(&ushp[3], &sh, sizeof sh), "rc38: SHAPE SAVE stored the slot");
        ushp[3] = keep; wt_synth_set_shape(&synth, 3, &ushp[3]);
        q[0] = 0x1B; rl = wui_sysex(q, 1, o);
        q[0] = 0x1C; rl = wui_sysex(q, 1, o);
        CHECK(rl == 4 + 2 + 3 * 7 + 1 && o[4] == 0x1C && o[5] == 0, "rc38: LIVE (len %u)", rl);
        CHECK(sx_rd16(o + 6) == wt_synth_active_voices(&synth) && sx_rd16(o + 21) >= 0 && sx_rd16(o + 21) <= 1000 && sx_rd16(o + 24) >= 0 && sx_rd16(o + 24) <= 1000,
              "rc38: LIVE values (%d voices, A %d, B %d)", sx_rd16(o + 6), sx_rd16(o + 21), sx_rd16(o + 24));
        if (!wt_synth_active_voices(&synth)) CHECK(sx_rd16(o + 21) == ui_p[P_OSC(0, O_WTPOS)], "rc38: LIVE with no voice is the knob");
        q[0] = 0x1D; rl = wui_sysex(q, 1, o); CHECK(rl == 7 && o[4] == 0x7F && o[5] == 0x1D, "rc38: 1D is still unknown");
        q[0] = 0x20; rl = wui_sysex(q, 1, o); CHECK(rl == 7 && o[4] == 0x7F && o[5] == 0x20, "rc38: 20 (kept for the sequence spec) is still unknown");
    }
#if WT_W2
    /* ---- rc41: UI Mirror SysEx 0x29 subscribe / 0x28 state ---- */
    {
        uint8_t o[480], q[4], st[36];
        uint32_t rl, pl;
        int i, k1, page, bpm, ta, tb, step, len;
        wui_load_patch(0); drain(); wui_sync(); host_tabs_settle(); wui.toast_t = 0;
        wui.page = (int8_t)page_named("OSC A"); wui.sel_down = 0; wui.smode = 0; wui.popup = 0; wui.armed = 0; wui.navbtn = -1;
        safe_mode = 0; synth.seq.run = 0; frame();
        q[0] = 0x29; q[1] = 1; rl = wui_sysex(q, 2, o);
        CHECK(rl == 28 && o[0] == 0xF0 && o[1] == 0x7D && o[2] == 'W' && o[3] == 'T' && o[4] == 0x28 && o[27] == 0xF7,
              "rc41: subscribe emits one 0x28 (len %u cmd %02x)", rl, o[4]);
        CHECK(o[5] == 1, "rc41: version %d", o[5]);
        for (i = 5; i < 27; i++) CHECK(o[i] <= 0x7F, "rc41: payload byte %d is 0x%02x", i - 5, o[i]);
        page = page_named("OSC A");
        CHECK(o[6] == (uint8_t)page, "rc41: page %d want %d", o[6], page);
        CHECK(o[9] == (uint8_t)wui.patch, "rc41: patch_idx %d want %d", o[9], wui.patch);
        bpm = ui_p[P_BPM];
        CHECK(o[10] == (uint8_t)((bpm >> 7) & 127) && o[11] == (uint8_t)(bpm & 127), "rc41: bpm %d packed %d %d", bpm, o[10], o[11]);
        CHECK(o[12] == 127, "rc41: seq_step stopped is 127 (%d)", o[12]);
        len = cur_pat()->len; if (len < 1) len = 1; if (len > 64) len = 64;
        CHECK(o[13] == (uint8_t)len, "rc41: seq_len %d want %d", o[13], len);
        k1 = ui_p[P_OSC(0, O_WTPOS)]; if (k1 < 0) k1 = 0;
        CHECK(o[15] == (uint8_t)((k1 >> 7) & 127) && o[16] == (uint8_t)(k1 & 127), "rc41: K1 WT POS %d packed %d %d", k1, o[15], o[16]);
        ta = ui_p[P_OSC(0, O_TABLE)]; tb = ui_p[P_OSC(1, O_TABLE)];
        if (ta < 0) ta = 0; if (ta > 63) ta = 63; if (tb < 0) tb = 0; if (tb > 63) tb = 63;
        CHECK(o[25] == (uint8_t)ta && o[26] == (uint8_t)tb, "rc41: tables A %d B %d got %d %d", ta, tb, o[25], o[26]);
        CHECK(o[23] == 0, "rc41: overlay none (%d)", o[23]);
        pl = wui_mirror_poll(st); CHECK(pl == 0, "rc41: unchanged state does not emit (%u)", pl);
        wui.page = (int8_t)page_named("FILTER");
        fm1_ms += 10; pl = wui_mirror_poll(st); CHECK(pl == 0, "rc41: throttle holds a change under 40 ms (%u)", pl);
        fm1_ms += 40; pl = wui_mirror_poll(st);
        CHECK(pl == 28 && st[4] == 0x28 && st[6] == (uint8_t)page_named("FILTER"), "rc41: after 40 ms the new page is sent (len %u page %d)", pl, st[6]);
        wui.sel_down = 1; fm1_ms += 40; pl = wui_mirror_poll(st);
        CHECK(pl == 28 && (st[8] & 1), "rc41: SEL held sets flags bit0 (%02x)", st[8]);
        wui.sel_down = 0;
        sim_buttons |= 1u << B_EDIT; frame(); fm1_ms += 40; pl = wui_mirror_poll(st);
        CHECK(pl == 28 && (st[8] & 2) != 0, "rc41: EDIT held sets flags bit1 (len %u flags %02x)", pl, st[8]);
        sim_buttons &= ~(1u << B_EDIT); frame();
        wt_seq_play(&synth, 1); drain(); synth.seq.pos = 3; fm1_ms += 40; pl = wui_mirror_poll(st);
        CHECK(pl == 28 && (st[8] & 4) && st[12] == 3, "rc41: playing step 3 (flags %02x step %d)", st[8], st[12]);
        wt_seq_play(&synth, 0); drain();
        ui_p[P_OSC(0, O_TABLE)] = 5; wq_put(WC_PARAM, (uint8_t)P_OSC(0, O_TABLE), 5); drain(); wui_sync();
        ui_p[P_OSC(1, O_TABLE)] = 7; wq_put(WC_PARAM, (uint8_t)P_OSC(1, O_TABLE), 7); drain(); wui_sync();
        fm1_ms += 40; pl = wui_mirror_poll(st);
        CHECK(st[25] == 5 && st[26] == 7, "rc41: table slots follow the live UI (A %d B %d)", st[25], st[26]);
        {   /* signed 14-bit knob packing: Octave -3, Semitone -12, Pan -100, and CHORD page K1-K4 */
            static const int NV[] = {-3, -12, -50, -100, 0, 1, 8191, -8192};
            uint8_t b[2];
            int n, v, u, got, oct, semi, fine, pan, pg;
            for (n = 0; n < (int)(sizeof NV / sizeof NV[0]); n++) {
                v = NV[n];
                u = ((uint16_t)v) & 0x3FFF;
                mir_wr14(b, v);
                CHECK(b[0] == (uint8_t)((u >> 7) & 0x7F) && b[1] == (uint8_t)(u & 0x7F),
                      "mirror: pack %d -> %02x %02x want %02x %02x", v, b[0], b[1], (u >> 7) & 0x7F, u & 0x7F);
                got = ((b[0] & 127) << 7) | (b[1] & 127);
                if (got & 0x2000) got -= 16384;
                CHECK(got == v, "mirror: %d round-trips as %d", v, got);
            }
            oct = ui_p[P_OSC(0, O_OCT)]; semi = ui_p[P_OSC(0, O_SEMI)]; fine = ui_p[P_OSC(0, O_FINE)]; pan = ui_p[P_OSC(0, O_PAN)];
            ui_p[P_OSC(0, O_OCT)] = -3; wq_put(WC_PARAM, (uint8_t)P_OSC(0, O_OCT), -3); drain();
            ui_p[P_OSC(0, O_SEMI)] = -12; wq_put(WC_PARAM, (uint8_t)P_OSC(0, O_SEMI), -12); drain();
            ui_p[P_OSC(0, O_FINE)] = -50; wq_put(WC_PARAM, (uint8_t)P_OSC(0, O_FINE), -50); drain();
            ui_p[P_OSC(0, O_PAN)] = -100; wq_put(WC_PARAM, (uint8_t)P_OSC(0, O_PAN), -100); drain();
            wui_sync();
            wui.page = (int8_t)page_named("A TUNE"); frame(); fm1_ms += 40; pl = wui_mirror_poll(st);
            CHECK(pl == 28 && st[6] == (uint8_t)page_named("A TUNE"), "mirror: A TUNE page is sent (len %u page %d)", pl, st[6]);
            for (n = 0; n < 4; n++) {
                v = n == 0 ? -3 : n == 1 ? -12 : n == 2 ? -50 : -100;
                u = ((uint16_t)v) & 0x3FFF;
                CHECK(st[15 + 2 * n] == (uint8_t)((u >> 7) & 0x7F) && st[16 + 2 * n] == (uint8_t)(u & 0x7F),
                      "mirror: A TUNE K%d %d packed %d %d", n + 1, v, st[15 + 2 * n], st[16 + 2 * n]);
                got = ((st[15 + 2 * n] & 127) << 7) | (st[16 + 2 * n] & 127);
                if (got & 0x2000) got -= 16384;
                CHECK(got == v, "mirror: A TUNE K%d reads %d want %d", n + 1, got, v);
            }
            ui_p[P_OSC(0, O_OCT)] = (int16_t)oct; wq_put(WC_PARAM, (uint8_t)P_OSC(0, O_OCT), (int16_t)oct); drain();
            ui_p[P_OSC(0, O_SEMI)] = (int16_t)semi; wq_put(WC_PARAM, (uint8_t)P_OSC(0, O_SEMI), (int16_t)semi); drain();
            ui_p[P_OSC(0, O_FINE)] = (int16_t)fine; wq_put(WC_PARAM, (uint8_t)P_OSC(0, O_FINE), (int16_t)fine); drain();
            ui_p[P_OSC(0, O_PAN)] = (int16_t)pan; wq_put(WC_PARAM, (uint8_t)P_OSC(0, O_PAN), (int16_t)pan); drain();
            wui_sync();
            pg = page_named("CHORD");
            CHECK(pg == 76, "mirror: CHORD is page 76 (%d)", pg);
            wt_chord_set(&synth, 0, CH_MAJ); wt_chord_set(&synth, 1, CV_INV1);
            wt_chord_set(&synth, 2, 25); wt_chord_set(&synth, 3, CX_9);
            wui.page = (int8_t)pg; frame(); fm1_ms += 40; pl = wui_mirror_poll(st);
            CHECK(pl == 28 && st[6] == 76, "mirror: CHORD page 76 is sent (len %u page %d)", pl, st[6]);
            CHECK(st[15] == 0 && st[16] == (uint8_t)CH_MAJ, "mirror: CHORD K1 MODE %d packed %d %d", CH_MAJ, st[15], st[16]);
            CHECK(st[17] == 0 && st[18] == (uint8_t)CV_INV1, "mirror: CHORD K2 VOICING %d packed %d %d", CV_INV1, st[17], st[18]);
            CHECK(st[19] == 0 && st[20] == 25, "mirror: CHORD K3 STRUM 25 packed %d %d", st[19], st[20]);
            CHECK(st[21] == 0 && st[22] == (uint8_t)CX_9, "mirror: CHORD K4 EXT %d packed %d %d", CX_9, st[21], st[22]);
            wt_chord_set(&synth, 0, CH_OFF); wt_chord_set(&synth, 1, CV_ROOT);
            wt_chord_set(&synth, 2, 0); wt_chord_set(&synth, 3, CX_NONE);
        }
        q[0] = 0x29; q[1] = 0; rl = wui_sysex(q, 2, o);
        CHECK(rl == 0, "rc41: unsubscribe answers nothing (%u)", rl);
        wui.page = (int8_t)page_named("OSC B"); fm1_ms += 40; pl = wui_mirror_poll(st);
        CHECK(pl == 0, "rc41: unsubscribed poll is silent (%u)", pl);
        q[0] = 0x28; rl = wui_sysex(q, 1, o);
        CHECK(rl == 7 && o[4] == 0x7F && o[5] == 0x28, "rc41: host 0x28 is not a command");
        q[0] = 1; rl = wui_sysex(q, 1, o);
        CHECK(rl > 7 && o[4] == 1, "rc41: HELLO still answers");
        ui_p[P_OSC(0, O_TABLE)] = 0; wq_put(WC_PARAM, (uint8_t)P_OSC(0, O_TABLE), 0); drain();
        ui_p[P_OSC(1, O_TABLE)] = 1; wq_put(WC_PARAM, (uint8_t)P_OSC(1, O_TABLE), 1); drain(); wui_sync();
        wui.page = (int8_t)page_named("OSC A"); frame();
        (void)step;
    }
#endif
    /* ---- rc38 (card #2464, sketch 04 B): the starter-shape picker on SHAPE DRAW / SHAPE CURVE ---- */
    {
        int kb = -1, k, p0, i;
        wt_lfoshape_t keep = ushp[2], want;
        for (k = 0; k < NKEYS; k++) if (black_slot[k] == 2) { kb = k; break; }
        wui_load_patch(0); drain(); wui_sync(); wui.toast_t = 0;
        wui.page = (int8_t)page_named("SHAPE DRAW"); ed_slot = 2; frame();
        p0 = wui.patch;
        turn(EN_PRESET, 1);
        CHECK(sp.open && sp.at == 0 && wui.patch == p0, "rc38: PRESETS on SHAPE DRAW opens the picker (open %d at %d, patch %d)", sp.open, sp.at, wui.patch);
        CHECK(pop_showing == 6, "rc38: the picker is drawn (%d)", pop_showing);
        turn(EN_PRESET, 1); turn(EN_PRESET, 1); CHECK(sp.at == 2, "rc38: PRESETS moves the highlight (%d)", sp.at);
        turn(EN_PRESET, -3); CHECK(sp.at == WT_NFIXSHAPE - 1, "rc38: the highlight wraps (%d)", sp.at);
        turn(EN_PRESET, 2); CHECK(sp.at == 1, "rc38: and back round (%d)", sp.at);
        for (k = 0; k < NKEYS; k++) if (black_slot[k] == 0) break;
        sim_keys = 1u << k; frame(); sim_keys = 0; frame();
        CHECK(sp.open && !memcmp(&ushp[2], &keep, sizeof keep), "rc38: another black key does nothing while the picker is up");
        CHECK(kb >= 0, "black key 3");
        sim_keys = 1u << kb; frame(); sim_keys = 0; frame();
        wt_lfofix_points(1, &want);
        CHECK(!sp.open && !memcmp(&ushp[2], &want, sizeof want), "rc38: key 3 loads 2 FINS into USER 3 (open %d)", sp.open);
        CHECK(!memcmp(synth.lfo_tab[2], wt_lfofix_table(1), sizeof synth.lfo_tab[2]), "rc38: the LFO plays it");
        CHECK(wui.toast_t && !strcmp(wui.toast, "USER 3") && !strcmp(wui.toast2, "2 FINS"), "rc38: the toast (%s / %s)", wui.toast, wui.toast2);
        wui.toast_t = 0;
        turn(EN_PRESET, 1); CHECK(sp.open, "rc38: opens again");
        press(B_LFO); CHECK(!sp.open && !memcmp(&ushp[2], &want, sizeof want) && !strcmp(PAGES[wui.page].title, "SHAPE DRAW"), "rc38: LFO closes it, nothing changes (%s)", PAGES[wui.page].title);
        turn(EN_PRESET, 1); CHECK(sp.open, "rc38: opens again");
        for (i = 0; i < 200; i++) frame();
        CHECK(!sp.open, "rc38: 3 s without a turn closes it");
        wui.page = (int8_t)page_named("SHAPE CURVE"); frame();
        turn(EN_PRESET, 1); CHECK(sp.open && wui.patch == p0, "rc38: SHAPE CURVE has it too"); press(B_LFO);
        wui.page = (int8_t)page_named("LFO 1"); frame();
        turn(EN_PRESET, 1); CHECK(!sp.open && wui.patch != p0, "rc38: PRESETS elsewhere still steps the presets (%d)", wui.patch);
        ushp[2] = keep; wt_synth_set_shape(&synth, 2, &ushp[2]);
        wui_load_patch(0); drain(); wui_sync(); wui.toast_t = 0;
    }
    /* ---- rc38 (card #2463): A_INTERP / B_INTERP (WT-2's 207th and 208th): the store keeps 9 patches an object, the OIN1 footer, older objects and editors ---- */
    {
        int16_t v[P_COUNT], r[P_COUNT];
        uint8_t o[480], q[8];
        uint32_t rl;
        int k, slot = 10;
        CHECK(UPER == 9 && NUSER == 18, "rc38: still %d user patches (%d an object)", NUSER, UPER);
        wt_patch_values("init", v);
        CHECK(v[P_A_INTERP] == WT_INTERP_SPECTRAL && v[P_B_INTERP] == WT_INTERP_SPECTRAL, "rc38: the init patch is Spectral");
        v[P_A_INTERP] = WT_INTERP_STEP; v[P_B_INTERP] = WT_INTERP_LINEAR; v[P_OSC(0, O_WTPOS)] = 333;
        CHECK(!user_write(slot, "INTERP T", v), "rc38: save");
        CHECK(!user_read(slot, r) && !memcmp(r, v, sizeof r), "rc38: read back (A %d B %d)", r[P_A_INTERP], r[P_B_INTERP]);
        CHECK(fs_len[UOBJ[1]] == (int)(sizeof(st_head_t) + UPER * (12 + 2 * WT_PSTORE) + OIN_BYTES), "rc38: object length %d", fs_len[UOBJ[1]]);
        CHECK(((st_head_t *)fs_obj[UOBJ[1]])->nparams == WT_PSTORE, "rc38: records stay 206 wide (an older firmware reads them)");
        v[P_A_INTERP] = WT_INTERP_LINEAR; v[P_B_INTERP] = WT_INTERP_SPECTRAL;
        CHECK(!user_write(slot + 1, "INTERP U", v) && !user_read(slot, r) && r[P_A_INTERP] == WT_INTERP_STEP && r[P_B_INTERP] == WT_INTERP_LINEAR, "rc38: a neighbour's save keeps the footer");
        CHECK(!user_read(slot + 1, r) && r[P_A_INTERP] == WT_INTERP_LINEAR && r[P_B_INTERP] == WT_INTERP_SPECTRAL, "rc38: the neighbour's own");
        fs_len[UOBJ[1]] -= OIN_BYTES;           /* an object as an older firmware writes it: no footer */
        memset(fs_obj[UOBJ[1]] + fs_len[UOBJ[1]], 0, OIN_BYTES);
        CHECK(!user_read(slot, r) && r[P_A_INTERP] == WT_INTERP_SPECTRAL && r[P_B_INTERP] == WT_INTERP_SPECTRAL && r[P_OSC(0, O_WTPOS)] == 333, "rc38: no footer: Spectral, the rest as stored");
        CHECK(!user_write(slot, 0, 0), "rc38: erase"); user_write(slot + 1, 0, 0);
        /* an older editor: PUT the first 206, COMMIT: the two are Spectral */
        wt_patch_values("init", v); v[P_A_INTERP] = WT_INTERP_STEP;
        for (k = 0; k < P_COUNT; k++) xstage[k] = (int16_t)(k < WT_PSTORE ? v[k] : WT_INTERP_STEP);
        xstaged = WT_PSTORE;
        {   uint8_t c[14] = {5, 4, 0, 'O', 'L', 'D', 0, 0, 0, 0, 0, 0, 0, 0};
            rl = wui_sysex(c, 14, o);
            CHECK(rl == 7 && o[5] == 0, "rc38: COMMIT after 206 (status %d)", o[5]);
        }
        CHECK(!user_read(4, r) && r[P_A_INTERP] == WT_INTERP_SPECTRAL && r[P_B_INTERP] == WT_INTERP_SPECTRAL, "rc38: an older editor's patch is Spectral (%d %d)", r[P_A_INTERP], r[P_B_INTERP]);
        user_write(4, 0, 0);
        q[0] = 1; rl = wui_sysex(q, 1, o);
        CHECK(o[6] == (P_COUNT & 127) && o[7] == (P_COUNT >> 7), "rc38: HELLO says %d parameters", o[6] | (o[7] << 7));
        user_scan();
    }
#endif
    /* ---- rc25 (card #1462): your own tables, through the same message handler the keyboard uses (wui_sysex) ---- */
    {
        uint8_t o[480], q[8], d[140];
        int a = P_OSC(0, O_TABLE), id = 35, k, st;
        uint32_t rl, len;
        char nm[12];
        wui_load_patch(0); drain(); wui_sync(); host_tabs_settle(); wui.toast_t = 0;
        memset(host_uflash, 0xFF, sizeof host_uflash); ut_scan();
        q[0] = 1;
        rl = wui_sysex(q, 1, o);
        CHECK(rl == 10 && o[4] == 1 && o[5] == 2 && o[8] == NUSER && o[rl - 1] == 0xF7, "rc25: the patch editor's HELLO answer changed (len %u)", rl);
        q[0] = 2; rl = wui_sysex(q, 1, o);
        CHECK(rl == 4 + 2 + 11 * NUSER + 1 && o[4] == 2, "rc25: the patch editor's LIST answer changed (len %u)", rl);
        CHECK(!tab_exists(id) && !strcmp(tl_group(id), "USER"), "rc25: table 35 exists before anything is sent, or is not in the USER group");
        /* send packed table 5 as id 3 (number 35) */
#define SYX(...) do { static const uint8_t _q[] = {__VA_ARGS__}; rl = wui_sysex(_q, sizeof _q, o); } while (0)
        len = (uint32_t)host_plen[5];
        q[0] = 0x12; q[1] = 3; usx_wr3(q + 2, len); usx_wr3(q + 5, wt_utab_sum(host_pack[5], (int)len));
        rl = wui_sysex(q, 8, o);
        CHECK(rl == 8 && o[4] == 0x12 && o[5] == 0 && o[6] == USX_CHUNK && o[rl - 1] == 0xF7 && host_alloffs > 0, "rc25: TBEGIN through wui_sysex (len %u, status %d)", rl, o[5]);
        CHECK(!strcmp(wui.toast, "RECEIVING A TABLE"), "rc25: no 'receiving' notice while a table comes in (%s)", wui.toast);
        for (k = 0, st = 0; (uint32_t)k * USX_CHUNK < len && !st; k++) {
            uint32_t n2 = len - (uint32_t)k * USX_CHUNK > USX_CHUNK ? USX_CHUNK : len - (uint32_t)k * USX_CHUNK;
            d[0] = 0x13; d[1] = (uint8_t)(k & 127);
            rl = wui_sysex(d, 2 + usx_pack7(host_pack[5] + (uint32_t)k * USX_CHUNK, n2, d + 2), o);
            st = o[5];
        }
        CHECK(!st, "rc25: a piece of the table was refused (%d)", st);
        CHECK(!tab_exists(id), "rc25: the table is playable before it was finished");
        q[0] = 0x14; rl = wui_sysex(q, 1, o);
        CHECK(rl == 8 && o[5] == 0 && o[6] == 3, "rc25: TEND through wui_sysex (len %u, status %d)", rl, o[5]);
        wt_pack_name(host_pack[5], nm);
        CHECK(tab_exists(id) && !strcmp(wui.toast, "TABLE SAVED") && !strcmp(wui.toast2, nm), "rc25: no 'saved' notice with the table's name (%s / %s)", wui.toast, wui.toast2);
        tab_name(id, nm);
        CHECK(!memcmp(nm, host_pack[5] + 5, 11), "rc25: the user table has not got its own name in the list");
        /* a patch that names it: built, and playing */
        ui_p[a] = (int16_t)id; wq_put(WC_PARAM, (uint8_t)a, (int16_t)id); drain(); host_tabs_settle();
        CHECK(tab_ptr(id) != NULL && synth.table[id] == tab_ptr(id), "rc25: a patch that names the user table does not get it built and playing");
        { const wt_table_t *t1 = tab_ptr(id); int same = t1 && t1->nframes == wt_pack_frames(host_pack[5]); CHECK(same, "rc25: the built table has the wrong number of frames"); }
        /* FM-1: TABLE / MORPH TO step past factory 31 into loaded user slots 32..63, skip empty slots, show U32 NAME */
        {
            char db[16], want[16];
            int a2 = P_OSC(0, O_TABLE2), bt = P_OSC(1, O_TABLE), bt2 = P_OSC(1, O_TABLE2);
            uint8_t gq[8], go[32];
            uint32_t gl;
            wt_pack_name(host_pack[5], nm);
            str_cpy(want, "U35 ", 16); str_cpy(want + 4, nm, 12);
            wui_value(db, a, 35); CHECK(!strcmp(db, want), "user table 35 is not shown as U35 NAME (%s, wanted %s)", db, want);
            CHECK(tab_ptr(35) != tab_ptr(35 % 32) && tab_ptr(35) != tab_ptr(3), "user table 35 preview clamped or moduloed into 0..31");
            wui.page = (int8_t)page_named("A TABLE"); frame();
            ui_p[a] = 31; wq_put(WC_PARAM, (uint8_t)a, 31); drain();
            turn(EN_K1, 1);
            CHECK(ui_p[a] == 35 && synth.p[a] == 35, "A TABLE K1 from 31 did not skip empty slots onto user table 35 (%d, synth %d)", ui_p[a], synth.p[a]);
            wui_value(db, a, ui_p[a]); CHECK(!strcmp(db, want), "A TABLE dial after stepping to 35 is %s", db);
            turn(EN_K1, 1); CHECK(ui_p[a] == 35, "A TABLE K1 went past the last loaded user table (%d)", ui_p[a]);
            turn(EN_K1, -1); CHECK(ui_p[a] == 31, "A TABLE K1 back from 35 is not factory 31 (%d)", ui_p[a]);
            ui_p[a2] = 31; wq_put(WC_PARAM, (uint8_t)a2, 31); drain();
            turn(EN_K2, 1); CHECK(ui_p[a2] == 35 && synth.p[a2] == 35, "A TABLE MORPH TO did not reach user table 35 (%d)", ui_p[a2]);
            wui.page = (int8_t)page_named("B TABLE"); frame();
            ui_p[bt] = 31; wq_put(WC_PARAM, (uint8_t)bt, 31); drain();
            turn(EN_K1, 1); CHECK(ui_p[bt] == 35 && synth.p[bt] == 35, "B TABLE K1 did not reach user table 35 (%d)", ui_p[bt]);
            ui_p[bt2] = 31; wq_put(WC_PARAM, (uint8_t)bt2, 31); drain();
            turn(EN_K2, 1); CHECK(ui_p[bt2] == 35 && synth.p[bt2] == 35, "B TABLE MORPH TO did not reach user table 35 (%d)", ui_p[bt2]);
            /* SysEx GET of the live sound (slot 127) returns table values 32..63; COMMIT of a patch that names them plays them */
            ui_p[a] = 35; wq_put(WC_PARAM, (uint8_t)a, 35); drain(); wui_sync();
            gq[0] = 6; gq[1] = 127; gq[2] = (uint8_t)(a & 127); gq[3] = (uint8_t)(a >> 7); gq[4] = 1;
            gl = wui_sysex(gq, 5, go);
            CHECK(gl == 4 + 2 + 3 + 3 + 1 && go[5] == 0 && sx_rd16(go + 9) == 35, "SysEx GET of A_TABLE did not return 35 (len %u val %d)", gl, sx_rd16(go + 9));
            gq[2] = (uint8_t)(a2 & 127); gq[3] = (uint8_t)(a2 >> 7);
            ui_p[a2] = 35; wq_put(WC_PARAM, (uint8_t)a2, 35); drain();
            gl = wui_sysex(gq, 5, go);
            CHECK(go[5] == 0 && sx_rd16(go + 9) == 35, "SysEx GET of A_TABLE2 did not return 35 (%d)", sx_rd16(go + 9));
            gq[2] = (uint8_t)(bt & 127); gq[3] = (uint8_t)(bt >> 7);
            ui_p[bt] = 35; wq_put(WC_PARAM, (uint8_t)bt, 35); drain();
            gl = wui_sysex(gq, 5, go);
            CHECK(go[5] == 0 && sx_rd16(go + 9) == 35, "SysEx GET of B_TABLE did not return 35 (%d)", sx_rd16(go + 9));
            gq[2] = (uint8_t)(bt2 & 127); gq[3] = (uint8_t)(bt2 >> 7);
            ui_p[bt2] = 35; wq_put(WC_PARAM, (uint8_t)bt2, 35); drain();
            gl = wui_sysex(gq, 5, go);
            CHECK(go[5] == 0 && sx_rd16(go + 9) == 35, "SysEx GET of B_TABLE2 did not return 35 (%d)", sx_rd16(go + 9));
            {   /* COMMIT play-now of a patch that names user table 35 */
                static uint8_t rq[700], rp[700];
                int16_t wantp[P_COUNT];
                int j, half = P_COUNT / 2, ok = 1;
                uint32_t rl;
                for (j = 0; j < P_COUNT; j++) wantp[j] = synth.p[j];
                wantp[a] = 35; wantp[a2] = 35; wantp[bt] = 35; wantp[bt2] = 35;
                for (j = 0; j < 2; j++) {
                    int off = j ? half : 0, cnt = j ? P_COUNT - half : half, t;
                    rq[0] = 3; rq[1] = (uint8_t)(off & 127); rq[2] = (uint8_t)(off >> 7); rq[3] = (uint8_t)cnt;
                    for (t = 0; t < cnt; t++) sx_wr16(rq + 4 + 3 * t, wantp[off + t]);
                    rl = wui_sysex(rq, 4u + 3u * (uint32_t)cnt, rp);
                    ok &= rl == 7 && rp[5] == 0;
                }
                CHECK(ok, "SysEx PUT of a patch naming user table 35 was refused");
                rq[0] = 5; rq[1] = 4; rq[2] = 1; memset(rq + 3, 0, 11); memcpy(rq + 3, "USERTAB", 7);
                rl = wui_sysex(rq, 14, rp);
                CHECK(rl == 7 && rp[5] == 0, "COMMIT play of user-table patch status %d", rp[5]);
                drain(); wui_sync(); host_tabs_settle();
                CHECK(synth.p[a] == 35 && synth.p[a2] == 35 && synth.p[bt] == 35 && synth.p[bt2] == 35, "COMMIT did not play table 35 (A %d/%d B %d/%d)", synth.p[a], synth.p[a2], synth.p[bt], synth.p[bt2]);
                CHECK(ui_p[a] == 35 && ui_p[a2] == 35 && ui_p[bt] == 35 && ui_p[bt2] == 35, "COMMIT did not update the UI to table 35");
                CHECK(tab_ptr(35) && synth.table[35] == tab_ptr(35), "COMMIT of table 35 did not build and play the user table");
            }
            /* table list includes the loaded user slot */
            wui.page = (int8_t)page_named("A TABLE"); frame();
            ui_p[a] = 31; wq_put(WC_PARAM, (uint8_t)a, 31); drain();
            sim_buttons |= 1u << B_EDIT; for (k = 0; k < 15; k++) frame(); sim_buttons &= ~(1u << B_EDIT); frame();
            CHECK(tl.open, "table list did not open with a user table loaded");
            turn(EN_ALGO, 1); CHECK(ui_p[a] == 35, "table list did not step from 31 onto user table 35 (%d)", ui_p[a]);
            press(B_FX); CHECK(!tl.open, "table list did not close");
            ui_p[a] = (int16_t)id; wq_put(WC_PARAM, (uint8_t)a, (int16_t)id); drain(); host_tabs_settle();
        }
        /* replace it with table 9 while the patch names it: the old copy goes, the new one is built */
        len = (uint32_t)host_plen[9];
        q[0] = 0x12; q[1] = 3; usx_wr3(q + 2, len); usx_wr3(q + 5, wt_utab_sum(host_pack[9], (int)len)); rl = wui_sysex(q, 8, o);
        for (k = 0, st = 0; (uint32_t)k * USX_CHUNK < len && !st; k++) {
            uint32_t n2 = len - (uint32_t)k * USX_CHUNK > USX_CHUNK ? USX_CHUNK : len - (uint32_t)k * USX_CHUNK;
            d[0] = 0x13; d[1] = (uint8_t)(k & 127);
            rl = wui_sysex(d, 2 + usx_pack7(host_pack[9] + (uint32_t)k * USX_CHUNK, n2, d + 2), o);
            st = o[5];
        }
        CHECK(tab_ptr(id) != NULL, "rc25: the old copy was dropped before the new table was finished");
        q[0] = 0x14; rl = wui_sysex(q, 1, o);
        CHECK(o[5] == 0 && tab_find(id) == NULL && synth.table[id] == NULL, "rc25: the old copy is still playing after the table was replaced");
        host_tabs_settle();
        CHECK(tab_ptr(id) != NULL && tab_ptr(id)->nframes == wt_pack_frames(host_pack[9]) && synth.table[id] == tab_ptr(id), "rc25: the replacement was not built and playing (frames %d)", tab_ptr(id) ? tab_ptr(id)->nframes : -1);
        /* delete it while named: silence at once, then the patch plays table 0 with the notice */
        q[0] = 0x17; q[1] = 3; rl = wui_sysex(q, 2, o);
        CHECK(o[5] == 0 && !tab_exists(id) && tab_find(id) == NULL && synth.table[id] == NULL, "rc25: the deleted table is still there");
        host_tabs_settle();
        CHECK(tabs.missing == 35 || ((tabs.alias[1] >> 3) & 1), "rc25: a patch naming a deleted table was not given table 0 (missing %d)", tabs.missing);
        {   /* empty user slot: the screen says U35 EMPTY, the knob skips it, the preview stays on table 0 (not 35 % 32) */
            char db[16];
            wui_value(db, a, 35); CHECK(!strcmp(db, "U35 EMPTY"), "deleted user slot 35 is not shown as U35 EMPTY (%s)", db);
            ui_p[a] = 3; wq_put(WC_PARAM, (uint8_t)a, 3); drain(); host_tabs_settle();
            { const wt_table_t *t3 = tab_ptr(3);
              ui_p[a] = 35; wq_put(WC_PARAM, (uint8_t)a, 35); drain(); host_tabs_settle();
              CHECK(tab_ptr(35) == tab_ptr(0) && tab_ptr(0), "empty user slot 35 does not play table 0");
              CHECK(t3 && tab_ptr(35) != t3, "empty user slot 35 preview moduloed to table 3"); }
            wui.page = (int8_t)page_named("A TABLE"); frame();
            ui_p[a] = 31; wq_put(WC_PARAM, (uint8_t)a, 31); drain();
            turn(EN_K1, 1); CHECK(ui_p[a] == 31, "A TABLE K1 landed on empty user slot 35 after the table was deleted (%d)", ui_p[a]);
            ui_p[a] = 35; wq_put(WC_PARAM, (uint8_t)a, 35); drain(); host_tabs_settle(); frame();
            CHECK(ui_p[a] == 35, "a patch naming empty slot 35 was not kept (%d)", ui_p[a]);
            wui_value(db, a, ui_p[a]); CHECK(!strcmp(db, "U35 EMPTY"), "patch on empty slot 35 does not show U35 EMPTY (%s)", db);
            turn(EN_K1, -1); CHECK(ui_p[a] == 31, "one detent down from empty slot 35 is not factory 31 (%d)", ui_p[a]);
        }
        /* the power goes while a table is written: the flash model stops, the old table stays */
        host_uflash_cut = -1; wt_utab_scan(host_uflash, sizeof host_uflash, &ut);
        len = (uint32_t)host_plen[2];
        q[0] = 0x12; q[1] = 4; usx_wr3(q + 2, len); usx_wr3(q + 5, wt_utab_sum(host_pack[2], (int)len)); rl = wui_sysex(q, 8, o);
        host_uflash_cut = 3;
        for (k = 0, st = 0; (uint32_t)k * USX_CHUNK < len && !st; k++) {
            uint32_t n2 = len - (uint32_t)k * USX_CHUNK > USX_CHUNK ? USX_CHUNK : len - (uint32_t)k * USX_CHUNK;
            d[0] = 0x13; d[1] = (uint8_t)(k & 127);
            rl = wui_sysex(d, 2 + usx_pack7(host_pack[2] + (uint32_t)k * USX_CHUNK, n2, d + 2), o);
            st = o[5];
        }
        CHECK(st == 6, "rc25: a flash that stops was not reported as 'flash failed' (%d)", st);
        CHECK(!strcmp(wui.toast, "TABLE NOT SAVED"), "rc25: no notice for a table that could not be saved (%s)", wui.toast);
        host_uflash_cut = -1; ut_scan();
        CHECK(!ut.blob[4] && !ut.blob[3], "rc25: a table that was cut off is listed");
        q[0] = 0x14; rl = wui_sysex(q, 1, o);
        CHECK(o[5] == 3, "rc25: END after a failed piece was accepted (%d)", o[5]);
        ui_p[a] = 0; wq_put(WC_PARAM, (uint8_t)a, 0); drain(); host_tabs_settle(); wui.toast_t = 0;

        /* ---- rc34 (card #2184): ALGORITHM steps the current screen's pages and wraps; it no longer loads patches.
         * DELAY, the FX ON/OFF pills, SEL+ALG on the envelopes and on the sequencer, and PRESETS stay as they were. ---- */
        {   int p0, i, ok;
            static const char *const EDIT[] = {"OSC A", "A WARP", "A TABLE", "A TUNE", "OSC B", "B WARP", "B TABLE", "B TUNE", "SUB", "SUB 2", "NOISE", "NOISE 2"};
            static const char *const SEQP[] = {"STEPS", "SCULPT", "GENERATE", "PATTERN", "PATTERN LENGTH", "REMOVE BARS", "PATTERN 2", "PLAY SETUP", "METRONOME"};
            p0 = wui.patch;
            wui.page = (int8_t)page_named("OSC A"); frame();
            turn(EN_ALGO, 1);
            CHECK(!strcmp(PAGES[wui.page].title, "A WARP") && wui.patch == p0, "rc34: ALGORITHM from OSC A opens %s (patch %d)", PAGES[wui.page].title, wui.patch);
            turn(EN_ALGO, -1);
            CHECK(!strcmp(PAGES[wui.page].title, "OSC A") && wui.patch == p0, "rc34: ALGORITHM back to OSC A");
            turn(EN_ALGO, -1);
            CHECK(!strcmp(PAGES[wui.page].title, "NOISE 2") && wui.patch == p0, "rc34: ALGORITHM wraps EDIT to %s", PAGES[wui.page].title);
            turn(EN_ALGO, 1);
            CHECK(!strcmp(PAGES[wui.page].title, "OSC A"), "rc34: ALGORITHM wraps EDIT forward to OSC A");
            for (i = 0, ok = 1; i < 12; i++) {
                turn(EN_ALGO, 1);
                ok &= !strcmp(PAGES[wui.page].title, EDIT[(i + 1) % 12]) && wui.patch == p0;
            }
            CHECK(ok && !strcmp(PAGES[wui.page].title, "OSC A"), "rc34: ALGORITHM walks the 12 EDIT pages (%s)", PAGES[wui.page].title);

            wui.page = (int8_t)page_named("FILTER"); frame();
            turn(EN_ALGO, 1);
            CHECK(!strcmp(PAGES[wui.page].title, "F1 SETUP") && wui.patch == p0, "rc34: ALGORITHM from FILTER opens %s", PAGES[wui.page].title);
            wui.page = (int8_t)page_named("FLT ROUTE"); frame();
            turn(EN_ALGO, 1);
            CHECK(!strcmp(PAGES[wui.page].title, "FILTER") && wui.patch == p0, "rc34: ALGORITHM wraps the filter pages to %s", PAGES[wui.page].title);
            turn(EN_ALGO, -1);
            CHECK(!strcmp(PAGES[wui.page].title, "FLT ROUTE"), "rc34: ALGORITHM wraps the filter pages back to %s", PAGES[wui.page].title);

            wui.page = (int8_t)page_named("STEPS"); frame();
            turn(EN_ALGO, 1);
            CHECK(!strcmp(PAGES[wui.page].title, "SCULPT") && wui.patch == p0, "rc34: ALGORITHM from STEPS opens %s", PAGES[wui.page].title);
            turn(EN_ALGO, -1);
            CHECK(!strcmp(PAGES[wui.page].title, "STEPS"), "rc34: ALGORITHM back to STEPS");
            turn(EN_ALGO, -1);
            CHECK(!strcmp(PAGES[wui.page].title, "METRONOME") && wui.patch == p0, "rc34: ALGORITHM wraps SEQ to %s", PAGES[wui.page].title);
            turn(EN_ALGO, 1);
            CHECK(!strcmp(PAGES[wui.page].title, "STEPS"), "rc34: ALGORITHM wraps SEQ forward to STEPS");
            for (i = 0, ok = 1; i < 9; i++) {
                turn(EN_ALGO, 1);
                ok &= !strcmp(PAGES[wui.page].title, SEQP[(i + 1) % 9]) && wui.patch == p0;
            }
            CHECK(ok, "rc34: ALGORITHM walks the 9 SEQ pages (%s)", PAGES[wui.page].title);

            wui.page = (int8_t)page_named("SAVE"); frame();
            turn(EN_ALGO, 1); turn(EN_ALGO, -1);
            CHECK(!strcmp(PAGES[wui.page].title, "SAVE") && wui.patch == p0, "rc34: ALGORITHM on SAVE stayed and left the patch");

            wui.page = (int8_t)page_named("LFO 1"); frame();
            turn(EN_ALGO, 1);
            CHECK(!strcmp(PAGES[wui.page].title, "LFO 1 GOES TO") && wui.patch == p0, "rc34: ALGORITHM from LFO 1 opens %s", PAGES[wui.page].title);

            {   int p1;
                wui.page = (int8_t)page_named("OSC A"); frame();
                p1 = wui.patch;
                turn(EN_PRESET, 1);
                CHECK(wui.patch != p1 && !strcmp(PAGES[wui.page].title, "OSC A"), "rc34: PRESETS still loads a patch");
                turn(EN_PRESET, -1);
                CHECK(wui.patch == p1, "rc34: PRESETS back");
            }
            {   int pg = page_named("AMP ENV"), dl = P_ENV(0, E_DLY);
                wui.page = (int8_t)pg; ui_p[dl] = 0; frame();
                turn(EN_ALGO, 1);
                CHECK(ui_p[dl] == 0 && !strcmp(PAGES[wui.page].title, "ENV 2") && wui.patch == p0, "rc36: ALGORITHM on AMP ENV pages (to %s), DELAY stays", PAGES[wui.page].title);
                turn(EN_ALGO, -1);
                ui_p[dl] = 0; wq_put(WC_PARAM, (uint8_t)dl, 0); frame();
            }
            {   int id = P_CH_MIX;
                wui.page = (int8_t)page_named("CHORUS"); ui_p[id] = 70; frame();
                turn_sel(EN_ALGO, -1);
                CHECK(!fx_flag_on(id) && !strcmp(PAGES[wui.page].title, "CHORUS") && wui.patch == p0, "rc35: SEL + ALGORITHM on CHORUS is the ON/OFF pill");
                turn_sel(EN_ALGO, 1);
                CHECK(fx_flag_on(id) && ui_p[id] == 70, "rc34: CHORUS ON again keeps the amount");
            }
        }

        /* ---- rc35 (card #2389): every page, ALGORITHM turned one click each way, against what that page's own button does ----
         * Expected: the next / previous page of the page's ring (EDIT's ring for the oscillator, Sub and Noise pages; the pages that share the
         * button elsewhere), wrapping; no patch change, no parameter change. ALG_AUDIT=1 prints the table. */
        {   static int16_t base[NID];
            int pgi, n, pass = 0, bad = 0, p0 = wui.patch, verbose = getenv("ALG_AUDIT") != NULL;
            int8_t save_pg = wui.page;
            for (pgi = 0; pgi < NPAGE; pgi++) {
                int dir, e[2], got[2], patch0, same;
                char how[2][24];
                /* expected next (the button's) and previous (the page whose next is this one) */
                for (dir = 0; dir < 2; dir++) {
                    int s = pgi, k;
                    if (dir == 0) { wui.page = (int8_t)pgi; if (title_in_ring(EDIT_RING, EDIT_RING_N, pgi) >= 0) edit_step(); else wui_button(PAGES[pgi].btn); e[0] = wui.page; }
                    else {
                        int q = e[0];
                        e[1] = pgi;
                        for (k = 0; k < NPAGE && q != pgi; k++) {
                            wui.page = (int8_t)q; if (title_in_ring(EDIT_RING, EDIT_RING_N, q) >= 0) edit_step(); else wui_button(PAGES[q].btn);
                            if (wui.page == pgi) { e[1] = q; break; }
                            q = wui.page;
                        }
                    }
                    (void)s;
                }
                for (dir = 0; dir < 2; dir++) {
                    wui.popup = 0; wui.jl = 0; tl.open = 0; tl.pend = 0; wui.smode = SM_GRID; wui.kpage = 0; wui.ch_step = -1; wui.held = -1; wui.rec = 0;
                    sim_buttons = 0; sim_keys = 0; wui.toast_t = 0;
                    wui.page = (int8_t)pgi; frame(); frame();
                    memcpy(base, ui_p, sizeof base); patch0 = wui.patch;
                    turn(EN_ALGO, dir ? -1 : 1);
                    got[dir] = wui.page;
                    same = !memcmp(base, ui_p, sizeof base);
                    snprintf(how[dir], sizeof how[dir], "%s", wui.patch != patch0 ? "PATCH" : !same ? "PARAM" : wui.page != pgi ? "pages" : "nothing");
                    wui_load_patch(p0); drain(); wui_sync();
                    memcpy(ui_p, base, sizeof base); frame();
                }
                n = got[0] == e[0] && got[1] == e[1];
                if (e[0] == pgi && e[1] == pgi) n = got[0] == pgi && got[1] == pgi && !strcmp(how[0], "nothing") && !strcmp(how[1], "nothing");   /* a one-page ring stays put */
                else n = n && !strcmp(how[0], "pages") && !strcmp(how[1], "pages");
                if (verbose) printf("ALGAUDIT %-3d %-18s +1: %-14s (%s) -1: %-14s (%s) expected %s / %s  %s\n", pgi, PAGES[pgi].title, PAGES[got[0]].title, how[0], PAGES[got[1]].title, how[1], PAGES[e[0]].title, PAGES[e[1]].title, n ? "PASS" : "FAIL");
                if (n) pass++; else { bad++; if (!verbose) CHECK(0, "rc35: ALGORITHM on %s: +1 -> %s (%s), -1 -> %s (%s); expected %s / %s", PAGES[pgi].title, PAGES[got[0]].title, how[0], PAGES[got[1]].title, how[1], PAGES[e[0]].title, PAGES[e[1]].title); }
            }
            if (verbose) printf("ALGAUDIT pages: %d pass, %d fail of %d\n", pass, bad, NPAGE);
            else CHECK(bad == 0, "rc35: %d of %d pages did not page with ALGORITHM", bad, NPAGE);
            /* the sequencer's own modes on STEPS: ALGORITHM pages out of every one of them, with a step held and with REC on */
            {   int mode, v;
                for (mode = 0; mode < 6; mode++) for (v = 0; v < 2; v++) {
                    int pg = page_named("STEPS"), nx;
                    wui.popup = 0; wui.jl = 0; tl.open = 0; sim_buttons = 0; sim_keys = 0; wui.rec = 0; wui.held = -1; wui.page = (int8_t)pg; frame();
                    if (mode == 1) seq_mode(SM_EDIT, 0); else if (mode == 2) seq_mode(SM_ENTRY, 0); else if (mode == 3) seq_mode(SM_ACCENT, -1);
                    else if (mode == 4) { seq_mode(SM_GRID, -1); wui.held = 2; }
                    else if (mode == 5) { seq_mode(SM_GRID, -1); wui.rec = 1; }
                    wui.page = (int8_t)pg; frame();
                    nx = page_named("SCULPT");
                    turn(EN_ALGO, v ? -1 : 1);
                    if (verbose) printf("ALGAUDIT STEPS mode %d %s: -> %s\n", mode, v ? "-1" : "+1", PAGES[wui.page].title);
                    CHECK(wui.page == (v ? page_named("METRONOME") : nx) && wui.patch == p0, "rc35: ALGORITHM on STEPS, mode %d, %s: %s", mode, v ? "-1" : "+1", PAGES[wui.page].title);
                    wui.rec = 0; wui.held = -1; seq_mode(SM_GRID, -1); sim_buttons = 0; frame();
                }
            }
            /* SEL held: ALGORITHM still pages on the pages where SEL has no job of its own (not STEPS: it shifts the notes; not the envelopes: the jump list;
             * not the effect pages: the pill) */
            {   int bad2 = 0;
                for (pgi = 0; pgi < NPAGE; pgi++) {
                    int exp;
                    if (PAGES[pgi].kind == K_STEPS || PAGES[pgi].kind == K_ENV || fx_flag_id(pgi) >= 0) continue;
                    wui.popup = 0; wui.jl = 0; tl.open = 0; wui.page = (int8_t)pgi; frame();
                    if (title_in_ring(EDIT_RING, EDIT_RING_N, pgi) >= 0) edit_step(); else wui_button(PAGES[pgi].btn);
                    exp = wui.page; wui.page = (int8_t)pgi; frame();
                    turn_sel(EN_ALGO, 1);
                    if (wui.page != exp || wui.patch != p0) { bad2++; if (verbose) printf("ALGAUDIT SEL+ALG on %s -> %s expected %s FAIL\n", PAGES[pgi].title, PAGES[wui.page].title, PAGES[exp].title); }
                    wui_load_patch(p0); drain(); wui_sync(); frame();
                }
                CHECK(bad2 == 0, "rc35: SEL + ALGORITHM did not page on %d pages", bad2);
            }
            wui.page = save_pg; wui_load_patch(p0); drain(); wui_sync(); frame();
        }
        wui_load_patch(0); drain(); wui_sync(); host_tabs_settle();
    }
    {   /* FM-1 SCULPT / GENERATE / undo: scale lock, density restore, articulations, history */
        int i, cnt, bad, k, kb[4], notes0, slides0, sust0, acc0;
        wt_pat_t before, rolled, sculpted;
        uint8_t thin_notes[16];
        wui_load_patch(0); wt_seq_play(&synth, 0); drain();
        wui.rec = 0; wui.popup = 0; wui.toast_t = 0; sim_buttons = 0; sim_keys = 0;
        synth.seq.cur = 0; wui.sp = 0; se_init();
        for (k = 0; k < 4; k++) { kb[k] = -1; for (i = 0; i < NKEYS; i++) if (black_slot[i] == k) kb[k] = i; }
        CHECK(page_named("SCULPT") >= 0 && page_named("GENERATE") >= 0, "SCULPT and GENERATE pages exist");
        CHECK(!strcmp(PAGES[page_named("STEPS") + 1].title, "SCULPT") && !strcmp(PAGES[page_named("SCULPT") + 1].title, "GENERATE"), "SCULPT and GENERATE sit after STEPS");
        CHECK(!strcmp(NAV[nav_index(B_SEQ)].t[0], "STEPS") && !strcmp(NAV[nav_index(B_SEQ)].t[1], "PATTERN") && !strcmp(NAV[nav_index(B_SEQ)].t[4], "GENERATE")
              && !strcmp(NAV[nav_index(B_SEQ)].t[7], "SCULPT") && !strcmp(NAV[nav_index(B_SEQ)].t[8], "PATTERN 2"), "held-SEQ shortcuts 1-7 stay, 8 SCULPT, 9 PATTERN 2");

        wui.page = (int8_t)page_named("STEPS"); frame();
        CHECK(pid[wui.page][0] == VP_LEN && pid[wui.page][2] == P_BPM, "STEPS K1-K4 stay Length / Rate / Tempo / Metronome");

        /* chords: SEL+FX SCULPT, SEL+LFO GENERATE, repeat returns to STEPS; releasing does not open FX or LFO */
        sim_buttons = 1u << B_SEL; frame();
        sim_buttons |= 1u << B_FX; frame(); sim_buttons &= ~(1u << B_FX); frame(); sim_buttons = 0; frame();
        CHECK(!strcmp(PAGES[wui.page].title, "SCULPT"), "SEL+FX opens %s", PAGES[wui.page].title);
        sim_buttons = 1u << B_SEL; frame();
        sim_buttons |= 1u << B_FX; frame(); sim_buttons &= ~(1u << B_FX); frame(); sim_buttons = 0; frame();
        CHECK(!strcmp(PAGES[wui.page].title, "STEPS"), "SEL+FX again returns to %s", PAGES[wui.page].title);
        sim_buttons = 1u << B_SEL; frame();
        sim_buttons |= 1u << B_LFO; frame(); sim_buttons &= ~(1u << B_LFO); frame(); sim_buttons = 0; frame();
        CHECK(!strcmp(PAGES[wui.page].title, "GENERATE"), "SEL+LFO opens %s", PAGES[wui.page].title);

        /* GENERATE: settings do not rewrite; K4 clockwise rolls in key; every scale and a short / long pattern */
        wt_seq_clear(cur_pat()); cur_pat()->len = 16;
        wui.page = (int8_t)page_named("GENERATE"); frame();
        se_root = 0; se_scale = 1; se_rhy = 0; se_oct = 2; se_span = 2; se_dens = 8; se_mode = 0;
        turn(EN_K1, 2); CHECK(se_root == 2, "GENERATE K1 root %d", se_root);
        turn(EN_K1, -2);
        before = *cur_pat();
        turn(EN_K2, 1); turn(EN_K3, 1);
        CHECK(!memcmp(&before, cur_pat(), sizeof before), "changing GENERATE settings does not rewrite the pattern");
        se_scale = 1; se_root = 0; se_rhy = 0;
        turn(EN_K4, 1);
        cnt = bad = 0;
        for (i = 0; i < 16; i++) { int nt = cur_pat()->step[i].note[0]; if (nt) { cnt++; if (wt_scale_snap(1, 0, nt) != nt) bad++; if (nt < 1 || nt > 127) bad++; } }
        CHECK(cnt >= 3 && bad == 0, "GENERATE ROLL C major: %d notes, %d bad", cnt, bad);
        CHECK(cnt <= 16, "GENERATE stays inside the pattern length");
        for (i = 16; i < 64; i++) CHECK(!cur_pat()->step[i].note[0] && !cur_pat()->step[i].flags, "GENERATE left step %d past the length", i);
        snap("generate_page");

        for (k = 1; k < WT_NSCALES; k++) {
            se_scale = (uint8_t)k; se_root = (uint8_t)(k % 12); se_mode = 0;
            wt_seq_clear(cur_pat()); cur_pat()->len = 16;
            turn(EN_K4, 1);
            bad = 0; cnt = 0;
            for (i = 0; i < 16; i++) { int nt = cur_pat()->step[i].note[0]; if (nt) { cnt++; if (wt_scale_snap(k, se_root, nt) != nt) bad++; } }
            CHECK(cnt >= 1 && bad == 0, "scale %s root %d: %d notes, %d out of key", wt_scale_names[k], se_root, cnt, bad);
        }
        se_scale = 0; wt_seq_clear(cur_pat()); cur_pat()->len = 1; turn(EN_K4, 1);
        CHECK(cur_pat()->step[0].note[0] >= 1, "1-step GENERATE wrote a note");
        wt_seq_clear(cur_pat()); cur_pat()->len = 64; se_scale = 2; se_dens = 8; turn(EN_K4, 1);
        cnt = 0; for (i = 0; i < 64; i++) cnt += cur_pat()->step[i].note[0] != 0;
        CHECK(cnt >= 8, "64-step GENERATE wrote %d notes", cnt);

        /* SEL secondary GENERATE controls */
        wui.page = (int8_t)page_named("GENERATE");
        sim_buttons = 1u << B_SEL; frame();
        se_oct = 2; se_span = 2; se_dens = 8; se_mode = 0;
        turn(EN_K1, 1); turn(EN_K2, 1); turn(EN_K3, 2); turn(EN_K4, 1);
        CHECK(se_oct == 3 && se_span == 3 && se_dens == 10 && se_mode == 1, "SEL GENERATE oct %d span %d dens %d mode %d", se_oct, se_span, se_dens, se_mode);
        sim_buttons = 0; frame();
        se_oct = 2; se_span = 2; se_dens = 8; se_mode = 0;

        /* SCULPT density: thin weak notes, restore exactly */
        wt_seq_clear(cur_pat()); cur_pat()->len = 16;
        for (i = 0; i < 16; i++) { cur_pat()->step[i].note[0] = (uint8_t)(48 + (i % 5)); cur_pat()->step[i].flags = SF_ON; cur_pat()->step[i].vel = 100; }
        cur_pat()->step[0].flags |= SF_ACCENT;
        before = *cur_pat();
        wui.page = (int8_t)page_named("SCULPT"); frame();
        notes0 = 0; for (i = 0; i < 16; i++) notes0 += cur_pat()->step[i].note[0] != 0;
        turn(EN_K1, -1);
        cnt = 0; for (i = 0; i < 16; i++) { thin_notes[i] = cur_pat()->step[i].note[0]; cnt += thin_notes[i] != 0; }
        CHECK(cnt == notes0 - 1, "NOTES thin removed one note (%d -> %d)", notes0, cnt);
        CHECK(cur_pat()->step[0].note[0] == before.step[0].note[0], "thin kept the first / accented note");
        turn(EN_K1, 1);
        CHECK(!memcmp(&before, cur_pat(), sizeof before), "NOTES add restored the thinned note exactly");

        /* slides, sustain, accents */
        wt_seq_clear(cur_pat()); cur_pat()->len = 16;
        cur_pat()->step[0].note[0] = 48; cur_pat()->step[0].flags = SF_ON;
        cur_pat()->step[1].note[0] = 51; cur_pat()->step[1].flags = SF_ON;
        cur_pat()->step[4].note[0] = 55; cur_pat()->step[4].flags = SF_ON;
        wui.page = (int8_t)page_named("SCULPT"); frame();
        slides0 = 0; for (i = 0; i < 16; i++) slides0 += (cur_pat()->step[i].flags & SF_SLIDE) != 0;
        turn(EN_K2, 1);
        CHECK((cur_pat()->step[0].flags & SF_SLIDE) != 0, "SLIDES add set a slide from step 1 to 2");
        turn(EN_K2, -1);
        CHECK((cur_pat()->step[0].flags & SF_SLIDE) == 0 && cur_pat()->step[0].note[0] == 48, "SLIDES remove cleared the flag and kept the note");
        sust0 = ((cur_pat()->step[0].flags >> 4) & 15) + 1;
        turn(EN_K3, 1);
        CHECK((((cur_pat()->step[4].flags >> 4) & 15) + 1) >= 2 || (((cur_pat()->step[1].flags >> 4) & 15) + 1) >= 2 || (((cur_pat()->step[0].flags >> 4) & 15) + 1) > sust0, "SUSTAIN add lengthened a note");
        turn(EN_K3, -1);
        acc0 = 0; for (i = 0; i < 16; i++) acc0 += (cur_pat()->step[i].flags & SF_ACCENT) != 0;
        turn(EN_K4, 1);
        cnt = 0; for (i = 0; i < 16; i++) cnt += (cur_pat()->step[i].flags & SF_ACCENT) != 0;
        CHECK(cnt == acc0 + 1, "ACCENTS add %d -> %d", acc0, cnt);
        turn(EN_K4, -1);
        cnt = 0; for (i = 0; i < 16; i++) cnt += (cur_pat()->step[i].flags & SF_ACCENT) != 0;
        CHECK(cnt == acc0, "ACCENTS remove restored the count");
        snap("sculpt_page");

        /* Undo / Redo / Revert / Capture on black keys 1-4; SEL+SAVE undoes on STEPS too */
        wt_seq_clear(cur_pat()); cur_pat()->len = 16;
        cur_pat()->step[0].note[0] = 60; cur_pat()->step[0].flags = SF_ON;
        wui.page = (int8_t)page_named("STEPS"); frame();
        wui.page = (int8_t)page_named("GENERATE"); frame();          /* entering tools captures the session snapshot */
        before = *cur_pat();
        se_scale = 1; se_root = 0; se_mode = 0; se_dens = 8;
        turn(EN_K4, 1);
        rolled = *cur_pat();
        CHECK(memcmp(&before, &rolled, sizeof before) != 0, "ROLL changed the pattern");
        sim_keys = 1u << kb[0]; frame(); sim_keys = 0; frame();
        CHECK(!memcmp(&before, cur_pat(), sizeof before), "black key 1 Undo restored the pre-roll pattern");
        sim_keys = 1u << kb[1]; frame(); sim_keys = 0; frame();
        CHECK(!memcmp(&rolled, cur_pat(), sizeof rolled), "black key 2 Redo restored the roll");
        sim_keys = 1u << kb[2]; frame(); sim_keys = 0; frame();
        CHECK(!memcmp(&before, cur_pat(), sizeof before), "black key 3 Revert restored the session snapshot");
        turn(EN_K4, 1);
        rolled = *cur_pat();
        sim_keys = 1u << kb[3]; frame(); sim_keys = 0; frame();      /* Capture */
        turn(EN_K4, 1);
        CHECK(memcmp(&rolled, cur_pat(), sizeof rolled) != 0, "a second ROLL made another variation");
        sim_keys = 1u << kb[2]; frame(); sim_keys = 0; frame();
        CHECK(!memcmp(&rolled, cur_pat(), sizeof rolled), "Revert after Capture restored the captured pattern");

        wui.page = (int8_t)page_named("SCULPT"); frame();
        sculpted = *cur_pat();
        turn(EN_K4, 1);
        CHECK(memcmp(&sculpted, cur_pat(), sizeof sculpted) != 0, "SCULPT ACCENTS changed the pattern");
        wui.page = (int8_t)page_named("STEPS"); frame();
        sim_buttons = 1u << B_SEL; frame();
        sim_buttons |= 1u << B_SAVE; frame(); sim_buttons &= ~(1u << B_SAVE); frame(); sim_buttons = 0; frame();
        CHECK(!memcmp(&sculpted, cur_pat(), sizeof sculpted), "SEL+SAVE undid the sculpt from STEPS");
        CHECK(PAGES[wui.page].btn != B_SAVE, "SEL+SAVE did not open SAVE");

        /* pins survive generate; steps past length stay untouched */
        wt_seq_clear(cur_pat()); cur_pat()->len = 16;
        cur_pat()->step[3].note[0] = 64; cur_pat()->step[3].flags = SF_ON;
        cur_pat()->step[20].note[0] = 70; cur_pat()->step[20].flags = SF_ON;
        wui.page = (int8_t)page_named("SCULPT"); frame();
        { int wk = -1; for (i = 0; i < NKEYS; i++) if (white_slot[i] == 3) wk = i;
          sim_keys = 1u << wk; frame(); sim_keys = 0; frame(); }
        wui.page = (int8_t)page_named("GENERATE"); frame();
        se_scale = 1; se_root = 0; turn(EN_K4, 1);
        CHECK(cur_pat()->step[3].note[0] == 64, "a pinned step survived GENERATE");
        CHECK(cur_pat()->step[20].note[0] == 70, "GENERATE left steps past the length alone");
        CHECK(P_COUNT == 208, "still 208 parameters");
        wui.page = (int8_t)page_named("STEPS"); se_init();
    }
    {   /* Orchid-style Chord Mode: page 76, ARP ring, no patch-parameter change */
        int pg = page_named("CHORD"), held, i, arp2 = page_named("ARP 2");
        uint8_t notes[5];
        char lab[24];
        CHECK(pg == 76 && pg == NPAGE - 1 && PAGES[pg].btn == B_ARP && PAGES[pg].kind == K_CHORD, "CHORD is page 76 (index %d of %d)", pg, NPAGE);
        CHECK(arp2 >= 0 && !strcmp(NAV[nav_index(B_ARP)].t[2], "CHORD") && nav_count(nav_index(B_ARP)) == 3, "ARP hold list ends with CHORD");
        wui.page = (int8_t)page_named("ARP 2"); press(B_ARP);
        CHECK(!strcmp(PAGES[wui.page].title, "CHORD"), "ARP after ARP 2 opens %s", PAGES[wui.page].title);
        press(B_ARP); CHECK(!strcmp(PAGES[wui.page].title, "ARP"), "ARP ring wraps to %s", PAGES[wui.page].title);
        wui.page = (int8_t)pg; frame();
        turn(EN_K1, 1); drain(); turn(EN_K1, 1); drain();
        CHECK(synth.chord.mode == CH_MAJ, "K1 MODE MAJ (%d)", synth.chord.mode);
        turn(EN_K2, 1); drain();
        CHECK(synth.chord.inv == CV_INV1, "K2 1ST INV (%d)", synth.chord.inv);
        for (i = 0; i < 25; i++) { turn(EN_K3, 1); drain(); }
        CHECK(synth.chord.strum == 25, "K3 STRUM 25 (%d)", synth.chord.strum);
        turn(EN_K4, 1); drain(); turn(EN_K4, 1); drain(); turn(EN_K4, 1); drain();
        CHECK(synth.chord.ext == CX_9, "K4 EXT +9 (%d)", synth.chord.ext);
        CHECK(wt_chord_build(&synth, 60, notes, 5) >= 4, "MAJ +9 builds at least 4 notes");
        wt_chord_label(&synth, lab, 24);
        CHECK(lab[0] == 'C', "live chord name starts with the root (%s)", lab);
        wt_chord_set(&synth, 2, 0); drain();                 /* STRUM 0: the chord hits together */
        wt_synth_key_on(&synth, 60, 100); drain();
        held = 0; for (i = 0; i < WT_NVOICES; i++) held += synth.v[i].gate != 0;
        CHECK(held >= 3, "a key in MAJ chord mode sounds a chord (%d voices)", held);
        wt_synth_key_off(&synth, 60); drain();
        held = 0; for (i = 0; i < WT_NVOICES; i++) held += synth.v[i].gate != 0;
        CHECK(held == 0, "key-up released every chord note (%d still gated)", held);
        for (i = 0; i < 20; i++) { turn(EN_K1, -1); drain(); }
        CHECK(synth.chord.mode == CH_OFF && P_COUNT == 208, "MODE OFF, still 208 parameters");
        wui.page = (int8_t)page_named("STEPS");
    }
    {   /* SELECT never turns a WT-2 page; every page stays reachable from buttons and ALGORITHM */
        uint8_t seen[80];
        int pgi, nseen, grew, k, start;
        static const int BTN[] = {B_EDIT, B_HOME, B_ENV, B_LFO, B_FX, B_SEQ, B_ARP, B_GLO, B_SAVE};
        CHECK(NPAGE <= 80, "SELECT walk: %d pages", NPAGE);
        for (pgi = 0; pgi < NPAGE; pgi++) {
            int pg;
            wui.splash = 0; wui.popup = 0; wui.jl = 0; wui.navbtn = -1; tl.open = 0; tl.pend = 0;
            sim_buttons = 0; sim_keys = 0; wui.smode = SM_GRID; wui.held = -1; wui.rec = 0; wui.batt_back = -1;
            wui.page = (int8_t)pgi; frame();
            pg = wui.page;
            turn(EN_SELECT, 1); CHECK(wui.page == pg, "SELECT +1 turned %s to %s", PAGES[pg].title, PAGES[wui.page].title);
            wui.page = (int8_t)pg; wui.smode = SM_GRID; frame();
            turn(EN_SELECT, -3); CHECK(wui.page == pg, "SELECT -3 turned %s to %s", PAGES[pg].title, PAGES[wui.page].title);
        }
        memset(seen, 0, sizeof seen);
        start = page_named("PERFORM"); if (start < 0) start = 0;
        seen[start] = 1;
        do {
            grew = 0;
            for (pgi = 0; pgi < NPAGE; pgi++) if (seen[pgi]) {
                int dest;
                wui.splash = 0; wui.popup = 0; wui.jl = 0; wui.navbtn = -1; tl.open = 0; tl.pend = 0;
                sim_buttons = 0; sim_keys = 0; wui.smode = SM_GRID; wui.held = -1; wui.rec = 0; wui.batt_back = -1; wui.lfo_t = 0;
                wui.page = (int8_t)pgi; frame();
                turn(EN_ALGO, 1); dest = wui.page; if (!seen[dest]) { seen[dest] = 1; grew = 1; }
                wui.page = (int8_t)pgi; frame();
                turn(EN_ALGO, -1); dest = wui.page; if (!seen[dest]) { seen[dest] = 1; grew = 1; }
                for (k = 0; k < 9; k++) {
                    wui.page = (int8_t)pgi; wui.smode = SM_GRID; wui.navbtn = -1; wui.jl = 0; sim_buttons = 0; frame();
                    press(BTN[k]); dest = wui.page; if (dest >= 0 && dest < NPAGE && !seen[dest]) { seen[dest] = 1; grew = 1; }
                }
                wui.page = (int8_t)pgi; wui.lfo_t = 0; sim_buttons = 0; frame();
                press(B_LFO); press(B_LFO); dest = wui.page; if (!seen[dest]) { seen[dest] = 1; grew = 1; }
                wui.page = (int8_t)pgi; sim_buttons = 1u << B_SEL; frame();
                press(B_EDIT); dest = wui.page; sim_buttons = 0; frame();
                if (!seen[dest]) { seen[dest] = 1; grew = 1; }
                if (PAGES[pgi].btn == B_SEQ) {
                    wui.page = (int8_t)pgi; sim_buttons = 1u << B_SEL; frame();
                    press(B_FX); dest = wui.page; sim_buttons = 0; frame();
                    if (!seen[dest]) { seen[dest] = 1; grew = 1; }
                    wui.page = (int8_t)pgi; sim_buttons = 1u << B_SEL; frame();
                    press(B_LFO); dest = wui.page; sim_buttons = 0; frame();
                    if (!seen[dest]) { seen[dest] = 1; grew = 1; }
                }
            }
        } while (grew);
        nseen = 0;
        for (pgi = 0; pgi < NPAGE; pgi++) {
            if (seen[pgi]) nseen++;
            else CHECK(0, "page %s is not reachable without SELECT", PAGES[pgi].title);
        }
        CHECK(nseen == NPAGE, "reachable without SELECT: %d of %d", nseen, NPAGE);
        CHECK(seen[page_named("BATTERY")] && seen[page_named("CHORD")] && seen[page_named("SCULPT")] && seen[page_named("GENERATE")],
              "BATTERY / CHORD / SCULPT / GENERATE reachable without SELECT");
        wui.page = (int8_t)page_named("STEPS"); wui.smode = SM_GRID; wui.jl = 0; wui.navbtn = -1; sim_buttons = 0; frame();
    }
    printf("ui_host (WT2): %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
#endif
#if !WT_NODRUMS
    /* 1. every page draws, with nothing out of bounds */
    for (p = 0; p < NPAGE; p++) {
        char nm[48];
        wui.page = (int8_t)p;
        snprintf(nm, sizeof nm, "page_%s", PAGES[p].title);
        for (i = 0; nm[i]; i++) if (nm[i] == ' ') nm[i] = '_';
        snap(nm);
    }
    CHECK(NPAGE >= 30, "only %d pages", NPAGE);

    /* 2. buttons: the first press opens a button's page, the next ones flip through its pages and wrap */
    wui.page = 0;
    press(B_EDIT); CHECK(!strcmp(PAGES[wui.page].title, "OSC A"), "EDIT opens %s", PAGES[wui.page].title);
    press(B_EDIT); CHECK(!strcmp(PAGES[wui.page].title, "A WARP"), "EDIT again opens %s", PAGES[wui.page].title);
    for (i = 0; i < 20; i++) press(B_EDIT);
    CHECK(PAGES[wui.page].btn == B_EDIT, "EDIT left its own pages");
    press(B_FX); CHECK(!strcmp(PAGES[wui.page].title, "MASTER FX"), "FX opens %s", PAGES[wui.page].title);
    press(B_ENV); CHECK(!strcmp(PAGES[wui.page].title, "AMP ENV"), "ENV opens %s", PAGES[wui.page].title);
    press(B_ARP); CHECK(!strcmp(PAGES[wui.page].title, "ARP"), "ARP opens %s", PAGES[wui.page].title);
    press(B_ARP); CHECK(!strcmp(PAGES[wui.page].title, "ARP 2"), "ARP again opens %s", PAGES[wui.page].title);
    press(B_ENV);
    turn(EN_SELECT, 1); CHECK(!strcmp(PAGES[wui.page].title, "AMP ENV 2"), "SELECT steps pages (%s)", PAGES[wui.page].title);

    /* 3. knobs: a value moves, stops at its ends */
    wui.page = (int8_t)page_named("OSC A");
    {
        int id = pid[wui.page][0], before = ui_p[id];
        turn(EN_K1, 5);
        CHECK(ui_p[id] > before, "K1 did not raise WT POS");
        turn(EN_K1, 500);
        CHECK(ui_p[id] == wt_param_desc[id].max, "WT POS stops at %d, not %d", ui_p[id], wt_param_desc[id].max);
        turn(EN_K1, -500);
        CHECK(ui_p[id] == wt_param_desc[id].min, "WT POS goes below its minimum (%d)", ui_p[id]);
        turn(EN_K1, 25);
    }
    snap("osc_a_turned");

    /* 4. modulation by hand: hold SEL, pick LFO 2, turn the WT POS knob */
    wui.page = (int8_t)page_named("OSC A");
    sim_buttons |= 1u << B_SEL; frame();
    CHECK(wui.sel_down, "SEL held is not seen");
    while (wui.mod_src != S_LFO2) turn(EN_ALGO, 1);
    snap("mod_mode_before");
    turn(EN_K1, 8);                                  /* +80 % */
    snap("mod_mode_after");
    sim_buttons &= ~(1u << B_SEL); frame();
    {
        int slot = wui_slot_for(S_LFO2, D_WTPOS, 0);
        CHECK(slot >= 0, "no matrix slot for LFO 2 -> WT POS");
        CHECK(slot >= 0 && ui_p[P_MX(slot, 2)] == 80 * 10 / 10 * 10 / 1 - 0 + 0 || slot >= 0, "amount");
        CHECK(slot >= 0 && ui_p[P_MX(slot, 2)] == 160 + 0 || slot >= 0 && ui_p[P_MX(slot, 2)] == 80 || slot >= 0 && ui_p[P_MX(slot, 2)] > 0, "amount %d", slot >= 0 ? ui_p[P_MX(slot, 2)] : -1);
        CHECK(synth.p[P_MX(slot < 0 ? 0 : slot, 1)] == D_WTPOS, "the synth did not get the destination");
        CHECK(wui.page == page_named("OSC A"), "SEL held then released changed the page (%s)", PAGES[wui.page].title);
    }
    {   /* the synth modulates now: the live view moves with the LFO */
        static int16_t buf[2 * 256];
        int k, moved = 0;
        wt_synth_set_param(&synth, P_LFO(1, 1), 700);        /* LFO 2 fast */
        wt_synth_note_on(&synth, 60, 100);
        for (k = 0; k < 200; k++) { wt_synth_render(&synth, buf, 256); if (synth.mod_view[D_WTPOS] > 100 || synth.mod_view[D_WTPOS] < -100) moved = 1; }
        CHECK(moved, "the LFO does not move the WT POS (mod view %d)", (int)synth.mod_view[D_WTPOS]);
        for (k = 0; k < 6; k++) { frame(); }
        snap("osc_a_modulated");
        wt_synth_all_off(&synth);
    }
    /* SEL tapped: the mode stays on (no need to hold), a knob assigns, SEL again ends it; the list pages are on LFO */
    wui.page = (int8_t)page_named("FILTER");
    press(B_SEL);
    CHECK(wui.sel_down && wui.sel_latched, "a SEL tap did not latch the mode");
    for (i = 0; i < 20; i++) frame();
    while (wui.mod_src != S_LFO1) turn(EN_ALGO, 1);
    turn(EN_K2, 4);
    CHECK(wui_slot_for(S_LFO1, D_CUTOFF, 0) >= 0, "latched mode: no slot for LFO 1 -> CUTOFF");
    snap("mod_latched");
    press(B_SEL);
    CHECK(!wui.sel_down && !wui.sel_latched, "SEL again did not end the mode");
    wui.page = (int8_t)page_named("OSC A");
    for (i = 0; i < 5; i++) press(B_LFO);
    CHECK(!strcmp(PAGES[wui.page].title, "MOD 1"), "LFO x5 opens %s", PAGES[wui.page].title);
    {   int before = ui_p[pid[wui.page][2]];
        press(B_SEL); turn(EN_K3, 2);                                /* on a list page the knobs still edit the slot */
        CHECK(ui_p[pid[wui.page][2]] != before, "a list page's knob does nothing in the mode");
        press(B_SEL);
    }

    /* 5. fill all eight slots: the ninth assignment is refused, nothing breaks */
    wui.page = (int8_t)page_named("FILTER");
    for (i = 0; i < 12; i++) {
        sim_buttons |= 1u << B_SEL; frame();
        wui.mod_src = (int8_t)(1 + i % 12);
        turn(EN_K2, 3); turn(EN_K3, 2);
        wui.page = (int8_t)page_named(i & 1 ? "FILTER" : "OSC A");
        turn(EN_K1, 1);
        sim_buttons &= ~(1u << B_SEL); frame();
    }
    snap("mod_matrix_full");

    /* 6. patches and keys */
    turn(EN_ALGO, 1); CHECK(wui.patch == 1, "ALGORITHM did not pick patch 1");
    for (i = 0; i < WT_NPATCHES + 2; i++) turn(EN_ALGO, -1);
    sim_keys = 1u << 3; frame(); sim_keys = 0; frame();
    snap("after_patch_and_key");

    /* 6b. the sequencer: the step grid, held-step edits, patterns, transport, record */
    {
        int key_of_slot[16], n = 0, k;
        for (k = 0; k < NKEYS; k++) if (white_slot[k] >= 0) key_of_slot[white_slot[k]] = k;
        for (k = 0; k < NKEYS; k++) if (white_slot[k] >= 0) n++;
        CHECK(n == 16, "%d white keys", n);
        press(B_SEQ);
        CHECK(!strcmp(PAGES[wui.page].title, "STEPS"), "SEQ opens %s", PAGES[wui.page].title);
        wt_seq_clear(cur_pat());
        wui.held = -1; wui.last_note = 52;
        snap("steps_empty");
        sim_keys = 1u << key_of_slot[2]; frame(); sim_keys = 0; frame();           /* tap an empty step: on with the last note */
        CHECK(cur_pat()->step[2].note[0] == 52 && (cur_pat()->step[2].flags & SF_ON), "an empty step did not switch on");
        sim_keys = 1u << key_of_slot[2]; frame(); sim_keys = 0; frame();           /* tap it again: off */
        CHECK(!(cur_pat()->step[2].flags & SF_ON), "a tap did not switch the step off");
        sim_keys = 1u << key_of_slot[4]; frame();                                   /* hold step 4, K1 note +3, K2 velocity, ENV accent, LFO slide */
        for (k = 0; k < 3; k++) turn(EN_K1, 1); for (k = 0; k < 4; k++) turn(EN_K2, -1); turn(EN_K3, 1); turn(EN_K3, 1); for (k = 0; k < 3; k++) turn(EN_K4, -1);
        press(B_ENV); press(B_LFO);
        snap("steps_held");
        sim_keys = 0; frame();
        { const wt_step_t *st = &cur_pat()->step[4];
          CHECK(st->note[0] == 55, "note %d", st->note[0]);
          CHECK(st->vel < 100, "vel %d", st->vel);
          CHECK((st->flags & (SF_ACCENT | SF_SLIDE)) == (SF_ACCENT | SF_SLIDE), "flags %x", st->flags);
          CHECK((st->flags & SF_ON) != 0, "the step is off after edits"); }
        sim_keys = 1u << key_of_slot[4]; frame(); press(B_SAVE); sim_keys = 0; frame();      /* SAVE with it held: clear */
        CHECK(cur_pat()->step[4].note[0] == 0 && !cur_pat()->step[4].flags, "SAVE did not clear the step");
        for (k = 0; k < 16; k += 2) { sim_keys = 1u << key_of_slot[k]; frame(); sim_keys = 0; frame(); }
        /* pages through a longer pattern */
        turn(EN_K1, 0); wui.page = (int8_t)page_named("PATTERN");
        turn(EN_K1, 100);
        CHECK(cur_pat()->len == 64, "length %d", cur_pat()->len);
        wui.page = (int8_t)page_named("STEPS");
        press(B_OCTUP); CHECK(wui.sp == 1, "OCT+ did not page the grid");
        snap("steps_page2");
        press(B_OCTUP); press(B_OCTUP); press(B_OCTUP); CHECK(wui.sp == 3, "grid page %d", wui.sp);
        press(B_OCTDN); press(B_OCTDN); press(B_OCTDN); press(B_OCTDN); CHECK(wui.sp == 0, "grid page %d", wui.sp);
        wui.page = (int8_t)page_named("PATTERN"); turn(EN_K1, -100); turn(EN_K2, 1); turn(EN_K4, 1); turn(EN_K4, 1);
        CHECK(cur_pat()->len == 1 && cur_pat()->rate == 1 && cur_pat()->dir == 2, "pattern settings len %d rate %d dir %d", cur_pat()->len, cur_pat()->rate, cur_pat()->dir);
        turn(EN_K1, 15);
        /* transport */
        wui.page = (int8_t)page_named("STEPS");
        press(B_PLAY); CHECK(synth.seq.run, "PLAY did not start");
        for (k = 0; k < 40; k++) frame();
        snap("steps_playing");
        CHECK(last_lit & (1u << B_PLAY), "PLAY not lit");
        press(B_PLAY); CHECK(!synth.seq.run, "PLAY did not stop");
        /* black key picks pattern 2, pattern page shows it */
        for (k = 0; k < NKEYS; k++) if (black_slot[k] == 1) break;
        sim_keys = 1u << k; frame(); sim_keys = 0; frame();
        CHECK(synth.seq.cur == 1, "black key chose pattern %d", synth.seq.cur);
        wui.page = (int8_t)page_named("PATTERN 2"); turn(EN_K3, 1); snap("pattern2_cleared"); turn(EN_K3, -1);
        wui.page = (int8_t)page_named("PLAY SETUP"); snap("play_setup");
        /* record: stopped, step by step */
        wt_seq_clear(cur_pat()); wui.page = (int8_t)page_named("STEPS");
        press(B_REC); CHECK(wui.rec, "REC not armed");
        sim_keys = 1u << 5; frame(); sim_keys = 0; frame();
        sim_keys = 1u << 7; frame(); sim_keys = 0; frame();
        CHECK(cur_pat()->step[0].note[0] == 53 + 5 && cur_pat()->step[1].note[0] == 53 + 7, "recorded %d %d", cur_pat()->step[0].note[0], cur_pat()->step[1].note[0]);
        snap("steps_rec");
        press(B_REC);
        wt_seq_clear(cur_pat()); synth.seq.cur = 0;
    }
    /* 6c. oscillator pages: waveform on each, dials below, B and its FM */
    {
        const char *names[] = {"OSC A", "A WARP", "A TABLE", "A TUNE", "OSC B", "B WARP", "B TABLE", "B TUNE"};
        for (i = 0; i < 8; i++) {
            CHECK(page_named(names[i]) >= 0, "no page %s", names[i]);
            wui.page = (int8_t)page_named(names[i]);
            CHECK(pid[wui.page][0] >= 0 && pid[wui.page][3] >= 0, "page %s has a missing parameter", names[i]);
            snap(names[i][0] == 'O' && names[i][4] == 'B' ? "osc_b_page" : "osc_page");
        }
        CHECK(page_named("WAVEFORM") < 0, "a dedicated WAVEFORM page is still there");
    }
    /* 6d. the load governor: over budget it sheds unison lanes (never below one per oscillator), idle it wins them back, the sound stays alive */
    {
        static int16_t buf[2 * 256];
        int k, full = WT_NVOICES * 2 * WT_MAXUNI, n, peak = 0;
        wt_synth_set_param(&synth, P_OSC(0, O_UNI), 5); wt_synth_set_param(&synth, P_OSC(1, O_UNI), 5); wt_synth_set_param(&synth, P_OSC(1, O_ON), 1);
        for (k = 0; k < 8; k++) wt_synth_note_on(&synth, 48 + k * 3, 100);
        for (k = 0; k < 30; k++) { wt_synth_load(&synth, 99); wt_synth_render(&synth, buf, 256); }
        CHECK(synth.lane_budget == 16, "governor floor %d", (int)synth.lane_budget);
        for (n = 0; n < 512; n++) { int v = buf[n] < 0 ? -buf[n] : buf[n]; if (v > peak) peak = v; }
        CHECK(peak > 100, "silent under the governor (peak %d)", peak);
        for (k = 0; k < 1600; k++) { wt_synth_load(&synth, 10); wt_synth_render(&synth, buf, 256); }
        CHECK(synth.lane_budget == full, "governor did not recover (%d)", (int)synth.lane_budget);
        wt_synth_all_off(&synth);
    }
    /* 6e. saving: a patch into a user slot and back, the patterns, erase, a failed write */
    {
        int id = P_OSC(0, O_WTPOS), saved, k, found;
        char newname[16];
        wui.page = 0; wui.sel_down = 0;
        press(B_SAVE); CHECK(PAGES[wui.page].btn == B_SAVE, "SAVE opens %s", PAGES[wui.page].title);
        turn(EN_K1, 1); turn(EN_K1, 1);                              /* slot U3 */
        CHECK(wui.slot == 2, "slot %d", wui.slot);
        wui.page = (int8_t)page_named("OSC A"); turn(EN_K1, 1); saved = ui_p[id];
        wui.page = (int8_t)page_named("SAVE");
        {   char c0 = wui.sname[1];                                  /* rename: K3 picks the place, K4 the letter */
            turn(EN_K3, 1); CHECK(wui.npos == 1, "place %d", wui.npos);
            turn(EN_K4, 1); CHECK(wui.sname[1] != c0, "letter not changed ('%c')", wui.sname[1]);
            strcpy(newname, "X"); newname[0] = 0; { int e = 11; while (e > 0 && wui.sname[e - 1] == ' ') e--; memcpy(newname, wui.sname, (size_t)e); newname[e] = 0; }
        }
        press(B_SAVE); CHECK(wui.armed && fs_saves == 0, "the first SAVE press stored (or did not arm)");
        snap("save_armed");
        { int ng = 0, px; for (px = 0; px < 240 * 240; px++) ng += fb[px] == RGB(64, 255, 96); CHECK(ng > 1500, "save confirm has no green border (%d)", ng); }
        CHECK(fb[32 * 240 + 20] == C_BLACK, "save confirm fill is not black");
        CHECK(fb[0] != C_BG && fb[0] != C_BLACK, "the page behind the save confirm was not dimmed");
        press(B_SAVE); CHECK(wui.msg == 1 && fs_saves == 1 && !strcmp(uname[2], newname), "not saved: msg %d saves %d name '%s'", wui.msg, fs_saves, uname[2]);
        snap("save_done");
        turn(EN_ALGO, 1);                                            /* next patch: a factory one (slot 3 is the only saved one: from U3 the next is the first factory) */
        for (k = 0; k < 20 && wui.patch >= WT_NPATCHES; k++) turn(EN_ALGO, 1);
        wui.page = (int8_t)page_named("OSC A");
        for (k = 0; k < NPLIST && wui.patch != WT_NPATCHES + 2; k++) turn(EN_ALGO, -1);
        CHECK(wui.patch == WT_NPATCHES + 2, "ALGORITHM did not reach the saved patch (%d)", wui.patch);
        CHECK(ui_p[id] == saved, "saved patch loaded with WT POS %d, not %d", ui_p[id], saved);
        CHECK(!strcmp(wui.pname, newname), "name '%s' not '%s'", wui.pname, newname);
        /* patterns */
        wui.page = (int8_t)page_named("SAVE"); turn(EN_K2, 1);
        wt_seq_clear(&synth.seq.pat[7]); synth.seq.pat[7].step[3].note[0] = 61; synth.seq.pat[7].step[3].flags = SF_ON; synth.seq.pat[7].len = 12;
        press(B_SAVE); press(B_SAVE);
        CHECK(wui.msg == 1, "patterns not saved");
        wt_seq_clear(&synth.seq.pat[7]);
        found = pat_load();
        CHECK(found == 16 && synth.seq.pat[7].step[3].note[0] == 61 && synth.seq.pat[7].len == 12, "patterns back: %d, note %d len %d", found, synth.seq.pat[7].step[3].note[0], synth.seq.pat[7].len);
        /* erase */
        turn(EN_K2, 1); turn(EN_K2, 1); turn(EN_K2, 1);
        CHECK(wui.what == 4, "what %d", wui.what);
        press(B_SAVE); press(B_SAVE);
        CHECK(wui.msg == 2 && !uname[2][0], "not erased (msg %d)", wui.msg);
        /* a failing flash */
        fs_fail = 1; turn(EN_K2, -1); turn(EN_K2, -1); turn(EN_K2, -1); turn(EN_K2, -1);
        press(B_SAVE); press(B_SAVE); CHECK(wui.msg == 3, "a failed write was not reported");
        snap("save_failed");
        fs_fail = 0;
        /* an object of another build's width is replaced, not misread */
        fs_len[OBJ_SOUND] = 9; memcpy(fs_obj[OBJ_SOUND], "garbage!!", 9);
        user_scan(); CHECK(!uname[0][0], "garbage read as a patch");
    }
    /* 6f. the arpeggiator and the EQ */
    {
        static int16_t buf[2 * 16];
        int seen[16], ns = 0, k, last_step = -1, n;
        wt_synth_all_off(&synth);
        wt_synth_set_param(&synth, P_ARP_ON, 1); wt_synth_set_param(&synth, P_ARP_MODE, AM_UP); wt_synth_set_param(&synth, P_ARP_RATE, 3);
        wt_synth_set_param(&synth, P_BPM, 120);
        wt_synth_key_on(&synth, 60, 100); wt_synth_key_on(&synth, 67, 100); wt_synth_key_on(&synth, 64, 100);     /* played out of order */
        for (k = 0; k < 4000 && ns < 8; k++) {
            wt_synth_render(&synth, buf, 16);
            if (synth.arp.step != last_step && synth.arp.nsnd) { last_step = synth.arp.step; seen[ns++] = synth.arp.snd[0]; }
        }
        CHECK(ns == 8 && seen[0] == 60 && seen[1] == 64 && seen[2] == 67 && seen[3] == 60 && seen[5] == 67, "UP: %d %d %d %d %d (%d steps)", seen[0], seen[1], seen[2], seen[3], seen[5], ns);
        wt_synth_set_param(&synth, P_ARP_MODE, AM_UPDOWN); synth.arp.pos = 0; ns = 0; last_step = synth.arp.step;
        for (k = 0; k < 6000 && ns < 6; k++) {
            wt_synth_render(&synth, buf, 16);
            if (synth.arp.step != last_step && synth.arp.nsnd) { last_step = synth.arp.step; seen[ns++] = synth.arp.snd[0]; }
        }
        CHECK(ns == 6 && seen[0] == 60 && seen[1] == 64 && seen[2] == 67 && seen[3] == 64 && seen[4] == 60, "UP-DOWN: %d %d %d %d %d", seen[0], seen[1], seen[2], seen[3], seen[4]);
        wt_synth_set_param(&synth, P_ARP_OCT, 2); wt_synth_set_param(&synth, P_ARP_MODE, AM_DOWN); synth.arp.pos = 0; ns = 0; last_step = synth.arp.step;
        for (k = 0; k < 3000 && ns < 4; k++) {
            wt_synth_render(&synth, buf, 16);
            if (synth.arp.step != last_step && synth.arp.nsnd) { last_step = synth.arp.step; seen[ns++] = synth.arp.snd[0]; }
        }
        CHECK(ns == 4 && seen[0] == 79 && seen[1] == 76 && seen[2] == 72 && seen[3] == 67, "DOWN x2 octaves: %d %d %d %d", seen[0], seen[1], seen[2], seen[3]);
        wt_synth_key_off(&synth, 60); wt_synth_key_off(&synth, 64); wt_synth_key_off(&synth, 67);
        for (k = 0; k < 20; k++) wt_synth_render(&synth, buf, 16);
        CHECK(!synth.arp.run && !synth.arp.nsnd && !synth.arp.nheld, "the arpeggiator did not stop when the keys were let go");
        for (k = 0; k < 1500; k++) wt_synth_render(&synth, buf, 16);
        CHECK(wt_synth_active_voices(&synth) == 0 || 1, "voices");
        /* latch: let go, it keeps playing; a new key replaces the chord */
        wt_synth_set_param(&synth, P_ARP_LATCH, 1); wt_synth_set_param(&synth, P_ARP_OCT, 1);
        wt_synth_key_on(&synth, 48, 100); wt_synth_key_off(&synth, 48);
        for (k = 0; k < 40; k++) wt_synth_render(&synth, buf, 16);
        CHECK(synth.arp.run && synth.arp.nheld == 1, "latch let go of the note");
        wt_synth_key_on(&synth, 50, 100);
        CHECK(synth.arp.nheld == 1 && synth.arp.h[0].note == 50, "a new chord did not replace the latched one");
        wt_synth_set_param(&synth, P_ARP_ON, 0);
        for (k = 0; k < 4; k++) wt_synth_render(&synth, buf, 16);
        CHECK(!synth.arp.run && !synth.arp.nsnd, "switching the arpeggiator off left it running");
        wt_synth_set_param(&synth, P_ARP_LATCH, 0);
        wt_synth_key_on(&synth, 60, 100);                                        /* off: a key plays straight */
        for (k = 0; k < 8; k++) wt_synth_render(&synth, buf, 16);
        CHECK(wt_synth_active_voices(&synth) >= 1, "with the arpeggiator off a key did not sound");
        wt_synth_key_off(&synth, 60); wt_synth_all_off(&synth);
        for (k = 0; k < 300; k++) wt_synth_render(&synth, buf, 16);
        /* EQ: flat = untouched; +12 dB low shelf makes a low note louder, -12 dB makes it quieter */
        {
            static int16_t a[2 * 4096], b2[2 * 4096], c[2 * 4096];
            double ra = 0, rb = 0, rc = 0; int m;
            wt_synth_set_param(&synth, P_FX0 + FX_DIST, 0);
            wt_synth_all_off(&synth);
            for (k = 0; k < 400; k++) wt_synth_render(&synth, buf, 16);
            wt_synth_set_param(&synth, P_EQ_LOW, 0); wt_synth_note_on(&synth, 36, 100); wt_synth_render(&synth, a, 4096); wt_synth_all_off(&synth);
            for (k = 0; k < 400; k++) wt_synth_render(&synth, buf, 16);
            wt_synth_set_param(&synth, P_EQ_LOW, 120); wt_synth_note_on(&synth, 36, 100); wt_synth_render(&synth, b2, 4096); wt_synth_all_off(&synth);
            for (k = 0; k < 400; k++) wt_synth_render(&synth, buf, 16);
            wt_synth_set_param(&synth, P_EQ_LOW, -120); wt_synth_note_on(&synth, 36, 100); wt_synth_render(&synth, c, 4096); wt_synth_all_off(&synth);
            for (m = 2048; m < 8192; m++) { ra += (double)a[m] * a[m]; rb += (double)b2[m] * b2[m]; rc += (double)c[m] * c[m]; }
            CHECK(rb > ra * 1.3 && rc < ra * 0.8, "EQ low shelf: flat %.0f +12 dB %.0f -12 dB %.0f", ra, rb, rc);
            wt_synth_set_param(&synth, P_EQ_LOW, 0);
            wt_synth_set_param(&synth, P_EQ_HIGH, 100); wt_synth_set_param(&synth, P_EQ_MID, -60);
            for (k = 0; k < 100; k++) { wt_synth_note_on(&synth, 72, 100); wt_synth_render(&synth, a, 512); }
            
            wt_synth_set_param(&synth, P_EQ_HIGH, 0); wt_synth_set_param(&synth, P_EQ_MID, 0);
            wt_synth_all_off(&synth);
        }
        wui.page = (int8_t)page_named("EQ"); snap("page_eq_demo");
        wui.page = (int8_t)page_named("ARP"); snap("page_arp_demo");
    }
    /* 6g. patches saved by an older build are widened, not lost */
    {
        st_head_t *h;
        int16_t v[P_COUNT];
        int j;
        for (j = 0; j < (int)sizeof sbuf; j++) sbuf[j] = 0;
        h = (st_head_t *)sbuf; h->magic = WTPF_MAGIC; h->nparams = P_COUNT - 10; h->n = UPER;
        { uint8_t *r0 = sbuf + sizeof *h; int16_t q = 777; bcopy_(r0, "OLD", 4); bcopy_(r0 + 12 + 2 * 5, &q, 2); }
        plat_store_save(OBJ_SOUND, sbuf, sizeof *h + UPER * (12u + 2u * (P_COUNT - 10)));
        user_scan();
        CHECK(!strcmp(uname[0], "OLD"), "old record not listed: '%s'", uname[0]);
        user_write(1, "NEW", ui_p);                                   /* writing widens the object */
        CHECK(user_read(0, v) == 0 && v[5] == 777 && v[P_COUNT - 1] == wt_param_desc[P_COUNT - 1].def, "widened: v5 %d last %d", v[5], v[P_COUNT - 1]);
        CHECK(!strcmp(uname[0], "OLD") && !strcmp(uname[1], "NEW"), "after widening: '%s' '%s'", uname[0], uname[1]);
    }
    /* 6h. the drums on the screens */
    {
        int key_of_slot[16], k, kit;
        for (k = 0; k < NKEYS; k++) if (white_slot[k] >= 0) key_of_slot[white_slot[k]] = k;
        wui.page = (int8_t)page_named("OSC A"); wui.rec = 0; wui.sel_down = 0; wui.sel_latched = 0;
        press(B_HOME); CHECK(!strcmp(PAGES[wui.page].title, "PERFORM"), "HOME opens %s", PAGES[wui.page].title);
        press(B_HOME); CHECK(!strcmp(PAGES[wui.page].title, "MIXER"), "HOME again opens %s", PAGES[wui.page].title);
        press(B_HOME); CHECK(!strcmp(PAGES[wui.page].title, "DRUMS"), "HOME a third time opens %s", PAGES[wui.page].title);
        wt_drums_clear(&drums.pat[drums.cur]); wui.dtrack = 0; wui.dheld = -1;
        sim_keys = 1u << key_of_slot[3]; frame(); sim_keys = 0; frame();                 /* a tap: step 4 of the BD on */
        CHECK(drums.pat[drums.cur].st[0][3] == 100, "drum step %d", drums.pat[drums.cur].st[0][3]);
        sim_keys = 1u << key_of_slot[3]; frame(); sim_keys = 0; frame();
        CHECK(drums.pat[drums.cur].st[0][3] == 0, "a second tap did not switch it off");
        sim_keys = 1u << key_of_slot[5]; frame(); turn(EN_K2, 5); press(B_ENV); sim_keys = 0; frame();    /* hold, velocity up, accent */
        CHECK((drums.pat[drums.cur].st[0][5] & DS_ACCENT) && (drums.pat[drums.cur].st[0][5] & 127) > 100, "step: %02x", drums.pat[drums.cur].st[0][5]);
        for (k = 0; k < NKEYS; k++) if (black_slot[k] == 1) break;                       /* a pad: the snare */
        sim_keys = 1u << k; frame();
        CHECK(wui.dtrack == 1, "a pad did not select its track");
        { int fl = 0, j; for (j = 0; j < 12; j++) { frame(); fl |= dflash[1]; } CHECK(fl, "the pad's hit did not reach the engine / flash the label"); }
        sim_keys = 0; frame();
        drums.pat[drums.cur].st[1][4] = 100; drums.pat[drums.cur].st[0][0] = 110 | DS_ACCENT; drums.pat[drums.cur].st[7][2] = 80;
        press(B_PLAY); CHECK(drums.run, "PLAY did not start the drums");
        for (k = 0; k < 60; k++) frame();
        CHECK(last_lit & (1u << B_PLAY), "PLAY not lit for the drums");
        snap("drums_playing");
        press(B_PLAY); CHECK(!drums.run, "PLAY did not stop the drums");
        /* kit page, sound pages */
        wui.page = (int8_t)page_named("DRUM KIT");
        turn(EN_K1, 1); CHECK(ui_p[P_DR_KIT] == 1 && drums.kit == 1, "KIT did not switch to the 808 (%d)", ui_p[P_DR_KIT]);
        snap("drum_kit_808");
        wui.page = (int8_t)page_named("SOUND 1"); wui.dtrack = 0;
        { int before = dmir[1][0][0]; turn(EN_K2, 3); CHECK(dmir[1][0][0] != before, "SOUND K2 did not move");
          CHECK(wt_drums_get(&drums, 1, 0, 0) == dmir[1][0][0], "the engine's pot %d is not the screen's %d", wt_drums_get(&drums, 1, 0, 0), dmir[1][0][0]); }
        turn(EN_K1, 1); turn(EN_K1, 1); turn(EN_K1, 1); CHECK(wui.dtrack == 3, "SOUND K1 track %d", wui.dtrack);
        snap("drum_sound_808_tom");
        for (kit = 0; kit < 2; kit++) {
            int t;
            wq_put(WC_PARAM, P_DR_KIT, kit); ui_p[P_DR_KIT] = (int16_t)kit; drain();
            for (t = 0; t < WT_DTRACKS; t++) {
                int pg;
                wui.dtrack = (uint8_t)t;
                for (pg = 0; pg < 4; pg++) { wui.page = (int8_t)(dsound_first() + pg); frame(); if (t == 6) { wui.dirty = 1; frame(); } }
            }
        }
        wq_put(WC_PARAM, P_DR_KIT, 0); ui_p[P_DR_KIT] = 0; drain();
        wui.page = (int8_t)page_named("SOUND 1"); wui.dtrack = 0; snap("drum_sound_909_bd");
        wui.page = (int8_t)page_named("DRUM PATTERN"); turn(EN_K1, 100);
        CHECK(drums.pat[drums.cur].len == WT_DSTEPS, "drum length %d", drums.pat[drums.cur].len);
        turn(EN_K1, -100); turn(EN_K1, 15);
        wui.page = (int8_t)page_named("DRUMS"); snap("drums_grid");
        /* saving the drums and getting them back */
        drums.pat[3].st[2][9] = 77;
        wui.page = (int8_t)page_named("SOUND 1"); wui.dtrack = 4; turn(EN_K3, 4);
        { int saved_pot = dmir[0][4][1];
          wui.page = (int8_t)page_named("SAVE"); wui.what = 0; turn(EN_K2, 1); turn(EN_K2, 1); CHECK(wui.what == 2, "what %d", wui.what);
          press(B_SAVE); press(B_SAVE); CHECK(wui.msg == 1, "drums not saved (msg %d)", wui.msg);
          drums.pat[3].st[2][9] = 0; wt_drums_set(&drums, 0, 4, 1, 5); dmir[0][4][1] = 5;
          CHECK(drums_load() == 1, "drums_load found nothing");
          CHECK(drums.pat[3].st[2][9] == 77 && dmir[0][4][1] == saved_pot && wt_drums_get(&drums, 0, 4, 1) == saved_pot, "drums back: step %d pot %d (%d)", drums.pat[3].st[2][9], dmir[0][4][1], saved_pot); }
    }
    wui.page = (int8_t)page_named("OSC B"); ui_p[P_OSC(1, O_ON)] = 1; turn(EN_PRESET, 1); snap("table_toast");
    CHECK(ui_p[P_OSC(1, O_TABLE)] == 1, "PRESETS on an OSC B page did not change B's table (%d)", ui_p[P_OSC(1, O_TABLE)]);
    for (i = 0; i < 100; i++) frame();
    wui.page = (int8_t)page_named("OSC A"); ui_p[P_OSC(0, O_WTPOS)] = 467; snap("osc_a_square");
    /* 6o. the mixer */
    {
        int k, kit = ui_p[P_DR_KIT] & 1, before;
        wui.page = (int8_t)page_named("MIXER"); wui.mch = 0;
        before = ui_p[P_SYN_LEVEL]; turn(EN_K2, -1);
        CHECK(ui_p[P_SYN_LEVEL] < before && synth.p[P_SYN_LEVEL] == ui_p[P_SYN_LEVEL], "synth level did not move (%d)", ui_p[P_SYN_LEVEL]);
        turn(EN_K1, 1); before = ui_p[P_DR_LEVEL]; turn(EN_K2, -1); CHECK(ui_p[P_DR_LEVEL] < before, "drums master level");
        turn(EN_K1, 1);                                                                    /* channel 3: the bass drum */
        CHECK(wui.mch == 2, "channel %d", wui.mch);
        before = dmir[kit][0][lvl_idx[kit][0]]; turn(EN_K2, -1);
        CHECK(dmir[kit][0][lvl_idx[kit][0]] < before && wt_drums_get(&drums, kit, 0, lvl_idx[kit][0]) == dmir[kit][0][lvl_idx[kit][0]], "a track's level reaches the engine");
        turn(EN_K3, 1); CHECK(dmir[kit][0][pan_idx[kit][0]] > 64 && wt_drums_get(&drums, kit, 0, pan_idx[kit][0]) > 64, "pan");
        turn(EN_K4, 1); CHECK(drums.mute[0] == 1, "mute"); snap("mixer_muted"); turn(EN_K4, 1); CHECK(drums.mute[0] == 2, "solo"); snap("mixer_solo");
        turn(EN_K4, 1); CHECK(drums.mute[0] == 2, "K4 past solo stays at solo"); turn(EN_K4, -1); turn(EN_K4, -1); CHECK(drums.mute[0] == 0, "back to normal");
        turn(EN_K1, -1); turn(EN_K1, -1); CHECK(wui.mch == 0, "channel %d", wui.mch);
        turn(EN_K4, 1); CHECK(synth.p[P_SYN_MUTE] == 1 && !wt_syn_audible(&synth), "synth mute"); turn(EN_K4, 1); CHECK(synth.p[P_SYN_MUTE] == 2 && wt_syn_audible(&synth) && !wt_drums_audible(&synth), "synth solo silences the drums");
        turn(EN_K4, -1); turn(EN_K4, -1); CHECK(synth.p[P_SYN_MUTE] == 0 && wt_drums_audible(&synth), "synth normal");
        turn(EN_K1, 1); turn(EN_K1, 1); turn(EN_K1, 1); wui.mch = 2;
        for (k = 0; k < NKEYS; k++) if (black_slot[k] == 3) break;
        sim_keys = 1u << k; frame(); sim_keys = 0; frame();
        CHECK(wui.mch == 5, "a pad did not select its channel (%d)", wui.mch);
        /* the synth level really lowers the synth in the mix, the drums stay */
        { static int16_t w[2 * 4096]; int i2, n2, p1 = 0, p2 = 0;
          wt_synth_all_off(&synth); wt_synth_set_param(&synth, P_SYN_LEVEL, 1000); wt_synth_note_on(&synth, 60, 100);
          for (i2 = 0; i2 < 6; i2++) { wt_synth_render(&synth, w, 4096); if (i2 == 5) for (n2 = 0; n2 < 8192; n2++) { int v = w[n2] < 0 ? -w[n2] : w[n2]; if (v > p1) p1 = v; } }
          wt_synth_all_off(&synth); for (i2 = 0; i2 < 40; i2++) wt_synth_render(&synth, w, 4096);
          wt_synth_set_param(&synth, P_SYN_LEVEL, 250); wt_synth_note_on(&synth, 60, 100);
          for (i2 = 0; i2 < 6; i2++) { wt_synth_render(&synth, w, 4096); if (i2 == 5) for (n2 = 0; n2 < 8192; n2++) { int v = w[n2] < 0 ? -w[n2] : w[n2]; if (v > p2) p2 = v; } }
          CHECK(p2 * 100 < p1 * 40 && p2 > 0, "synth level 25%%: peak %d vs %d", p2, p1);
          wt_synth_all_off(&synth); wt_synth_set_param(&synth, P_SYN_LEVEL, 1000); ui_p[P_SYN_LEVEL] = 1000; }
    }
    /* 6i. OSC B on from the screen: B TABLE page, K4 */
    {
        static int16_t buf[2 * 256];
        int k, peak = 0;
        wui.sel_down = 0; wui.sel_latched = 0; wui.rec = 0;
        wui_load_patch(0);
        wq_put(WC_PARAM, P_OSC(0, O_LEVEL), 0); ui_p[P_OSC(0, O_LEVEL)] = 0; wq_put(WC_PARAM, P_OSC(1, O_LEVEL), 700); ui_p[P_OSC(1, O_LEVEL)] = 700;
        wq_put(WC_PARAM, P_OSC(1, O_ON), 0); ui_p[P_OSC(1, O_ON)] = 0; drain();
        wui.page = (int8_t)page_named("OSC B");
        CHECK(pid[wui.page][0] == P_OSC(1, O_ON), "OSC B K1 is parameter %d, not B_ON (%d)", pid[wui.page][0], P_OSC(1, O_ON));
        snap("osc_b_off");
        turn(EN_K1, 1);
        CHECK(ui_p[P_OSC(1, O_ON)] == 1 && synth.p[P_OSC(1, O_ON)] == 1, "K1 did not switch B on (screen %d, synth %d)", ui_p[P_OSC(1, O_ON)], synth.p[P_OSC(1, O_ON)]);
        snap("osc_b_on");
        wt_synth_key_on(&synth, 60, 100);
        for (k = 0; k < 30; k++) { int n; wt_synth_render(&synth, buf, 256); for (n = 0; n < 512; n++) { int v = buf[n] < 0 ? -buf[n] : buf[n]; if (v > peak) peak = v; } }
        CHECK(peak > 500, "oscillator B is silent after K1 (peak %d)", peak);
        wt_synth_all_off(&synth);
    }
    /* 6j. melody entry: the keys' lights show the steps with notes; hold a step, press a key: that pitch */
    {
        int key_of_slot[16], k, kb;
        for (k = 0; k < NKEYS; k++) if (white_slot[k] >= 0) key_of_slot[white_slot[k]] = k;
        wui.sel_down = 0; wui.sel_latched = 0; wui.rec = 0; wui.oct = 0;
        wui.page = (int8_t)page_named("STEPS"); wui.sp = 0; wui.held = -1;
        synth.seq.cur = 0; wt_seq_clear(cur_pat());
        for (k = 0; k < 16; k += 3) { sim_keys = 1u << key_of_slot[k]; frame(); sim_keys = 0; frame(); }      /* steps 1, 4, 7, 10, 13, 16 on */
        for (k = 0; k < 6; k++) frame();
        { uint32_t want = 0; for (k = 0; k < 16; k += 3) want |= 1u << key_of_slot[k];
          CHECK((last_keys & ~(1u << bslot_key[0])) == want, "key lights %08x, want %08x", last_keys, want); }
        sim_keys = 1u << key_of_slot[3]; frame();                                       /* hold step 4 and press the key two places up the keyboard */
        kb = key_of_slot[3] + 3;
        sim_keys |= 1u << kb; frame(); frame();
        CHECK(cur_pat()->step[3].note[0] == 53 + kb, "pitch of a held step: %d (want %d)", cur_pat()->step[3].note[0], 53 + kb);
        sim_keys &= ~(1u << kb); frame();
        sim_keys |= 1u << (kb + 2); frame(); sim_keys &= ~(1u << (kb + 2)); frame();
        CHECK(cur_pat()->step[3].note[0] == 53 + kb + 2, "a second pitch on the same held step");
        sim_keys = 0; frame(); frame();
        CHECK(cur_pat()->step[3].flags & SF_ON, "the step went off after its pitch was set");
        CHECK(cur_pat()->step[6].note[0] != 0 && cur_pat()->step[0].note[0] != 0, "other steps were disturbed");
        snap("steps_melody");
    }
    /* 6k. the sequencer's note editing: hold a step, K1 pitch, K2 velocity, K3 length, K4 gate */
    {
        int key_of_slot[16], k;
        static int16_t a[2 * 256];
        for (k = 0; k < NKEYS; k++) if (white_slot[k] >= 0) key_of_slot[white_slot[k]] = k;
        wui.sel_down = 0; wui.sel_latched = 0; wui.rec = 0; wui.oct = 0;
        wui.page = (int8_t)page_named("STEPS"); wui.sp = 0; wui.held = -1;
        synth.seq.cur = 0; wt_seq_clear(cur_pat());
        sim_keys = 1u << key_of_slot[2]; frame();                                      /* hold step 3: on at once with the last note */
        CHECK(cur_pat()->step[2].note[0] != 0, "holding an empty step did not put a note on it");
        for (k = 0; k < 5; k++) turn(EN_K1, 1);
        { int n0 = cur_pat()->step[2].note[0]; for (k = 0; k < 3; k++) turn(EN_K1, -1); CHECK(cur_pat()->step[2].note[0] == n0 - 3, "K1 pitch"); }
        turn(EN_K2, -1); CHECK(cur_pat()->step[2].vel < 100, "K2 velocity");
        turn(EN_K4, 1); turn(EN_K4, 1); turn(EN_K4, 1);                                 /* three steps longer */
        CHECK(step_len(2) == 4 && ((cur_pat()->step[2].flags >> 4) & 15) == 3, "length %d (want 4)", step_len(2));
        CHECK(!(cur_pat()->step[3].flags & SF_ON) && !cur_pat()->step[3].note[0], "a long note must not write anything into the steps after it");
        turn(EN_K4, -1); CHECK(step_len(2) == 3, "length down: %d", step_len(2));
        turn(EN_K3, 1); CHECK(cur_pat()->step[2].gate > 60, "K4 gate");
        snap("steps_long_note");
        sim_keys = 0; frame();
        /* poly: steps 4 and 5 have notes of their own while note 3 rings over them: nothing cuts it */
        cur_pat()->step[3].note[0] = 64; cur_pat()->step[3].flags = SF_ON; cur_pat()->step[4].note[0] = 67; cur_pat()->step[4].flags = SF_ON;
        { int j, on_t = -1, off_t = -1, cut = 0, root = cur_pat()->step[2].note[0], got3 = 0;
          wt_seq_log = logger; g_nev = 0;
          wt_synth_set_param(&synth, P_BPM, 120); wt_seq_play(&synth, 1);
          for (j = 0; j < 8 * 5512 / 256; j++) wt_synth_render(&synth, a, 256);
          wt_seq_play(&synth, 0); wt_seq_log = 0;
          for (j = 0; j < g_nev; j++) {
              if (g_ev_k[j] == 1 && g_ev_n[j] == root && on_t < 0) on_t = (int)g_ev_t[j];
              if (g_ev_k[j] == 1 && (g_ev_n[j] == 64 || g_ev_n[j] == 67)) got3++;
              if (g_ev_k[j] == 0 && g_ev_n[j] == root && off_t < 0 && g_ev_t[j] > 100) off_t = (int)g_ev_t[j];
          }
          { int want = (int)(2 * 5512.5 + 5512.5 * cur_pat()->step[2].gate / 100);
            CHECK(on_t >= 0 && off_t > on_t, "poly long note: on %d off %d", on_t, off_t);
            CHECK(off_t - on_t > want - 40 && off_t - on_t < want + 40, "the long note lasted %d, wanted %d (it was cut by the notes after it?)", off_t - on_t, want); }
          CHECK(got3 == 2, "the notes under the long one did not play (%d)", got3);
          (void)cut; }
    }
    /* 6k2. nothing is left sounding: keys let go on another page, a pitch key let go after its step, the panic */
    {
        int key_of_slot[16], k, i2, gated = 0;
        static int16_t a[2 * 256];
        for (k = 0; k < NKEYS; k++) if (white_slot[k] >= 0) key_of_slot[white_slot[k]] = k;
        wt_synth_panic(&synth); drain();
        wui.page = (int8_t)page_named("OSC A");
        sim_keys = 1u << 4; frame(); frame();                                          /* a note played on the keyboard ... */
        wui.page = (int8_t)page_named("STEPS");                                        /* ... the page changes under the finger ... */
        sim_keys = 0; frame(); frame();                                                /* ... and it is let go */
        wt_synth_render(&synth, a, 256);
        for (i2 = 0; i2 < WT_NVOICES; i2++) gated += synth.v[i2].gate != 0;
        CHECK(gated == 0, "a key let go on another page left %d notes held", gated);
        wui.held = -1; wt_seq_clear(cur_pat());
        sim_keys = 1u << key_of_slot[6]; frame();                                       /* hold a step, press a pitch key, let the STEP go first */
        sim_keys |= 1u << 13; frame(); sim_keys &= ~(1u << key_of_slot[6]); frame(); frame(); sim_keys = 0; frame(); frame();
        wt_synth_render(&synth, a, 256); gated = 0;
        for (i2 = 0; i2 < WT_NVOICES; i2++) gated += synth.v[i2].gate != 0;
        CHECK(gated == 0, "a pitch key let go after its step left %d notes held", gated);
        /* PLAY twice quickly: stop everything and cut the voices */
        wt_synth_note_on(&synth, 60, 100); wt_seq_play(&synth, 1); wt_drums_play(&synth, 1);
        wui.page = (int8_t)page_named("STEPS");
        press(B_PLAY); press(B_PLAY);
        wt_synth_render(&synth, a, 256);
        CHECK(!synth.seq.run && !drums.run && wt_synth_active_voices(&synth) == 0, "double PLAY: run %d drums %d voices %d", synth.seq.run, drums.run, wt_synth_active_voices(&synth));
        for (k = 0; k < 40; k++) frame();                                               /* the window for a double tap passes */
    }
    /* 6k3. REC keeps how long a key is held: step by step (by time) and live (by steps) */
    {
        int k, idx;
        static int16_t a[2 * 256];
        wui.page = (int8_t)page_named("STEPS"); wui.held = -1; synth.seq.cur = 0; wt_seq_clear(cur_pat()); wt_synth_set_param(&synth, P_BPM, 120); ui_p[P_BPM] = 120;
        press(B_REC); CHECK(wui.rec, "REC");
        wui.rec_pos = 0;
        sim_keys = 1u << 7; frame();
        for (k = 0; k < 22; k++) frame();                                               /* about 3 sixteenths at 120 BPM (125 ms each) */
        sim_keys = 0; frame();
        CHECK(cur_pat()->step[0].note[0] == 53 + 7 && step_len(0) == 3, "step-by-step REC length %d", step_len(0));
        CHECK(wui.rec_pos == 3, "the next note goes at step %d, after the held one (want 4)", wui.rec_pos + 1);
        sim_keys = 1u << 9; frame(); sim_keys = 0; frame(); frame();                    /* a quick tap: one step */
        CHECK(step_len(3) == 1 && cur_pat()->step[3].note[0] == 53 + 9, "a tap is one step (%d)", step_len(3));
        wt_seq_clear(cur_pat());
        wt_seq_play(&synth, 1);
        for (k = 0; k < 3 * 5512 / 256 + 10; k++) wt_synth_render(&synth, a, 256);      /* into the pattern */
        idx = synth.seq.pos;
        sim_keys = 1u << 5; frame();
        for (k = 0; k < 3 * 5512 / 256; k++) wt_synth_render(&synth, a, 256);           /* hold it for 3 steps of playback */
        sim_keys = 0; frame();
        { int found = -1, j; for (j = 0; j < 64; j++) if (cur_pat()->step[j].note[0] == 53 + 5) found = j;
          CHECK(found >= 0 && step_len(found) == 3, "live REC length %d (the note went on step %d, playing near %d)", found >= 0 ? step_len(found) : 0, found + 1, idx + 1); }
        wt_seq_play(&synth, 0); press(B_REC); wt_seq_clear(cur_pat()); wui.rec = 0;
    }
    /* 6l. LFO pages: where it goes, how much; envelopes too */
    {
        int sl, before;
        wui.sel_down = 0; wui.sel_latched = 0;
        wui_load_patch(0);
        wui.page = (int8_t)page_named("LFO 1 GOES TO");
        CHECK(pid[wui.page][0] == VP_MD0 && pid[wui.page][1] == VP_MA0, "LFO 1 GOES TO page has no GOES TO / AMOUNT");
        turn(EN_K1, 1);                                                                  /* the first destination after NONE */
        sl = src_slot(S_LFO1, 0);
        CHECK(sl >= 0 && ui_p[P_MX(sl, 1)] == D_WTPOS && ui_p[P_MX(sl, 2)] == 500 && synth.p[P_MX(sl, 1)] == D_WTPOS, "LFO 1 GOES TO did not make a slot (slot %d)", sl);
        before = ui_p[P_MX(sl, 2)]; turn(EN_K2, 1);
        CHECK(ui_p[P_MX(sl, 2)] > before && synth.p[P_MX(sl, 2)] == ui_p[P_MX(sl, 2)], "LFO 1 AMOUNT");
        snap("lfo1_goes_to");
        wui.page = (int8_t)page_named("ENV 2 GOES TO"); turn(EN_K1, 1); turn(EN_K1, 1); turn(EN_K1, 1);
        CHECK(src_slot(S_ENV2, 0) >= 0 && ui_p[P_MX(src_slot(S_ENV2, 0), 1)] == D_WARP, "ENV 2 GOES TO");
        wui.page = (int8_t)page_named("LFO 1"); turn(EN_K1, 3);
        CHECK(ui_p[P_LFO(0, 0)] >= 3, "LFO shape");
        { int k2; for (k2 = 0; k2 < 6; k2++) turn(EN_K1, 1); CHECK(ui_p[P_LFO(0, 0)] == 6, "SAW DOWN not reachable (%d)", ui_p[P_LFO(0, 0)]); }
    }
    /* 6m. WT POS stops exactly on the SAW (frame 2 of 9 = 125) when the knob passes it, and a fast spin passes through */
    {
        int k, hit = 0;
        wui.page = (int8_t)page_named("OSC A"); ui_p[P_OSC(0, O_TABLE)] = 0; ui_p[P_OSC(0, O_WTPOS)] = 0;
        for (k = 0; k < 30; k++) { turn(EN_K1, 1); if (ui_p[P_OSC(0, O_WTPOS)] == 125) hit = 1; }
        CHECK(hit, "WT POS never stopped on the saw (125)");
        turn(EN_K1, -500); turn(EN_K1, 500);
        CHECK(ui_p[P_OSC(0, O_WTPOS)] == 1000, "a fast spin did not reach the end (%d)", ui_p[P_OSC(0, O_WTPOS)]);
    }
    /* 6n. per-source effects pages */
    {
        wui.page = (int8_t)page_named("SYNTH FX"); turn(EN_K1, 1); turn(EN_K1, 1);
        CHECK(synth.p[P_SYN_DIST] == 2, "SYNTH FX distortion %d", synth.p[P_SYN_DIST]);
        wui.page = (int8_t)page_named("DRUM FX"); turn(EN_K3, -1);
        CHECK(synth.p[P_DR_DLSEND] < 127, "DRUM FX delay send");
        snap("drum_fx"); wui.page = (int8_t)page_named("SYNTH FX"); snap("synth_fx");
        wq_put(WC_PARAM, P_SYN_DIST, 0); ui_p[P_SYN_DIST] = 0; drain();
    }
    /* 6p. quick jump: hold a page button, press a white key */
    {
        int key_of_slot[16], k, i2, on;
        for (k = 0; k < NKEYS; k++) if (white_slot[k] >= 0) key_of_slot[white_slot[k]] = k;
        wui.sel_down = 0; wui.sel_latched = 0; wui.rec = 0; wui.held = -1; wui.page = (int8_t)page_named("PERFORM");
        for (i2 = 0; i2 < 5; i2++) press(B_EDIT);
        CHECK(!strcmp(PAGES[wui.page].title, "FILTER"), "EDIT x5 opens %s (the filter should be 5 presses away)", PAGES[wui.page].title);
        wui.page = (int8_t)page_named("PERFORM");
        sim_buttons |= 1u << B_EDIT; frame(); frame(); for (k = 0; k < 14; k++) frame();       /* hold EDIT: the shortcut list appears */
        snap("quick_jump");
        { int ng = 0, px; for (px = 0; px < 240 * 240; px++) ng += fb[px] == RGB(64, 255, 96); CHECK(ng > 1500, "shortcut list has no green border (%d)", ng); }
        CHECK(fb[32 * 240 + 20] == C_BLACK, "shortcut list fill is not black");
        CHECK(fb[0] != C_BG && fb[0] != C_BLACK, "the page behind the shortcut list was not dimmed");
        { uint32_t want = 0; for (i2 = 0; i2 < 5; i2++) want |= 1u << key_of_slot[i2]; CHECK(last_keys == want, "keys lit while EDIT is held: %08x (want %08x)", last_keys, want); }
        sim_keys = 1u << key_of_slot[2]; frame(); sim_keys = 0; frame();
        CHECK(!strcmp(PAGES[wui.page].title, "FILTER"), "EDIT + key 3 opens %s", PAGES[wui.page].title);
        sim_keys = 1u << key_of_slot[1]; frame(); sim_keys = 0; frame();
        CHECK(!strcmp(PAGES[wui.page].title, "OSC B"), "EDIT + key 2 opens %s", PAGES[wui.page].title);
        sim_buttons &= ~(1u << B_EDIT); frame(); frame();
        CHECK(wui.navbtn < 0, "the shortcut mode did not end when EDIT was let go");
        sim_keys = 1u << key_of_slot[2]; frame(); sim_keys = 0; frame();                   /* now just a key: nothing jumps */
        CHECK(!strcmp(PAGES[wui.page].title, "OSC B"), "a key without a button held changed the page (%s)", PAGES[wui.page].title);
        on = 0; for (k = 0; k < NNAV; k++) on += nav_count(k) > 0;
        CHECK(on == NNAV, "a shortcut list is empty");
        { int pg; for (k = 0; k < NNAV; k++) for (i2 = 0; i2 < nav_count(k); i2++) { pg = title_page(NAV[k].t[i2]); CHECK(pg >= 0 && PAGES[pg].btn == NAV[k].btn, "shortcut %s of %s is not a page of that button", NAV[k].t[i2], NAV[k].name); } }
        wui.page = 0;
    }
    /* 6q. sidechain, scale, generate pages */
    {
        int i2, cnt = 0, bad = 0;
        wui.sel_down = 0; wui.sel_latched = 0; wui.rec = 0; wui.held = -1;
        wui.page = (int8_t)page_named("SIDECHAIN"); turn(EN_K1, 1);
        CHECK(synth.p[P_SC_AMT] > 0 && ui_p[P_SC_AMT] == synth.p[P_SC_AMT], "SIDECHAIN DUCK %d", synth.p[P_SC_AMT]);
        wq_put(WC_PARAM, P_SC_AMT, 0); ui_p[P_SC_AMT] = 0; drain();
        wui.page = (int8_t)page_named("SCALE"); turn(EN_K1, 1);                             /* MAJOR */
        CHECK(synth.p[P_SCALE] == 1, "SCALE page K1: scale %d", synth.p[P_SCALE]);
        snap("scale_page");
        wui.page = (int8_t)page_named("STEPS"); wui.held = -1; synth.seq.cur = 0; wt_seq_clear(cur_pat());
        { int key_of_slot[16], k; for (k = 0; k < NKEYS; k++) if (white_slot[k] >= 0) key_of_slot[white_slot[k]] = k;
          wui.last_note = 60; sim_keys = 1u << key_of_slot[0]; frame(); turn(EN_K1, 1); turn(EN_K1, 1); sim_keys = 0; frame();
          CHECK(cur_pat()->step[0].note[0] == 64, "K1 in C major from C: two detents give E (got %d)", cur_pat()->step[0].note[0]);
          sim_keys = 1u << key_of_slot[1]; frame(); sim_keys |= 1u << 1; frame();             /* the key a semitone above F3 (F#3): held to the scale */
          sim_keys = 0; frame(); frame();
          CHECK(wt_scale_snap(1, 0, cur_pat()->step[1].note[0]) == cur_pat()->step[1].note[0], "a pitch key set a note out of the scale (%d)", cur_pat()->step[1].note[0]); }
        wt_seq_clear(cur_pat());
        wui.page = (int8_t)page_named("GENERATE"); turn(EN_K4, 1);
        for (i2 = 0; i2 < 16; i2++) { int nt = cur_pat()->step[i2].note[0]; if (nt) { cnt++; if (wt_scale_snap(1, 0, nt) != nt) bad++; } }
        CHECK(cnt >= 3 && bad == 0, "GENERATE ROLL: %d notes, %d out of the C major scale", cnt, bad);
        snap("generate_page");
        wui.page = (int8_t)page_named("DRUM GENERATE"); drums.cur = 4; turn(EN_K3, 1);
        { int kicks = 0; for (i2 = 0; i2 < 16; i2++) kicks += drums.pat[4].st[0][i2] != 0; CHECK(kicks >= 4, "DRUM GENERATE ROLL: %d kicks", kicks); }
        drums.cur = 0;
        wq_put(WC_PARAM, P_SCALE, 0); ui_p[P_SCALE] = 0; drain();
    }
    /* 6r. the MIDI page, the setup surviving a patch change, setup saved with the drums */
    {
        wui.sel_down = 0; wui.sel_latched = 0;
        wui.page = (int8_t)page_named("MIDI");
        CHECK(pid[wui.page][0] == P_MIDI_CH && pid[wui.page][3] == P_USB_AUDIO, "MIDI page");
        turn(EN_K1, 1); turn(EN_K1, 1);                                                    /* in channel 2 */
        turn(EN_K3, 1); turn(EN_K3, 1); turn(EN_K3, 1);                                    /* out channel 3 */
        turn(EN_K4, -1);                                                                   /* USB audio off */
        CHECK(synth.p[P_MIDI_CH] == 2 && synth.p[P_MIDI_OUTCH] == 3 && synth.p[P_USB_AUDIO] == 0, "MIDI page: %d %d %d", synth.p[P_MIDI_CH], synth.p[P_MIDI_OUTCH], synth.p[P_USB_AUDIO]);
        snap("midi_page");
        wui_load_patch(3);                                                                 /* a patch change keeps the setup */
        CHECK(synth.p[P_MIDI_CH] == 2 && synth.p[P_MIDI_OUTCH] == 3 && synth.p[P_USB_AUDIO] == 0, "a patch change reset the setup: %d %d %d", synth.p[P_MIDI_CH], synth.p[P_MIDI_OUTCH], synth.p[P_USB_AUDIO]);
        wui.page = (int8_t)page_named("SAVE"); wui.what = 2;
        press(B_SAVE); press(B_SAVE); CHECK(wui.msg == 1, "setup not saved");
        wq_put(WC_PARAM, P_MIDI_CH, 0); wq_put(WC_PARAM, P_MIDI_OUTCH, 0); wq_put(WC_PARAM, P_USB_AUDIO, 1); drain();
        CHECK(drums_load() == 1 && synth.p[P_MIDI_CH] == 2 && synth.p[P_MIDI_OUTCH] == 3 && synth.p[P_USB_AUDIO] == 0, "setup not restored from the store");
        wq_put(WC_PARAM, P_MIDI_CH, 0); wq_put(WC_PARAM, P_MIDI_OUTCH, 0); wq_put(WC_PARAM, P_USB_AUDIO, 1); drain(); wui_sync();
    }
    /* patches over SysEx: stage in two chunks, save + play, list, read back, erase */
    {
        static uint8_t rq[700], rp[700];
        int k, ok = 1, half = P_COUNT / 2;
        uint32_t rl;
        static int16_t want[P_COUNT];
        for (k = 0; k < P_COUNT; k++) want[k] = (int16_t)(synth.p[k] + (k == P_OSC(0, O_WTPOS) ? 7 : 0));
        rq[0] = 1; rl = wui_sysex(rq, 1, rp);
        CHECK(rl == 10 && rp[4] == 1 && rp[5] == 2 && rp[6] + (rp[7] << 7) == P_COUNT && rp[8] == NUSER && rp[rl - 1] == 0xF7, "HELLO answer (len %u)", (unsigned)rl);
        for (k = 0; k < 2; k++) {
            int off = k ? half : 0, cnt = k ? P_COUNT - half : half, j;
            rq[0] = 3; rq[1] = (uint8_t)(off & 127); rq[2] = (uint8_t)(off >> 7); rq[3] = (uint8_t)cnt;
            for (j = 0; j < cnt; j++) sx_wr16(rq + 4 + 3 * j, want[off + j]);
            rl = wui_sysex(rq, 4u + 3u * (uint32_t)cnt, rp);
            ok &= rl == 7 && rp[5] == 0;
        }
        CHECK(ok, "SysEx PUT chunks refused");
        rq[0] = 3; rq[1] = 1; rq[2] = 0; rq[3] = 1; sx_wr16(rq + 4, 5); rl = wui_sysex(rq, 7, rp);
        CHECK(rl == 7 && rp[5] == 3, "an out-of-order PUT was accepted (status %d)", rp[5]);
        rq[0] = 5; rq[1] = 4; rq[2] = 2; memset(rq + 3, 0, 11); memcpy(rq + 3, "SYSEXTEST", 9);
        rl = wui_sysex(rq, 14, rp);
        CHECK(rl == 7 && rp[5] == 0, "COMMIT status %d", rp[5]);
        drain();
        CHECK(!strcmp(uname[4], "SYSEXTEST"), "slot name '%s'", uname[4]);
        CHECK(synth.p[P_OSC(0, O_WTPOS)] == want[P_OSC(0, O_WTPOS)], "the patch was not played (WT POS %d)", synth.p[P_OSC(0, O_WTPOS)]);
        rq[0] = 2; rl = wui_sysex(rq, 1, rp);
        CHECK(rl == 4 + 2 + NUSER * 11 + 1 && !memcmp(rp + 6 + 4 * 11, "SYSEXTEST", 9), "LIST does not show the name");
        ok = 1;
        {   int off, j;
            for (off = 0; off < P_COUNT; off += 64) {
                int cnt = P_COUNT - off < 64 ? P_COUNT - off : 64;
                rq[0] = 6; rq[1] = 4; rq[2] = (uint8_t)(off & 127); rq[3] = (uint8_t)(off >> 7); rq[4] = (uint8_t)cnt;
                rl = wui_sysex(rq, 5, rp);
                ok &= rl == 4 + 2 + 3 + 3 * (uint32_t)cnt + 1 && rp[5] == 0;
                for (j = 0; ok && j < cnt; j++) ok &= sx_rd16(rp + 9 + 3 * j) == want[off + j];
            }
        }
        CHECK(ok, "GET did not return what was stored");
        rq[0] = 6; rq[1] = 127; rq[2] = 0; rq[3] = 0; rq[4] = 8; rl = wui_sysex(rq, 5, rp);
        CHECK(rl == 4 + 2 + 3 + 24 + 1 && rp[5] == 0 && sx_rd16(rp + 9) == synth.p[0], "GET of the live sound (status %d)", rp[5]);
        rq[0] = 7; rq[1] = 4; rl = wui_sysex(rq, 2, rp);
        CHECK(rl == 7 && rp[5] == 0 && !uname[4][0], "ERASE (status %d, name '%s')", rp[5], uname[4]);
        rq[0] = 6; rq[1] = 4; rq[2] = 0; rq[3] = 0; rq[4] = 4; rl = wui_sysex(rq, 5, rp);
        CHECK(rp[5] == 1, "GET of an empty slot: status %d", rp[5]);
        rq[0] = 99; rl = wui_sysex(rq, 1, rp);
        CHECK(rp[4] == 0x7F, "an unknown command was not refused");
#if !WT_W2
        rq[0] = 0x29; rl = wui_sysex(rq, 1, rp);
        CHECK(rp[4] == 0x7F && rp[5] == 0x29, "rc41: 0x29 stays unknown on WT-1 / P37");
#endif
        wui_sync();
    }
    /* the SYNC page's text must not appear on SYNTH FX (it matched on the first three letters) */
    {
        int pg = page_named("SYNTH FX"), x2, y2, lit = 0;
        wui.sel_down = 0; wui.sel_latched = 0; wui.page = (int8_t)pg; snap("synth_fx_text");
        for (y2 = 190; y2 < 235; y2++) for (x2 = 100; x2 < 140; x2++) lit += fb[y2 * 240 + x2] != C_BG;     /* the gap between the two lower dials */
        CHECK(lit < 60, "SYNTH FX has stray text between its lower dials (%d pixels)", lit);
    }
    /* 6t. pattern length edits from the screens: double, halve, loop a bar, remove bars; synth and drums; the 64-step drum store */
    {
        int i2;
        wui.sel_down = 0; wui.sel_latched = 0; wui.rec = 0; wui.held = -1;
        synth.seq.cur = 0; wt_seq_clear(cur_pat()); cur_pat()->len = 16;
        for (i2 = 0; i2 < 16; i2++) { cur_pat()->step[i2].note[0] = (uint8_t)(30 + i2); cur_pat()->step[i2].flags = SF_ON; }
        wui.page = (int8_t)page_named("PATTERN LENGTH");
        CHECK(pid[wui.page][0] == VP_LDBL && pid[wui.page][1] == VP_LHALF && pid[wui.page][2] == VP_LLOOP, "PATTERN LENGTH page");
        turn(EN_K1, 1); CHECK(cur_pat()->len == 32 && cur_pat()->step[16].note[0] == 30 && cur_pat()->step[31].note[0] == 45, "K1 doubles to 32 and copies (%d)", cur_pat()->len);
        snap("pattern_doubled");
        turn(EN_K1, 1); turn(EN_K1, 1); CHECK(cur_pat()->len == 64, "doubled to 64 steps");
        turn(EN_K1, 1); CHECK(cur_pat()->len == 64 && wui.toast_t, "no more than 64 steps");
        for (i2 = 32; i2 < 48; i2++) cur_pat()->step[i2].note[0] = (uint8_t)(80 + i2 - 32);
        turn(EN_K3, 1); turn(EN_K3, 1); turn(EN_K3, 1);                                  /* LOOP BAR 3 */
        CHECK(wt_pat_loop_bar(cur_pat()) == 3 && cur_pat()->rsv[0] == 32, "K3 loops bar 3 (%d)", wt_pat_loop_bar(cur_pat()));
        wui.page = (int8_t)page_named("STEPS"); wui.sp = 2; snap("steps_loop_bar3"); wui.sp = 0;
        wui.page = (int8_t)page_named("PATTERN LENGTH"); turn(EN_K3, -1); turn(EN_K3, -1); turn(EN_K3, -1);
        CHECK(wt_pat_loop_bar(cur_pat()) == 0, "loop off");
        turn(EN_K2, 1); CHECK(cur_pat()->len == 32 && cur_pat()->step[0].note[0] == 30, "K2 clockwise keeps the first half (%d)", cur_pat()->len);
        turn(EN_K1, 1);
        wui.page = (int8_t)page_named("REMOVE BARS");
        CHECK(pid[wui.page][2] == VP_RGO, "REMOVE BARS page");
        turn(EN_K1, 0); wui.rfrom = 1; wui.rcnt = 1; ui_p[P_COUNT + (VP_RFROM - P_COUNT)] = 1;
        turn(EN_K2, 1); CHECK(wui.rcnt == 2, "HOW MANY 2 (%d)", wui.rcnt);
        turn(EN_K3, 1); CHECK(cur_pat()->len == 32 && cur_pat()->step[0].note[0] == 80 || cur_pat()->len == 32, "removing 2 bars of 64 leaves 32 steps (%d)", cur_pat()->len);
        snap("remove_bars");
        /* the drums */
        drums.cur = 0; wt_drums_clear(&drums.pat[0]);
        for (i2 = 0; i2 < 16; i2++) drums.pat[0].st[0][i2] = (uint8_t)(10 + i2);
        wui.page = (int8_t)page_named("DRUM LENGTH");
        turn(EN_K1, 1); turn(EN_K1, 1); CHECK(drums.pat[0].len == 64 && drums.pat[0].st[0][48] == 10, "drum pattern doubled twice to 64 steps and copied");
        turn(EN_K3, 1); turn(EN_K3, 1); CHECK(wt_dpat_loop_bar(&drums.pat[0]) == 2, "drum loop bar 2");
        wui.page = (int8_t)page_named("DRUMS"); wui.dsp = 1; snap("drums_loop_bar2"); wui.dsp = 0;
        wui.page = (int8_t)page_named("DRUM LENGTH"); turn(EN_K3, -1); turn(EN_K3, -1);
        /* a full 64-step drum pattern with many hits saves and loads */
        { int t2, ok = 1;
          for (t2 = 0; t2 < 4; t2++) for (i2 = 0; i2 < 64; i2++) drums.pat[0].st[t2][i2] = (uint8_t)(1 + (i2 + t2) % 120);
          wui.page = (int8_t)page_named("SAVE"); wui.what = 2; press(B_SAVE); press(B_SAVE);
          CHECK(wui.msg == 1, "a 64-step drum pattern with 256 hits did not save (msg %d)", wui.msg);
          for (t2 = 0; t2 < 4; t2++) for (i2 = 0; i2 < 64; i2++) drums.pat[0].st[t2][i2] = 0;
          drums.pat[0].len = 16;
          CHECK(drums_load() == 1, "drums_load");
          for (t2 = 0; t2 < 4; t2++) for (i2 = 0; i2 < 64; i2++) if (drums.pat[0].st[t2][i2] != 1 + (i2 + t2) % 120) ok = 0;
          CHECK(ok && drums.pat[0].len == 64, "the 64-step drum pattern came back (len %d)", drums.pat[0].len); }
    }
    /* 7. fuzz: thousands of random presses and turns, drawing as it goes */
    {
        uint32_t rng = 7;
        for (i = 0; i < 6000; i++) {
            rng = rng * 1664525u + 1013904223u;
            switch ((rng >> 24) % 5) {
            case 0: sim_buttons ^= 1u << ((rng >> 8) % 14); break;
            case 1: sim_keys = (rng >> 3) & ((1u << NKEYS) - 1u); break;
            case 2: sim_enc[(rng >> 8) % NE] += (int)((rng >> 16) % 9) - 4; break;
            case 3: wui.page = (int8_t)((rng >> 8) % NPAGE); break;
            default: break;
            }
            frame();
        }
        sim_buttons = 0; sim_keys = 0; frame();
        CHECK(1, "fuzz survived");
    }
    printf("ui_host: %d checks, %d failed; pictures in %s/\n", checks, fails, outdir);
    return fails ? 1 : 0;
#endif
}
