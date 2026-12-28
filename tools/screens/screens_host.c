/* SPDX-License-Identifier: GPL-3.0-only
 * Every screen the WT-2 firmware draws on the FM-1, rendered by the firmware's own drawing code on the Mac.
 * It reuses tests/ui_host.c (wt_ui.c + gfx.c painting into a 240x240 picture, buttons and knobs scripted) and
 * only adds a script that visits every page, overlay and message, and the one-shot system screens of
 * main_wt.c / panel.c / wt1.c (re-drawn here with the same draw_text_box calls, since those files need the chip).
 * Writes <out>/raw/NNN_name.ppm and <out>/screens.tsv; tools/screens/make_screens.py turns them into PNGs.
 * Build: tools/screens/build.sh  (VARIANT=wt2: -DWT_NODRUMS=1). Nothing here changes the firmware. */
#define main ui_host_main
#include "../../tests/ui_host.c"
#undef main

static FILE *meta;
static int nshot;
static const char *BTN_NAME[] = {"FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ", "PLAY", "REC", "OCT-", "OCT+"};

static void write_ppm(const char *name)
{
    char path[512]; FILE *f; int i;
    snprintf(path, sizeof path, "%s/raw/%03d_%s.ppm", outdir, nshot, name);
    f = fopen(path, "wb"); if (!f) { perror(path); exit(1); }
    fprintf(f, "P6\n240 240\n255\n");
    for (i = 0; i < 240 * 240; i++) { uint16_t v = fb[i]; fputc((v >> 11) * 255 / 31, f); fputc(((v >> 5) & 63) * 255 / 63, f); fputc((v & 31) * 255 / 31, f); }
    fclose(f);
}
/* group | name | title | how to reach | what it shows */
static void rec(const char *group, const char *name, const char *how, const char *what)
{
    write_ppm(name);
    fprintf(meta, "%03d\t%s\t%s\t%s\t%s\n", nshot, group, name, how, what);
    nshot++;
}
static void shot(const char *group, const char *name, const char *how, const char *what) { wui.dirty = 1; frame(); rec(group, name, how, what); }

/* the system screens: lcd_fill as the device does it, into the picture */
static void lcd_fill_h(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{ uint32_t i, j; for (j = y; j < y + h && j < 240; j++) for (i = x; i < x + w && i < 240; i++) fb[j * 240 + i] = c; }
#define lcd_fill lcd_fill_h

static void clear_ui_state(void)
{
    wui.held = -1; wui.rec = 0; wui.armed = 0; wui.msg = 0; wui.toast_t = 0; wui.navbtn = -1; wui.sel_down = 0; wui.sel_latched = 0;
#if WT_W2
    wui.jl = 0;
    wui.smode = 0; wui.kpage = 0; wui.ch_step = -1;
#endif
    sim_buttons = 0; sim_keys = 0; frame();
}
static int key_of_slot[16];
#if WT_W2
static void seq_demo(void)          /* rc10: a pattern showing every kind of step (notes, chord, tie, accent, slide, cond, off) */
{
    static const uint8_t N[16] = {48, 0, 55, 0, 60, 0, 58, 55, 48, 0, 51, 0, 53, 55, 0, 60};
    static const uint8_t V[16] = {100, 0, 70, 0, 127, 100, 96, 110, 40, 0, 80, 0, 100, 112, 0, 70};
    wt_pat_t *q = cur_pat();
    int k;
    wui.page = (int8_t)title_page("STEPS"); wt_seq_clear(q); q->len = 64; wui.sp = 0; wui.cur = 0;
    for (k = 0; k < 16; k++) if (N[k]) { q->step[k].note[0] = N[k]; q->step[k].vel = V[k]; q->step[k].flags = SF_ON; }
    q->step[0].flags |= SF_ACCENT; q->step[4].flags |= SF_ACCENT; q->step[12].flags |= SF_ACCENT;
    q->step[5].flags = SF_ON | SF_TIE; q->step[5].vel = 127;
    q->step[6].flags |= SF_SLIDE; q->step[7].prob = 50;
    q->step[8].note[1] = 51; q->step[8].note[2] = 55;
    q->step[13].flags = 0;
    wui.dirty = 1;
}
#endif

/* how a page is reached: its button, pressed n times (a button opens its first page, then steps through its ring) */
static void page_how(int pg, char *out, size_t n)
{
    const wpage_t *p = &PAGES[pg];
    int i, k = 0, ni, slot = -1, j;
#if WT_W2
    if (p->kind == K_OSC_A || p->kind == K_OSC_B) {
        int at = osc_ring_at(pg);
        if (p->kind == K_OSC_A)
            snprintf(out, n, "Press EDIT, or tap SEL. Press again for the next A page (hold EDIT and a white key still jumps to a B page). SELECT on an oscillator page steps the oscillator ring, %d/%d", at + 1, OSC_RING_N);
        else
            snprintf(out, n, "Hold SEL and press EDIT. Press that chord again for the next B page. SELECT on an oscillator page steps the oscillator ring, %d/%d", at + 1, OSC_RING_N);
        return;
    }
#endif
    if (p->btn < 0) { snprintf(out, n, "SELECT knob to page %d of %d", pg + 1, NPAGE); return; }
    for (i = 0; i <= pg; i++) if (PAGES[i].btn == p->btn && (p->btn != B_LFO || is_mod_page(i) == is_mod_page(pg))) k++;
    ni = nav_index(p->btn);
    if (ni >= 0) for (j = 0; j < nav_count(ni); j++) if (!strcmp(NAV[ni].t[j], p->title)) slot = j;
    if (p->btn == B_LFO && is_mod_page(pg))
        snprintf(out, n, "Double-tap LFO (opens MOD 1)%s%s%d more LFO press%s", k > 1 ? ", then " : "", k > 1 ? "" : "", k - 1, k - 1 == 1 ? "" : "es");
    else if (k == 1) snprintf(out, n, "Press %s once", BTN_NAME[p->btn]);
    else snprintf(out, n, "Press %s %d times", BTN_NAME[p->btn], k);
    if (p->btn == B_LFO && is_mod_page(pg) && k == 1) snprintf(out, n, "Double-tap LFO");
    if (slot >= 0) { size_t L = strlen(out); snprintf(out + L, n - L, "; or hold %s and press white key %d", BTN_NAME[p->btn], slot + 1); }
    { size_t L = strlen(out); snprintf(out + L, n - L, "; or turn SELECT to page %d/%d", pg + 1, NPAGE); }
}
static void page_fields(int pg, char *out, size_t n)
{
    const wpage_t *p = &PAGES[pg];
    int i; size_t L = 0;
    out[0] = 0;
    for (i = 0; i < 4; i++) if (pid[pg][i] >= 0) {
        int id = pid[pg][i];
        L += (size_t)snprintf(out + L, n - L, "%sK%d %s = %s (%d..%d)", L ? "; " : "", i + 1, p->l[i] ? p->l[i] : "", pname(id), pmin(id), pmax(id));
    }
}

int main(int argc, char **argv)
{
    int i, k;
    char how[400], what[600], nm[64];
    if (argc > 1) outdir = argv[1];
    snprintf(how, sizeof how, "%s/screens.tsv", outdir);
    meta = fopen(how, "w"); if (!meta) { perror(how); return 1; }
    fprintf(meta, "n\tgroup\tname\thow\twhat\n");
    wt_global_init();
    wt_synth_init(&synth);
    host_tables();

    /* ---- 1. power-on and system screens (main_wt.c, panel.c, wt1.c) ---- */
    lcd_fill(0, 0, 240, 240, C_BLACK); palette_set(5);
    draw_text_box(0, 96, 240, &FONT_M, WT_PRODUCT, C_HI, 1);
    draw_text_box(0, 134, 240, &FONT_S, "WAVETABLE SYNTH", C_GRAY, 1);
    rec("System", "boot_splash", "Power on", "The first thing drawn at power-on: product name.");
    draw_text_box(0, 168, 240, &FONT_S, "BUILDING WAVETABLES...", C_AMB, 1);
    rec("System", "boot_building_tables", "Power on (about a second after the splash)", "The three factory wavetables are being built in RAM.");
    /* rc20: these two as WT-2 really draws them (main_wt.c): over the landing screen, in the rows it leaves free */
    boot_landing();
    draw_text_box(0, LAND_NOTE_Y1, 240, &FONT_S, "RESTARTED AFTER A CRASH", RGB(255, 80, 60), 1);
    draw_text_box(0, LAND_NOTE_Y2, 240, &FONT_S, "PC 0012A4F0", C_GRAY, 1);
    rec("System", "boot_after_crash", "Power on after the firmware crashed (shown 2.5 s)", "Notice that the last run crashed; PC = code address of the crash (example value).");
    boot_landing();
    draw_text_box(0, LAND_FAIL_Y, 240, &FONT_S, "TABLE BUILD FAILED", RGB(255, 80, 60), 1);
    rec("System", "boot_table_build_failed", "Only if building the wavetables fails (not normally reachable)", "Boot stops here; after two failed boots SAFE MODE takes over.");
    lcd_fill(0, 0, 240, 240, C_BLACK);
    draw_text_box(0, 18, 240, &FONT_B, WT_PRODUCT " SAFE MODE", C_HI, 1);
    draw_text_box(0, 52, 240, &FONT_S, "IT CRASHED TWICE", C_WHITE, 1);
    draw_text_box(0, 72, 240, &FONT_S, "WHILE STARTING.", C_WHITE, 1);
    draw_text_box(0, 102, 240, &FONT_S, "NO SOUND. USB IS ON:", C_WHITE, 1);
    draw_text_box(0, 122, 240, &FONT_S, "REINSTALL FROM THE", C_WHITE, 1);
    draw_text_box(0, 142, 240, &FONT_S, "WEB INSTALLER.", C_WHITE, 1);
    draw_text_box(0, 172, 240, &FONT_S, "PLAY: TRY AGAIN", C_HI, 1);
    draw_text_box(0, 208, 240, &FONT_S, "PC 0012A4F0", C_GRAY, 1);
    rec("System", "safe_mode", "Automatic after two crashes/hangs within 30 s of power-on", "No audio; USB stays on so the web installer can reinstall. PLAY = try a normal start. PC = last crash address (example).");
    draw_text_box(0, 172, 240, &FONT_S, "STARTING " WT_PRODUCT "...", C_HI, 1);
    rec("System", "safe_mode_restarting", "In SAFE MODE, press PLAY", "Shown for a moment before the device reboots.");
    lcd_fill(0, 0, 240, 240, RGB(160, 0, 0));
    draw_text_box(0, 8, 240, &FONT_S, WT_PRODUCT " CRASH", C_WHITE, 1);
    draw_text_box(10, 40, 220, &FONT_S, "00000012", C_WHITE, 0);
    draw_text_box(10, 60, 220, &FONT_S, "0012A4F0", C_WHITE, 0);
    draw_text_box(10, 84, 220, &FONT_S, "00000000", C_WHITE, 0);
    draw_text_box(10, 102, 220, &FONT_S, "00000000", C_WHITE, 0);
    draw_text_box(10, 120, 220, &FONT_S, "0012A3C8", C_WHITE, 0);
    rec("System", "crash", "Only on a CPU fault (shown 4 s, then reboot)", "Red crash screen: exception vector, PC, EMU, DBG and return address (example values).");
    {   static const char *const BN[] = {"FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ", "PLAY", "REC", "OCT-", "OCT+"};
        static const char *const EN[] = {"SELECT", "ALGORITHM", "PRESETS", "KNOB 1", "KNOB 2", "KNOB 3", "KNOB 4"};
        lcd_fill(0, 0, 240, 240, C_BLACK);
        draw_text_box(0, 10, 240, &FONT_S, "HARDWARE CALIBRATION", C_WHITE, 1);
        draw_text_box(0, 30, 240, &FONT_S, "TEACH EACH BUTTON AND KNOB", C_GRAY, 1);
        draw_text_box(0, 80, 240, &FONT_S, "PRESS", C_GRAY, 1);
        draw_text_box(0, 100, 240, &FONT_M, BN[0], C_WHITE, 1);
        rec("System", "calibration_press", "Hold OCT- and OCT+ while powering on", "Teaches the panel: press the named button (FX, SEL, ENV, LFO, EDIT, GLO, HOME, SAVE, ARP, SEQ, PLAY, REC, OCT-, OCT+ in turn). 30 s idle = cancel.");
        draw_text_box(0, 80, 240, &FONT_S, "TURN RIGHT", C_GRAY, 1);
        draw_text_box(0, 100, 240, &FONT_M, EN[1], C_WHITE, 1);
        rec("System", "calibration_turn", "Calibration, after all buttons", "Turn the named knob clockwise (SELECT, ALGORITHM, PRESETS, KNOB 1-4 in turn).");
        (void)BN;
    }
    lcd_fill(0, 0, 240, 240, C_BLACK);
    draw_text_box(0, 110, 240, &FONT_S, "UBOOT", C_WHITE, 1);
    rec("System", "uboot", "Hold OCT- + OCT+ for 5 s while running (or the updater asks over USB: 'UBOOT (USB)')", "The chip's update mode (for M-UPGRADE / the web installer).");
    {   static const char *const STEP[] = {"PACKAGE", "CHECK HEAD", "LOADER", "CONFIRM", "RESTART", "DRY RUN OK", "FAILED"};
        for (k = 0; k < 7; k++) {
            lcd_fill(0, 0, 240, 240, C_BLACK);
            draw_text_box(0, 92, 240, &FONT_S, "UPDATE", C_WHITE, 1);
            draw_text_box(0, 124, 240, &FONT_S, STEP[k], C_HI, 1);
            snprintf(nm, sizeof nm, "update_%d", k + 1);
            snprintf(what, sizeof what, "Firmware update over USB, stage '%s'%s", STEP[k], k == 5 ? " (a test install that writes nothing)" : k == 6 ? " (the install was refused; the old firmware keeps running)" : "");
            rec("System", nm, "Install a .fwsc from the web installer while WT-2 runs", what);
        }
    }

    /* ---- 2. the UI ---- */
    palette_set(5);
    wui_init();
    drain();
#if WT_W2
    fm1_ms = 3000; wui.splash = 1; wui.splash_t = 1;                  /* rc24c: the landing screen is final 2.1 s after it came up */
#endif
    shot("System", "landing", "Power on: the landing screen (about 3.5 s after ready, or until any button or key)", "Black: WT-2 large in green / Firmware for FM-1 / Manual & Editor At (green) / thatsoundshot.com/wt-2/ (orange) / version rc20b (green).");
    wui.splash = 0;
    for (k = 0; k < NKEYS; k++) if (white_slot[k] >= 0) key_of_slot[white_slot[k]] = k;
    for (k = 0; k < 30; k++) frame();
    shot("System", "first_screen", "Power on: the first UI screen", "What the UI opens on after power-on.");
    wui_load_patch(1); drain(); for (k = 0; k < 30; k++) frame();       /* "pad": a patch with modulation, so the rings show */
    { int key = key_of_slot[4]; sim_keys = 1u << key; for (k = 0; k < 20; k++) frame(); }   /* a note held: the live modulation markers move */

    for (i = 0; i < NPAGE; i++) {
        const char *t = PAGES[i].title; char gname[64];
        if (PAGES[i].kind == K_BATT) continue;          /* rc13: BATTERY is shot at the end, so every earlier screen keeps its number */
        if (PAGES[i].kind == K_CHORD) continue;         /* CHORD is shot at the end, so every earlier screen keeps its number */
        wui.page = (int8_t)i;
        if (PAGES[i].kind == K_STEPS) { sim_keys = 0; frame(); }
        page_how(i, how, sizeof how); page_fields(i, what, sizeof what);
        if (PAGES[i].kind == K_STEPS) snprintf(what, sizeof what, "16 white keys = 16 steps; black keys = pattern. Each card: note, velocity bar, accent/slide/tie/chance marks.");
        if (PAGES[i].kind == K_PERF) snprintf(what, sizeof what, "CPU use by part (voices, 2nd core, effects+EQ, control), total CPU and peak, voices playing, unison lanes in use/max, 2nd core on/off, CPU mode.");
        if (PAGES[i].kind == K_ABOUT) snprintf(what, sizeof what, "Credits, editor address, firmware version (dev in this host render; the release build shows its version), build identity.");
        if (PAGES[i].kind == K_LFOED) { ed_slot = 0; ed_pt = 1; }
        snprintf(gname, sizeof gname, "page_%s", t);
        for (k = 0; gname[k]; k++) if (gname[k] == ' ' || gname[k] == '/') gname[k] = '_'; else if (gname[k] >= 'A' && gname[k] <= 'Z') gname[k] = (char)(gname[k] - 'A' + 'a');
        { char grp[32]; int b = PAGES[i].btn;
          snprintf(grp, sizeof grp, "Pages: %s", b == B_LFO && is_mod_page(i) ? "MOD (LFO x2)" : b >= 0 ? BTN_NAME[b] : "other");
          shot(grp, gname, how, what); }
        if (PAGES[i].kind == K_STEPS) { int key = key_of_slot[4]; sim_keys = 1u << key; frame(); }
    }
    sim_keys = 0; frame();

    /* ---- 3. states within pages ---- */
    clear_ui_state();
    {   /* rc17 (card #1187): SEL held opens no list any more; HOME held is the 13-row HOME list (ALGORITHM or SELECT move it) */
        wui.page = (int8_t)page_named("PERFORM");
        sim_buttons = 1u << B_HOME; for (k = 0; k < 15; k++) frame();
        shot("States", "home_list_top", "Hold HOME", "rc17: HOME's list, all 13 rows on one screen: the filter pages first, then the oscillator pages; row 1 highlighted.");
        for (k = 0; k < 12; k++) { sim_enc[EN_ALGO] += 1; frame(); }
        shot("States", "home_list_bottom", "Hold HOME, turn ALGORITHM twelve clicks", "rc17: the highlight stops on row 13 (B TUNE); the page and patch do not change while HOME is held.");
        clear_ui_state();
    }
    /* the header with a scale on */
    ui_p[P_SCALE] = 1; wq_put(WC_PARAM, P_SCALE, 1); ui_p[P_ROOT] = 9; wq_put(WC_PARAM, P_ROOT, 9); drain();
    wui.page = (int8_t)page_named("FILTER");
    shot("States", "header_scale_on", "GLO > SCALE: set a scale", "With a scale on, the header shows the root and scale in amber on every page.");
    ui_p[P_SCALE] = 0; wq_put(WC_PARAM, P_SCALE, 0); drain();
    ui_p[P_CPUMODE] = 2; wq_put(WC_PARAM, P_CPUMODE, 2); drain();
    shot("States", "header_cpu_save", "GLO > LEVELS: CPU MODE = SAVE", "Header shows SAVE next to CPU % when CPU MODE is SAVE (LIMIT shows when voices are being shed).");
    ui_p[P_CPUMODE] = 0; wq_put(WC_PARAM, P_CPUMODE, 0); drain();
    /* patch change: PRESETS (rc34, card #2184: ALGORITHM no longer loads patches; it steps the screen's pages) */
    wui.page = (int8_t)page_named("OSC A");
    turn(EN_PRESET, 1); wui.toast_t = 0; for (k = 0; k < 4; k++) frame();
    shot("States", "patch_changed", "Turn PRESETS", "PRESETS steps through the factory patches then the saved user slots; the name top-right changes. (The PRESET toast has faded; ALGORITHM no longer loads patches, card #2184.)");
    /* bypassed values */
    wui.page = (int8_t)page_named("CHORUS");
    { int id = P_CH_MIX; int v = ui_p[id] ? ui_p[id] : 300; ui_p[id] = (int16_t)-v; wq_put(WC_PARAM, (uint8_t)id, (int16_t)-v); drain(); }
    shot("States", "effect_bypassed", "An effect switched off (ALGORITHM counter-clockwise, or the web editor's switch)", "rc15: the header pill reads OFF; the knob keeps showing the remembered amount.");
    { int id = P_CH_MIX; ui_p[id] = (int16_t)-ui_p[id]; wq_put(WC_PARAM, (uint8_t)id, ui_p[id]); drain(); }
    /* SYNTH FX 2: clip threshold live vs greyed */
    {   int pg = page_named("SYNTH FX 2"), d;
        if (pg >= 0) {
            wui.page = (int8_t)pg;
            for (d = 0; d < 8; d++) if (!strcmp(wt_fx_dist_names[d], "CLIP")) break;
            if (d < 8) { ui_p[P_SYN_DIST] = (int16_t)d; wq_put(WC_PARAM, P_SYN_DIST, (int16_t)d); }
            ui_p[P_DIST_THR] = -12; wq_put(WC_PARAM, P_DIST_THR, -12); drain();
            shot("States", "synth_fx2_clip_active", "FX > SYNTH FX: DISTORT = CLIP, then FX again for SYNTH FX 2", "CLIP THRESH with the distortion in Clip mode (example -6 dB).");
            ui_p[P_SYN_DIST] = 0; wq_put(WC_PARAM, P_SYN_DIST, 0); drain();
            shot("States", "synth_fx2_clip_inactive", "SYNTH FX 2 with DISTORT not CLIP", "On the device the knob is not greyed out (only the web editor greys it); the threshold only acts when DISTORT is CLIP.");
        }
    }
    /* OSC B off */
    wui.page = (int8_t)page_named("OSC B"); ui_p[P_OSC(1, O_ON)] = 0; wq_put(WC_PARAM, P_OSC(1, O_ON), 0); drain();
    shot("States", "osc_b_off", "EDIT, with OSC B switched off (K1)", "OFF in red top-right when oscillator B is off.");
    ui_p[P_OSC(1, O_ON)] = 1; wq_put(WC_PARAM, P_OSC(1, O_ON), 1); drain();
    /* SYNC: waiting / locked */
    wui.page = (int8_t)page_named("SYNC");
    ui_p[P_CLK_SRC] = 1; wq_put(WC_PARAM, P_CLK_SRC, 1); drain(); synth.clk.seen = 0;
    shot("States", "sync_waiting", "GLO > SYNC: CLOCK FROM = MIDI IN, no clock arriving", "Waiting for an external MIDI clock.");
    synth.clk.seen = 1; synth.clk.bpm = 124.0f;
    shot("States", "sync_locked", "GLO > SYNC with an external clock running", "Locked to the external clock; its tempo.");
    synth.clk.seen = 0; ui_p[P_CLK_SRC] = 0; wq_put(WC_PARAM, P_CLK_SRC, 0); drain();

    /* overlays: shortcut lists (hold a page button) */
    {   static const int NB2[] = {B_EDIT, B_HOME, B_ARP, B_FX, B_ENV, B_LFO, B_SEQ, B_GLO};     /* rc17: SEL has no list */
        for (k = 0; k < (int)(sizeof NB2 / sizeof NB2[0]); k++) {
            clear_ui_state(); wui.page = (int8_t)page_named("PERFORM");
            sim_buttons = 1u << NB2[k]; frame(); for (i = 0; i < 16; i++) frame();
            snprintf(nm, sizeof nm, "shortcuts_%s", BTN_NAME[NB2[k]]); for (i = 0; nm[i]; i++) if (nm[i] >= 'A' && nm[i] <= 'Z') nm[i] = (char)(nm[i] + 32); else if (nm[i] == '-' || nm[i] == '+') nm[i] = '_';
            snprintf(how, sizeof how, "Hold %s (about 0.2 s)", BTN_NAME[NB2[k]]);
            shot("Overlays", nm, how, "List picker: black panel, green border, the current page a green bar with black text, other rows dim green, n / total under the list. A white key still jumps.");
            sim_buttons = 0; frame();
        }
    }
    clear_ui_state();
    sim_buttons = 1u << B_GLO; frame(); for (i = 0; i < 16; i++) frame();   /* the press also opens a GLOBAL page; put SCALE back while GLO stays held */
    wui.page = (int8_t)page_named("SCALE"); wui.dirty = 1; frame();
    shot("Overlays", "shortcuts_glo_mid", "Hold GLO, on SCALE", "List picker with the current page (SCALE, 5/9) centred in the list.");
    sim_buttons = 0; frame();
    clear_ui_state();
    /* toasts */
#if WT_W2
    {   /* rc13 (card 972): PRESETS loads the next / previous preset on every page (no table toast any more). The sound is put
         * back afterwards so every later screen is drawn from the same state as before. */
        static int16_t sv[P_COUNT];
        int sv_patch = wui.patch, id;
        char sv_pname[sizeof wui.pname], sv_sname[sizeof wui.sname];
        memcpy(sv, ui_p, sizeof sv); memcpy(sv_pname, wui.pname, sizeof sv_pname); memcpy(sv_sname, wui.sname, sizeof sv_sname);
        wui.page = (int8_t)page_named("OSC A"); turn(EN_PRESET, 1); drain(); frame();
        shot("States", "presets_next_osc_a", "Turn PRESETS clockwise (OSC A shown)", "The next preset is loaded; its name shows top right. PRESETS no longer changes a wavetable (A TABLE / B TABLE do).");
        for (k = 0; k < 100; k++) frame();
        wui.page = (int8_t)page_named("STEPS"); turn(EN_PRESET, 1); drain(); frame();
        shot("States", "presets_next_steps", "Turn PRESETS on the step sequencer", "The sequencer page stays; PRESETS loads the next preset here too (it used to change OSC A's table).");
        for (k = 0; k < 100; k++) frame();
        for (id = 0; id < P_COUNT; id++) if (ui_p[id] != sv[id]) { ui_p[id] = sv[id]; wq_put(WC_PARAM, (uint8_t)id, sv[id]); drain(); }
        wui.patch = (int8_t)sv_patch; memcpy(wui.pname, sv_pname, sizeof sv_pname); memcpy(wui.sname, sv_sname, sizeof sv_sname);
        for (k = 0; k < 30; k++) frame();
    }
#else
    wui.page = (int8_t)page_named("OSC A"); turn(EN_PRESET, 1); frame();
    shot("Overlays", "toast_table_osc_a", "Turn PRESETS on any page except OSC B", "Oscillator A's wavetable changed (BASIC SHP / FOLD-SINE / ODD-EVEN), shown 1.5 s.");
    for (k = 0; k < 100; k++) frame();
    wui.page = (int8_t)page_named("OSC B"); turn(EN_PRESET, 1); frame();
    shot("Overlays", "toast_table_osc_b", "Turn PRESETS on an OSC B page", "Oscillator B's wavetable changed.");
    for (k = 0; k < 100; k++) frame();
#endif
    wui.page = (int8_t)page_named("FILTER"); press(B_PLAY); press(B_PLAY);
    shot("Overlays", "toast_panic", "Press PLAY twice within half a second", "Panic: sequencer stopped and every voice cut.");
    for (k = 0; k < 100; k++) frame();
    {   int pg = page_named("SHAPE DRAW");
        if (pg >= 0) { int pre = ui_p[P_LFO(0, 0)]; wui.page = (int8_t)pg; ed_slot = 0;
            ui_toast("LFO 1", wt_lfoshape_name(ed_slot));
            shot("Overlays", "toast_lfo_shape", "SHAPE DRAW/CURVE: the black key that assigns the shape to an LFO", "The edited user shape was given to LFO 1."); (void)pre;
            for (k = 0; k < 100; k++) frame(); }
    }
    /* LFO shape editor: draw with other point */
    {   int pg = page_named("SHAPE DRAW");
        if (pg >= 0) { wui.page = (int8_t)pg; ed_slot = 1; ed_pt = 0; shot("States", "shape_draw_point1", "LFO x5 (SHAPE DRAW), K1 = shape 2, K2 = point 1", "Another user shape, first point selected (amber square).");
            wui.page = (int8_t)page_named("SHAPE CURVE"); ed_pt = 0; shot("States", "shape_curve_point1", "SHAPE CURVE with point 1 selected", "Point 1 has no curve: the hint asks for point 2 or more."); }
    }

    /* the sequencer */
    clear_ui_state();
    wui.page = (int8_t)page_named("STEPS"); wt_seq_clear(cur_pat()); wui.last_note = 52;
    shot("Sequencer", "steps_empty", "Press SEQ (empty pattern)", "An empty 16-step page.");
    {   static const int8_t MEL[16] = {48, 0, 55, 0, 60, 0, 58, 55, 48, 0, 51, 0, 53, 55, 0, 60};
        wt_pat_t *q = cur_pat();
        for (k = 0; k < 16; k++) if (MEL[k]) { q->step[k].note[0] = (uint8_t)MEL[k]; q->step[k].vel = (uint8_t)(70 + (k * 13) % 57); q->step[k].gate = 60; q->step[k].prob = k == 7 ? 50 : 100; q->step[k].flags = SF_ON | (k == 4 ? SF_ACCENT : 0) | (k == 6 ? SF_SLIDE : 0) | (k == 12 ? (1 << 4) : 0); }
        q->len = 32;
        for (k = 16; k < 32; k++) if (MEL[k - 16]) { q->step[k] = q->step[k - 16]; q->step[k].note[0] = (uint8_t)(MEL[k - 16] + 3); }
    }
    shot("Sequencer", "steps_pattern", "SEQ with a pattern (accent on 5, slide on 7, 50% chance on 8, a 2-step note on 13)", "Cards tinted where a step has a note; bars = velocity; marks = accent / slide / tie / chance.");
    sim_keys = 1u << key_of_slot[4]; frame(); turn(EN_K1, 1); frame();
    shot("Sequencer", "steps_held", "Hold a white key (step) on STEPS", "Held step outlined in white; rc18: four dials, K1 NOTE, K2 VEL, K3 NOTE LEN, K4 GATE (with ARP held: chance); ENV accent, LFO slide, SAVE clear, OCT -/+ octave. A tap switches a step on / off; a long press only edits it.");
    sim_keys = 0; frame(); wui.held = -1;
    turn(EN_SELECT, 1);
    shot("Sequencer", "steps_page2", "SELECT right on STEPS (pattern longer than 16)", "Steps 17-32.");
    turn(EN_SELECT, -1);
    press(B_PLAY); for (k = 0; k < 30; k++) frame();
    shot("Sequencer", "steps_playing", "Press PLAY", "Playhead step outlined in yellow.");
    press(B_PLAY); for (k = 0; k < 40; k++) frame();
    press(B_REC); frame();
    shot("Sequencer", "steps_rec", "Press REC (stopped: STEP ENTRY)", "STEP ENTRY: a key writes the cursor step and the cursor moves on by INC; K1 VEL K2 GATE K3 NOTE LEN K4 INC; OCT- rest, OCT+ tie. rc18: REC is the next step, SEQ leaves.");
    press(B_SEQ);
    cur_pat()->rsv[0] = 16; cur_pat()->rsv[1] = 16; wui.sp = 0; frame();
    shot("Sequencer", "steps_loop_bar", "SEQ > PATTERN LENGTH: LOOP BAR = BAR 2", "Bar 1 is outside the looped bar 2, so its steps are blanked (they do not play).");
    cur_pat()->rsv[0] = 0; cur_pat()->rsv[1] = 0; wui.sp = 0;
    wui.page = (int8_t)page_named("PATTERN 2"); turn(EN_K3, 1);
    shot("Sequencer", "pattern2_cleared", "SEQ > PATTERN 2: turn K3 (CLEAR) right", "The CLEAR dial flashes DONE.");
    for (k = 0; k < 60; k++) frame();
    wui.page = (int8_t)page_named("GENERATE"); turn(EN_K4, 1);
    shot("Sequencer", "generate_rolled", "SEQ > GENERATE: turn K4 (ROLL) right", "A new in-key pattern was generated. K1 Root, K2 Scale, K3 Rhythm, K4 Roll. SEL shows octave, span, density and mode.");
    for (k = 0; k < 60; k++) frame();
    wui.page = (int8_t)page_named("PATTERN LENGTH"); turn(EN_K1, 1);
    shot("Sequencer", "length_doubled", "SEQ > PATTERN LENGTH: turn K1 right", "The pattern was doubled: DOUBLE flashes.");
    for (k = 0; k < 60; k++) frame();

    /* SAVE */
    clear_ui_state(); wt_seq_clear(cur_pat());
    press(B_SAVE);
    shot("Save", "save_patch", "Press SAVE", "K1 slot U1-U18, K2 what (PATCH, PATTERNS, SETUP+SHAPES, ALL, ERASE), K3 name place, K4 letter. Bottom lines: flash store status at power-on.");
    turn(EN_K3, 1); turn(EN_K4, 3);
    shot("Save", "save_naming", "SAVE page: K3 to a place, K4 to change its letter", "The name being typed; the place being edited underlined.");
    press(B_SAVE);
    shot("Save", "save_armed", "On the SAVE page press SAVE", "Confirm pop-up: SAVE PATCH?, NO (K1-K4 cancels) and YES (SAVE). It still cancels after 5 s.");
    press(B_SAVE);
    shot("Save", "save_saved", "Press SAVE again", "SAVED (3 s).");
    for (k = 0; k < 200; k++) frame();
    turn(EN_K2, 1); turn(EN_K2, 1); shot("Save", "save_what_patterns", "SAVE page: K2 = ALL PATTERNS (rc18: PATTERN, one pattern into a slot, comes before it)", "Stores all 16 patterns.");
    turn(EN_K2, 1); shot("Save", "save_what_setup", "SAVE page: K2 = SETUP+SHAPES", "Stores MIDI, scale, clock settings and the user LFO shapes.");
    turn(EN_K2, 1); shot("Save", "save_what_all", "SAVE page: K2 = ALL", "Patch, patterns and setup together.");
    turn(EN_K2, 1); shot("Save", "save_what_erase", "SAVE page: K2 = ERASE", "Empties the slot; shows the name in it.");
    press(B_SAVE);
    shot("Save", "save_erase_confirm", "ERASE, then press SAVE once", "Confirm pop-up with two lines: ERASE SLOT? and the name in the slot.");
    press(B_SAVE);
    shot("Save", "save_erased", "ERASE, SAVE twice", "ERASED.");
    for (k = 0; k < 200; k++) frame();
    turn(EN_K2, -4); fs_fail = 1; press(B_SAVE); press(B_SAVE);
    shot("Save", "save_failed", "SAVE when the flash write fails", "FAILED in red.");
    fs_fail = 0; for (k = 0; k < 200; k++) frame();

    /* update-mode countdown over the UI */
    clear_ui_state(); wui.page = (int8_t)page_named("FILTER"); wui.dirty = 1; frame();
    lcd_fill(0, 220, 240, 20, C_BLACK);
    draw_text_box(0, 222, 240, &FONT_S, "UPDATE MODE IN 3...", C_HI, 1);
    rec("System", "update_mode_countdown", "Hold OCT- + OCT+ for 2 s while running", "Counts down 3, 2, 1; at 5 s the device enters UBOOT (update mode). Let go to cancel.");

    /* rc6: reach each new modal through real hardware-button scripts. */
    clear_ui_state(); wui.popup = 0; wui.metro_on = 0; wui.metro_volume = 60; wui.metro_countin = 0;
    wt_seq_play(&synth, 0); wui.page = (int8_t)page_named("FILTER");
    sim_buttons = (1u << B_SEL) | (1u << B_SEQ); frame(); sim_buttons = 0; frame();
    shot("rc6", "rc6_metronome_off", "Sel + Seq", "Solid black terminal panel with green text/box; K1 on/off, K2 volume, K3 count-in; Seq closes.");
    turn(EN_K1, 1); turn(EN_K3, 1);
    shot("rc6", "rc6_metronome_on", "Sel + Seq; K1 right, K3 right", "Metronome on, volume 60, one-bar count-in enabled.");
    press(B_SEQ); press(B_REC);
    shot("rc6", "rc6_count_in", "Enable count-in then press Rec while stopped", "Green/black count-in panel: four beats before playback/recording begins. Rec or Play cancels.");
    press(B_REC); wui.metro_countin = 0; wt_metro_set(&synth, 2, 0);
    ui_p[P_ROOT] = 0; wq_put(WC_PARAM, P_ROOT, 0); drain();
    sim_buttons = (1u << B_SEL) | (1u << B_PLAY); frame(); sim_buttons = 0; frame(); turn(EN_K1, 3);
    shot("rc6", "rc6_transpose_d_sharp", "Sel + Play/Stop; K1 +3", "Non-destructive +3 semitone transpose, root D# from C. Solid green/black modal over a dimmed page.");
    press(B_SEQ); cur_pat()->trans = 24;
    wt_seq_clear(cur_pat()); cur_pat()->len = 64; wui.sp = 0; wui.rec = 0;
    ui_p[P_SCALE] = 1; ui_p[P_ROOT] = 0; wq_put(WC_PARAM, P_SCALE, 1); wq_put(WC_PARAM, P_ROOT, 0); drain();
#if WT_W2
    /* rc10: the sequencer's modes (in the places of the rc6 step-mode shots) */
    clear_ui_state(); seq_demo();
    press(B_EDIT); turn(EN_SELECT, 4);
    shot("rc10", "rc10_step_edit", "STEPS: press EDIT, SELECT to step 5", "STEP EDIT: white cursor; K1 NOTE K2 VEL K3 GATE K4 COND (5-100 %, then the trig conditions); a key replaces the note, keys within 50 ms a chord.");
    press(B_OCTUP);
    shot("rc10", "rc10_step_edit_page2", "STEP EDIT: press OCT+ (or tap SEL)", "Page 2/3 (shown at the end of header line 2): K1 NOTE LEN, K2 SLIDE, K3 TIE, K4 LOCK (rc12: the chosen parameter's lock on this step, OFF here).");
    press(B_OCTDN); turn(EN_SELECT, 3); turn(EN_K4, 5); turn(EN_K4, 8);
    shot("rc10", "rc10_step_edit_cond", "STEP EDIT on step 8: K4 past 100 %", "A trig condition by name (here 1:3); the cond mark on the step.");
    press(B_SEQ); wui.sp = 0;
#endif

    /* rc8: changed terminal overlays, new F2 pages, and modifier focus states. */
    clear_ui_state(); wui.popup = 0; wt_seq_play(&synth, 0);
    wui_load_patch(0); drain();
    wt_f2_edit(synth.p, F2_TYPE, 2); wt_f2_edit(synth.p, F2_CUTOFF, 800);
    wt_f2_edit(synth.p, F2_RESO, 360); wt_f2_edit(synth.p, F2_DRIVE, 140);
    wt_f2_edit(synth.p, F2_KEYTRK, 500); wt_f2_edit(synth.p, F2_MIX, 750);
    wt_f2_edit(synth.p, F2_ENV, 400); wt_f2_edit(synth.p, F2_F1OUT, 2); wui_sync();
    wui.page = (int8_t)page_named("FILTER 2");
    shot("rc8", "rc8_filter2_lp24", "HOME hold + white 3", "Independent F2 LP24 mode, cutoff, resonance and drive.");
    wt_f2_edit(synth.p, F2_TYPE, 6); wui_sync();
    shot("rc8", "rc8_filter2_vowel", "FILTER 2: K1 VOWEL", "F2 vowel morph matches F1's five formants.");
    wt_f2_edit(synth.p, F2_TYPE, 2); wui_sync(); wui.page = (int8_t)page_named("F2 SETUP");
    shot("rc8", "rc8_f2_setup", "HOME hold + white 4", "Key tracking, mix, signed ENV2 amount, F1 output to OUT + F2.");
    wui.page = (int8_t)page_named("F1 SETUP");
    shot("rc8", "rc8_f1_setup", "HOME hold + white 2", "Original second F1 page, renamed to avoid confusion with the new filter.");
    ui_p[P_OSC(0, O_FLT)] = 0; ui_p[P_OSC(1, O_FLT)] = 1; ui_p[P_SUB_FLT] = 2; ui_p[P_NOI_FLT] = 3;
    wui.page = (int8_t)page_named("FLT ROUTE");
    shot("rc8", "rc8_filter_routes", "HOME hold + white 5", "The four source destinations: DIRECT, F1, F2 and F1 + F2.");
    { static const int buttons[] = {B_EDIT,B_ARP,B_FX,B_ENV,B_LFO,B_SEQ,B_GLO};          /* rc17: SEL has no list; HOME's is the jump list (rc17 screens) */
      for (i = 0; i < 7; i++) {
        clear_ui_state(); sim_buttons = 1u << buttons[i]; frame();
        int ni = nav_index(buttons[i]); wui.page = (int8_t)title_page(NAV[ni].t[0]);
        for (k = 0; k < 16; k++) frame();
        snprintf(nm, sizeof nm, "rc8_list_%s", BTN_NAME[buttons[i]]);
        shot("rc8", nm, "Hold page button; SELECT scrolls", "Opaque green/black list; selected row green with black text; old shortcut keys retained.");
      }
    }
    clear_ui_state(); wui.page = (int8_t)page_named("FX RESET"); ui_toast("EFFECTS", "RESET");
    shot("rc8", "rc8_effects_reset", "FX RESET, turn RESET past halfway", "Existing EFFECTS RESET toast, same layout in terminal green/black.");
    clear_ui_state(); wui.page = (int8_t)page_named("STEPS"); ui_toast("PATTERN", "2");
    shot("rc8", "rc8_pattern_popup", "Sel + Octave Right", "Existing pattern toast, opaque terminal palette.");
    clear_ui_state(); wui.page = (int8_t)page_named("SAVE"); wui.armed = 0; press(B_SAVE);
    shot("rc8", "rc8_save_confirm", "SAVE page, press SAVE once", "Original inline PRESS SAVE AGAIN confirmation now green on black, not a new dialog layout.");
    clear_ui_state(); wui.armed = 0; wui.metro_on = 1; wui.metro_volume = 60; wui.metro_countin = 1;
    wt_metro_set(&synth, 0, 1); wt_metro_set(&synth, 2, 1); wui.page = (int8_t)page_named("FILTER"); wui.popup = 1;
    shot("rc8", "rc8_metronome_reference", "Sel + Seq", "Unchanged exact reference green and black for every popup.");
    press(B_SEQ); press(B_REC);
    shot("rc8", "rc8_count_in", "Metronome count-in enabled, Rec from stopped", "Count-in panel now opaque green/black.");
    press(B_REC); wt_metro_set(&synth, 2, 0); wui.metro_countin = 0;
    cur_pat()->trans = 27; wui.popup = 2;
    shot("rc8", "rc8_transpose", "Sel + Play/Stop", "Same transpose popup and keys in terminal green/black; +3/root D#.");
#if WT_W2
    /* rc10: STEP ENTRY, ACCENT and the red accent outline on the grid (in the places of the rc8 step-mode shots) */
    press(B_SEQ); clear_ui_state(); cur_pat()->trans = 24; seq_demo();
    press(B_REC); for (i = 0; i < 2; i++) { sim_keys = 1u << slot_key[i * 2]; frame(); sim_keys = 0; frame(); fm1_ms += 100; }
    shot("rc10", "rc10_step_entry", "STEPS stopped: press REC, play two keys", "STEP ENTRY: the cursor moves on by INC; K1 VEL (PLAY = key velocity) K2 GATE K3 NOTE LEN K4 INC. rc18: REC is the next step, SEQ leaves.");
    press(B_SEQ); clear_ui_state();
    sim_buttons = 1u << B_SEL; frame(); press(B_SEQ); sim_buttons = 0; frame();
    shot("rc10", "rc10_accent", "STEPS: SEL + SEQ", "ACCENT: white keys toggle accents (red outline); K1 the accent amount. The keys' lights blink on accents.");
    sim_buttons = 1u << B_SEL; frame(); press(B_SEQ); sim_buttons = 0; frame();
    shot("rc10", "rc10_grid", "STEPS (GRID) with accents", "Accented steps outlined in red; white note, velocity bar; TIE joined to its note.");
    cur_pat()->step[4].flags |= SF_ACCENT;
    wui.play_t = 0; press(B_PLAY); for (k = 0; k < 400 && synth.seq.pos != 4; k++) frame();
    wui.dirty = 1;
    shot("rc10", "rc10_grid_playhead_accent", "PLAY: the playhead on an accented step", "The playhead fill drawn 2 px inside the red accent outline.");
    wt_seq_play(&synth, 0); wui.play_t = 0;
    /* rc12: parameter locks (appended, so every earlier screen keeps its number) */
    {   int p0 = synth.seq.cur % WT_NPAT, k2;
        for (k2 = 0; k2 < WT_NPAT; k2++) lk_clear_pat(k2);
        clear_ui_state(); seq_demo(); drain();
        lk_set(p0, 15, P_F_CUTOFF, 837); lk_set(p0, 15, P_F_RESO, 600); lk_set(p0, 2, P_F_CUTOFF, 300); lk_set(p0, 7, lkp_id[4], -1000); lk_set(p0, 10, lkp_id[21], 200);
        press(B_EDIT); turn(EN_SELECT, 15); press(B_SEL); wui.lk_sel = 0; wui.toast_t = 0;
        shot("rc12", "rc12_step_edit_lock", "STEP EDIT on step 16, tap SEL (2/3); K4 turned right", "K4 LOCK: the cutoff locked to 62 % on this step (C 62). The white dot marks a step with locks. SEL+K4 picks the parameter, SEL+REC clears the step's locks.");
        turn(EN_SELECT, -3);
        shot("rc12", "rc12_step_edit_lock_off", "STEP EDIT 2/3, SELECT to step 13", "No cutoff lock on this step: C OFF. Turning K4 right records one, starting from the sound's own value.");
        turn(EN_SELECT, -5); for (k2 = 0; k2 < 4; k2++) { sim_buttons |= 1u << B_SEL; frame(); turn(EN_K4, 1); sim_buttons &= ~(1u << B_SEL); frame(); } wui.toast_t = 0;
        shot("rc12", "rc12_step_edit_lock_wide", "STEP EDIT 2/3 on step 8, SEL+K4 to A WARP", "A centred parameter locked at its bottom: -100 in the dial and the tag under it (LOCK XA), as XA -100 is wider than the dial.");
        sim_buttons |= 1u << B_SEL; frame(); turn(EN_K4, -3); sim_buttons &= ~(1u << B_SEL); frame();
        shot("rc12", "rc12_lock_pick", "STEP EDIT 2/3: hold SEL and turn K4", "The parameter K4 locks, by name (here RESONANCE), for 1.5 s.");
        wui.toast_t = 0; turn(EN_SELECT, -6); turn(EN_K4, 1);
        shot("rc12", "rc12_lock_needs_note", "STEP EDIT 2/3 on an empty step: turn K4", "A step takes locks only when it has a note.");
        wui.toast_t = 0; turn(EN_SELECT, 14);
        sim_buttons = 1u << B_SEL; frame(); sim_buttons |= 1u << B_REC; frame(); sim_buttons = 0; frame();
        shot("rc12", "rc12_locks_cleared", "STEP EDIT 2/3 on step 16: SEL + REC", "Clears that step's locks; its note stays (SEL + REC on page 1/3 clears the step and its locks).");
        wui.toast_t = 0; lk_set(p0, 15, P_F_CUTOFF, 837); lk_set(p0, 15, P_F_RESO, 600);
        press(B_SEQ); wui.sp = 0;
        shot("rc12", "rc12_grid_locks", "STEPS (GRID) with parameter locks", "Steps 3, 8, 11 and 16 have locks: a 4 x 4 white dot at the cell's lower right (on filled steps).");
        wui.play_t = 0; press(B_PLAY); for (k2 = 0; k2 < 800 && synth.seq.pos != 15; k2++) frame();
        wui.dirty = 1;
        shot("rc12", "rc12_grid_playhead_lock", "PLAY: the playhead on a locked step", "The dot turns black on the playhead's green fill; the step's cutoff and resonance locks sound while it plays.");
        wt_seq_play(&synth, 0); wui.play_t = 0; drain();
        for (k2 = 0; k2 < WT_NPAT; k2++) lk_clear_pat(k2);
    }
    /* rc13 (card 970): the BATTERY page and the low-battery dot (appended) */
    {   int raw72 = 600, raw8 = 520, n2;
        for (n2 = 507; n2 <= 626; n2++) { if (batt_pct_of(n2) == 72) { raw72 = n2; break; } }
        for (n2 = 507; n2 <= 626; n2++) { if (batt_pct_of(n2) == 8) { raw8 = n2; break; } }
        clear_ui_state(); wui.popup = 0; wui.batt_thr = 10; sim_usb_power = 0;
        wui.page = (int8_t)page_named("PERFORMANCE"); frame();
        sim_batt_raw = raw72; wui.page = (int8_t)page_named("BATTERY"); frame(); frame();
        shot("rc13", "rc13_battery", "GLO, tap to BATTERY (after PERFORMANCE), on battery", "The level (72 %), ON BATTERY; K1 LOW ALERT (OFF, 5-30 % in 5s, default 10 %); HOME goes back to the page before.");
        sim_batt_raw = raw8; frame(); frame();
        shot("rc13", "rc13_battery_low", "BATTERY at 8 % (LOW ALERT 10 %)", "At or below LOW ALERT the fill turns red and the red dot shows at the top right of every screen.");
        sim_usb_power = 1; frame(); frame();
        shot("rc13", "rc13_battery_usb", "BATTERY with a USB host", "ON USB POWER and --%: no dot, the outline empty (no fill). The level reads the (higher) charging voltage, so no number; the FM-1 has no charge-status line, so no CHARGING / FULL.");
        sim_usb_power = 0; turn(EN_K1, -2); frame();
        shot("rc13", "rc13_battery_alert_off", "BATTERY: K1 LOW ALERT to OFF", "LOW ALERT OFF: no red fill, no dot.");
        turn(EN_K1, 2); seq_demo(); wui.page = (int8_t)page_named("STEPS"); wui.smode = 0; wui.sp = 0; wui.dirty = 1; frame(); frame();
        shot("rc13", "rc13_low_dot_grid", "STEPS (GRID) at 8 %", "The low-battery dot: 6 x 6 red in a 1 px black ring at x 229-234, y 34-39, drawn last.");
        wui.page = (int8_t)page_named("FILTER"); wui.popup = 1; wui.dirty = 1; frame(); frame();
        shot("rc13", "rc13_low_dot_popup", "Sel + Seq at 8 %", "The dot stays on top of pop-ups.");
        wui.popup = 0; wui.dirty = 1; frame(); frame();
        shot("rc13", "rc13_low_dot_page", "FILTER at 8 %", "On the synth pages the dot sits clear of the CPU readout, which ends at x 224 on every page.");
        sim_batt_raw = -1; frame(); clear_ui_state();
    }
    /* rc15 (cards #1050 #1052 #1056 #1058, UI Designer's rc15 spec; appended, so every earlier screen keeps its number) */
    {   static const char *const EN[3] = {"AMP ENV", "ENV 2", "ENV 3"};
        static const char *const FP[] = {"SYNTH FX", "SYNTH FX 2", "CHORUS", "COMPRESS", "DELAY", "DELAY 2", "TAPE", "REVERB", "REVERB 2", "EQ", "EQ 2"};
        int16_t keep[P_COUNT];
        int e, f, j;
        clear_ui_state(); wui.popup = 0; memcpy(keep, ui_p, sizeof keep);
        for (e = 0; e < 3; e++) {
            char nm2[48], hw[128];
            int pg = page_named(EN[e]);
            for (j = 0; j < 4; j++) {
                static const char *const CASE[4] = {"zero", "max", "delay_hold", "lit"};
                for (f = 0; f < E_SIZE; f++) ui_p[P_ENV(e, f)] = (int16_t)(j == 0 ? 0 : j == 1 ? 1000 : f == E_DLY ? 200 : f == E_ATK ? 400 : f == E_HLD ? 250 : f == E_DEC ? 500 : f == E_SUS ? 600 : 500);
                wui.page = (int8_t)pg; wui.eseg = 0; wui.eseg_t = 0;
                if (j == 3) { wui.eseg = 1; wui.eseg_t = fm1_ms ? fm1_ms : 1; }          /* the DELAY segment lit white, as a knob turn lights it (rc36: ALGORITHM pages now; DELAY is the ENV DELAY page) */
                snprintf(nm2, sizeof nm2, "rc15_%s_%s", e == 0 ? "amp_env" : e == 1 ? "env_2" : "env_3", CASE[j]);
                snprintf(hw, sizeof hw, "%s: %s", EN[e], j == 0 ? "every knob at 0" : j == 1 ? "every knob at 100 %" : j == 2 ? "DELAY 20 %, HOLD 25 % (ENV DELAY and ENV HOLD pages)" : "DELAY segment lit white");
                shot("rc15", nm2, hw, "One page per envelope: the shape (DLY A HLD D SUS R) over x 8..231, A D S R on r18 knobs; hint [SEL]+ALG JUMP LIST only (rc36: the ALG DELAY n% line is gone).");
            }
            for (f = 0; f < E_SIZE; f++) ui_p[P_ENV(e, f)] = keep[P_ENV(e, f)];
        }
        for (j = 0; j < (int)(sizeof FP / sizeof FP[0]); j++) {
            int pg = page_named(FP[j]), id = fx_flag_id(pg), on;
            if (pg < 0 || id < 0) continue;
            for (on = 1; on >= 0; on--) {
                char nm2[48], gn[40];
                ui_p[id] = (int16_t)(id == P_EQ_ON ? on : (on ? 1 : -1) * (id == P_SYN_DIST ? 2 : id == P_CH_MIX ? 500 : 64));
                ui_p[P_RV_PRE] = WT_RV_PRE0 + 20; ui_p[P_RV_SPACE] = 7;
                wui.page = (int8_t)pg;
                snprintf(gn, sizeof gn, "%s", FP[j]); for (f = 0; gn[f]; f++) gn[f] = gn[f] == ' ' ? '_' : (char)(gn[f] >= 'A' && gn[f] <= 'Z' ? gn[f] - 'A' + 'a' : gn[f]);
                snprintf(nm2, sizeof nm2, "rc15_%s_%s", gn, on ? "on" : "off");
                shot("rc15", nm2, on ? "ALGORITHM clockwise" : "ALGORITHM counter-clockwise", "The header's ON / OFF pill, centred on the title's capitals; knobs unchanged when OFF.");
            }
        }
        memcpy(ui_p, keep, sizeof keep); wui_sync(); clear_ui_state();
    }
    /* rc16 (card #1099): REVERB 2 K4 HI CUT, sharing the RV_PRE word with PRE-DELAY (appended: earlier screens keep their numbers) */
    {   int16_t keep[P_COUNT];
        static const int HC[2] = {67, WT_RV_HC_MAX};
        int j;
        clear_ui_state(); wui.popup = 0; memcpy(keep, ui_p, sizeof keep);
        for (j = 0; j < 2; j++) {
            char nm2[48];
            ui_p[P_FX_RVSEND] = 64; ui_p[P_RV_SPACE] = 7; ui_p[P_RV_PRE] = (int16_t)wt_rv_pack(20, HC[j]);
            wui.page = (int8_t)page_named("REVERB 2"); wui_vsync();
            snprintf(nm2, sizeof nm2, "rc16_reverb_2_hicut_%s", j ? "1k" : "4k");
            shot("rc16", nm2, j ? "REVERB 2, K4 all the way down" : "REVERB 2, K4 turned down to about 4 kHz",
                 "HI CUT: a low-pass on the reverb's wet return, OPEN (knob at the top) down to 1.0k; PRE-DELAY keeps its 20ms.");
        }
        memcpy(ui_p, keep, sizeof keep); wui_sync(); clear_ui_state();
    }
    /* rc17 (card #1187, UI Designer's review; appended): the HOME list, the envelope jump list, the ENV HOLD page */
    {   int16_t keep[P_COUNT];
        static const int AT[7] = {0, 4, 8, 10, 12, 16, 20};         /* detents after the first: 1/5 row 1, 2/5 row 1, 3/5, 4/5, 5/5 row 1, 5/5 row 5, past the end */
        static const char *const NM[7] = {"1of5", "2of5", "3of5", "4of5", "5of5", "5of5_row5", "5of5_clamp"};
        int j, f;
        clear_ui_state(); wui.popup = 0; wui.jl = 0; memcpy(keep, ui_p, sizeof keep);
        wui.page = (int8_t)page_named("OSC B"); sim_buttons = 1u << B_HOME; for (k = 0; k < 15; k++) frame();
        shot("rc17", "rc17_home_list", "Hold HOME (here from OSC B: HOME opens FILTER, the list starts on row 1)", "13 rows on one screen, 14 px apart: FILTER .. FLT ROUTE (keys 1-5), OSC A .. B TUNE (keys 6-13). Sub-header HOME / PRESS A WHITE KEY:.");
        for (k = 0; k < 9; k++) { sim_enc[EN_ALGO] += 1; frame(); }
        shot("rc17", "rc17_home_list_row10", "Hold HOME, turn ALGORITHM nine clicks", "Row 10 (OSC B) highlighted; letting HOME go opens it.");
        for (k = 0; k < 5; k++) { sim_enc[EN_ALGO] += 1; frame(); }
        shot("rc17", "rc17_home_list_row13", "Hold HOME, keep turning ALGORITHM", "The highlight stops on row 13 (B TUNE).");
        clear_ui_state(); wui.jl = 0;
        for (f = 0; f < E_SIZE; f++) ui_p[P_ENV(0, f)] = (int16_t)(f == E_DLY ? 200 : f == E_ATK ? 400 : f == E_HLD ? 250 : f == E_DEC ? 500 : f == E_SUS ? 600 : 500);
        wui.page = (int8_t)page_named("AMP ENV");
        shot("rc17", "rc17_amp_env_hints", "EDIT .. ENV: AMP ENV (DELAY 20 %, HOLD 25 % set on ENV DELAY / ENV HOLD)", "Hint row [SEL] + ALG JUMP LIST (y 222) only, no ALG DELAY line (rc36); the DLY and HLD segments still drawn.");
        for (j = 0; j < 7; j++) {
            char hw[96];
            clear_ui_state(); wui.jl = 0; wui.page = (int8_t)page_named("AMP ENV");
            sim_buttons = 1u << B_SEL; frame(); turn(EN_ALGO, 1);
            for (k = 0; k < AT[j]; k++) turn(EN_ALGO, 1);
            snprintf(hw, sizeof hw, "AMP ENV: hold SEL, turn ALGORITHM %d click%s", AT[j] + 1, AT[j] ? "s" : "");
            snprintf(nm, sizeof nm, "rc17_env_jump_%s", NM[j]);
            shot("rc17", nm, hw, j < 6 ? "The envelope jump list: the screen's name, PRESS A WHITE KEY:, s/5; keys 1..n for this screen, 20 px rows." : "Past the last row of 5/5: it stops.");
            sim_buttons = 0; wui.jl = 0; frame();
        }
        clear_ui_state(); wui.jl = 0;
        ui_p[P_ENV(0, E_HLD)] = 0; ui_p[P_ENV(1, E_HLD)] = 250; ui_p[P_ENV(2, E_HLD)] = 0;
        for (j = 0; j < 3; j++) wq_put(WC_PARAM, (uint8_t)P_ENV(j, E_HLD), ui_p[P_ENV(j, E_HLD)]);
        drain(); wui.page = (int8_t)page_named("ENV HOLD");
        shot("rc17", "rc17_env_hold", "ENV, four presses: ENV HOLD", "K1 AMP HOLD, K2 ENV 2 HOLD, K3 ENV 3 HOLD (standard dials), K4 empty, no hint rows.");
        memcpy(ui_p, keep, sizeof keep); wui_sync(); clear_ui_state();
    }
#endif

#if WT_W2
    /* rc18 (cards #1406, #1407, #1408, #1409, #1414; appended): the Nov 15 hardware-test fixes */
    {   int16_t keep[P_COUNT];
        int kp, mv = wui.metro_volume;
        clear_ui_state(); wui.popup = 0; wui.jl = 0; memcpy(keep, ui_p, sizeof keep);
        for (k = 0; k < WT_NPAT; k++) { lk_clear_pat(k); pn_set(k, "", 0); }
        pat_saved = 0; wt_seq_play(&synth, 0); wui.play_t = 0; synth.seq.cur = 0; synth.seq.next = 255; drain();
        cur_pat()->trans = 24; seq_demo(); cur_pat()->len = 16; wui.metro_on = 0; wt_metro_set(&synth, 0, 0);
        shot("rc18", "rc18_grid", "SEQ: STEPS (the grid), nothing held", "Four dials the knobs turn: K1 PAT LEN, K2 RATE, K3 BPM (1 a detent), K4 METRONOME (right ON, left OFF). Hints: KEYS tap on/off, hold edit; SELECT step edit; REC entry.");
        sim_keys = 1u << slot_key[2]; for (k = 0; k < 24; k++) frame();
        shot("rc18", "rc18_grid_held", "STEPS: hold a step's white key", "The held step's dials: K1 NOTE, K2 VEL, K3 NOTE LEN, K4 GATE. Hints: ENV accent, LFO slide, SAVE clear, OCT -/+ octave. Letting go of a long press leaves the step on.");
        sim_keys = 0; frame();
        press(B_EDIT); turn(EN_SELECT, 2);
        shot("rc18", "rc18_step_edit_page1", "STEPS: EDIT (or SELECT), SELECT to step 3", "STEP EDIT 1/3: NOTE VEL GATE COND. Hint: OCT -/+ KNOBS turns the knob pages.");
        press(B_OCTUP); press(B_OCTUP); turn(EN_K1, 6); turn(EN_K2, 3);
        shot("rc18", "rc18_step_edit_page3", "STEP EDIT: OCT+ twice; K1 and K2 turned right", "STEP EDIT 3/3: this step's own CUTOFF and RESO (parameter locks), DRIVE and WT POS not locked (--). SEL + REC unlocks.");
        press(B_SEQ); press(B_REC);
        shot("rc18", "rc18_step_entry", "STEPS stopped: press REC", "STEP ENTRY: hints KEYS write note, REC next step, OCT- rest, OCT+ tie, SEQ done. K3 is NOTE LEN.");
        press(B_REC); press(B_REC);
        shot("rc18", "rc18_step_entry_rec_twice", "STEP ENTRY: press REC twice", "The cursor two steps on; nothing was written.");
        press(B_SEQ);
        sim_buttons = 1u << B_SEL; frame(); turn(EN_ALGO, 1); turn(EN_ALGO, 1); sim_buttons = 0; frame();
        shot("rc18", "rc18_grid_shifted", "STEPS: hold SEL, turn ALGORITHM two clicks right", "Every note of the pattern two steps later (around the pattern's 16 steps); the locks went with them.");
        sim_buttons = 1u << B_SEL; frame(); turn(EN_ALGO, -1); turn(EN_ALGO, -1); sim_buttons = 0; frame();
        turn(EN_K4, 1); wui.play_t = 0; press(B_PLAY); press(B_REC); for (k = 0; k < 400 && synth.seq.pos != 9; k++) frame();
        wui.dirty = 1;
        shot("rc18", "rc18_grid_rec_live", "STEPS: K4 right (metronome ON), PLAY, REC", "Recording live: REC LIVE in the header, K4 METRONOME ON, hints KEYS write the nearest step, K4 metronome, REC done.");
        press(B_REC); wt_seq_play(&synth, 0); wui.play_t = 0; wui.rec = 0; drain();
        wui.page = (int8_t)page_named("METRONOME"); turn(EN_K3, 1);
        shot("rc18", "rc18_metronome_page", "SEQ, last page (or hold SEQ, white key 7)", "METRONOME: K1 ON / OFF, K2 VOLUME, K3 COUNT-IN. The same three settings as the SEL + SEQ pop-up.");
        turn(EN_K3, -1); turn(EN_K1, -1); wui.metro_volume = (uint8_t)mv;
        wui.page = (int8_t)page_named("PATTERN"); sim_buttons = 1u << B_SEQ; for (k = 0; k < 15; k++) frame();
        shot("rc18", "rc18_seq_list", "Hold SEQ", "SEQ's list has METRONOME as row 7.");
        clear_ui_state();
        /* the matrix: d-quantum uses all eight slots */
        for (kp = 0; kp < WT_NPATCHES && strcmp(wt_patch_names[kp], "d-quantum"); kp++) ;
        wui_load_patch(kp); drain();
        wui.page = (int8_t)page_named("PERFORM");
        shot("rc18", "rc18_perform_macros", "GLO (d-quantum loaded)", "PERFORM: each macro with its value and what the matrix sends it to (NOT ASSIGNED when nothing). Hint: GLO again is MOD MATRIX.");
        wui.page = (int8_t)page_named("MOD MATRIX"); wui.mx_row = 0; turn(EN_K1, 1); turn(EN_K1, 1);
        shot("rc18", "rc18_mod_matrix", "GLO twice: MOD MATRIX; K1 two clicks", "The eight slots: source > destination, amount. K1 the cursor (slot 3), K2 SOURCE, K3 DEST, K4 AMOUNT.");
        wui.page = (int8_t)page_named("PERFORM"); sim_buttons = 1u << B_GLO; for (k = 0; k < 15; k++) frame();
        shot("rc18", "rc18_glo_list", "Hold GLO", "GLOBAL's list: MOD MATRIX is row 2 (10 rows; 9 show).");
        clear_ui_state();
        wui.page = (int8_t)page_named("FILTER");
        shot("rc18", "rc18_dial_source_filter", "HOME: FILTER (d-quantum)", "CUTOFF is moved by ENV2 and one more source: ENV2+ in green under the value, inside the green range ring.");
        wui.page = (int8_t)page_named("DELAY");
        shot("rc18", "rc18_dial_source_delay", "FX: DELAY (d-quantum)", "SYNTH SEND is moved by MAC4 (macro 4).");
        wui.page = (int8_t)page_named("OSC A");
        shot("rc18", "rc18_dial_source_osc_a", "EDIT: OSC A (d-quantum)", "WT POS is moved by ENV2: the tag fits between the small dial's arc ends.");
        wui.page = (int8_t)page_named("LFO 2 GOES TO"); frame();
        shot("rc18", "rc18_goes_to_full_page", "LFO: LFO 2 GOES TO (d-quantum)", "NOT ASSIGNED, MATRIX FULL 8/8, GLO: MOD MATRIX: why GOES TO cannot take a destination here.");
        turn(EN_K1, 1);
        shot("rc18", "rc18_goes_to_full_toast", "LFO 2 GOES TO with the matrix full: turn K1", "MOD MATRIX IS FULL / FREE A SLOT; the dial stays at NONE (it used to move and spring back).");
        wui.toast_t = 0;
        wui.page = (int8_t)page_named("LFO 1 GOES TO"); wui_load_patch(1); drain(); frame();
        shot("rc18", "rc18_goes_to_slot", "LFO: LFO 1 GOES TO (pad)", "MOD SLOT 1, +1 MORE (LFO 1 has two destinations), 6 OF 8 FREE.");
        /* SAVE: one pattern into a slot */
        wui_load_patch(0); drain(); clear_ui_state(); seq_demo(); cur_pat()->len = 16;
        wui.page = (int8_t)page_named("SAVE"); wui.what = W_PATCH; wui.slot = 0; frame();
        turn(EN_K2, 1); for (k = 0; k < 20; k++) frame();
        { static const char NM8[] = "ACIDLINE"; for (k = 0; k < 8; k++) wui.qname[k] = NM8[k]; wui.npos = 7; }
        turn(EN_K1, 1); turn(EN_K1, 1); for (k = 0; k < 20; k++) frame();
        { static const char NM8[] = "ACIDLINE"; for (k = 0; k < 8; k++) wui.qname[k] = NM8[k]; }
        shot("rc18", "rc18_save_pattern", "SAVE: K2 = PATTERN, K1 to P03, a name typed with K3 / K4", "The pattern's name (8 places), K1 the pattern slot P01-P16, and the slots with their names: P01 is the one being edited, P03 is empty.");
        press(B_SAVE);
        shot("rc18", "rc18_save_pattern_confirm", "SAVE: PATTERN, press SAVE once", "SAVE PATTERN? PATTERN P01 TO SLOT P03, SLOT IS EMPTY. NO (K1-K4), YES (SAVE).");
        press(B_SAVE);
        shot("rc18", "rc18_save_pattern_saved", "Press SAVE again", "PATTERN SAVED: P03 has the pattern and its name; only that slot went to the flash.");
        wui.msg = 0; frame(); press(B_SAVE);
        shot("rc18", "rc18_save_pattern_replaces", "SAVE: PATTERN into a slot that has a pattern, press SAVE once", "SAVE PATTERN? PATTERN P01 TO SLOT P03, REPLACES: ACIDLINE.");
        turn(EN_K3, 1); wui.armed = 0;
        turn(EN_K2, 1); press(B_SAVE);
        shot("rc18", "rc18_save_all_patterns_confirm", "SAVE: K2 = ALL PATTERNS, press SAVE once", "SAVE ALL PATTERNS? ALL 16 PATTERN SLOTS.");
        wui.armed = 0; wui.what = W_PATCH; frame(); for (k = 0; k < 20; k++) frame(); press(B_SAVE);
        shot("rc18", "rc18_save_patch_confirm", "SAVE: K2 = PATCH, press SAVE once", "SAVE PATCH? THIS SOUND ONLY, TO U1; SLOT U1 IS EMPTY.");
        wui.armed = 0; wui.what = W_ALL; frame(); press(B_SAVE);
        shot("rc18", "rc18_save_all_confirm", "SAVE: K2 = ALL, press SAVE once", "SAVE ALL? PATCH + ALL PATTERNS + SETUP.");
        wui.armed = 0; wui.what = W_PATCH; wui.msg = 0;
        /* QA round 1 (appended): REC on while stopped, the + on a small dial, a save that leaves locks out */
        clear_ui_state(); seq_demo(); cur_pat()->len = 16;
        wui.play_t = 0; press(B_PLAY); press(B_REC); wui.play_t = 0; press(B_PLAY); drain(); frame();
        shot("rc18", "rc18_grid_rec_stopped", "STEPS: PLAY, REC, PLAY (stopped with REC still on)", "REC (not REC LIVE) in the header; hint KEYS WRITE STEP BY STEP: stopped, the keys write one step after another.");
        press(B_REC); wui.rec = 0; wui.play_t = 0; clear_ui_state();
        wui_load_patch(kp); drain();
        { int wp = wt_param_find("A_WTPOS"); ui_p[P_MX(7, 1)] = dest_of[wp]; wq_put(WC_PARAM, (uint8_t)P_MX(7, 1), dest_of[wp]); drain(); }
        wui.page = (int8_t)page_named("OSC A");
        shot("rc18", "rc18_dial_source_small_plus", "OSC A (d-quantum, slot 8's DEST turned to A_WTPOS)", "Two sources on WT POS: ENV2+ in full, under the small dial's arc and above its label.");
        wui_load_patch(0); drain(); clear_ui_state(); seq_demo(); cur_pat()->len = 16;
        {   int p2, k2;
            for (p2 = 0; p2 < 3; p2++) for (k2 = 0; k2 < (p2 < 2 ? 64 : 30); k2++) lk_write(p2, k2, k2 & 63, P_F_CUTOFF, 100 + k2);
            lk_count_put(0, 64); lk_count_put(1, 64); lk_count_put(2, 30);
            for (k2 = 0; k2 < 20; k2++) lk_set(7, k2, P_F_CUTOFF, 200 + k2);
            synth.seq.pat[7] = synth.seq.pat[0]; synth.seq.cur = 7;
            wui.page = (int8_t)page_named("STEPS"); frame(); wui.what = W_PAT; press(B_SAVE); for (k = 0; k < 20; k++) frame();
            turn(EN_K1, -1); turn(EN_K1, -1); turn(EN_K1, -1); for (k = 0; k < 20; k++) frame();
            press(B_SAVE); press(B_SAVE);
            shot("rc18", "rc18_save_locks_left_out", "SAVE: PATTERN P08 (20 locks) into P05 when P01-P06 already hold 158 locks", "LOCK SPACE IS FULL / 16 LOCKS LEFT OUT over PATTERN SAVED: the copy took the 4 locks that fit.");
            wui.toast_t = 0; synth.seq.cur = 0;
        }
        for (k = 0; k < OBJ_NOBJ; k++) fs_len[k] = -1;
        for (k = 0; k < WT_NPAT; k++) { lk_clear_pat(k); pn_set(k, "", 0); }
        pat_saved = 0; user_scan(); qname_load();
        memcpy(ui_p, keep, sizeof keep); wui_sync(); clear_ui_state();
    }
#endif

#if WT_NODRUMS
    {   /* rc23 (cards #1457 to #1459): tables beyond the first three */
        int a = P_OSC(0, O_TABLE);
        wui_load_patch(0); drain(); clear_ui_state(); wui_sync(); host_tabs_settle();
        wui.page = (int8_t)page_named("A TABLE");
        ui_p[a] = 10; wq_put(WC_PARAM, (uint8_t)a, 10); drain();
        wt_tabs_poll(); fm1_ms += 200; wt_tabs_poll(); wt_tabs_poll(); wt_tabs_poll(); wt_tabs_poll(); wt_tabs_poll();
        shot("rc23", "rc23_table_building", "A TABLE: K1 turned to RESO SAW, a moment after the knob rests", "The table's name at once; the wave panel reads BUILDING and a percentage until the table is in RAM (the oscillator is silent meanwhile).");
        host_tabs_settle();
        shot("rc23", "rc23_table_built", "A TABLE: RESO SAW, built", "One of the 29 packed tables: its name and its wave at WT POS.");
        ui_p[a] = 0; wq_put(WC_PARAM, (uint8_t)a, 0);
        ui_p[P_OSC(0, O_TABLE2)] = 0; wq_put(WC_PARAM, (uint8_t)P_OSC(0, O_TABLE2), 0);
        ui_p[P_OSC(1, O_TABLE)] = 1; wq_put(WC_PARAM, (uint8_t)P_OSC(1, O_TABLE), 1);
        ui_p[P_OSC(1, O_TABLE2)] = 2; wq_put(WC_PARAM, (uint8_t)P_OSC(1, O_TABLE2), 2);
        drain(); host_tabs_settle();
        ui_p[a] = 5; wq_put(WC_PARAM, (uint8_t)a, 5); drain(); host_tabs_settle();
        shot("rc23", "rc23_table_no_room", "A TABLE: SQR SYNC while the patch also names BASIC SHP, FOLD-SINE and ODD-EVEN", "The one combination with no room: the three first tables and a fourth. TABLE MEMORY FULL; the panel reads NO ROOM FOR A 4TH TABLE and that oscillator is silent.");
        wui.toast_t = 0;
        shot("rc23", "rc23_table_no_room_panel", "The same, after the notice has gone", "The wave panel keeps saying NO ROOM FOR A 4TH TABLE until one of the three first tables is let go.");
        ui_p[P_OSC(1, O_TABLE)] = 0; wq_put(WC_PARAM, (uint8_t)P_OSC(1, O_TABLE), 0);
        ui_p[P_OSC(1, O_TABLE2)] = 0; wq_put(WC_PARAM, (uint8_t)P_OSC(1, O_TABLE2), 0);
        ui_p[a] = 40; wq_put(WC_PARAM, (uint8_t)a, 40); drain(); host_tabs_settle();
        shot("rc23", "rc23_table_none", "A patch that names table number 40 (no such table on this keyboard)", "NO SUCH TABLE / PLAYING BASIC SHP; the dial and the name read U40 EMPTY and the panel shows BASIC SHP, which is what plays.");
        wui.toast_t = 0;
        wui_load_patch(0); drain(); clear_ui_state(); wui_sync(); host_tabs_settle();
#if WT_W2
        /* rc23b (card #1458): the table list */
        wui.page = (int8_t)page_named("A TABLE"); frame();
        sim_buttons |= 1u << B_EDIT; for (k = 0; k < 15; k++) frame(); sim_buttons &= ~(1u << B_EDIT); frame();
        shot("rc23", "rc23b_table_list_top", "A TABLE: hold EDIT 0.2 s", "The table list: OSC A TABLE 1/32; number, name, group; BASIC SHP highlighted; ANY BUTTON CLOSES.");
        for (k = 0; k < 21; k++) turn(EN_ALGO, 1);
        shot("rc23", "rc23b_table_list_building", "The list, ALGORITHM turned 21 clicks", "The highlight on 22 FM BELL, the list scrolled to keep it in view; the footer reads BUILDING until the table is in RAM.");
        host_tabs_settle();
        shot("rc23", "rc23b_table_list_built", "The same, a moment later", "FM BELL built: the footer reads ANY BUTTON CLOSES again.");
        for (k = 0; k < 20; k++) turn(EN_ALGO, 1);
        host_tabs_settle();
        shot("rc23", "rc23b_table_list_end", "The list at its end", "32 SCREECH, the last row; the highlight stops here.");
        press(B_FX);
        wui_load_patch(0); drain(); clear_ui_state(); wui_sync(); host_tabs_settle();
#endif
    }
#endif

#if WT_W2
    {   /* rc24c (card #1490): the landing screen's animation, frames at 0, 450, 800, 1150, 1500 and 1850 ms after it came up */
        static const int T[6] = {0, 450, 800, 1150, 1500, 1850};
        char nm[32];
        int j;
        for (j = 0; j < 6; j++) {
            wui.splash = 1; wui.splash_t = 100000; fm1_ms = 100000u + (uint32_t)T[j] - 17u;
            snprintf(nm, sizeof nm, "rc24c_landing_%04d", T[j]);
            shot("rc24c", nm, "Power on: the landing screen, animating in", "A green interference field swells and drains away while WT-2 and the four lines come up one after another; ends on the landing screen above.");
        }
        wui.splash = 0;
    }
#endif

#if WT_W2
    {   /* rc34 (card #2184): ALGORITHM steps the current screen's pages and wraps; PRESETS loads patches */
        clear_ui_state(); wui_load_patch(0); drain(); wui_sync();
        wui.page = (int8_t)page_named("OSC A"); frame();
        turn(EN_ALGO, 1);
        shot("rc34", "rc34_alg_osc_a_next", "OSC A: turn ALGORITHM clockwise", "The next page of EDIT's ring (A WARP). The patch is unchanged; PRESETS is the one that loads presets.");
        turn(EN_ALGO, -2);
        shot("rc34", "rc34_alg_edit_wrap", "From OSC A, turn ALGORITHM counter-clockwise", "The ring wraps to NOISE 2, the last EDIT page.");
        wui.page = (int8_t)page_named("STEPS"); frame();
        turn(EN_ALGO, 1);
        shot("rc34", "rc34_alg_steps_next", "STEPS: turn ALGORITHM clockwise", "The next sequencer page (PATTERN). ALGORITHM no longer loads a patch here.");
        turn(EN_ALGO, -2);
        shot("rc34", "rc34_alg_seq_wrap", "From STEPS, turn ALGORITHM counter-clockwise", "The sequencer pages wrap to METRONOME, SEQ's last page.");
        clear_ui_state(); wui_load_patch(0); drain(); wui_sync();
    }
    {   /* rc36 (card #2389, UI Designer): DELAY has its own page after ENV HOLD; ALGORITHM pages the ENV ring; the ALG DELAY hint is gone */
        int j;
        static const int16_t DV[3] = {200, 350, 0};
        clear_ui_state(); wui_load_patch(0); drain(); wui_sync();
        for (j = 0; j < 3; j++) { ui_p[P_ENV(j, E_DLY)] = DV[j]; wq_put(WC_PARAM, (uint8_t)P_ENV(j, E_DLY), DV[j]); }
        ui_p[P_ENV(0, E_HLD)] = 250; wq_put(WC_PARAM, (uint8_t)P_ENV(0, E_HLD), 250);
        drain(); wui.page = (int8_t)page_named("ENV DELAY");
        shot("rc36", "rc36_env_delay", "ENV, fifth press: ENV DELAY", "K1 AMP DELAY 20 %, K2 ENV 2 DELAY 35 %, K3 ENV 3 DELAY 0, K4 empty, no hint rows; a copy of ENV HOLD.");
        wui.page = (int8_t)page_named("AMP ENV");
        shot("rc36", "rc36_amp_env_no_alg_hint", "AMP ENV (DELAY 20 %, HOLD 25 %)", "The graph still draws DLY and HLD; the only hint row is [SEL] + ALG JUMP LIST (y 222); the ALG DELAY line is gone and nothing replaces it.");
        turn(EN_ALGO, 1);
        shot("rc36", "rc36_alg_amp_env_next", "AMP ENV: turn ALGORITHM clockwise", "ENV 2, the next page of the ENV ring; DELAY unchanged.");
        wui.page = (int8_t)page_named("ENV 3 GOES TO"); frame();
        turn(EN_ALGO, 1);
        shot("rc36", "rc36_alg_env_wrap", "ENV 3 GOES TO: turn ALGORITHM clockwise", "The ENV ring wraps to AMP ENV.");
        for (j = 0; j < 3; j++) { ui_p[P_ENV(j, E_DLY)] = 0; wq_put(WC_PARAM, (uint8_t)P_ENV(j, E_DLY), 0); }
        wq_put(WC_PARAM, (uint8_t)P_ENV(0, E_HLD), 0);
        clear_ui_state(); wui_load_patch(0); drain(); wui_sync();
    }
    {   /* rc37 (card #2390, UI Designer 2026-12-03): GLOBAL > MIDI K4 USB OUT, the USB audio level apart from the MASTER pot */
        clear_ui_state(); wui_load_patch(0); drain(); wui_sync();
        wui.page = (int8_t)page_named("MIDI"); frame();
        turn(EN_K4, 1); turn(EN_K4, -1);
        shot("rc37", "rc37_midi_usb_out", "GLOBAL > MIDI: turn K4", "K1 IN CHANNEL, K2 OUT CHANNEL, K3 USB AUDIO, K4 USB OUT 50 % (the default: the old USB level at the pot's power-on place); the readout above says USB OUT 50%.");
        { int j; for (j = 0; j < 60; j++) turn(EN_K4, -1); }
        shot("rc37", "rc37_midi_usb_out_zero", "GLOBAL > MIDI: K4 all the way down", "USB OUT 0%: nothing goes to the computer over USB audio; the speaker still follows the MASTER pot.");
        { int j; for (j = 0; j < 130; j++) turn(EN_K4, 1); }
        shot("rc37", "rc37_midi_usb_out_max", "GLOBAL > MIDI: K4 all the way up", "USB OUT 100%: the synth's own level over USB (+12 dB over the default), whatever the MASTER pot says.");
        usbout_set(WT_USBOUT_DEF);
        clear_ui_state(); wui_load_patch(0); drain(); wui_sync();
    }
    {   /* rc38 (card #2464, Manish 2026-12-04): LFO SHAPE 15..24, the 10 built-in shapes, named on the LFO pages in the existing style */
        static const struct { int v; const char *nm, *desc; } R38[] = {
            {15, "rc38_lfo1_shape_shark_fin", "K1 SHAPE 15: SHARK FIN (the first built-in shape, after the 8 drawn slots USER 1..8)."},
            {17, "rc38_lfo1_shape_3_fins", "K1 SHAPE 17: 3 FINS."},
            {21, "rc38_lfo1_shape_stairs_up_4", "K1 SHAPE 21: STAIRS UP 4, the longest built-in name (11 characters), fits the K1 value line."},
            {24, "rc38_lfo1_shape_pulse_12", "K1 SHAPE 24: PULSE 12, the last value (the knob stops here)."},
        };
        int j;
        clear_ui_state(); wui_load_patch(0); drain(); wui_sync();
        wui.page = (int8_t)page_named("LFO 1"); frame();
        for (j = 0; j < (int)(sizeof R38 / sizeof R38[0]); j++) {
            ui_p[P_LFO(0, 0)] = (int16_t)(R38[j].v - 1); wq_put(WC_PARAM, (uint8_t)P_LFO(0, 0), (int16_t)(R38[j].v - 1)); drain(); frame();
            turn(EN_K1, 1);
            shot("rc38", R38[j].nm, "LFO 1: turn K1 (SHAPE)", R38[j].desc);
        }
        wui.page = (int8_t)page_named("LFO 2"); frame();
        ui_p[P_LFO(1, 0)] = 21; wq_put(WC_PARAM, (uint8_t)P_LFO(1, 0), 21); drain(); frame();
        turn(EN_K1, 1);
        shot("rc38", "rc38_lfo2_shape_stairs_dn_4", "LFO 2: turn K1 (SHAPE)", "K1 SHAPE 22: STAIRS DN 4 on LFO 2 (both LFOs have the built-in shapes).");
        clear_ui_state(); wui_load_patch(0); drain(); wui_sync();
    }
    {   /* rc38 (card #2464, Manish 2026-12-04, sketch 04 B): the starter-shape picker on SHAPE DRAW / SHAPE CURVE */
        wt_lfoshape_t keep = ushp[2];
        int kb, k;
        clear_ui_state(); wui_load_patch(0); drain(); wui_sync();
        wui.page = (int8_t)page_named("SHAPE DRAW"); ed_slot = 2; ed_pt = 0; frame();
        turn(EN_PRESET, 1);
        shot("rc38", "rc38_picker_open", "SHAPE DRAW on USER 3: turn PRESETS one click", "The picker opens on 1 SHARK FIN: 5 x 2 thumbnails of the 10 built-in shapes, the picked one solid green with black ink; SHARK FIN REPLACES USER 3; KEY 3 LOAD  LFO EXIT.");
        turn(EN_PRESET, 1);
        shot("rc38", "rc38_picker_2_fins", "the picker: PRESETS one more click", "2 FINS picked (the second cell); the line says 2 FINS REPLACES USER 3.");
        turn(EN_PRESET, -2);
        shot("rc38", "rc38_picker_wrap", "the picker: PRESETS two clicks back", "The highlight wrapped from 1 to 10 PULSE 12.");
        turn(EN_PRESET, 2);
        for (kb = 0; kb < NKEYS; kb++) if (black_slot[kb] == 2) break;
        sim_keys = 1u << kb; frame(); sim_keys = 0; frame();
        shot("rc38", "rc38_picker_loaded", "the picker: black key 3", "2 FINS loaded into USER 3: the picker closes, the usual toast says USER 3 / 2 FINS over the shape (the slot keeps its name USER 3 STAIRS: drawn slots have fixed names).");
        wui.toast_t = 0; frame();
        shot("rc38", "rc38_shape_draw_2_fins", "SHAPE DRAW after the toast", "USER 3 holds the 5 points of 2 FINS, POINT 1/5.");
        wui.page = (int8_t)page_named("SHAPE CURVE"); frame();
        turn(EN_PRESET, 1); for (k = 0; k < 7; k++) turn(EN_PRESET, 1);
        shot("rc38", "rc38_picker_curve_stairs_dn", "SHAPE CURVE: PRESETS, then 7 clicks", "The picker on SHAPE CURVE too, 8 STAIRS DN 4 picked.");
        press(B_LFO);
        ushp[2] = keep; wt_synth_set_shape(&synth, 2, &ushp[2]);
        clear_ui_state(); wui_load_patch(0); drain(); wui_sync();
    }
    {   /* Orchid-style Chord Mode: appended page, shot last so earlier screen numbers stay put */
        clear_ui_state(); wui_load_patch(0); drain(); wui_sync();
        wui.page = (int8_t)page_named("CHORD"); frame();
        shot("chord", "chord_off", "ARP three times, or hold ARP and white key 3", "CHORD page, MODE OFF: keys play single notes as before.");
        wt_chord_set(&synth, 0, CH_MAJ9); wt_chord_set(&synth, 1, CV_INV1); wt_chord_set(&synth, 2, 25);
        wt_synth_key_on(&synth, 60, 100); drain();
        wui.dirty = 1; frame();
        shot("chord", "chord_cmaj9", "CHORD: MODE MAJ9, VOICING 1ST INV, STRUM 25MS, key C", "Live name Cmaj9  1ST INV  25MS in orange on charcoal.");
        wt_synth_key_off(&synth, 60); drain();
        wt_chord_set(&synth, 0, 0); wt_chord_set(&synth, 1, 0); wt_chord_set(&synth, 2, 0);
        clear_ui_state(); wui_load_patch(0); drain(); wui_sync();
    }
#endif

    fclose(meta);
    printf("%d screens, %d pages in this build (NPAGE)\n", nshot, NPAGE);
    return 0;
}
