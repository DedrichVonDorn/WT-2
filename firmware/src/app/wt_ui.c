/* SPDX-License-Identifier: GPL-3.0-only */
/* WT-1 screens and controls. Included by wt_app.c on the device and by tests/ui_host.c on the Mac (which draws the same
 * screens into a picture and runs button / knob scripts under a memory checker), so it uses only: the synth and its tables
 * (synth, wtab), the command queue (wq_put, WC_*, wpatch, wpatch_pending), plat.h, and gfx.c's drawing calls.
 *
 * Pages: a button opens its first page and flips to the next one when pressed again. On WT-1, SELECT steps through
 * all of them. On WT-2, SELECT never turns pages: ALGORITHM steps the current screen's pages and wraps, as the page
 * buttons do. SELECT still moves a jump-list or held-button list cursor, the table list, and the STEPS sequencer
 * (STEP EDIT from GRID, the step cursor, ACCENT step pages). The oscillator header still shows the ring position
 * (OSC B is 2/8). EDIT opens oscillator A; SEL held with EDIT opens oscillator B. A tap of SEL still opens oscillator A.
 * PRESETS loads patches.
 * Each page shows up to four dials (K1..K4), big and readable. A dial's amber arc is the value; a blue ring outside it
 * shows how far modulation can move it, and a bright blue marker follows the modulated value live (as in Serum).
 *
 * SEQUENCER: SEQ opens STEPS (the 16 white keys are 16 steps: tap one to switch it on or off; hold one and turn K1 note, K2 velocity,
 * K3 gate, K4 chance; with a step held ENV = accent, LFO = slide, ARP = tie, SAVE = clear it; OCT -/+ page through up to 64 steps (with a step held:
 * its note an octave down/up); the black keys pick the pattern), PATTERN and PATTERN 2 (length, rate, swing, direction, transpose, pattern, clear) and
 * PLAY SETUP (tempo, accent, slide time). PLAY starts and stops; REC makes the keys a keyboard that writes steps (stopped: step by step; playing: live).
 * On WT-2 (rc10) STEPS has four modes: GRID (as above; SELECT opens STEP EDIT, OCT is the keyboard octave), STEP EDIT (EDIT: a cursor, a key replaces
 * its note, K1 NOTE K2 VEL K3 GATE K4 COND, a SEL tap K1 LEN K2 SLIDE K3 TIE, SEL+REC clears), STEP ENTRY (REC while stopped: keys write
 * and the cursor moves on by INC, OCT- rest, OCT+ tie) and ACCENT (SEL+SEQ: white keys toggle accents). SEQ or EDIT go back to GRID.
 * rc18 (WT-2): the grid's knobs are PAT LEN, RATE, BPM and the METRONOME; a tap switches a step, a long press edits it (K1 NOTE K2 VEL
 * K3 NOTE LEN K4 GATE); SEL + ALGORITHM shifts the pattern's notes; STEP EDIT has three knob pages on OCT- / OCT+ (3/3: the step's own
 * CUTOFF, RESO, DRIVE, WT POS); REC in STEP ENTRY is the next step. GLOBAL has MOD MATRIX (the eight slots on one screen) after PERFORM
 * (the macros and what they move); SAVE can store one pattern into a named pattern slot; METRONOME is SEQ's last page.
 *
 * SAVE: the SAVE button opens the SAVE page: K1 picks a user slot (U1..U18: NUSER, as many as the two patch objects hold), K2 what to store (the patch, the 16 patterns, both, or erase the slot);
 * press SAVE again to do it. PRESETS steps through the factory patches and the saved ones. Stored in the flash store (plat_store_*).
 * The armed confirm, and the list that appears while a page button is held, are green-on-black pop-ups (pop_panel): the page behind them is dimmed,
 * and the keys that already did the job still do it.
 *
 * MODULATION BY HAND: hold SEL, choose the source with ALGORITHM, and turn the knob of the parameter you want it on
 * (on any page): the dial then shows that source's amount on it. SEL tapped (not held) opens the list pages MOD 1-8. */
#include "wt_int.h"
#include "wt_out.h"                       /* rc37 (card #2390): USB OUT, the USB audio level apart from the MASTER pot */
#if WT_P37
#define KEYVEL(i) plat_key_vel(i)         /* the keybed's velocity */
#else
#define KEYVEL(i) 100
#endif

/* WT2 on the FM-1: one button per place (EDIT steps OSC A..A TUNE, OSC B..B TUNE, then SUB, SUB 2, NOISE, NOISE 2, SEL+EDIT opens OSC B, SEL is only a shift, HOME FILTER,
 * LFO and a fast double tap for MOD, ENV, ARP, FX, SEQ, GLOBAL, SAVE). SEL is not a modulation mode. */
#define WT_W2 (WT_NODRUMS && !WT_P37)
#if WT_W2
#ifdef X0X_HOST
/* tests/ui_host.c defines safe_mode for the mirror flag */
#else
extern uint8_t safe_mode;                 /* main_wt.c: 1 after two failed boots; the UI loop does not run then */
#endif
#define BT_OSCA B_SEL
#define BT_OSCB B_EDIT
#define BT_FILT B_HOME
#define BT_MOD  B_LFO                      /* reached by a fast double tap on LFO */
#define BT_PERF B_GLO
#define BT_ARP  B_ARP
#define BT_SRC  B_EDIT                     /* rc15 (card #1051): SUB and NOISE belong to EDIT's ring only, not to the FILTER button's */
#define K_ENVP  K_ENV                      /* rc15 (card #1050): one page per envelope, its shape drawn */
#else
#define BT_OSCA B_EDIT
#define BT_OSCB B_EDIT
#define BT_FILT B_EDIT
#define BT_MOD  B_LFO
#define BT_PERF B_HOME
#define BT_ARP  B_ARP
#define BT_SRC  B_EDIT
#define K_ENVP  K_DIALS
#endif
#if WT_NODRUMS
#define WT_DTRACKS 11              /* only so the virtual-parameter ranges below stay the same numbers; no drum state is kept */
#define WT_NDPAT 8
#define WT_DSTEPS 64
#endif
typedef struct { const char *title; int8_t btn; uint8_t kind; const char *p[4]; const char *l[4]; } wpage_t;
enum { K_DIALS, K_OSC_A, K_OSC_B, K_STEPS, K_DSTEPS, K_DSOUND, K_PERF, K_MIXER, K_P37, K_LFOED, K_ABOUT, K_BATT, K_ENV,
       K_MACROS, K_MATRIX,                      /* rc18 (card #1408), WT-2: PERFORM lists what each macro moves; MOD MATRIX is the eight slots on one screen */
       K_METRO,                                 /* rc18 (card #1414), WT-2: the metronome as a page of SEQ's ring */
       K_GEN, K_SCULPT,                         /* FM-1 Generate and Sculpt: own screens, RAM-only settings */
       K_CHORD };                               /* Orchid-style Chord Mode: RAM-only settings, page appended so 0-75 stay put */
static const wpage_t PAGES[] = {
#if WT_W2   /* rc18 (card #1408): GLOBAL opens on the macros (each with what it moves), then the whole modulation matrix */
    {"PERFORM", BT_PERF, K_MACROS, {"MACRO1", "MACRO2", "MACRO3", "MACRO4"}, {"MACRO 1", "MACRO 2", "MACRO 3", "MACRO 4"}},
    {"MOD MATRIX", B_GLO, K_MATRIX, {0, 0, 0, 0}, {0, 0, 0, 0}},
#else
    {"PERFORM", BT_PERF, K_DIALS, {"MACRO1", "MACRO2", "MACRO3", "MACRO4"}, {"MACRO 1", "MACRO 2", "MACRO 3", "MACRO 4"}},
#endif
#if !WT_NODRUMS
    {"MIXER", B_HOME, K_MIXER, {0, 0, 0, 0}, {0, 0, 0, 0}},
    {"DRUMS", B_HOME, K_DSTEPS, {0, 0, 0, 0}, {0, 0, 0, 0}},
    {"DRUM KIT", B_HOME, K_DIALS, {"DR_KIT", "DR_LEVEL", "DR_SEQ", "VP_DPAT"}, {"KIT", "LEVEL", "WITH PLAY", "PATTERN"}},
    {"DRUM ACCENT", B_HOME, K_DIALS, {"DR_ACCENT", "DR_SOFT", 0, 0}, {"LOUD ACCENT", "SOFT ACCENT", 0, 0}},
    {"DRUM LENGTH", B_HOME, K_DIALS, {"VP_LDBL", "VP_LHALF", "VP_LLOOP", 0}, {"DOUBLE", "HALVE", "LOOP BAR", 0}},
    {"DRUM REMOVE BARS", B_HOME, K_DIALS, {"VP_RFROM", "VP_RCNT", "VP_RGO", 0}, {"FROM BAR", "HOW MANY", "REMOVE", 0}},
    {"DRUM PATTERN", B_HOME, K_DIALS, {"VP_DLEN", "VP_DRATE", "VP_DSWING", "VP_DCLEAR"}, {"LENGTH", "RATE", "SWING", "CLEAR"}},
    {"DRUM GENERATE", B_HOME, K_DIALS, {"VP_DGSTYLE", "VP_DGDENS", "VP_DGROLL", 0}, {"STYLE", "EXTRAS", "ROLL", 0}},
    {"SOUND 1", B_HOME, K_DSOUND, {0, 0, 0, 0}, {0, 0, 0, 0}},
    {"SOUND 2", B_HOME, K_DSOUND, {0, 0, 0, 0}, {0, 0, 0, 0}},
    {"SOUND 3", B_HOME, K_DSOUND, {0, 0, 0, 0}, {0, 0, 0, 0}},
    {"SOUND 4", B_HOME, K_DSOUND, {0, 0, 0, 0}, {0, 0, 0, 0}},
#endif
    {"OSC A", BT_OSCA, K_OSC_A, {"A_WTPOS", "A_DETUNE", "A_UNI", "A_LEVEL"}, {"WT POS", "DETUNE", "UNISON", "LEVEL"}},
    {"A WARP", BT_OSCA, K_OSC_A, {"A_WARPMODE", "A_WARP", "A_FM", "A_PD"}, {"WARP", "AMOUNT", "FM FROM B", "PD FROM B"}},
    {"A TABLE", BT_OSCA, K_OSC_A, {"A_TABLE", "A_TABLE2", "A_MORPH", "A_PHASE"}, {"TABLE", "MORPH TO", "MORPH", "PHASE"}},
    {"A TUNE", BT_OSCA, K_OSC_A, {"A_OCT", "A_SEMI", "A_FINE", "A_PAN"}, {"OCTAVE", "SEMITONE", "FINE", "PAN"}},
    {"FILTER", BT_FILT, K_DIALS, {"F_TYPE", "F_CUTOFF", "F_RESO", "F_DRIVE"}, {"TYPE", "CUTOFF", "RESONANCE", "DRIVE"}},
#if WT_W2
    {"F1 SETUP", BT_FILT, K_DIALS, {"F_KEYTRK", "F_MIX", 0, 0}, {"KEY TRACK", "MIX", 0, 0}},
    {"FILTER 2", BT_FILT, K_DIALS, {"VP_F2_TYPE", "VP_F2_CUTOFF", "VP_F2_RESO", "VP_F2_DRIVE"}, {"MODE", "CUTOFF", "RESONANCE", "DRIVE"}},
    {"F2 SETUP", BT_FILT, K_DIALS, {"VP_F2_KEYTRK", "VP_F2_MIX", "VP_F2_ENV", "VP_F2_F1OUT"}, {"KEY TRACK", "MIX", "ENV 2 AMT", "F1 OUTPUT"}},
#else
    {"FILTER 2", BT_FILT, K_DIALS, {"F_KEYTRK", "F_MIX", 0, 0}, {"KEY TRACK", "MIX", 0, 0}},
#endif
    {"FLT ROUTE", BT_FILT, K_DIALS, {"A_FLT", "B_FLT", "SUB_FLT", "NOI_FLT"}, {"OSC A", "OSC B", "SUB", "NOISE"}},
    {"OSC B", BT_OSCB, K_OSC_B, {"B_ON", "B_WTPOS", "B_UNI", "B_LEVEL"}, {"OSC B", "WT POS", "UNISON", "LEVEL"}},
    {"B WARP", BT_OSCB, K_OSC_B, {"B_WARPMODE", "B_WARP", "B_FM", "B_PD"}, {"WARP", "AMOUNT", "FM FROM A", "PD FROM A"}},
    {"B TABLE", BT_OSCB, K_OSC_B, {"B_TABLE", "B_TABLE2", "B_MORPH", "B_DETUNE"}, {"TABLE", "MORPH TO", "MORPH", "DETUNE"}},
    {"B TUNE", BT_OSCB, K_OSC_B, {"B_OCT", "B_SEMI", "B_FINE", "B_PAN"}, {"OCTAVE", "SEMITONE", "FINE", "PAN"}},
    {"SUB", BT_SRC, K_DIALS, {"SUB_ON", "SUB_WAVE", "SUB_PW", "SUB_LEVEL"}, {"ON", "WAVE", "PULSE W", "LEVEL"}},
    {"SUB 2", BT_SRC, K_DIALS, {"SUB_OCT", "SUB_CRS", "SUB_PAN", 0}, {"OCTAVE", "COARSE", "PAN", 0}},
    {"NOISE", BT_SRC, K_DIALS, {"NOI_ON", "NOI_TYPE", "NOI_LEVEL", "NOI_STEREO"}, {"ON", "COLOUR", "LEVEL", "STEREO"}},
    {"NOISE 2", BT_SRC, K_DIALS, {"NOI_FILTER", "NOI_PAN", "NOI_SMP", "NOI_SMP_LEVEL"}, {"FILTER", "PAN", "SAMPLE", "SMP LEVEL"}},
#if WT_W2   /* rc15 (card #1050, UI Designer's spec): A D S R on the knobs, DELAY on ALGORITHM; AMP ENV 2 is gone.
             * rc17 (card #1187): SEL + ALGORITHM is the jump list now; HOLD has its own page, ENV HOLD (the same three parameters) */
    {"AMP ENV", B_ENV, K_ENVP, {"AMP_ATK", "AMP_DEC", "AMP_SUS", "AMP_REL"}, {"A", "D", "S", "R"}},
    {"ENV 2", B_ENV, K_ENVP, {"ENV2_ATK", "ENV2_DEC", "ENV2_SUS", "ENV2_REL"}, {"A", "D", "S", "R"}},
    {"ENV 3", B_ENV, K_ENVP, {"ENV3_ATK", "ENV3_DEC", "ENV3_SUS", "ENV3_REL"}, {"A", "D", "S", "R"}},
    {"ENV HOLD", B_ENV, K_DIALS, {"AMP_HLD", "ENV2_HLD", "ENV3_HLD", 0}, {"AMP HOLD", "ENV 2 HOLD", "ENV 3 HOLD", 0}},
    {"ENV DELAY", B_ENV, K_DIALS, {"AMP_DLY", "ENV2_DLY", "ENV3_DLY", 0}, {"AMP DELAY", "ENV 2 DELAY", "ENV 3 DELAY", 0}},   /* rc36 (card #2389, UI Designer): DELAY has its own page, a copy of ENV HOLD, so ALGORITHM can page the envelopes */
#else
    {"AMP ENV", B_ENV, K_DIALS, {"AMP_ATK", "AMP_DEC", "AMP_SUS", "AMP_REL"}, {"ATTACK", "DECAY", "SUSTAIN", "RELEASE"}},
    {"AMP ENV 2", B_ENV, K_DIALS, {"AMP_DLY", "AMP_HLD", 0, 0}, {"DELAY", "HOLD", 0, 0}},
    {"ENV 2", B_ENV, K_DIALS, {"ENV2_ATK", "ENV2_DEC", "ENV2_SUS", "ENV2_REL"}, {"ATTACK", "DECAY", "SUSTAIN", "RELEASE"}},
    {"ENV 3", B_ENV, K_DIALS, {"ENV3_ATK", "ENV3_DEC", "ENV3_SUS", "ENV3_REL"}, {"ATTACK", "DECAY", "SUSTAIN", "RELEASE"}},
#endif
    {"ENV 2 GOES TO", B_ENV, K_DIALS, {"VP_MD2", "VP_MA2", 0, 0}, {"GOES TO", "AMOUNT", 0, 0}},
    {"ENV 3 GOES TO", B_ENV, K_DIALS, {"VP_MD3", "VP_MA3", 0, 0}, {"GOES TO", "AMOUNT", 0, 0}},
    {"LFO 1", B_LFO, K_DIALS, {"LFO1_SHAPE", "LFO1_RATE", "LFO1_SYNC", "LFO1_KEY"}, {"SHAPE", "RATE", "SYNC TO TEMPO", "RESTART"}},
    {"LFO 1 GOES TO", B_LFO, K_DIALS, {"VP_MD0", "VP_MA0", "LFO1_POL", 0}, {"GOES TO", "AMOUNT", "POLARITY", 0}},
    {"LFO 2", B_LFO, K_DIALS, {"LFO2_SHAPE", "LFO2_RATE", "LFO2_SYNC", "LFO2_KEY"}, {"SHAPE", "RATE", "SYNC TO TEMPO", "RESTART"}},
    {"LFO 2 GOES TO", B_LFO, K_DIALS, {"VP_MD1", "VP_MA1", "LFO2_POL", 0}, {"GOES TO", "AMOUNT", "POLARITY", 0}},
#if WT_LFOSHAPES
    {"SHAPE DRAW", B_LFO, K_LFOED, {0, 0, 0, 0}, {"SHAPE", "POINT", "HEIGHT", "TIME"}},
    {"SHAPE CURVE", B_LFO, K_LFOED, {0, 0, 0, 0}, {"SHAPE", "POINT", "CURVE", 0}},
#endif
    {"MOD 1", BT_MOD, K_DIALS, {"MX1_SRC", "MX1_DST", "MX1_AMT", 0}, {"SOURCE", "DEST", "AMOUNT", 0}},
    {"MOD 2", BT_MOD, K_DIALS, {"MX2_SRC", "MX2_DST", "MX2_AMT", 0}, {"SOURCE", "DEST", "AMOUNT", 0}},
    {"MOD 3", BT_MOD, K_DIALS, {"MX3_SRC", "MX3_DST", "MX3_AMT", 0}, {"SOURCE", "DEST", "AMOUNT", 0}},
    {"MOD 4", BT_MOD, K_DIALS, {"MX4_SRC", "MX4_DST", "MX4_AMT", 0}, {"SOURCE", "DEST", "AMOUNT", 0}},
    {"MOD 5", BT_MOD, K_DIALS, {"MX5_SRC", "MX5_DST", "MX5_AMT", 0}, {"SOURCE", "DEST", "AMOUNT", 0}},
    {"MOD 6", BT_MOD, K_DIALS, {"MX6_SRC", "MX6_DST", "MX6_AMT", 0}, {"SOURCE", "DEST", "AMOUNT", 0}},
    {"MOD 7", BT_MOD, K_DIALS, {"MX7_SRC", "MX7_DST", "MX7_AMT", 0}, {"SOURCE", "DEST", "AMOUNT", 0}},
    {"MOD 8", BT_MOD, K_DIALS, {"MX8_SRC", "MX8_DST", "MX8_AMT", 0}, {"SOURCE", "DEST", "AMOUNT", 0}},
#if WT_W2   /* rc18 (cards #1406, #1414): on the grid, with no step held, the knobs are the pattern's length and rate, the tempo, and K4 the metronome (ON / OFF) */
    {"STEPS", B_SEQ, K_STEPS, {"VP_LEN", "VP_RATE", "BPM", 0}, {"PAT LEN", "RATE", "BPM", "METRONOME"}},
    {"SCULPT", B_SEQ, K_SCULPT, {0, 0, 0, 0}, {"NOTES", "SLIDES", "SUSTAIN", "ACCENTS"}},
    {"GENERATE", B_SEQ, K_GEN, {0, 0, 0, 0}, {"ROOT", "SCALE", "RHYTHM", "ROLL"}},
#else
    {"STEPS", B_SEQ, K_STEPS, {0, 0, 0, 0}, {0, 0, 0, 0}},
#endif
    {"PATTERN", B_SEQ, K_DIALS, {"VP_LEN", "VP_RATE", "VP_SWING", "VP_DIR"}, {"LENGTH", "RATE", "SWING", "DIRECTION"}},
#if !WT_W2
    {"GENERATE", B_SEQ, K_DIALS, {"VP_GDENS", "VP_GRANGE", "VP_GSPICE", "VP_GROLL"}, {"DENSITY", "RANGE", "SPICE", "ROLL"}},
#endif
    {"PATTERN LENGTH", B_SEQ, K_DIALS, {"VP_LDBL", "VP_LHALF", "VP_LLOOP", 0}, {"DOUBLE", "HALVE", "LOOP BAR", 0}},
    {"REMOVE BARS", B_SEQ, K_DIALS, {"VP_RFROM", "VP_RCNT", "VP_RGO", 0}, {"FROM BAR", "HOW MANY", "REMOVE", 0}},
    {"PATTERN 2", B_SEQ, K_DIALS, {"VP_PAT", "VP_TRANS", "VP_CLEAR", 0}, {"PATTERN", "TRANSPOSE", "CLEAR", 0}},
    {"PLAY SETUP", B_SEQ, K_DIALS, {"BPM", "ACCENT", "SLIDE", 0}, {"TEMPO", "ACCENT", "SLIDE TIME", 0}},
#if WT_W2   /* rc18 (card #1414): the metronome where the recording is done: SEQ's last page (it is still the SEL + SEQ pop-up on the other pages) */
    {"METRONOME", B_SEQ, K_METRO, {0, 0, 0, 0}, {"METRONOME", "VOLUME", "COUNT-IN", 0}},
#endif
    {"SAVE", B_SAVE, K_DIALS, {"VP_SLOT", "VP_WHAT", "VP_NPOS", "VP_NCH"}, {"SLOT", "WHAT", "PLACE", "LETTER"}},
#if !WT_W2
    {"MASTER FX", B_FX, K_DIALS, {"FX_DIST", "FX_DRIVE", "FX_COMP", "FX_VOL"}, {"DISTORT", "DRIVE", "COMPRESS", "OUTPUT"}},
#endif
    {"SYNTH FX", B_FX, K_DIALS, {"SYN_DIST", "SYN_DRIVE", "DL_SEND", "RV_SEND"}, {"DISTORT", "DRIVE", "DELAY SEND", "REVERB SEND"}},
#if WT_NODRUMS
    {"SYNTH FX 2", B_FX, K_DIALS, {"DIST_THR", "VP_SYN_MIX", 0, 0}, {"CLIP THRESH", "MIX", 0, 0}},        /* rc32: the Mix of the synth's distortion (in the SYN_DRIVE word) */
#endif
#if !WT_NODRUMS
    {"SIDECHAIN", B_FX, K_DIALS, {"SC_AMT", "SC_REL", 0, 0}, {"DUCK", "RECOVER", 0, 0}},
#endif
#if !WT_NODRUMS
    {"DRUM FX", B_FX, K_DIALS, {"DR_DIST", "DR_DRIVE", "DR_DLSEND", "DR_RVSEND"}, {"DISTORT", "DRIVE", "DELAY SEND", "REVERB SEND"}},
#endif
#if WT_LFOSHAPES
#if WT_NODRUMS
    {"CHORUS", B_FX, K_DIALS, {"CH_MIX", "CH_RATE", "CH_DEPTH", "HYPER"}, {"MIX", "RATE", "DEPTH", "HYPER"}},
    {"COMPRESS", B_FX, K_DIALS, {"FX_COMP", "VP_COMP_MIX", 0, 0}, {"AMOUNT", "MIX", 0, 0}},          /* rc32: the Mix of the compressor (in the FX_COMP word) */
#else
    {"CHORUS", B_FX, K_DIALS, {"CH_MIX", "CH_RATE", "CH_DEPTH", 0}, {"MIX", "RATE", "DEPTH", 0}},
#endif
#endif
    {"DELAY", B_FX, K_DIALS, {"DL_SEND", "DL_TIME", "DL_FDBK", "BPM"}, {"SYNTH SEND", "TIME", "FEEDBACK", "TEMPO"}},
#if WT_W2   /* rc15 (card #1056): LO CUT is the send's high-pass (was HI-PASS), HI CUT the loop's low-pass (was TONE): the same filters, renamed */
    {"DELAY 2", B_FX, K_DIALS, {"DL_HPF", "DL_TONE", "DL_LEVEL", "DL_TYPE"}, {"LO CUT", "HI CUT", "RETURN", "TYPE"}},
#else
    {"DELAY 2", B_FX, K_DIALS, {"DL_TONE", "DL_LEVEL", "DL_HPF", "DL_TYPE"}, {"TONE", "RETURN", "HI-PASS", "TYPE"}},
#endif
    {"TAPE", B_FX, K_DIALS, {"DL_WEAR", "DL_PING", 0, 0}, {"WEAR", "PING-PONG", 0, 0}},
#if WT_W2   /* rc15 (card #1058): SPACE on K2 of the first page; PRE-DELAY new; LO CUT is the send's high-pass; no reverb low-pass, so K4 is empty */
    {"REVERB", B_FX, K_DIALS, {"RV_SEND", "RV_SPACE", "RV_DECAY", "RV_LEVEL"}, {"SYNTH SEND", "SPACE", "DECAY", "RETURN"}},
    {"REVERB 2", B_FX, K_DIALS, {"VP_RV_PREDLY", "RV_TONE", "RV_HPF", "VP_RV_HICUT"}, {"PRE-DELAY", "TONE", "LO CUT", "HI CUT"}},
#else
    {"REVERB", B_FX, K_DIALS, {"RV_SEND", "RV_DECAY", "RV_TONE", "RV_LEVEL"}, {"SYNTH SEND", "DECAY", "TONE", "RETURN"}},
#if WT_NODRUMS
    {"REVERB 2", B_FX, K_DIALS, {"RV_SPACE", "RV_HPF", "RV_LCUT", 0}, {"SPACE", "HI-PASS", "LOW CUT", 0}},
#else
    {"REVERB 2", B_FX, K_DIALS, {"RV_HPF", 0, 0, 0}, {"HI-PASS", 0, 0, 0}},
#endif
#endif
#if WT_W2   /* rc15 (card #1052): the header's ON / OFF pill (ALGORITHM) is EQ ON now; K4 is free */
    {"EQ", B_FX, K_DIALS, {"EQ_LOW", "EQ_MID", "EQ_HIGH", 0}, {"LOW", "MID", "HIGH", 0}},
#else
    {"EQ", B_FX, K_DIALS, {"EQ_LOW", "EQ_MID", "EQ_HIGH", "EQ_ON"}, {"LOW", "MID", "HIGH", "EQ"}},
#endif
    {"EQ 2", B_FX, K_DIALS, {"EQ_LOWF", "EQ_MIDF", "EQ_Q", "EQ_HIGHF"}, {"LOW FREQ", "MID FREQ", "MID Q", "HIGH FREQ"}},
#if WT_NODRUMS
    {"FX RESET", B_FX, K_DIALS, {"VP_FXRST", 0, 0, 0}, {"RESET", 0, 0, 0}},
#endif
    {"ARP", BT_ARP, K_DIALS, {"ARP_ON", "ARP_MODE", "ARP_RATE", "ARP_OCT"}, {"ARP", "MODE", "RATE", "OCTAVES"}},
    {"ARP 2", BT_ARP, K_DIALS, {"ARP_GATE", "ARP_SWING", "ARP_LATCH", 0}, {"GATE", "SWING", "LATCH", 0}},
    {"VOICE", B_GLO, K_DIALS, {"VOICEMODE", "GLIDE", "BEND", "TUNE"}, {"MODE", "GLIDE", "BEND RANGE", "TUNE"}},
#if WT_NODRUMS
    {"UNISON", B_GLO, K_DIALS, {"UNI_TOP", 0, 0, 0}, {"TOP NOTE ONLY", 0, 0, 0}},
#endif
    {"SCALE", B_GLO, K_DIALS, {"SCALE", "ROOT", "SCALE_SEQ", 0}, {"SCALE", "ROOT", "HOLD SEQ TO IT", 0}},
#if WT_W2   /* rc37 (card #2390, UI Designer 2026-12-03): K4 USB OUT, the level sent over USB audio (a device setting; the MASTER pot is the speaker's only) */
    {"MIDI", B_GLO, K_DIALS, {"MIDI_CH", "MIDI_OUTCH", "USB_AUDIO", "VP_USBOUT"}, {"IN CHANNEL", "OUT CHANNEL", "USB AUDIO", "USB OUT"}},
#elif WT_NODRUMS
    {"MIDI", B_GLO, K_DIALS, {"MIDI_CH", "MIDI_OUTCH", "USB_AUDIO", 0}, {"IN CHANNEL", "OUT CHANNEL", "USB AUDIO", 0}},
#else
    {"MIDI", B_GLO, K_DIALS, {"MIDI_CH", "MIDI_DRCH", "MIDI_OUTCH", "USB_AUDIO"}, {"IN CHANNEL", "DRUM CHANNEL", "OUT CHANNEL", "USB AUDIO"}},
#endif
    {"SYNC", B_GLO, K_DIALS, {"CLK_SRC", "CLK_SS", 0, 0}, {"CLOCK FROM", "START / STOP", 0, 0}},
    {"PERFORMANCE", B_GLO, K_PERF, {0, 0, 0, 0}, {0, 0, 0, 0}},
#if WT_W2
    {"BATTERY", B_GLO, K_BATT, {0, 0, 0, 0}, {0, 0, 0, 0}},             /* rc13 (card 970): level, LOW ALERT (K1); HOME goes back */
#endif
    {"LEVELS", B_GLO, K_DIALS, {"VELAMP", "MASTER", "CPU_MODE", "CORE2"}, {"VELOCITY", "MASTER", "CPU MODE", "2ND CORE"}},
#if WT_NODRUMS
    {"ABOUT", B_GLO, K_ABOUT, {0, 0, 0, 0}, {0, 0, 0, 0}},
    /* rc33 (Manish: "Yes, build the Clipper and FX_VOL pages"): the effects destinations that had no dial. They are appended after ABOUT so that no existing page changes its number (the "n/NPAGE" in
     * every header only has a bigger total); the FX button's jump list lists them after FX RESET, so no existing key changes either. */
    {"CLIPPER", B_FX, K_DIALS, {"CLIP_DRIVE", "CLIP_THR", "CLIP_MIX", "CLIP_OUT"}, {"DRIVE", "THRESHOLD", "MIX", "OUTPUT"}},     /* the last stage before the output; its pill (ALGORITHM) is the clipper's switch, its type stays on the editor */
    {"FX LEVELS", B_FX, K_DIALS, {"SYN_LEVEL", "FX_VOL", 0, 0}, {"SYNTH LEVEL", "FX OUTPUT", 0, 0}},
    {"REVERB 3", B_FX, K_DIALS, {"RV_LCUT", 0, 0, 0}, {"RETURN LO CUT", 0, 0, 0}},            /* the high-pass on the reverb's wet return (REVERB 2's LO CUT is the one on the send) */
#endif
#if WT_W2
    {"CHORD", BT_ARP, K_CHORD, {0, 0, 0, 0}, {"MODE", "VOICING", "STRUM", "EXT"}},           /* appended: page 76 (index 76); ARP / ARP 2 keep their numbers */
#endif
#if WT_P37
    {"P37 CONTROLS", -1, K_P37, {0, 0, 0, 0}, {0, 0, 0, 0}},          /* what the faders, wheels, pedal, pads and buttons read: for bring-up */
#endif
};
#define NPAGE ((int)(sizeof PAGES / sizeof PAGES[0]))

/* rc13 (card 970, the reading only: no Battery page and no dot yet). The battery is the FM-1's ADC ch3 (PB1, a divider on the cell;
 * hal/fm1_adc.h), smoothed by the main loop (plat_battery_raw). There is no charger-status line: a USB host
 * (plat_battery() == 4) is the only sign of outside power, and a plain charger looks like the battery. The percentage follows a
 * Li-ion cell's curve with the reading scaled so 626 = 4.20 V, the reading zen-1 (GPL-3.0, its ui.c amb_batt_pct) measured
 * when the charger showed full; the empty end (3.40 V, about 507) is still unchecked on hardware. */
#define BATT_FULL_RAW 626
#define BATT_THR_DEF 10                         /* LOW ALERT: 0 = OFF, or 5..30 % in steps of 5 (UI Designer's rc13 spec) */
#define BATT_THR_MAX 30
#define BATT_THR_OK(v) ((v) <= BATT_THR_MAX && (v) % 5 == 0)
static inline int batt_pct_of(int raw)          /* -1: not read yet */
{
    static const uint16_t MV[11] = {4200, 4100, 4000, 3900, 3800, 3750, 3700, 3650, 3600, 3500, 3400};
    static const uint8_t PCT[11] = {100, 90, 78, 65, 50, 40, 28, 18, 10, 4, 0};
    int32_t mv;
    int i;
    if (raw < 0) return -1;
    mv = (int32_t)raw * 4200 / BATT_FULL_RAW;
    if (mv >= MV[0]) return 100;
    for (i = 1; i < 11; i++)
        if (mv >= MV[i]) return PCT[i] + (int)((mv - MV[i]) * (PCT[i - 1] - PCT[i]) / (MV[i - 1] - MV[i]));
    return 0;
}
static inline int batt_pct(void) { return batt_pct_of(plat_battery_raw()); }
static inline int batt_usb_power(void) { return plat_battery() == 4; }     /* a USB host: powered (and probably charging; not detectable) */
static inline int batt_low(int thr) { int p = batt_pct(); return thr > 0 && !batt_usb_power() && p >= 0 && p <= thr; }    /* at or below LOW ALERT, on battery */

/* WT-2 overlays and leftover terminal tokens now use the charcoal + orange studio palette. */
#if WT_W2
#define C_TERM_BG C_BG
#define C_TERM_FG C_ACCENT
#define C_TERM_TRACK C_SURFACE
#define C_KTRACK C_BORDER
#define C_KRANGE C_AMBER
#define C_KORANGE C_ACCENT
#define C_KNOW C_INK
#else
#define C_TERM_BG C_BLACK
#define C_TERM_FG RGB(64, 255, 96)
#define C_TERM_TRACK RGB(0, 80, 16)
#define C_KTRACK RGB(72, 72, 72)
#define C_KRANGE C_TERM_FG
#define C_KORANGE RGB(255, 122, 2)
#define C_KNOW C_WHITE
#endif

/* parameters the matrix can modulate: the destination, and how a matrix unit becomes a parameter unit (num / den) */
static const struct { const char *name; uint8_t dest; int16_t num, den; } MODMAP[] = {
    {"A_WTPOS", D_WTPOS, 1, 1}, {"B_WTPOS", D_WTPOS_B, 1, 1}, {"A_WARP", D_WARP, 1, 1}, {"B_WARP", D_WARP_B, 1, 1},
    {"A_DETUNE", D_DETUNE, 1, 1}, {"B_DETUNE", D_DETUNE_B, 1, 1}, {"A_LEVEL", D_LEVEL, 1, 1}, {"B_LEVEL", D_LEVEL_B, 1, 1},
    {"A_PAN", D_PAN, 1, 1}, {"B_PAN", D_PAN_B, 1, 1}, {"A_SEMI", D_PITCH, 24, 1000}, {"B_SEMI", D_PITCH_B, 24, 1000},
    {"A_FM", D_FM, 1, 1}, {"B_FM", D_FM_B, 1, 1}, {"A_MORPH", D_MORPH, 1, 1}, {"B_MORPH", D_MORPH_B, 1, 1},
    {"F_CUTOFF", D_CUTOFF, 6, 10}, {"F_RESO", D_RESO, 1, 1}, {"F_DRIVE", D_DRIVE, 1, 1}, {"SUB_PW", D_SUBPW, 1, 1},
#if WT_NODRUMS
    {"SUB_LEVEL", D_SUBLVL, 1, 1}, {"NOI_LEVEL", D_NOILVL, 1, 1},
    {"AMP_ATK", D_AMPATK, 1, 1}, {"AMP_DEC", D_AMPDEC, 1, 1}, {"AMP_REL", D_AMPREL, 1, 1},
    {"LFO1_RATE", D_LFO1R, 1, 1}, {"LFO2_RATE", D_LFO2R, 1, 1},
    {"CH_MIX", D_CHMIX, 1, 1}, {"DL_SEND", D_DLSEND, 127, 1000}, {"RV_SEND", D_RVSEND, 127, 1000},
    {"MASTER", D_MASTER, 1, 1},
    /* rc31 (cards #1649, #1650, #1652): the effects destinations. num 0: the matrix unit is the knob's whole range / 1000 (wt_dst_span), set up below */
    {"SYN_DRIVE", D_SYN_DRIVE, 0, 0}, {"FX_DRIVE", D_FX_DRIVE, 0, 0}, {"FX_COMP", D_FX_COMP, 0, 0}, {"FX_VOL", D_FX_VOL, 0, 0},
    {"SYN_LEVEL", D_SYN_LEVEL, 0, 0}, {"DIST_THR", D_DIST_THR, 0, 0}, {"CH_RATE", D_CH_RATE, 0, 0}, {"CH_DEPTH", D_CH_DEPTH, 0, 0},
    {"DL_FDBK", D_DL_FDBK, 0, 0}, {"DL_TONE", D_DL_TONE, 0, 0}, {"DL_LEVEL", D_DL_LEVEL, 0, 0}, {"DL_HPF", D_DL_HPF, 0, 0}, {"DL_WEAR", D_DL_WEAR, 0, 0},
    {"RV_DECAY", D_RV_DECAY, 0, 0}, {"RV_TONE", D_RV_TONE, 0, 0}, {"RV_HPF", D_RV_HPF, 0, 0}, {"RV_LEVEL", D_RV_LEVEL, 0, 0},
    {"EQ_LOW", D_EQ_LOW, 0, 0}, {"EQ_MID", D_EQ_MID, 0, 0}, {"EQ_HIGH", D_EQ_HIGH, 0, 0}, {"EQ_LOWF", D_EQ_LOWF, 0, 0}, {"EQ_MIDF", D_EQ_MIDF, 0, 0},
    {"EQ_HIGHF", D_EQ_HIGHF, 0, 0}, {"EQ_Q", D_EQ_Q, 0, 0},
    {"CLIP_DRIVE", D_CLIP_DRIVE, 0, 0}, {"CLIP_THR", D_CLIP_THR, 0, 0}, {"CLIP_MIX", D_CLIP_MIX, 0, 0}, {"CLIP_OUT", D_CLIP_OUT, 0, 0},
    {"RV_LCUT", D_RV_LCUT, 0, 0},                       /* rc33: REVERB 3's dial */
#endif
};
#define NMODMAP ((int)(sizeof MODMAP / sizeof MODMAP[0]))
/* the pattern's own settings are shown on dials too: "virtual" parameters after the synth's (ids P_COUNT ..), kept in the pattern */
/* the characters a saved sound's name is typed from (SAVE page: one knob picks the place, one the letter) */
static const char NCHARS[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-";
#define NNCH ((int)sizeof NCHARS - 1)
/* the flash store's user patch slots: as many as fit two store objects (9 each now, so U1..U18) */
#define UPER ((int)((PLAT_STORE_MAX - 8) / (12 + 2 * WT_PSTORE)))    /* patches per store object (rc38: records are WT_PSTORE = 206 words; WT-2's 207th and 208th ride in the OIN1 footer) */
#define NUSER (2 * UPER)
/* what the SAVE page's WHAT knob stores. rc18 (card #1409), WT-2: PATTERN is the pattern being edited, into a pattern slot
 * P01..P16 picked with K1 (its own name, a confirm that says what it replaces); ALL PATTERNS is the old PATTERNS */
#if WT_W2
enum { W_PATCH, W_PAT, W_PATS, W_SETUP, W_ALL, W_ERASE, W_N };
#else
enum { W_PATCH, W_PATS, W_SETUP, W_ALL, W_ERASE, W_N };
#endif
enum { VP_LEN = P_COUNT, VP_RATE, VP_SWING, VP_DIR, VP_TRANS, VP_PAT, VP_CLEAR, VP_SLOT, VP_WHAT, VP_DPAT, VP_DLEN, VP_DRATE, VP_DSWING, VP_DCLEAR, VP_MD0, VP_MD1, VP_MD2, VP_MD3, VP_MA0, VP_MA1, VP_MA2, VP_MA3, VP_GDENS, VP_GRANGE, VP_GSPICE, VP_GROLL, VP_DGSTYLE, VP_DGDENS, VP_DGROLL, VP_LDBL, VP_LHALF, VP_LLOOP, VP_RFROM, VP_RCNT, VP_RGO, VP_NPOS, VP_NCH, VP_FXRST, VP_F2_TYPE, VP_F2_CUTOFF, VP_F2_RESO, VP_F2_DRIVE, VP_F2_KEYTRK, VP_F2_MIX, VP_F2_ENV, VP_F2_F1OUT,
#if WT_W2
       VP_RV_PREDLY, VP_RV_HICUT,            /* rc16: REVERB 2 K1 / K4, the two halves of the RV_PRE word */
       VP_SYN_MIX, VP_COMP_MIX,              /* rc32 (card #1689): SYNTH FX 2 K2 and COMPRESS K2: the Mix (% wet, 100 = the old sound) in the high bits of SYN_DRIVE / FX_COMP */
       VP_USBOUT,                            /* rc37 (card #2390): MIDI K4 USB OUT, 0..100 %; a device setting in the setup object (USBO), not a patch parameter */
#endif
       VP_END };
#define NVP (VP_END - P_COUNT)
#define NID VP_END
static const char *const VP_NAME[NVP] = {"VP_LEN", "VP_RATE", "VP_SWING", "VP_DIR", "VP_TRANS", "VP_PAT", "VP_CLEAR", "VP_SLOT", "VP_WHAT", "VP_DPAT", "VP_DLEN", "VP_DRATE", "VP_DSWING", "VP_DCLEAR", "VP_MD0", "VP_MD1", "VP_MD2", "VP_MD3", "VP_MA0", "VP_MA1", "VP_MA2", "VP_MA3", "VP_GDENS", "VP_GRANGE", "VP_GSPICE", "VP_GROLL", "VP_DGSTYLE", "VP_DGDENS", "VP_DGROLL", "VP_LDBL", "VP_LHALF", "VP_LLOOP", "VP_RFROM", "VP_RCNT", "VP_RGO", "VP_NPOS", "VP_NCH", "VP_FXRST", "VP_F2_TYPE", "VP_F2_CUTOFF", "VP_F2_RESO", "VP_F2_DRIVE", "VP_F2_KEYTRK", "VP_F2_MIX", "VP_F2_ENV", "VP_F2_F1OUT",
#if WT_W2
    "VP_RV_PREDLY", "VP_RV_HICUT", "VP_SYN_MIX", "VP_COMP_MIX", "VP_USBOUT",
#endif
};
static const int16_t VP_MIN[NVP] = {1, 0, 50, 0, -24, 1, 0, 1, 0, 1, 1, 0, 50, 0, 0, 0, 0, 0, -1000, -1000, -1000, -1000, 0, 1, 0, 0, 0, 0, 0, 0, -1, 0, 1, 1, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, -1000, 0,
#if WT_W2
    0, 0, 0, 0, 0,
#endif
}, VP_MAX[NVP] = {64, 3, 75, 3, 24, 16, 1, NUSER, W_N - 1, WT_NDPAT, WT_DSTEPS, 3, 75, 1, D_COUNT - 1, D_COUNT - 1, D_COUNT - 1, D_COUNT - 1, 1000, 1000, 1000, 1000, 100, 3, 100, 1, 2, 100, 1, 1, 1, 4, 4, 3, 1, 11, NNCH - 1, 8, 6, 1350, 1000, 1000, 1000, 1000, 1000, 3,
#if WT_W2
    WT_RV_PRE_MAX, WT_RV_HC_MAX,              /* HI CUT on the knob: 127 = OPEN (stored 0) .. 0 = 1 kHz (stored 127) */
    100, 100,                                 /* the Mix, % wet */
    WT_USBOUT_MAX,                            /* USB OUT, % */
#endif
};
static int pmin(int id) { return id < P_COUNT ? wt_param_kmin(id) : VP_MIN[id - P_COUNT]; }   /* bypassable: the knob's range, not the stored negative one */
#if WT_NODRUMS
static int pmax(int id) { return id < P_COUNT ? wt_param_kmax(id) : VP_MAX[id - P_COUNT]; }   /* rc32: SYN_DRIVE, FX_DRIVE and FX_COMP hold their Mix above the knob: the knob's range, 127 */
#else
static int pmax(int id) { return id < P_COUNT ? wt_param_desc[id].max : VP_MAX[id - P_COUNT]; }
#endif
static const char *pname(int id) { return id < P_COUNT ? wt_param_desc[id].name : VP_NAME[id - P_COUNT] + 3; }
static int ui_find(const char *n)
{
    int i;
    if (n[0] == 'V' && n[1] == 'P' && n[2] == '_') { for (i = 0; i < NVP; i++) { const char *a = VP_NAME[i], *b = n; while (*a && *a == *b) { a++; b++; } if (!*a && !*b) return P_COUNT + i; } return -1; }
    return wt_param_find(n);
}
static int8_t dest_of[NID];                     /* parameter id -> destination (0 = cannot be modulated) */
static int16_t dnum[NID], dden[NID];

static int16_t pid[NPAGE][4];                   /* parameter ids, -1 = none */
static int16_t ui_p[NID];                       /* the main loop's mirror of the synth's parameters (and the pattern's) */
static uint32_t vp_t[NVP];                      /* when a pattern setting was last changed here: its mirror is not overwritten for a moment */
static struct {
    int8_t page, patch, oct;
    uint8_t dirty, anim, rec, sp;               /* sp: the 16-step page of the step grid */
    int8_t held;                                /* the step key held on the STEPS page, -1 none */
    uint8_t held_used, last_note, rec_pos, clear_msg;
    uint8_t rfrom, rcnt, opf;                                                      /* the remove-bars settings; flashes of the edit dials (bit 0 double, 1 first half, 2 second half, 3 remove) */
    uint8_t gdens, grange, gspice, groll, dgstyle, dgdens, dgroll;     /* the generators' settings and the "rolled" flashes */
    int8_t navbtn; uint8_t nav_used; uint32_t nav_t;                  /* a page button being held: its keys jump to its pages */
#if WT_W2
    int8_t jl, jl_s, jl_r; uint8_t jl_moved, jl_used; uint32_t jl_t;  /* rc17 (card #1187): the jump list open (JL_HOME, JL_ENV; 0 none), its screen and row,
                                                                       * the highlight moved, a key already jumped (the list hides), when it opened */
#endif
    uint8_t dtrack, dsp, dclear, mch;           /* ... mch: the mixer channel (0 synth, 1 drums, 2.. the drum tracks) */                /* the drum track edited, the drum grid's 16-step page, the "cleared" flash */
    int8_t dheld;                               /* the drum step key held, -1 none */
    uint8_t dheld_used, dhits;
    uint8_t slot, what, armed, msg;             /* SAVE page: the slot (0..NUSER-1), what to store, waiting for the second press, the last result (0 none, 1 saved, 2 erased, 3 failed) */
    uint32_t armed_t, msg_t;
    char toast[24], toast2[24]; uint32_t toast_t;           /* a message over the screen for a moment (the table PRESETS chose) */
    char sname[12]; uint8_t npos;               /* SAVE page: the name being typed (11 places, space padded) and the place being edited */
    char pname[14];                             /* the loaded patch's name */
    int8_t mod_src;                             /* the source a held SEL assigns (S_LFO1 ..), */
    uint8_t sel_down, sel_used, sel_latched, sel_ignore;                 /* SEL held / a knob or ALGORITHM was used while it was */
    uint8_t splash; uint32_t splash_t;          /* WT-2: the landing screen at power-on, until a key or about 3.5 s */
    uint8_t smode, kpage, e_vel, e_gate, e_len, e_inc, ch_n;   /* WT-2 sequencer: its mode on STEPS (SM_*), STEP EDIT's knob page, STEP ENTRY's velocity (0 = PLAY), gate, length,
                                                * increment (E_INC index), the notes of the chord being written */
    int8_t cur, ch_step;                        /* the STEP EDIT / ENTRY cursor; the step a chord goes into (-1 none) */
    uint32_t ch_t;                              /* when the chord's first key went down (keys within 50 ms join it) */
    uint8_t lk_sel;                             /* rc12: the parameter STEP EDIT's LOCK knob writes (LKP index) */
    uint8_t popup;                             /* 1 metronome, 2 transpose */
    uint8_t metro_on, metro_volume, metro_countin;
    uint8_t batt_thr;                                       /* rc13 (card 970): LOW ALERT, % (0 = OFF, 5..30 step 5, default 10); in the setup object */
    uint8_t usb_out;                                        /* rc37 (card #2390): USB OUT, % (0..100, default 50 = the old USB level at the pot's power-on place); in the setup object */
    uint8_t batt_dot; int8_t batt_back;                     /* the low-battery dot is showing; the page HOME returns to from BATTERY */
    uint8_t seq_arm, seq_used;                  /* WT-2, on a SEQ page: SEL is held, and Octave used it to change pattern */
#if WT_W2
    uint8_t eseg; uint32_t eseg_t;              /* rc15 envelope pages: the segment the last knob touched (1 DLY, 2 A, 3 HLD, 4 D, 5 SUS, 6 R), white for 1.5 s */
    uint32_t held_t;                            /* rc18 (card #1406): when the held grid step went down: a short tap switches it, a long press only edits it */
    uint8_t mx_row;                             /* rc18 (card #1408): the MOD MATRIX page's cursor (slot 0..7) */
    uint8_t pslot; char qname[9];               /* rc18 (card #1409): SAVE page, WHAT = PATTERN: the pattern slot (0..15) and the name being typed (8 places, space padded) */
    uint8_t arm_cur;                            /* the pattern being edited when the SAVE confirm was armed: the confirm is only good for that one */
    uint8_t save_open, save_cur;                /* the SAVE page is showing, and the pattern that was being edited the frame before (so coming to the page, and a pattern change while it shows, are seen) */
#endif
    uint32_t last_draw, keys, bprev, sel_t0, clear_t;
    uint8_t keynote[NKEYS];
    uint8_t recst[NKEYS];                       /* REC live: the step a key wrote (+1), and when */
    uint32_t rec8[NKEYS], rt0, play_t, lfo_t;
    int8_t rpk; uint8_t ri;                     /* REC step by step: the key held and the step it wrote */
#if WT_P37
    uint8_t fbank, fb_down, fb_used, fpend;     /* the fader bank 0..3; FADER BANK held / a knob went to the assignment meanwhile; faders waiting to catch their value (bit each) */
    uint32_t fb_t0, ft_t;                       /* FADER BANK pressed at; the fader readout shown since */
    int16_t ft_id;                              /* the parameter of that readout, -1 none */
    uint8_t flast[4], extnote[37], wcal;        /* the faders' last readings; the outer keys' notes; wheel calibration frames */
    int16_t wrest[2], whi[2], wlo[2], bend_sent, mod_sent;      /* the wheels: rest reading, the extremes seen, what was sent */
    uint8_t lastbtn, lastvel;                   /* the last button / key velocity (the P37 CONTROLS page) */
    uint16_t pdown;                             /* the pads held (bit per pad, top row first) */
    uint8_t pmode, ntap, nextused, pheld_used, psave_st, psave_ex, pstep, pflash_g, plit_v[16];     /* pads: 0 play the sounds / 1 step entry; > taps counted; the pad held in entry mode and its step / what the step was before the tap; the flash colour */
    int8_t pheld, pl_pad, pl_step;              /* the pad held (-1 none); the last tapped pad and its step (for the double tap) */
    uint32_t pk_prev, ntap_t, pl_t, pflash_t, plit_t[16];     /* pads held a frame ago; when > was tapped; when the pad was tapped; when the mode flash began; when each pad was struck */
#endif
} wui;
#if !WT_NODRUMS
static int8_t dmir[2][WT_DTRACKS][12];            /* the drum pots as the screen knows them (the engines are only written through the queue) */
static uint8_t dflash[WT_DTRACKS];
#endif
static int8_t slot_key[16], bslot_key[11];     /* the key of grid step j / of pattern j */
static int8_t white_slot[NKEYS], black_slot[NKEYS];      /* a key's step in the grid (white keys 0..15) or pattern (black keys 0..10); -1 */

static const char *const E_TABLES[3] = {"BASIC SHP", "FOLD-SINE", "ODD-EVEN"};
#if WT_NODRUMS
/* rc23 (cards #1457 to #1459): tables by number, 0..63 (wt_tabs.c). A name is good until four more have been asked for.
 * User slots 32..63 are shown as "U32 NAME" (or "U32 EMPTY" when a patch names a slot with no table), so the FM-1
 * screen tells them apart from the 32 factory tables. Factory tables keep the names they always had. */
static const char *ui_tab_name(int id)
{
    static char nm[4][16];
    static int k;
    char *b = nm[k++ & 3];
    char raw[12];
    int n, i;
    if (id >= 32 && id < WT_TABLE_IDS) {
        b[0] = 'U';
        fmt_int(b + 1, id);
        n = (int)str_len(b);
        if (tab_exists(id)) {
            tab_name(id, raw);
            if (raw[0]) {
                b[n++] = ' ';
                for (i = 0; raw[i] && n < 15; i++) b[n++] = raw[i];
                b[n] = 0;
            } else b[n] = 0;
        } else {
            b[n++] = ' ';
            str_cpy(b + n, "EMPTY", 16 - (unsigned)n);
        }
        return b;
    }
    tab_name(id, raw);
    for (i = 0; i < 12; i++) b[i] = raw[i];
    b[12] = 0;
    return b[0] ? b : "NO TABLE";
}
#define UI_TABNAME(v) ui_tab_name(v)
#define UI_TAB(v) tab_ptr(v)                    /* NULL while the table is not built */
#define UI_TAB_BASIC(v) ((v) == 0)
#define UI_TAB_OK(t) (t) &&
#define UI_IS_TABLE(id) ((id) == P_OSC(0, O_TABLE) || (id) == P_OSC(0, O_TABLE2) || (id) == P_OSC(1, O_TABLE) || (id) == P_OSC(1, O_TABLE2))
#else
#define UI_TABNAME(v) E_TABLES[(v) % 3]
#define UI_TAB(v) (&wtab[(v) % WT_NTABLES])
#define UI_TAB_BASIC(v) ((v) % 3 == 0)
#define UI_TAB_OK(t)
#endif
static const char *const E_SUBW[4] = {"SINE", "TRIANGLE", "SQUARE", "PULSE"};
static const char *const E_NOISE[5] = {"WHITE", "PINK", "BROWN", "GEIGER", "OFF"};
static const char *const E_FILT[7] = {"OFF", "LP12", "LP24", "HP12", "BP12", "NOTCH", "VOWEL"};
static const char *const E_VMODE[9] = {"POLY", "MONO", "LEGATO", "POLY 2", "POLY 3", "POLY 4", "POLY 5", "POLY 6", "POLY 7"};
static const char *const E_ONOFF[2] = {"OFF", "ON"};
static const char *const E_SMP[5] = {"NONE", "CRACKLE", "AIR", "RUMBLE", "(EMPTY)"};
#if WT_LFOSHAPES
#define LFO_NAME(v) ((v) < 7 ? E_LFO[(v)] : (v) >= WT_FIXSHAPE0 ? wt_lfofix_name((v) - WT_FIXSHAPE0) : wt_lfoshape_name((v) - 7))   /* rc38: 15..24 built in */
#else
#define LFO_NAME(v) E_LFO[(v) % 7]
#endif
static const char *const E_LFO[7] = {"SINE", "TRIANGLE", "SAW UP", "SQUARE", "S&H", "SMOOTH", "SAW DOWN"};
#if WT_NODRUMS
static const char *const E_WARP[7] = {"OFF", "BEND", "SYNC", "MIRROR", "ASYM", "QUANT", "PWM"};
#else
static const char *const E_WARP[4] = {"OFF", "BEND", "SYNC", "MIRROR"};
#endif

static const char *const E_CPU[3] = {"FULL", "AUTO", "SAVE"};
#if WT_W2
static const char *const E_WHAT[W_N] = {"PATCH", "PATTERN", "ALL PATTERNS", "SETUP+SHAPES", "ALL", "ERASE"};
#elif WT_NODRUMS
static const char *const E_WHAT[5] = {"PATCH", "PATTERNS", "SETUP+SHAPES", "ALL", "ERASE"};
#else
static const char *const E_WHAT[5] = {"PATCH", "PATTERNS", "DRUMS+SETUP", "ALL", "ERASE"};
#endif
/* BASIC SHAPES' 9 stored frames (the table sweeps smoothly between them; WT POS 0-100 % passes frame i at i / 8) */
static const char *const SHAPE_NAME[9] = {"TRIANGLE", "SAW", "SQUARE", "SINE", "PULSE 37", "PULSE 25", "PULSE 17", "PULSE 10", "PULSE 5"};
static const char *const E_DGS[3] = {"FOUR FLOOR", "BREAK", "RANDOM"};
static const char *const E_ROOT[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char *const E_CLK[3] = {"INTERNAL", "MIDI IN", "USB"};
#if !WT_NODRUMS
static const char *const E_KIT[2] = {"909", "808"};
#endif
static const char *const E_AMODE[AM_N] = {"UP", "DOWN", "UP-DOWN", "DOWN-UP", "RANDOM", "PLAYED", "CHORD"};
static const char *const E_ARATE[6] = {"1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"};
static const char *const E_RATE[4] = {"1/16", "1/16T", "1/32", "1/8T"};
static const char *const E_DIR[4] = {"FORWARD", "REVERSE", "PING-PONG", "RANDOM"};

#if WT_W2
/* rc15 (card #1052, UI Designer's spec): every effect page has an ON / OFF pill in its header, worked by SEL + ALGORITHM since rc35 (card #2389;
 * ALGORITHM alone steps the pages): clockwise ON, counter-clockwise OFF. It is the effect's existing bypass (a negative amount keeps the amount; the engine fades over 10 ms), so
 * the web editor's switches and the pill are one flag. Pages of one effect share it. -1: the page has no pill. */
static int teq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return !*a && !*b; }
static int fx_flag_id(int pg)
{
    const char *t;
    if (pg < 0 || pg >= NPAGE || PAGES[pg].btn != B_FX) return -1;
    t = PAGES[pg].title;
    if (teq(t, "SYNTH FX") || teq(t, "SYNTH FX 2")) return P_SYN_DIST;
    if (teq(t, "CHORUS")) return P_CH_MIX;
    if (teq(t, "COMPRESS")) return P_FX0 + FX_COMP;
    if (teq(t, "DELAY") || teq(t, "DELAY 2") || teq(t, "TAPE")) return P_FX_DLSEND;
    if (teq(t, "REVERB") || teq(t, "REVERB 2") || teq(t, "REVERB 3")) return P_FX_RVSEND;
#if WT_NODRUMS
    if (teq(t, "CLIPPER")) return P_CLIP_TYPE;                            /* rc33: the clipper's switch (negative = bypassed, the type kept) */
#endif
    if (teq(t, "EQ") || teq(t, "EQ 2")) return P_EQ_ON;
    return -1;
}
static int fx_flag_on(int id) { return id == P_EQ_ON ? ui_p[id] != 0 : ui_p[id] > 0; }   /* a type Off / an amount at 0 shows OFF too */
static void fx_flag_set(int id, int on)
{
    int v = ui_p[id], nv;
    if (id == P_EQ_ON) nv = on ? 1 : 0;
    else if (on) nv = v < 0 ? -v : v ? v : id == P_SYN_DIST ? 1 : id == P_CH_MIX ? 500 : id == P_CLIP_TYPE ? 1 : 64;   /* ON from nothing kept: Diode, a 50 % mix, a half amount */
    else nv = v > 0 ? -v : v;
    if (nv == v) return;
    ui_p[id] = (int16_t)nv;
    wq_put(WC_PARAM, (uint8_t)id, (int16_t)nv);
    wui.dirty = 1;
}
/* card #2402 (Manish 2026-12-04 6:34 PM CT; "check all the effects for this, including the EQs"): the knobs that switch an effect back on when it is OFF.
 * An amount or send that is itself the switch (DISTORT, CHORUS MIX, COMPRESS AMOUNT, DELAY / REVERB SYNTH SEND) does it in wui_knob: a turn stores the
 * kept amount positive. Here, the knobs that are not the switch: a Mix turned up (the distortion's, the compressor's, the clipper's) switches its effect on
 * with the kept type or amount; the EQ has no send: a band's gain moved away from 0 sets EQ ON and brings back that band if it was bypassed (a negative
 * frequency). A gain back to 0 leaves EQ ON as it is. Only an effect that is OFF is touched; a type Off (0, not bypassed) stays Off. */
static void fx_wake(int id, int32_t d, int v)
{
    int fl = -1, fi;
    if (id == P_EQ_LOW || id == P_EQ_MID || id == P_EQ_HIGH) {
        if (!v) return;
        if (!ui_p[P_EQ_ON]) fx_flag_set(P_EQ_ON, 1);
        fi = id == P_EQ_LOW ? P_EQ_LOWF : id == P_EQ_MID ? P_EQ_MIDF : P_EQ_HIGHF;
        if (ui_p[fi] < 0) { ui_p[fi] = (int16_t)-ui_p[fi]; wq_put(WC_PARAM, (uint8_t)fi, ui_p[fi]); wui.dirty = 1; }
        return;
    }
    if (d <= 0) return;
    if (id == VP_SYN_MIX) fl = P_SYN_DIST;
    else if (id == VP_COMP_MIX) fl = P_FX0 + FX_COMP;
#if WT_NODRUMS
    else if (id == P_CLIP_MIX) fl = P_CLIP_TYPE;
#endif
    if (fl >= 0 && ui_p[fl] < 0) fx_flag_set(fl, 1);
}
#endif
static const char *wui_enum(int id, int v)      /* the parameter's value as text, or 0 for a number */
{
    if (v < 0 && id >= 0 && id < P_COUNT && wt_param_byp(id)
#if WT_W2
        && id != fx_flag_id(wui.page)           /* rc15: the pill shows it; the knob keeps showing the amount */
#endif
        ) return "BYPASSED";
    if (id == VP_RATE) return E_RATE[v & 3];
    if (id == VP_DIR) return E_DIR[v & 3];
    if (id == VP_WHAT) return E_WHAT[v >= W_N ? W_N - 1 : v];
    if (id == VP_DRATE) return E_RATE[v & 3];
    if (id == VP_GROLL || id == VP_DGROLL) return v ? "ROLLED" : "TURN >";
    if (id == VP_DGSTYLE) return E_DGS[v > 2 ? 2 : v];
    if (id == VP_LDBL) return v ? "DOUBLED" : "TURN >";
    if (id == VP_LHALF) return v > 0 ? "1ST HALF" : v < 0 ? "2ND HALF" : "< TURN >";
    if (id == VP_RGO) return v ? "REMOVED" : "TURN >";
    if (id == VP_LLOOP) { static char lb[8]; if (!v) return "OFF"; lb[0] = 'B'; lb[1] = 'A'; lb[2] = 'R'; lb[3] = ' '; lb[4] = (char)('0' + v); lb[5] = 0; return lb; }
    if (id == VP_RFROM) { static char rb[8]; rb[0] = 'B'; rb[1] = 'A'; rb[2] = 'R'; rb[3] = ' '; rb[4] = (char)('0' + v); rb[5] = 0; return rb; }
    if (id == VP_RCNT) { static char cb[10]; cb[0] = (char)('0' + v); cb[1] = ' '; cb[2] = 'B'; cb[3] = 'A'; cb[4] = 'R'; cb[5] = v > 1 ? 'S' : 0; cb[6] = 0; return cb; }
    if (id == P_SCALE) return wt_scale_names[v % WT_NSCALES];
    if (id == P_MIDI_CH) return v ? 0 : "ALL";
    if (id == P_MIDI_DRCH || id == P_MIDI_OUTCH) return v ? 0 : "OFF";
    if (id == P_USB_AUDIO || id == P_CLK_SS) return E_ONOFF[v & 1];
    if (id == P_CLK_SRC) return E_CLK[v > 2 ? 2 : v];
    if (id == P_LFO1_POL || id == P_LFO2_POL) { static const char *const LP[3] = {"UP + DOWN", "UP ONLY", "DOWN ONLY"}; return LP[v > 2 ? 2 : v]; }
    if (id == P_LFO1_KEY || id == P_LFO2_KEY) { static const char *const LK[3] = {"FREE", "EVERY NOTE", "FIRST NOTE"}; return LK[v > 2 ? 2 : v]; }
    if (id == P_LFO1_SYNC || id == P_LFO2_SYNC) return wt_lfo_div_names[v > 15 ? 15 : v];
    if (id == P_ROOT) return E_ROOT[v % 12];
    if (id >= VP_MD0 && id <= VP_MD3) return wt_dst_names[v < 0 ? 0 : v % D_COUNT];
    if (id == P_SYN_DIST) return wt_fx_dist_names[v & 7];
#if WT_NODRUMS
    if (id == P_RV_SPACE) return wt_fx_space_names[v < 0 || v >= FX_RV_NSPACES ? 0 : v];
#endif
    if (id == P_OSC(0, O_FLT) || id == P_OSC(1, O_FLT) || id == P_SUB_FLT || id == P_NOI_FLT) {
#if WT_W2
        static const char *const route[4] = {"DIRECT", "F1", "F2", "F1 + F2"};
        return route[v & 3];
#else
        return v ? "FLT ON" : "FLT OFF";
#endif
    }
#if WT_W2
    if (id == VP_F2_TYPE) return E_FILT[v < 0 ? 0 : v > 6 ? 6 : v];
    if (id == VP_F2_F1OUT) { static const char *const dest[4] = {"OUT", "F2", "OUT + F2", "NEITHER"}; return dest[v & 3]; }
#endif
#if !WT_NODRUMS
    if (id == P_DR_DIST) return wt_fx_dist_names[v & 7];
#endif
    if (id == VP_DCLEAR) return v ? "DONE" : "TURN >";
#if WT_NODRUMS
    if (id == P_DR_KIT) return E_ONOFF[v & 1];          /* UNI_TOP */
#else
    if (id == P_DR_KIT) return E_KIT[v & 1];
#endif
    if (id == P_DR_SEQ || id == P_CORE2) return E_ONOFF[v & 1];
    if (id == VP_CLEAR) return v ? "DONE" : "TURN >";
    if (id == VP_FXRST) return v ? 0 : "TURN >";   /* 0 at rest; the number climbs until the reset fires */
    if (id >= P_COUNT) return 0;
    if (id == P_OSC(0, O_TABLE) || id == P_OSC(0, O_TABLE2) || id == P_OSC(1, O_TABLE) || id == P_OSC(1, O_TABLE2)) return UI_TABNAME(v);
    if (id == P_CPUMODE) return E_CPU[v % 3];
    if (id == P_ARP_MODE) return E_AMODE[v % AM_N];
    if (id == P_ARP_RATE) return E_ARATE[v % 6];
    if (id == P_ARP_ON || id == P_ARP_LATCH || id == P_EQ_ON || id == P_SCALE_SEQ) return E_ONOFF[v & 1];
    if (id == P_SUB_WAVE) return E_SUBW[v & 3];
    if (id == P_NOI_TYPE) return E_NOISE[v > 4 ? 4 : v];
    if (id == P_F_TYPE) return E_FILT[v < 0 ? 0 : v > 6 ? 6 : v];
    if (id == P_VOICEMODE) return E_VMODE[v < 0 ? 0 : v > 8 ? 8 : v];
    if (id == P_NOI_SMP) return E_SMP[v > 4 ? 4 : v];
    if (id == P_LFO(0, 0) || id == P_LFO(1, 0)) return LFO_NAME(v < 0 ? 0 : v);
    if (id == P_OSC(0, O_WARPMODE) || id == P_OSC(1, O_WARPMODE)) {
#if WT_NODRUMS
        return E_WARP[v < 0 ? 0 : v > 6 ? 6 : v];
#else
        return E_WARP[v & 3];
#endif
    }
    if (id == P_OSC(0, O_ON) || id == P_OSC(1, O_ON) || id == P_SUB_ON || id == P_NOI_ON || id == P_FX0 + FX_DL_PING) return E_ONOFF[v & 1];
    if (id == P_FX0 + FX_DIST) return wt_fx_dist_names[v & 7];
    if (id == P_FX0 + FX_DL_TIME) return wt_fx_div_names[v > 12 ? 12 : v];
    if (id == P_FX0 + FX_DL_TYPE) return wt_fx_type_names[v & 1];
    if (id >= P_MX0 && id < P_FX0 && (id - P_MX0) % 3 == 0) return wt_src_names[v % S_COUNT];
    if (id >= P_MX0 && id < P_FX0 && (id - P_MX0) % 3 == 1) return wt_dst_names[v % D_COUNT];
    return 0;
}

/* a number and a % sign: the length is taken once (measuring again after the '%' replaces the end mark scans past the buffer) */
static void fmt_pct(char *b, int v)
{
    uint32_t n;
    fmt_int(b, v);
    n = str_len(b);
    b[n] = '%'; b[n + 1] = 0;
}

#if WT_W2
static void fmt_hz(char *b, int hz)             /* rc15: 120Hz, 8.0k */
{
    int n;
    if (hz < 1000) { fmt_int(b, hz); n = (int)str_len(b); b[n++] = 'H'; b[n++] = 'z'; b[n] = 0; return; }
    hz = (hz + 50) / 100;
    fmt_int(b, hz / 10); n = (int)str_len(b); b[n++] = '.'; b[n++] = (char)('0' + hz % 10); b[n++] = 'k'; b[n] = 0;
}
#endif
static void wui_value(char *b, int id, int v)   /* the value as the screen shows it (b: 16 bytes) */
{
#if WT_NODRUMS
    if (id == P_CLIP_DRIVE || id == P_CLIP_THR || id == P_CLIP_OUT) {        /* rc33: the Clipper's 0.5 dB steps from its zero (a stored word with an offset) */
        int h = v - (id == P_CLIP_DRIVE ? WT_CLIP_DRIVE0 : id == P_CLIP_THR ? WT_CLIP_THR0 : WT_CLIP_OUT0), a = h < 0 ? -h : h, n = 0;
        if (h) b[n++] = h < 0 ? '-' : '+';
        fmt_int(b + n, a / 2); n = (int)str_len(b);
        b[n++] = '.'; b[n++] = a & 1 ? '5' : '0'; b[n++] = ' '; b[n++] = 'D'; b[n++] = 'B'; b[n] = 0;
        return;
    }
    if (id == P_CLIP_MIX) { fmt_pct(b, v - WT_CLIP_MIX0); return; }
#endif
    if (id == P_DR_ACCENT || id == P_DR_SOFT) {  /* an accent: a velocity it sets (FIX 100) or adds (+50 / -50) */
        int n = 0;
        if (v >= 128) { str_cpy(b, "FIX ", 15); fmt_int(b + 4, v - 128); }
        else { if (v > 0) b[n++] = '+'; fmt_int(b + n, v); }
        return;
    }
    const char *s = wui_enum(id, v);
    if (s) { str_cpy(b, s, 15); return; }
#if WT_W2
    if (id == P_RV_PRE) v = wt_rv_pre_ms(v), id = VP_RV_PREDLY;
    if (id == VP_RV_PREDLY) { int n; fmt_int(b, v); n = (int)str_len(b); b[n++] = 'm'; b[n++] = 's'; b[n] = 0; return; }   /* rc15: 20ms */
    if (id == VP_RV_HICUT) { if (v >= WT_RV_HC_MAX) str_cpy(b, "OPEN", 15); else fmt_hz(b, fxbus_rv_hc_hz(WT_RV_HC_MAX - v)); return; }   /* rc16 HI CUT */
    if (id == P_FX0 + FX_DL_HPF || id == P_FX0 + FX_RV_HPF) { fmt_hz(b, fxbus_hpf_hz(v)); return; }                              /* rc15 LO CUT */
    if (id == P_FX0 + FX_DL_TONE) { fmt_hz(b, fxbus_dl_tone_hz(v, ui_p[P_FX0 + FX_DL_TYPE] == 1, ui_p[P_FX0 + FX_DL_WEAR])); return; }   /* rc15 HI CUT */
#endif
#if WT_LFOSHAPES
    if (id == P_CH_MIX || id == P_CH_DEPTH) { fmt_pct(b, v / 10); return; }
    if (id == P_CH_RATE) { int hz10 = 1 + v * 39 / 1000; fmt_int(b, hz10 / 10); { int n = (int)str_len(b); b[n++] = '.'; b[n++] = (char)('0' + hz10 % 10); b[n++] = 'H'; b[n++] = 'z'; b[n] = 0; } return; }
#endif
    if ((id == P_F_CUTOFF && ui_p[P_F_TYPE] == 6)
#if WT_W2
        || (id == VP_F2_CUTOFF && ui_p[VP_F2_TYPE] == 6)
#endif
       ) {                        /* a vowel filter: the cutoff is where it is between A E I O U */
        int pos = v * 1024 / 1350, sg = pos >> 8, n;
        if (sg > 3) sg = 3;
        b[0] = "AEIOU"[sg]; b[1] = '>'; b[2] = "AEIOU"[sg + 1]; b[3] = ' ';
        fmt_int(b + 4, (pos - sg * 256) * 100 / 256); n = (int)str_len(b); b[n++] = '%'; b[n] = 0;
        return;
    }
#if WT_W2
    if (id >= VP_F2_CUTOFF && id <= VP_F2_ENV) { fmt_pct(b, v / 10); return; }
#endif
    if (id == P_EQ_LOW || id == P_EQ_MID || id == P_EQ_HIGH) {           /* dB with one decimal */
        int a = v < 0 ? -v : v, n = 0;
        if (v < 0) b[n++] = '-'; else if (v > 0) b[n++] = '+';
        fmt_int(b + n, a / 10); n = (int)str_len(b);
        b[n++] = '.'; b[n++] = (char)('0' + a % 10); b[n] = 0;
        return;
    }
    if (id == P_EQ_LOWF || id == P_EQ_MIDF || id == P_EQ_HIGHF) {        /* Hz, or kHz with one decimal */
        if (v >= 1000) { fmt_int(b, v / 1000); { int n = (int)str_len(b); b[n++] = '.'; b[n++] = (char)('0' + (v % 1000) / 100); b[n++] = 'k'; b[n] = 0; } }
        else fmt_int(b, v);
        return;
    }
#if WT_NODRUMS
    if (id == P_RV_LCUT) {                                               /* high-pass on the reverb's wet signal; the bottom of the knob is flat */
        int hz = wt_rv_lcut_hz(v), n;
        if (!hz) { str_cpy(b, "OFF", 15); return; }
        fmt_int(b, hz); n = (int)str_len(b); b[n++] = 'H'; b[n++] = 'z'; b[n] = 0;
        return;
    }
    if (id == P_DIST_THR) {                                              /* the Clip mode's threshold: 0.5 dB steps */
        int a = v < 0 ? -v : v, n = 0;
        if (v < 0) b[n++] = '-';
        fmt_int(b + n, a / 2); n = (int)str_len(b);
        b[n++] = '.'; b[n++] = a & 1 ? '5' : '0'; b[n++] = ' '; b[n++] = 'D'; b[n++] = 'B'; b[n] = 0;
        return;
    }
#endif
    if (id == P_EQ_Q) { fmt_int(b, v / 10); { int n = (int)str_len(b); b[n++] = '.'; b[n++] = (char)('0' + v % 10); b[n] = 0; } return; }
#if WT_W2
    if (id == VP_SYN_MIX || id == VP_COMP_MIX) { fmt_pct(b, v); return; }                 /* rc32: the Mix, % wet */
    if (id == VP_USBOUT) { fmt_pct(b, v); return; }                                       /* rc37: USB OUT, % */
#endif
    if (id == P_ARP_GATE || id == P_ARP_SWING || id == VP_DSWING || id == VP_GDENS || id == VP_GSPICE || id == VP_DGDENS) { fmt_pct(b, v); return; }
    if (id >= VP_MA0 && id <= VP_MA3) { if (v > 0) { b[0] = '+'; fmt_pct(b + 1, v / 10); } else fmt_pct(b, v / 10); return; }
#if WT_NODRUMS
    if (id == P_SYN_DRIVE || id == P_DR_DRIVE || id == P_DR_DLSEND)
#else
    if (id == P_SYN_DRIVE || id == P_DR_DRIVE || id == P_DR_RVSEND || id == P_DR_DLSEND)
#endif
    { fmt_pct(b, v * 100 / 127); return; }
    if (id == VP_NCH) { b[0] = NCHARS[v % NNCH]; if (b[0] == ' ') b[0] = '_'; b[1] = 0; return; }
#if WT_W2
    if (id == VP_SLOT && wui.what == W_PAT) { b[0] = 'P'; b[1] = (char)('0' + (v / 10) % 10); b[2] = (char)('0' + v % 10); b[3] = 0; return; }   /* rc18: a pattern slot, P07 */
#endif
    if (id == VP_SLOT) { b[0] = 'U'; fmt_int(b + 1, v); return; }
    if (id == P_BPM || id >= P_COUNT) { if (id == VP_SWING) fmt_pct(b, v); else fmt_int(b, v); return; }
#if WT_NODRUMS
    if (id >= P_FX0 && id <= P_FX_DLSEND && pmax(id) == 127) {      /* the effects' pots: percent (rc32: by the knob's range: FX_DRIVE and FX_COMP hold a Mix above it) */
#else
    if (id >= P_FX0 && id <= P_FX_DLSEND && wt_param_desc[id].max == 127) {      /* the effects' pots: percent */
#endif
        fmt_pct(b, v * 100 / 127);
        return;
    }
#if WT_NODRUMS
    if (pmax(id) >= 1000 && pmin(id) >= -1000) {      /* per mille: percent */
#else
    if (wt_param_desc[id].max >= 1000 && wt_param_desc[id].min >= -1000) {      /* per mille: percent */
#endif
        fmt_pct(b, v / 10);
        return;
    }
    fmt_int(b, v);
}

static int ui_snap(int n) { n = n < 0 ? 0 : n > 127 ? 127 : n; return ui_p[P_SCALE] ? wt_scale_snap(ui_p[P_SCALE], ui_p[P_ROOT], n) : n; }      /* a pitch, held to the scale when scale mode is on */
static wt_pat_t *cur_pat(void) { return &synth.seq.pat[synth.seq.cur % WT_NPAT]; }
#if WT_NODRUMS
static int ops_on_drums(void) { return 0; }
#else
static int ops_on_drums(void) { const char *t = PAGES[wui.page].title; return t[0] == 'D' && t[1] == 'R' && t[2] == 'U'; }       /* the length / remove pages of the DRUM group edit the drum pattern, the others the synth's */
#endif
static void ui_toast(const char *a, const char *b) { str_cpy(wui.toast, a, 23); str_cpy(wui.toast2, b, 23); wui.toast_t = fm1_ms ? fm1_ms : 1; wui.dirty = 1; }
static void ui_toast_len(const char *a, int len)
{
    char b[24];
    int n;
    fmt_int(b, len); n = (int)str_len(b);
    b[n++] = ' '; b[n++] = 'S'; b[n++] = 'T'; b[n++] = 'E'; b[n++] = 'P'; b[n++] = 'S'; b[n] = 0;
    ui_toast(a, b);
}

/* the LFOs' and envelopes' own pages: where each one goes and how much, kept in the first matrix slot it is the source of */
static const uint8_t MSRC[4] = {S_LFO1, S_LFO2, S_ENV2, S_ENV3};
static int src_slot(int src, int create)
{
    int i;
    for (i = 0; i < 8; i++) if (ui_p[P_MX(i, 0)] == src) return i;
    if (!create) return -1;
    for (i = 0; i < 8; i++) if (ui_p[P_MX(i, 0)] == 0 || ui_p[P_MX(i, 2)] == 0 || ui_p[P_MX(i, 1)] == 0) {
        ui_p[P_MX(i, 0)] = (int16_t)src; ui_p[P_MX(i, 1)] = 0; ui_p[P_MX(i, 2)] = 0;
        wq_put(WC_PARAM, (uint8_t)P_MX(i, 0), (int16_t)src); wq_put(WC_PARAM, (uint8_t)P_MX(i, 1), 0); wq_put(WC_PARAM, (uint8_t)P_MX(i, 2), 0);
        return i;
    }
    return -1;
}

#if WT_W2
/* rc18 (cards #1407, #1408): a matrix slot is in use when it has a source, a destination and an amount (what src_slot and wui_slot_for call free otherwise) */
static int mx_used(int i) { return ui_p[P_MX(i, 0)] && ui_p[P_MX(i, 1)] && ui_p[P_MX(i, 2)]; }
static int mx_free(void) { int i, n = 0; for (i = 0; i < 8; i++) n += !mx_used(i); return n; }
#endif
/* the pattern's settings into the mirror (a setting just changed here is left alone for a moment: the audio side confirms it later) */
static void wui_vsync(void)
{
    const wt_pat_t *q = cur_pat();
    int i;
    int16_t v[NVP];
    v[0] = q->len; v[1] = q->rate; v[2] = q->swing; v[3] = q->dir; v[4] = (int16_t)((int)q->trans - 24);
    v[5] = (int16_t)((synth.seq.next != 255 ? synth.seq.next : synth.seq.cur) + 1);
    v[6] = (int16_t)(wui.clear_msg ? 1 : 0);
    v[7] = (int16_t)(wui.slot + 1); v[8] = wui.what;
#if WT_W2
    if (wui.what == W_PAT) v[7] = (int16_t)(wui.pslot + 1);     /* rc18: K1 is the pattern slot there */
#endif
#if WT_NODRUMS
    v[9] = v[10] = v[11] = v[12] = v[13] = 0;
#else
    { const wt_dpat_t *dp = &drums.pat[drums.cur % WT_NDPAT];
      v[9] = (int16_t)((drums.next != 255 ? drums.next : drums.cur) + 1); v[10] = dp->len; v[11] = dp->rate; v[12] = dp->swing; v[13] = (int16_t)(wui.dclear ? 1 : 0); }
#endif
    v[22] = wui.gdens; v[23] = wui.grange; v[24] = wui.gspice; v[25] = (int16_t)(wui.groll ? 1 : 0); v[26] = wui.dgstyle; v[27] = wui.dgdens; v[28] = (int16_t)(wui.dgroll ? 1 : 0);
    {   int dr = ops_on_drums();                    /* the pattern edit pages: the loop bar of whichever pattern they edit, their own settings, the flashes */
        v[29] = (int16_t)(wui.opf & 1); v[30] = (int16_t)((wui.opf & 2) ? 1 : (wui.opf & 4) ? -1 : 0);
#if WT_NODRUMS
        v[31] = (int16_t)wt_pat_loop_bar(cur_pat());
        (void)dr;
#else
        v[31] = (int16_t)(dr ? wt_dpat_loop_bar(&drums.pat[drums.cur % WT_NDPAT]) : wt_pat_loop_bar(cur_pat()));
#endif
        v[32] = wui.rfrom; v[33] = wui.rcnt; v[34] = (int16_t)((wui.opf & 8) ? 1 : 0);
        v[35] = (int16_t)(wui.npos + 1);
#if WT_W2
        {   const char *cp = NCHARS; int k = 0; char cc = wui.what == W_PAT ? wui.qname[wui.npos % 8] : wui.sname[wui.npos];    /* rc18: the pattern's name there */
            while (cp[k] && cp[k] != cc) k++; v[36] = (int16_t)(cp[k] ? k : 0); }
#else
        { const char *cp = NCHARS; int k = 0; while (cp[k] && cp[k] != wui.sname[wui.npos]) k++; v[36] = (int16_t)(cp[k] ? k : 0); }
#endif
        v[37] = 0;                                 /* VP_FXRST rests at TURN >; it is not a pattern setting */
    }
    for (i = 0; i < 4; i++) {                       /* where each LFO / envelope goes (the first matrix slot it is the source of) */
        int sl = src_slot(MSRC[i], 0);
        v[14 + i] = sl >= 0 ? ui_p[P_MX(sl, 1)] : 0;
        v[18 + i] = sl >= 0 ? ui_p[P_MX(sl, 2)] : 0;
    }
    for (i = VP_F2_TYPE; i <= VP_F2_F1OUT; i++) {
#if WT_W2
        v[i - P_COUNT] = (int16_t)wt_f2_get(ui_p, i - VP_F2_TYPE);
#else
        v[i - P_COUNT] = 0;
#endif
    }
#if WT_W2
    v[VP_RV_PREDLY - P_COUNT] = (int16_t)wt_rv_pre_ms(ui_p[P_RV_PRE]);
    v[VP_RV_HICUT - P_COUNT] = (int16_t)(WT_RV_HC_MAX - wt_rv_hc(ui_p[P_RV_PRE]));
    v[VP_SYN_MIX - P_COUNT] = (int16_t)(100 - wt_xm_dry(synth.p[P_SYN_DRIVE]));          /* rc32: the Mix in the synth's own words (ui_p keeps the knobs) */
    v[VP_COMP_MIX - P_COUNT] = (int16_t)(100 - wt_xm_dry(synth.p[P_FX0 + FX_COMP]));
    v[VP_USBOUT - P_COUNT] = wui.usb_out;
#endif
    for (i = 0; i < NVP; i++)
        if (fm1_ms - vp_t[i] > 250u && ui_p[P_COUNT + i] != v[i]) { ui_p[P_COUNT + i] = v[i]; wui.dirty = 1; }
}

static void wui_sync(void)
{
    uint32_t i;
    for (i = 0; i < P_COUNT; i++) ui_p[i] = synth.p[i];
#if WT_NODRUMS
    for (i = 0; i < WT_XMIX_COUNT; i++) ui_p[wt_xmix_pid((int)i)] = (int16_t)wt_xm_knob(synth.p[wt_xmix_pid((int)i)]);     /* rc32: ui_p keeps the knobs of SYN_DRIVE, FX_DRIVE and FX_COMP; the Mix is read from the synth */
#endif
    for (i = 0; i < NVP; i++) vp_t[i] = 0;
    wui_vsync(); wui.dirty = 1;
}

/* ---- the flash store: NUSER user patches (UPER = 9 in each of two objects, so 18), the 16 patterns (6 + 6 + 4 in three objects) ---- */
#define NPLIST (WT_NPATCHES + NUSER)
#define WTPF_MAGIC 0x31505457u                   /* "WTP1" */
#define WTQ_MAGIC 0x31515457u                   /* "WTQ1" */
typedef struct { uint32_t magic; uint16_t nparams, n; } st_head_t;
typedef struct { char name[12]; int16_t v[WT_PSTORE]; } urec_t;
_Static_assert(sizeof(st_head_t) + UPER * sizeof(urec_t) <= PLAT_STORE_MAX, "a patch object does not fit the store");
#if WT_NODRUMS
/* rc38 (card #2463): after the UPER records, "OIN1" and one byte per record: A_INTERP | B_INTERP << 2. Missing (an object written by an older
 * firmware, which also drops it when it saves) = 0 = Spectral for every slot, the sound those patches always had. */
#define OIN_BYTES (4 + UPER)
_Static_assert(sizeof(st_head_t) + UPER * sizeof(urec_t) + OIN_BYTES <= PLAT_STORE_MAX, "the interp footer does not fit the store");
#else
#define OIN_BYTES 0
#endif
_Static_assert(sizeof(st_head_t) + 6 * sizeof(wt_pat_t) <= PLAT_STORE_MAX, "a pattern object does not fit the store");
#if WT_NODRUMS
#if WT_NODRUMS
static uint8_t sbuf[PLAT_STORE_MAX];           /* flash scratch. rc23: in the RAM again on WT-2 (the wavetable units took the pool's spare) */
#else
static uint8_t sbuf[PLAT_STORE_MAX] WT_POOL;   /* flash scratch: the pool, not the 96 KB RAM */
#endif
#else
static uint8_t sbuf[PLAT_STORE_MAX];
#endif
static char uname[NUSER][12];                   /* the saved patches' names; "" = an empty slot */
static const uint8_t UOBJ[2] = {OBJ_SOUND, OBJ_MOTION};
static const uint8_t QOBJ[3] = {OBJ_PAT0, OBJ_PAT1, OBJ_SONG};
static void bcopy_(void *d, const void *s_, uint32_t n) { uint8_t *a = d; const uint8_t *c = s_; while (n--) *a++ = *c++; }

static int uobj_len;                            /* rc38: the bytes the last uobj_load read (the OIN1 footer is only there when they reach it) */
static int uobj_load(int k)                     /* object k of the patch store into sbuf; 1 = it holds patches, else sbuf is empty */
{
    int n = plat_store_load(UOBJ[k], sbuf, sizeof sbuf);
    uobj_len = n;
    const st_head_t *h = (const st_head_t *)sbuf;
    if (n >= (int)sizeof(st_head_t) && h->magic == WTPF_MAGIC && h->nparams > 0 && h->nparams <= 400 && h->n >= UPER &&
        (uint32_t)n >= sizeof(st_head_t) + (uint32_t)UPER * (12u + 2u * h->nparams)) return 1;
    { uint32_t i; for (i = 0; i < sizeof sbuf; i++) sbuf[i] = 0; }
    ((st_head_t *)sbuf)->magic = WTPF_MAGIC; ((st_head_t *)sbuf)->nparams = WT_PSTORE; ((st_head_t *)sbuf)->n = UPER;
    return 0;
}
/* record i of the object in sbuf (the stored parameter count may differ from this build's: records are stored at the stored width) */
static uint8_t *urec_at(int i) { return sbuf + sizeof(st_head_t) + (uint32_t)i * (12u + 2u * ((st_head_t *)sbuf)->nparams); }
#if WT_NODRUMS
static int oin_here(void)                       /* rc38: the object in sbuf, as loaded, has the OIN1 footer after its records */
{
    const uint8_t *f = urec_at(UPER);
    return ((st_head_t *)sbuf)->nparams == WT_PSTORE && uobj_len >= (int)(f - sbuf) + OIN_BYTES && f[0] == 'O' && f[1] == 'I' && f[2] == 'N' && f[3] == '1';
}
#endif

static int16_t store_np[2], store_len[2], store_named[2], store_nrec[2];             /* what each patch object held at power-on: parameters per patch, its length in bytes, records, named records */
static int8_t store_stat[4];                    /* what the flash held at power-on: the two patch objects, the patterns, the drums: 1 readable, 0 something there that was not understood, -1 nothing */
static void user_scan(void)
{
    int k, i;
    for (i = 0; i < NUSER; i++) uname[i][0] = 0;
    for (k = 0; k < 2; k++) {
        int raw = plat_store_load(UOBJ[k], sbuf, sizeof sbuf);
        store_stat[k] = (int8_t)(raw < 0 ? -1 : 0);
        store_len[k] = (int16_t)(raw < 0 ? 0 : raw); store_np[k] = store_nrec[k] = store_named[k] = 0;
        if (raw >= (int)sizeof(st_head_t)) {                                                /* count what is in there, whatever the layout */
            const st_head_t *hh = (const st_head_t *)sbuf;
            int r2;
            store_np[k] = (int16_t)hh->nparams; store_nrec[k] = (int16_t)hh->n;
            if (hh->magic == WTPF_MAGIC && hh->nparams > 0 && hh->nparams <= 400)
                for (r2 = 0; r2 < hh->n && r2 < 32; r2++) {
                    uint32_t off = sizeof(st_head_t) + (uint32_t)r2 * (12u + 2u * hh->nparams);
                    if (off < (uint32_t)raw && sbuf[off]) store_named[k]++;
                }
        }
    }
    for (k = 0; k < 2; k++)
        if (uobj_load(k)) {
            store_stat[k] = 1;
            for (i = 0; i < UPER; i++) { const char *nm = (const char *)urec_at(i); if (nm[0]) { bcopy_(uname[k * UPER + i], nm, 12); uname[k * UPER + i][11] = 0; } }
        }
}
static int user_read(int slot, int16_t *out)    /* 0 = ok */
{
    int k = slot / UPER, i = slot % UPER, np, j;
    if (!uobj_load(k) || !((const char *)urec_at(i))[0]) return -1;
    np = ((st_head_t *)sbuf)->nparams;
    wt_patch_values(wt_patch_names[0], out);    /* what a newer build adds starts at the init patch's value */
    for (j = 0; j < np && j < WT_PSTORE; j++) { int16_t v; bcopy_(&v, urec_at(i) + 12 + 2 * j, 2); out[j] = v; }
#if WT_NODRUMS
    out[P_A_INTERP] = out[P_B_INTERP] = WT_INTERP_SPECTRAL;
    {   const uint8_t *f = urec_at(UPER);
        if (oin_here()) {
            int b = f[4 + i];
            out[P_A_INTERP] = (int16_t)((b & 3) < WT_INTERP_N ? (b & 3) : 0);
            out[P_B_INTERP] = (int16_t)(((b >> 2) & 3) < WT_INTERP_N ? ((b >> 2) & 3) : 0);
        }
    }
#endif
    return 0;
}
static int user_write(int slot, const char *name, const int16_t *vals)     /* name 0 = erase the slot; 0 = ok */
{
    int k = slot / UPER, i = slot % UPER, j, rc;
    uint8_t *r;
    char nm[12] = {0};
    if (uobj_load(k) && ((st_head_t *)sbuf)->nparams != WT_PSTORE) {
        int np = ((st_head_t *)sbuf)->nparams;
        if (np < WT_PSTORE) {                   /* patches saved by an older build: widen each record (the new parameters at the init patch's values), last first */
            int16_t init[P_COUNT];
            int r2, e;
            wt_patch_values(wt_patch_names[0], init);
            for (r2 = UPER - 1; r2 >= 0; r2--) {
                uint8_t *src = sbuf + sizeof(st_head_t) + (uint32_t)r2 * (12u + 2u * (uint32_t)np);
                uint8_t *dst = sbuf + sizeof(st_head_t) + (uint32_t)r2 * (12u + 2u * WT_PSTORE);
                int used = src[0] != 0;
                for (e = 12 + 2 * np - 1; e >= 0; e--) dst[e] = used ? src[e] : 0;
                for (e = np; e < WT_PSTORE; e++) { int16_t v = used ? init[e] : 0; bcopy_(dst + 12 + 2 * e, &v, 2); }
            }
            ((st_head_t *)sbuf)->nparams = WT_PSTORE; ((st_head_t *)sbuf)->n = UPER;
        } else {                                /* from a newer build: start afresh */
            for (j = 0; j < (int)sizeof sbuf; j++) sbuf[j] = 0;
            ((st_head_t *)sbuf)->magic = WTPF_MAGIC; ((st_head_t *)sbuf)->nparams = WT_PSTORE; ((st_head_t *)sbuf)->n = UPER;
        }
    }
    r = urec_at(i);
    for (j = 0; j < 12 + 2 * WT_PSTORE; j++) r[j] = 0;
    if (name) {
        str_cpy(nm, name, 11);
        bcopy_(r, nm, 12);
        bcopy_(r + 12, vals, 2u * WT_PSTORE);
    }
#if WT_NODRUMS
    {   uint8_t *f = urec_at(UPER);             /* rc38: the OIN1 footer (made when the object has none: every other slot Spectral) */
        if (!oin_here()) { f[0] = 'O'; f[1] = 'I'; f[2] = 'N'; f[3] = '1'; for (j = 0; j < UPER; j++) f[4 + j] = 0; }
        f[4 + i] = name ? (uint8_t)((vals[P_A_INTERP] & 3) | ((vals[P_B_INTERP] & 3) << 2)) : 0;
    }
#endif
    rc = plat_store_save(UOBJ[k], sbuf, sizeof(st_head_t) + UPER * (12u + 2u * WT_PSTORE) + OIN_BYTES);
    user_scan();
    return rc;
}
#if WT_W2
/* ---- rc12: parameter locks on the device ----
 * Every pattern gets a Sequencer v2 extension (wt_patx_t) with no note lengths and no micro flags, so it plays exactly as
 * before; only its lock list is used (core/wt_seq.c applies a step's locks as it plays, when its note plays, and puts the
 * values back as the next step fires). STEP EDIT page 2/2 writes the list: K4 the chosen parameter's value on the cursor
 * step (turning it records the lock, from the sound's own value; past the bottom it is OFF, gone), SEL+K4 picks the
 * parameter (LKP), SEL+REC there clears the step's locks. The audio interrupt reads the list while the main loop writes
 * it: a record is whole before nlock counts it, and one being overwritten is switched off first (param 255, which
 * playback skips), so playback never sees half a record. In RAM (.bss): the pool has only its 8 KB reserve to spare.
 * Saved after the patterns of each store object, and only when that object's patterns have locks ("LKS1": the count of
 * each pattern, then {step, param, value low, value high} per lock), so an object without locks is what rc11 wrote. */
#define LK_PAT WT_NSTEP                         /* locks per pattern at most */
#define LK_OFF (sizeof(st_head_t) + 6u * sizeof(wt_pat_t))
#define PN_LEN 8                                /* rc18 (card #1409): a pattern's name, 8 characters, stored after the locks ("PNM1", then 8 bytes a pattern) */
#define PN_BYTES (4u + 6u * PN_LEN)
#define LK_GRP_LOAD ((int)((PLAT_STORE_MAX - LK_OFF - 4u - 6u) / 4u))     /* per store object (6 patterns): what fits after them, 175 (what rc12..rc17 could save, still read) */
#define LK_GRP ((int)((PLAT_STORE_MAX - LK_OFF - 4u - 6u - PN_BYTES) / 4u))   /* what new locks may fill: 162, leaving room for the names */
_Static_assert(LK_OFF + 4u + 6u + 4u * (uint32_t)LK_GRP + PN_BYTES <= PLAT_STORE_MAX, "the locks and names do not fit after the patterns");
static wt_patx_t ui_px[WT_NPAT];
static wt_lock_t ui_lk[WT_NPAT][LK_PAT], lk_tmp[LK_PAT];
/* what a step can lock: the sound's continuous controls (no switches, tables or modes), with a short tag for the dial */
static const struct { const char *name, *tag, *label; } LKP[] = {
    {"F_CUTOFF", "C", "CUTOFF"}, {"F_RESO", "R", "RESONANCE"}, {"F_DRIVE", "DR", "DRIVE"},
    {"A_WTPOS", "WA", "A WT POS"}, {"A_WARP", "XA", "A WARP"}, {"A_MORPH", "MA", "A MORPH"}, {"A_FM", "FA", "A FM"},
    {"A_DETUNE", "DA", "A DETUNE"}, {"A_LEVEL", "LA", "A LEVEL"}, {"A_PAN", "PA", "A PAN"},
    {"B_WTPOS", "WB", "B WT POS"}, {"B_WARP", "XB", "B WARP"}, {"B_MORPH", "MB", "B MORPH"}, {"B_FM", "FB", "B FM"},
    {"B_DETUNE", "DB", "B DETUNE"}, {"B_LEVEL", "LB", "B LEVEL"}, {"B_PAN", "PB", "B PAN"},
    {"SUB_LEVEL", "LS", "SUB LEVEL"}, {"SUB_PW", "PW", "SUB PULSE W"}, {"NOI_LEVEL", "LN", "NOISE LEVEL"},
    {"AMP_ATK", "AA", "AMP ATTACK"}, {"AMP_DEC", "AD", "AMP DECAY"}, {"AMP_SUS", "AS", "AMP SUSTAIN"}, {"AMP_REL", "AR", "AMP RELEASE"},
    {"ENV2_DEC", "E2", "ENV 2 DECAY"}, {"LFO1_RATE", "L1", "LFO 1 RATE"}, {"LFO2_RATE", "L2", "LFO 2 RATE"},
    {"MACRO1", "M1", "MACRO 1"}, {"MACRO2", "M2", "MACRO 2"}, {"MACRO3", "M3", "MACRO 3"}, {"MACRO4", "M4", "MACRO 4"},
    {"GLIDE", "GL", "GLIDE"}, {"SYN_DRIVE", "SD", "SYNTH DRIVE"}, {"CH_MIX", "CH", "CHORUS MIX"},
    {"DL_SEND", "DS", "DELAY SEND"}, {"RV_SEND", "RS", "REVERB SEND"},
};
#define NLKP ((int)(sizeof LKP / sizeof LKP[0]))
static int16_t lkp_id[NLKP];
static void lk_count_put(int p, int n) { RING_PUBLISH(); *(volatile uint16_t *)&ui_px[p].nlock = (uint16_t)n; RING_PUBLISH(); }
static void lk_write(int p, int i, int step, int id, int v)
{
    volatile wt_lock_t *r = (volatile wt_lock_t *)&ui_lk[p][i];
    r->param = 255; RING_PUBLISH();             /* off while it is being written */
    r->step = (uint8_t)step; r->value = (int16_t)v; RING_PUBLISH();
    r->param = (uint8_t)id; RING_PUBLISH();
}
static int lk_pat_of(const wt_pat_t *q) { return (int)(q - synth.seq.pat) & (WT_NPAT - 1); }
static int lk_find(int p, int step, int id)     /* the lock of parameter id on that step, -1 none */
{
    int i;
    for (i = 0; i < ui_px[p].nlock; i++) if ((ui_lk[p][i].step & 63) == step && ui_lk[p][i].param == id) return i;
    return -1;
}
static int lk_on_step(int p, int step) { int i, n = 0; for (i = 0; i < ui_px[p].nlock; i++) n += (ui_lk[p][i].step & 63) == step; return n; }
static int lk_group_n(int p) { int g = p / 6, k, n = 0; for (k = g * 6; k < g * 6 + 6 && k < WT_NPAT; k++) n += ui_px[k].nlock; return n; }
static int lk_set(int p, int step, int id, int v)       /* 0, or -1 when the pattern (or its store object) is full */
{
    int i = lk_find(p, step, id), n = ui_px[p].nlock;
    if (i >= 0) { *(volatile int16_t *)&ui_lk[p][i].value = (int16_t)v; return 0; }
    if (n >= LK_PAT || lk_group_n(p) >= LK_GRP) return -1;
    lk_write(p, n, step, id, v);
    lk_count_put(p, n + 1);
    return 0;
}
static void lk_del(int p, int i)                /* the last record takes its place */
{
    int n = ui_px[p].nlock;
    if (i < 0 || i >= n) return;
    if (i != n - 1) { wt_lock_t l = ui_lk[p][n - 1]; lk_write(p, i, l.step, l.param, l.value); }
    lk_count_put(p, n - 1);
}
static int lk_clear_step(int p, int step)       /* the locks removed */
{
    int i, n = 0;
    for (i = ui_px[p].nlock - 1; i >= 0; i--) if ((ui_lk[p][i].step & 63) == step) { lk_del(p, i); n++; }
    return n;
}
static void lk_clear_pat(int p) { lk_count_put(p, 0); }
static void lk_remap(int p, const int8_t *src, int nl)  /* after a length operation: step d takes the locks step src[d] had (-1: none) */
{
    int n = ui_px[p].nlock, i, d, m = 0, room;
    for (i = 0; i < n; i++) lk_tmp[i] = ui_lk[p][i];
    lk_count_put(p, 0);                         /* (none play while the list is rebuilt) */
    room = LK_GRP - lk_group_n(p); if (room > LK_PAT) room = LK_PAT;
    for (d = 0; d < nl; d++)
        if (src[d] >= 0)
            for (i = 0; i < n && m < room; i++)
                if ((lk_tmp[i].step & 63) == src[d]) { ui_lk[p][m] = lk_tmp[i]; ui_lk[p][m].step = (uint8_t)(d | (lk_tmp[i].step & WT_LOCK_TRIGLESS)); m++; }
    lk_count_put(p, m);
}
static void lk_after_op(int id, int olen, int r, int v)     /* DOUBLE (copies the locks with the notes), HALVE (v < 0: keeps the 2nd half) and REMOVE BARS */
{
    int8_t src[WT_NSTEP];
    int d, s = (wui.rfrom - 1) * 16, c;
    olen = olen < 1 ? 1 : olen > WT_NSTEP ? WT_NSTEP : olen;
    c = olen - r;
    if (r < 1 || r > WT_NSTEP) return;
    for (d = 0; d < r; d++) {
        if (id == VP_LDBL) src[d] = (int8_t)(d < olen ? d : d - olen);
        else if (id == VP_LHALF) src[d] = (int8_t)(v < 0 ? olen - r + d : d);
        else src[d] = (int8_t)(d < s ? d : d + c);
    }
    lk_remap(synth.seq.cur % WT_NPAT, src, r);
}
static void lk_init(void)
{
    int p, i;
    for (p = 0; p < WT_NPAT; p++) {
        for (i = 0; i < WT_NSTEP; i++) ui_px[p].len[i] = ui_px[p].micro[i] = 0;
        ui_px[p].nlock = 0; ui_px[p].lock = ui_lk[p];
        wt_seq_set_ext(&synth, p, &ui_px[p]);
    }
    for (i = 0; i < NLKP; i++) { int id = ui_find(LKP[i].name); lkp_id[i] = (int16_t)(id >= 0 && id < P_COUNT ? id : -1); }
}
static uint32_t lk_put(int first, int n, uint8_t *q)    /* the trailer after one store object's patterns: its length, 0 = no locks, nothing written */
{
    int k, i, tot = 0;
    uint8_t *q0 = q;
    for (k = 0; k < n; k++) tot += ui_px[first + k].nlock;
    if (!tot) return 0;
    *q++ = 'L'; *q++ = 'K'; *q++ = 'S'; *q++ = '1';
    for (k = 0; k < n; k++) *q++ = (uint8_t)ui_px[first + k].nlock;
    for (k = 0; k < n; k++)
        for (i = 0; i < ui_px[first + k].nlock; i++) {
            const wt_lock_t *l = &ui_lk[first + k][i];
            *q++ = l->step; *q++ = l->param; *q++ = (uint8_t)((uint16_t)l->value & 255u); *q++ = (uint8_t)((uint16_t)l->value >> 8);
        }
    return (uint32_t)(q - q0);
}
static void lk_take(int first, int n, const uint8_t *q, uint32_t len)  /* the locks of a store object's patterns: none without a whole trailer */
{
    const uint8_t *cnt = q + 4, *r = q + 4 + n;
    int k, i, tot = 0;
    for (k = 0; k < n; k++) lk_count_put(first + k, 0);
    if (len < 4u + (uint32_t)n || q[0] != 'L' || q[1] != 'K' || q[2] != 'S' || q[3] != '1') return;
    for (k = 0; k < n; k++) { if (cnt[k] > LK_PAT) return; tot += cnt[k]; }
    if (tot > LK_GRP_LOAD || len != 4u + (uint32_t)n + 4u * (uint32_t)tot) return;
    for (k = 0; k < n; k++) {
        int m = 0;
        for (i = 0; i < cnt[k]; i++, r += 4) {
            wt_lock_t *l = &ui_lk[first + k][m];
            if (r[1] >= P_COUNT) continue;      /* a parameter this build does not have */
            l->step = (uint8_t)(r[0] & (63 | WT_LOCK_TRIGLESS)); l->param = r[1]; l->value = (int16_t)(uint16_t)(r[2] | (r[3] << 8));
            m++;
        }
        lk_count_put(first + k, m);
    }
}
/* ---- rc18 (card #1409): pattern slots with names, and saving one pattern into a slot ----
 * The 16 patterns are the 16 pattern slots P01..P16 (three store objects: 6 + 6 + 4). SAVE with WHAT = PATTERN copies the
 * pattern being edited into the chosen slot (in RAM, with its locks), names it, and writes that one slot to the flash:
 * the other slots of its store object are written back as the flash has them, not as they are in RAM, so nothing else is
 * saved by the way. (A store object the flash does not have yet is written whole, from RAM: there is nothing to keep.)
 * Names follow the locks in the object: "PNM1", then 8 bytes for each of its patterns (0 padded), only when one is named.
 * rc12..rc17 read the patterns of such an object; with names AND locks in it they drop its locks (their trailer check is
 * exact). pat_saved has a bit for every slot whose stored pattern has notes: the confirm pop-up says REPLACES for those. */
static char pat_name[WT_NPAT][PN_LEN + 1];
static uint16_t pat_saved;
static int pat_lost_locks, pat_lost_name;       /* what the last pattern save could not keep (QA, card #1409): locks left out, a name with no room */
static uint8_t pq_tmp[4 + 6 + 4 * LK_GRP_LOAD + PN_BYTES];      /* the new trailers of one object, built aside */
static int pat_has_notes(const wt_pat_t *q) { int i; for (i = 0; i < WT_NSTEP; i++) if (q->step[i].note[0] || (q->step[i].flags & SF_TIE)) return 1; return 0; }
static int grp_n(int g) { return 16 - g * 6 < 6 ? 16 - g * 6 : 6; }
static uint32_t lk_trailer_len(const uint8_t *q, uint32_t len, int n)       /* a whole LKS1 trailer at q: its length, 0 = none */
{
    uint32_t tot = 0, need;
    int k;
    if (len < 4u + (uint32_t)n || q[0] != 'L' || q[1] != 'K' || q[2] != 'S' || q[3] != '1') return 0;
    for (k = 0; k < n; k++) tot += q[4 + k];
    need = 4u + (uint32_t)n + 4u * tot;
    return need <= len ? need : 0;
}
static int pn_is(const uint8_t *q, uint32_t len, int n) { return len == 4u + (uint32_t)n * PN_LEN && q[0] == 'P' && q[1] == 'N' && q[2] == 'M' && q[3] == '1'; }
static uint32_t pn_put(int first, int n, uint8_t *q)    /* the names of one object's patterns: the length, 0 = none is named, nothing written */
{
    int k, i, any = 0;
    for (k = 0; k < n; k++) any |= pat_name[first + k][0];
    if (!any) return 0;
    *q++ = 'P'; *q++ = 'N'; *q++ = 'M'; *q++ = '1';
    for (k = 0; k < n; k++) for (i = 0; i < PN_LEN; i++) *q++ = (uint8_t)pat_name[first + k][i];
    return 4u + (uint32_t)n * PN_LEN;
}
static void pn_set(int p, const char *nm, int len)      /* slot p's name: len characters (trailing spaces dropped), 0 padded */
{
    int i;
    while (len > 0 && nm[len - 1] == ' ') len--;
    for (i = 0; i <= PN_LEN; i++) pat_name[p][i] = i < len && i < PN_LEN && nm[i] >= ' ' && nm[i] < 127 ? nm[i] : 0;
}
static void pn_take(int first, int n, const uint8_t *q, uint32_t len)
{
    int k;
    for (k = 0; k < n; k++) pn_set(first + k, "", 0);
    if (!pn_is(q, len, n)) return;
    for (k = 0; k < n; k++) { int e = 0; while (e < PN_LEN && q[4 + k * PN_LEN + e]) e++; pn_set(first + k, (const char *)q + 4 + k * PN_LEN, e); }
}
static void pat_saved_put(int p, int on) { pat_saved = (uint16_t)(on ? pat_saved | (1u << p) : pat_saved & ~(1u << p)); }
static int pat_save_group(int g)                /* one store object, whole, from RAM */
{
    int first = g * 6, n = grp_n(g), k, rc;
    st_head_t *h = (st_head_t *)sbuf;
    uint32_t len = (uint32_t)(sizeof *h + (uint32_t)n * sizeof(wt_pat_t));
    h->magic = WTQ_MAGIC; h->nparams = sizeof(wt_pat_t); h->n = (uint16_t)n;
    bcopy_(sbuf + sizeof *h, &synth.seq.pat[first], (uint32_t)n * sizeof(wt_pat_t));
    len += lk_put(first, n, sbuf + len);        /* rc12: the locks after the patterns, only if they have any */
    if (len + 4u + (uint32_t)n * PN_LEN <= PLAT_STORE_MAX) len += pn_put(first, n, sbuf + len);      /* rc18: then the names, when they fit */
    else for (k = 0; k < n; k++) if (pat_name[first + k][0]) pat_lost_name = 1;
    rc = plat_store_save(QOBJ[g], sbuf, len);
    if (!rc) for (k = 0; k < n; k++) pat_saved_put(first + k, pat_has_notes(&synth.seq.pat[first + k]));
    return rc;
}
static int pat_save(void) { int g, rc = 0; for (g = 0; g < 3; g++) rc |= pat_save_group(g); return rc; }
static void pat_copy(int src, int dst)          /* RAM: pattern src into slot dst, with as many of its locks as dst's store object has room for */
{
    int i, n = ui_px[src].nlock, room;
    if (src == dst) return;
    lk_count_put(dst, 0);
    synth.seq.pat[dst] = synth.seq.pat[src];
    room = LK_GRP - lk_group_n(dst);
    if (n > room) { pat_lost_locks += n - (room < 0 ? 0 : room); n = room < 0 ? 0 : room; }
    for (i = 0; i < n; i++) ui_lk[dst][i] = ui_lk[src][i];
    lk_count_put(dst, n);
}
static int pat_save_one(int dst)                /* the flash's slot dst = RAM pattern dst, its locks and its name; the object's other slots as the flash has them; 0 = ok */
{
    int g = dst / 6, first = g * 6, n = grp_n(g), k = dst - first, got, j, i, rc, nk = ui_px[dst].nlock, others = 0, any = 0;
    st_head_t *h = (st_head_t *)sbuf;
    uint32_t base = (uint32_t)(sizeof *h + (uint32_t)n * sizeof(wt_pat_t)), rest, ll, lklen = 0;
    const uint8_t *oc = 0, *orc = 0, *on = 0;   /* the stored trailers: lock counts, lock records, names */
    uint8_t *t = pq_tmp;
    got = plat_store_load(QOBJ[g], sbuf, sizeof sbuf);
    if (got < (int)base || h->magic != WTQ_MAGIC || h->nparams != sizeof(wt_pat_t) || h->n != n) return pat_save_group(g);
    rest = (uint32_t)got - base; ll = lk_trailer_len(sbuf + base, rest, n);
    if (ll) { oc = sbuf + base + 4; orc = oc + n; }
    if (pn_is(sbuf + base + ll, rest - ll, n)) on = sbuf + base + ll + 4;
    for (j = 0; j < n; j++) if (j != k && oc) others += oc[j];
    if (others + nk > LK_GRP_LOAD) {            /* the flash's other slots hold more locks than RAM's do now (locks cleared there and not saved): what fits goes in, and the SAVE page says how many did not */
        int fit = LK_GRP_LOAD - others;
        if (fit < 0) fit = 0;
        pat_lost_locks += nk - fit; nk = fit;
    }
    if (others + nk) {
        *t++ = 'L'; *t++ = 'K'; *t++ = 'S'; *t++ = '1';
        for (j = 0; j < n; j++) *t++ = (uint8_t)(j == k ? nk : oc ? oc[j] : 0);
        for (j = 0; j < n; j++) {
            int c = oc ? oc[j] : 0;
            if (j == k) for (i = 0; i < nk; i++) { const wt_lock_t *l = &ui_lk[dst][i]; *t++ = l->step; *t++ = l->param; *t++ = (uint8_t)((uint16_t)l->value & 255u); *t++ = (uint8_t)((uint16_t)l->value >> 8); }
            else if (c) { bcopy_(t, orc, 4u * (uint32_t)c); t += 4 * c; }
            if (oc) orc += 4 * c;
        }
        lklen = (uint32_t)(t - pq_tmp);
    }
    any = pat_name[dst][0];
    for (j = 0; j < n && on; j++) if (j != k) any |= on[j * PN_LEN];
    if (any && base + lklen + 4u + (uint32_t)n * PN_LEN > PLAT_STORE_MAX) pat_lost_name = 1;
    if (any && base + lklen + 4u + (uint32_t)n * PN_LEN <= PLAT_STORE_MAX) {
        *t++ = 'P'; *t++ = 'N'; *t++ = 'M'; *t++ = '1';
        for (j = 0; j < n; j++) for (i = 0; i < PN_LEN; i++) *t++ = (uint8_t)(j == k ? pat_name[dst][i] : on ? on[j * PN_LEN + i] : 0);
    }
    bcopy_(sbuf + sizeof *h + (uint32_t)k * sizeof(wt_pat_t), &synth.seq.pat[dst], sizeof(wt_pat_t));
    bcopy_(sbuf + base, pq_tmp, (uint32_t)(t - pq_tmp));
    rc = plat_store_save(QOBJ[g], sbuf, base + (uint32_t)(t - pq_tmp));
    if (!rc) pat_saved_put(dst, pat_has_notes(&synth.seq.pat[dst]));
    return rc;
}
static void qname_load(void)                    /* the name to start from on the SAVE page: the chosen pattern slot's own */
{
    int k;
    for (k = 0; k < PN_LEN; k++) { char c = pat_name[wui.pslot % WT_NPAT][k]; wui.qname[k] = c ? c : ' '; }
    wui.qname[PN_LEN] = 0;
}
#endif
#if !WT_W2
static int pat_save(void)
{
    int g, rc = 0;
    for (g = 0; g < 3; g++) {
        int first = g * 6, n = 16 - first < 6 ? 16 - first : 6;
        st_head_t *h = (st_head_t *)sbuf;
        uint32_t len = (uint32_t)(sizeof *h + (uint32_t)n * sizeof(wt_pat_t));
        h->magic = WTQ_MAGIC; h->nparams = sizeof(wt_pat_t); h->n = (uint16_t)n;
        bcopy_(sbuf + sizeof *h, &synth.seq.pat[first], (uint32_t)n * sizeof(wt_pat_t));
        rc |= plat_store_save(QOBJ[g], sbuf, len);
    }
    return rc;
}
#endif
static int pat_load(void)                       /* the saved patterns into the sequencer (before audio runs, or with it stopped); patterns found */
{
    int g, found = 0;
    for (g = 0; g < 3; g++) {
        int first = g * 6, n = 16 - first < 6 ? 16 - first : 6, got = plat_store_load(QOBJ[g], sbuf, sizeof sbuf);
        const st_head_t *h = (const st_head_t *)sbuf;
        uint32_t base = (uint32_t)(sizeof *h + (uint32_t)n * sizeof(wt_pat_t));
#if WT_W2
        int fits = got >= (int)base;            /* rc12: a lock trailer may follow (an older save has none: no locks) */
#else
        int fits = got == (int)base;
#endif
        if (fits && h->magic == WTQ_MAGIC && h->nparams == sizeof(wt_pat_t) && h->n == n) {
            bcopy_(&synth.seq.pat[first], sbuf + sizeof *h, (uint32_t)n * sizeof(wt_pat_t));
            found += n;
#if WT_W2
            {   uint32_t rest = (uint32_t)got - base, ll = lk_trailer_len(sbuf + base, rest, n);    /* rc18: the locks, then the names */
                int k2;
                lk_take(first, n, sbuf + base, ll);
                pn_take(first, n, sbuf + base + ll, rest - ll);
                for (k2 = 0; k2 < n; k2++) pat_saved_put(first + k2, pat_has_notes(&synth.seq.pat[first + k2]));
            }
#endif
        }
    }
    return found;
}

/* rc37 (card #2390): USB OUT, the level of the USB audio input (0..100 %), apart from the MASTER pot (wt_out.h) */
static void usbout_set(int v)
{
    if (v < 0 || v > WT_USBOUT_MAX) v = WT_USBOUT_DEF;
    wui.usb_out = (uint8_t)v;
    wt_usb_q12 = wt_usbout_q12(v);
}

/* the drums: the 8 patterns and every pot of both kits, in the settings object (3.1 KB of 3.8) */
#define WTD_MAGIC 0x31445457u                   /* "WTD1" */
static const uint8_t SETUP_ID[] = {P_MIDI_CH, P_MIDI_DRCH, P_MIDI_OUTCH, P_USB_AUDIO, P_SCALE, P_ROOT, P_SCALE_SEQ, P_CLK_SRC, P_CLK_SS};
#define NSETUP ((int)sizeof SETUP_ID)
#if WT_LFOSHAPES
/* (the editor's state, first) */
static wt_lfoshape_t ushp[WT_NUSHAPE];
static uint8_t ed_slot, ed_pt;
static int on_lfoed(void) { return PAGES[wui.page].kind == K_LFOED; }
static int ed_clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
#define LFS_MAGIC 0x31534C46u                   /* "FLS1": 8 fixed records (n, x[16], y[16], c[16]) at the very end of the setup object */
#define LFS_BYTES (4 + WT_NUSHAPE * (1 + 3 * WT_SHP_PTS))
#define LFS_RESERVE LFS_BYTES
static void lfs_init(void) { int k; for (k = 0; k < WT_NUSHAPE; k++) { wt_lfoshape_default(k, &ushp[k]); wt_synth_set_shape(&synth, k, &ushp[k]); } }
static uint8_t *lfs_put(uint8_t *q)
{
    int k, i;
    q[0] = 'F'; q[1] = 'L'; q[2] = 'S'; q[3] = '1'; q += 4;
    for (k = 0; k < WT_NUSHAPE; k++) {
        *q++ = ushp[k].n;
        for (i = 0; i < WT_SHP_PTS; i++) *q++ = ushp[k].x[i];
        for (i = 0; i < WT_SHP_PTS; i++) *q++ = (uint8_t)ushp[k].y[i];
        for (i = 0; i < WT_SHP_PTS; i++) *q++ = (uint8_t)ushp[k].c[i];
    }
    return q;
}
static int lfs_load(void)
{
    int got = plat_store_load(OBJ_SET, sbuf, sizeof sbuf), k, i;
    const uint8_t *q;
    if (got < LFS_BYTES + (int)sizeof(st_head_t)) return 0;
    q = sbuf + got - LFS_BYTES;
    if (q[0] != 'F' || q[1] != 'L' || q[2] != 'S' || q[3] != '1') return 0;
    q += 4;
    for (k = 0; k < WT_NUSHAPE; k++) {
        wt_lfoshape_t *sh = &ushp[k];
        sh->n = (uint8_t)ed_clamp(q[0], 2, WT_SHP_PTS); q++;
        for (i = 0; i < WT_SHP_PTS; i++) sh->x[i] = *q++;
        for (i = 0; i < WT_SHP_PTS; i++) sh->y[i] = (int8_t)ed_clamp((int8_t)*q++, -127, 127);
        for (i = 0; i < WT_SHP_PTS; i++) sh->c[i] = (int8_t)ed_clamp((int8_t)*q++, -100, 100);
        for (i = 1; i < sh->n; i++) if (sh->x[i] < sh->x[i - 1]) sh->x[i] = sh->x[i - 1];
        wt_synth_set_shape(&synth, k, sh);
    }
    return 1;
}
#else
#define LFS_RESERVE 0
#endif
#if WT_NODRUMS
/* WT-2 keeps MIDI / scale / clock (and the drawn shapes) in the setup object, and nothing of the drum machine.
 * Old WT-1 / early WT-2 objects (WTD1..WTD3) still yield those setup bytes: the pot block is a fixed 193 bytes,
 * which is what dr_npots() returned for both kits. The patterns are skipped. */
#define WTS_MAGIC 0x31535457u                   /* "WTS1": setup bytes, then the FLS1 shape footer */
#define WTD2_MAGIC 0x32445457u
#define WTD3_MAGIC 0x33445457u
#define WT_OLD_NPOTS 193
static void setup_take(const uint8_t *q, const uint8_t *end)
{
    int i;
    for (i = 0; i < NSETUP && q < end; i++, q++)
        if (SETUP_ID[i] != P_RV_PRE) wt_synth_set_param(&synth, SETUP_ID[i], *q);   /* rc15: that byte (the drum channel) is the patch's PRE-DELAY now */
}
static int drums_save(void)                     /* the name is historical: this stores the setup, not drums */
{
    st_head_t *h = (st_head_t *)sbuf;
    uint8_t *q = sbuf + sizeof *h;
    int i;
    h->magic = WTS_MAGIC; h->nparams = (uint16_t)NSETUP; h->n = 0;
    for (i = 0; i < NSETUP; i++) *q++ = SETUP_ID[i] == P_RV_PRE ? 10u : (uint8_t)ui_p[SETUP_ID[i]];   /* rc15: the drum channel's place keeps its old default */
    *q++ = 'M'; *q++ = 'T'; *q++ = 'R'; *q++ = '1';
    *q++ = wui.metro_on; *q++ = wui.metro_volume; *q++ = wui.metro_countin;
    *q++ = 'B'; *q++ = 'A'; *q++ = 'T'; *q++ = '1';    /* rc13: the low-battery threshold (older firmware reads MTR1 by place and the shapes from the end: it skips this) */
    *q++ = wui.batt_thr;
    *q++ = 'U'; *q++ = 'S'; *q++ = 'B'; *q++ = 'O';    /* rc37 (card #2390): USB OUT % (older firmware reads MTR1 and BAT1 by place and the shapes from the end: it skips this) */
    *q++ = wui.usb_out;
#if WT_LFOSHAPES
    q = lfs_put(q);
#endif
    return plat_store_save(OBJ_SET, sbuf, (uint32_t)(q - sbuf));
}
static void dmir_init(void) { }
static int drums_load(void)
{
    int got = plat_store_load(OBJ_SET, sbuf, sizeof sbuf);
    const st_head_t *h = (const st_head_t *)sbuf;
    const uint8_t *q = sbuf + sizeof *h, *end = sbuf + (got > 0 ? got : 0);
    if (got < (int)sizeof *h) return 0;
    if (h->magic == WTS_MAGIC && h->nparams == NSETUP) {
        setup_take(q, end);
        q += NSETUP;
        usbout_set(WT_USBOUT_DEF);                  /* rc37: an object from before USB OUT: the default (the old USB level) */
        if (end - q >= 7 && q[0] == 'M' && q[1] == 'T' && q[2] == 'R' && q[3] == '1') {
            wui.metro_on = q[4] != 0; wui.metro_volume = q[5] > 100 ? 100 : q[5]; wui.metro_countin = q[6] != 0;
            wt_metro_set(&synth, 0, wui.metro_on); wt_metro_set(&synth, 1, wui.metro_volume); wt_metro_set(&synth, 2, wui.metro_countin);
            q += 7;
            if (end - q >= 5 && q[0] == 'B' && q[1] == 'A' && q[2] == 'T' && q[3] == '1') {
                wui.batt_thr = BATT_THR_OK(q[4]) ? q[4] : BATT_THR_DEF;
                q += 5;
                if (end - q >= 5 && q[0] == 'U' && q[1] == 'S' && q[2] == 'B' && q[3] == 'O')
                    usbout_set(q[4]);               /* rc37 (card #2390): past 100: the default */
            }
        }
        return 1;
    }
    if ((h->magic == WTD2_MAGIC || h->magic == WTD3_MAGIC) && h->n == WT_NDPAT && h->nparams == WT_OLD_NPOTS) {
        if (q + WT_OLD_NPOTS > end) return 0;
        setup_take(q + WT_OLD_NPOTS, end);          /* pots, then the setup; patterns after that are ignored */
        return 1;
    }
    if (h->magic == WTD_MAGIC) {                    /* patterns (8 x 356), then pots, then setup */
        int base = (int)(sizeof *h + WT_NDPAT * 356u + WT_OLD_NPOTS);
        if (got != base && got != base + NSETUP && got != base + NSETUP - 2) return 0;
        setup_take(sbuf + sizeof *h + WT_NDPAT * 356u + WT_OLD_NPOTS, end);
        return 1;
    }
    return 0;
}
#else
static int dr_npots(void) { int n = 0, k, t; for (k = 0; k < 2; k++) for (t = 0; t < WT_DTRACKS; t++) n += wt_drums_nparams(k, t); return n; }
/* the drums: the kits' pots, the setup, then each pattern as its non-empty hits only (a 64-step pattern is 704 bytes dense, most of it zeros) */
#define WTD2_MAGIC 0x32445457u                  /* "WTD2" */
#define WTD3_MAGIC 0x33445457u                  /* "WTD3": as WTD2, and each hit also carries its extras (soft accent, probability) */
static int drums_save(void)
{
    st_head_t *h = (st_head_t *)sbuf;
    uint8_t *q = sbuf + sizeof *h, *end = sbuf + PLAT_STORE_MAX - LFS_RESERVE;
    int k, t, i, n, pi;
    if (sizeof *h + (uint32_t)dr_npots() + NSETUP + WT_NDPAT * 8u + LFS_RESERVE > PLAT_STORE_MAX) return -1;
    h->magic = WTD3_MAGIC; h->nparams = (uint16_t)dr_npots(); h->n = WT_NDPAT;
    for (k = 0; k < 2; k++) for (t = 0; t < WT_DTRACKS; t++) { n = wt_drums_nparams(k, t); for (i = 0; i < n; i++) *q++ = (uint8_t)dmir[k][t][i]; }
    for (i = 0; i < NSETUP; i++) *q++ = (uint8_t)ui_p[SETUP_ID[i]];                              /* the setup: MIDI channels, USB audio, scale, clock */
    for (pi = 0; pi < WT_NDPAT; pi++) {
        const wt_dpat_t *pp = &drums.pat[pi];
        uint8_t *cnt;
        int nh = 0;
        if (q + 8 > end) return -2;
        *q++ = pp->len; *q++ = pp->rate; *q++ = pp->swing; *q++ = pp->lstart; *q++ = pp->llen;
        cnt = q; q += 2;
        for (t = 0; t < WT_DTRACKS; t++)
            for (i = 0; i < WT_DSTEPS; i++)
                if (pp->st[t][i]) {
                    if (q + 4 > end) return -2;                                                 /* too many hits for one store object */
                    *q++ = (uint8_t)t; *q++ = (uint8_t)i; *q++ = pp->st[t][i]; *q++ = (uint8_t)dx_get(pp, t, i); nh++;
                }
        cnt[0] = (uint8_t)nh; cnt[1] = (uint8_t)(nh >> 8);
    }
#if WT_LFOSHAPES
    q = lfs_put(q);
#endif
    return plat_store_save(OBJ_SET, sbuf, (uint32_t)(q - sbuf));
}
static void dmir_init(void)
{
    int k, t, i;
    for (k = 0; k < 2; k++) for (t = 0; t < WT_DTRACKS; t++) { int n = wt_drums_nparams(k, t); for (i = 0; i < n && i < 12; i++) dmir[k][t][i] = (int8_t)wt_drums_get(&drums, k, t, i); }
}
static int drums_load(void)                     /* before the audio runs */
{
    int got = plat_store_load(OBJ_SET, sbuf, sizeof sbuf), k, t, i, n, pi;
    const st_head_t *h = (const st_head_t *)sbuf;
    const uint8_t *q = sbuf + sizeof *h, *end = sbuf + (got > 0 ? got : 0);
    if (got < (int)sizeof *h || h->n != WT_NDPAT || h->nparams != dr_npots()) return 0;
    if (h->magic == WTD2_MAGIC || h->magic == WTD3_MAGIC) {
        int rl = h->magic == WTD3_MAGIC ? 4 : 3;
        if (q + dr_npots() + NSETUP - 2 > end) return 0;
        for (k = 0; k < 2; k++) for (t = 0; t < WT_DTRACKS; t++) { n = wt_drums_nparams(k, t); for (i = 0; i < n; i++) { wt_drums_set(&drums, k, t, i, *q); dmir[k][t][i] = (int8_t)*q; q++; } }
        for (i = 0; i < NSETUP; i++) { wt_synth_set_param(&synth, SETUP_ID[i], *q); q++; }
        for (pi = 0; pi < WT_NDPAT; pi++) {
            wt_dpat_t *pp = &drums.pat[pi];
            int nh;
            if (q + 7 > end) return 1;
            wt_drums_clear(pp);
            pp->len = q[0]; pp->rate = q[1]; pp->swing = q[2]; pp->lstart = q[3]; pp->llen = q[4]; nh = q[5] | q[6] << 8; q += 7;
            if (pp->len < 1 || pp->len > WT_DSTEPS) pp->len = 16;
            for (i = 0; i < nh && q + rl <= end; i++, q += rl)
                if (q[0] < WT_DTRACKS && q[1] < WT_DSTEPS) { pp->st[q[0]][q[1]] = q[2]; if (rl == 4) dx_set(pp, q[0], q[1], q[3]); }
        }
        return 1;
    }
    if (h->magic == WTD_MAGIC) {                /* the older save: 32-step patterns, all of them, then the pots and the setup */
        int base = (int)(sizeof *h + WT_NDPAT * 356u + (uint32_t)dr_npots());
        if (got != base && got != base + NSETUP && got != base + NSETUP - 2) return 0;
        for (pi = 0; pi < WT_NDPAT; pi++) {
            wt_dpat_t *pp = &drums.pat[pi];
            wt_drums_clear(pp);
            for (t = 0; t < WT_DTRACKS; t++) for (i = 0; i < 32; i++) pp->st[t][i] = q[t * 32 + i];
            pp->len = q[352]; pp->rate = q[353]; pp->swing = q[354];
            q += 356;
        }
        for (k = 0; k < 2; k++) for (t = 0; t < WT_DTRACKS; t++) { n = wt_drums_nparams(k, t); for (i = 0; i < n; i++) { wt_drums_set(&drums, k, t, i, *q); dmir[k][t][i] = (int8_t)*q; q++; } }
        for (i = 0; i < NSETUP && q < end; i++) { wt_synth_set_param(&synth, SETUP_ID[i], *q); q++; }
        return 1;
    }
    return 0;
}
#endif /* WT_NODRUMS: setup store / the drum store */

static void wui_set_sname(const char *nm)       /* the name to start from: the loaded one (an old "U3 " prefix dropped) */
{
    int i = 0, k = 0;
    if (nm[0] == 'U' && nm[1] >= '0' && nm[1] <= '9') { int j = 1; while (nm[j] >= '0' && nm[j] <= '9') j++; if (nm[j] == ' ') i = j + 1; }
    for (; k < 11; k++) {
        char c = nm[i] ? nm[i++] : ' ';
        const char *cp = NCHARS;
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        while (*cp && *cp != c) cp++;
        wui.sname[k] = *cp ? c : ' ';
    }
    wui.sname[11] = 0;
}

static void wui_load_patch(int n)
{
    const char *nm;
    if (wpatch_pending) return;
    if (n < 0 || n >= NPLIST) n = 0;
    if (n < WT_NPATCHES) { wt_patch_values(wt_patch_names[n], wpatch); nm = wt_patch_names[n]; }
    else {
        if (user_read(n - WT_NPATCHES, wpatch)) return;
        nm = uname[n - WT_NPATCHES];
    }
    wui.patch = (int8_t)n;
    str_cpy(wui.pname, nm, 13);
    wui_set_sname(nm);
    wpatch_pending = 1;
    wq_put(WC_PATCH, 0, 0);
    {   uint32_t t0 = fm1_ms;                   /* the ISR takes it within a block (11 ms) */
        while (wpatch_pending && fm1_ms - t0 < 100u) fm1_wdt_feed();
    }
    wui_sync();
}
static void wui_step_patch(int dir)             /* the next factory or saved patch (empty slots are skipped) */
{
    int n = wui.patch, k;
    for (k = 0; k < NPLIST; k++) {
        n = (n + dir + NPLIST) % NPLIST;
        if (n < WT_NPATCHES || uname[n - WT_NPATCHES][0]) { wui_load_patch(n); return; }
    }
}

/* ---- patches over USB: SysEx  F0 7D 'W' 'T' cmd args F7  (7-bit bytes; an int16 is three). The editor sends one request and waits for the answer.
 *   01 HELLO                      -> 01 version (2) nparams-lo nparams-hi nslots
 *                                     (rc38, WT-2: nparams 208; a PUT of the first 206 then COMMIT still works, A_INTERP / B_INTERP Spectral)
 *   02 LIST                       -> 02 nslots, then 11 name characters per slot (0 = empty)
 *   03 PUT offlo offhi cnt vals.. -> 03 status      (the patch is staged: off 0 starts it, the next off follows the last)
 *   05 COMMIT slot mode name[11]  -> 05 status      (mode 0 save to the slot, 1 play it now, 2 both)
 *   06 GET slot offlo offhi cnt   (slot 127: the sound playing now) -> 06 status offlo offhi cnt vals..   (offsets are 14 bits: a byte holds 7)
 *   07 ERASE slot                 -> 07 status
 *   10..18 (WT-2 from rc25)       user wavetables: wt_usx.c has the messages
 *   (08..0A: taken by the knob-sync messages of the open PR #4, cursor/wt2-sysex-knobs)
 *   rc38, WT-2 (cards #2464, #2462; a firmware before rc38 answers 7F cmd, which is how the editor tells):
 *   19 SHAPE PUT slot v[49]        -> 19 status slot   drawn LFO shape slot 0..7 (LFO SHAPE 7..14) into RAM and the LFOs now; v = n, x[16],
 *                                     y[16], c[16] as 3-byte values (as GET's); checked like the stored shapes. 3 bad length, 4 bad slot
 *   1A SHAPE GET slot              -> 1A status slot v[49]
 *   1B SHAPE SAVE                  -> 1B status        the drawn shapes (and the setup) to the flash, as SAVE > SETUP does. 6 flash failed
 *   1C LIVE                        -> 1C 0 v[7]        read-only, for the editor's live wavetable view: voices sounding, the WT POS modulation
 *                                     of osc A and B in the last voice (1000 = the whole table), LFO 1 and 2 now (-32767..32767), and where
 *                                     osc A and B read (0..1000, the knob plus that modulation)
 *   rc41, WT-2: UI Mirror telemetry for the iOS app and the web editor (USB MIDI / BLE MIDI). Additive; 01..1C unchanged.
 *   29 UI_MIRROR_SUBSCRIBE enable  -> (enable 1: one 28 packet at once; enable 0: no answer)
 *   28 UI_MIRROR_STATE             FM-1 -> host, 22 payload bytes, all 7-bit, while subscribed:
 *                                     version=1 page subpage flags patch_idx bpm_hi7 bpm_lo7 seq_step seq_len seq_flags
 *                                     k1_hi7 k1_lo7 k2_hi7 k2_lo7 k3_hi7 k3_lo7 k4_hi7 k4_lo7 overlay_id overlay_val table_a table_b
 *                                     flags: bit0 SEL held, bit1 EDIT held, bit2 seq playing, bit3 list/menu open, bit4 safe mode
 *                                     seq_step 0..63 playing, 127 stopped. k1..k4 signed 14-bit two's complement, clamped -8192..8191
 *                                     (non-negative 0..8191 pack as before). overlay 0 = none.
 *                                     Emitted when the packed state changes, at most once every 40 ms.
 *   (20..26: kept for the sequence spec, seq-fm1-slots-spec.md, not built yet)
 * status 0 ok, 1 empty slot, 2 incomplete, 3 out of order, 4 bad slot, 5 busy, 6 flash failed */
#if WT_W2
static uint8_t mir_on, mir_last[22];            /* rc41: subscribe flag + last 22-byte 0x28 payload (RAM: 23 bytes) */
static uint32_t mir_t;                          /* last 0x28 emit, ms (RAM: 4 bytes; with padding still <= 32) */
static uint32_t wui_mirror_emit(uint8_t *o);
static uint32_t wui_mirror_poll(uint8_t *o);
#endif
static int16_t xstage[P_COUNT];
static int xstaged;
static int16_t xtmp[P_COUNT];
static int sx_rd16(const uint8_t *q) { return (int16_t)(uint16_t)(q[0] | (q[1] << 7) | (q[2] << 14)); }
static void sx_wr16(uint8_t *q, int v) { uint16_t u = (uint16_t)v; q[0] = (uint8_t)(u & 127); q[1] = (uint8_t)((u >> 7) & 127); q[2] = (uint8_t)(u >> 14); }
static uint32_t wui_sysex(const uint8_t *q, uint32_t n, uint8_t *o)       /* q: after the 7D 'W' 'T'; o: the whole answer F0 .. F7 (length returned, 0 = none) */
{
    uint32_t m = 0, i;
    int st = 0;
    o[m++] = 0xF0; o[m++] = 0x7D; o[m++] = 'W'; o[m++] = 'T';
    if (!n) return 0;
    switch (q[0]) {
    case 1: o[m++] = 1; o[m++] = 2; o[m++] = (uint8_t)(P_COUNT & 127); o[m++] = (uint8_t)(P_COUNT >> 7); o[m++] = NUSER; break;
    case 2:
        o[m++] = 2; o[m++] = NUSER;
        { int k; for (k = 0; k < NUSER; k++) for (i = 0; i < 11; i++) o[m++] = (uint8_t)(uname[k][i] & 127); }
        break;
    case 3: {
        int off = n > 3 ? q[1] | (q[2] << 7) : 0, cnt = n > 3 ? q[3] : 0, k;
        if (n != 4u + 3u * (uint32_t)cnt || off + cnt > P_COUNT) st = 3;
        else if (off != 0 && off != xstaged) st = 3;
        else { for (k = 0; k < cnt; k++) xstage[off + k] = (int16_t)sx_rd16(q + 4 + 3 * k); xstaged = off + cnt; }
        o[m++] = 3; o[m++] = (uint8_t)st; break; }
    case 5: {
        int slot = n >= 14 ? q[1] : 255, mode = n >= 14 ? q[2] : 0;
        char nm[12];
        if (n < 14u || slot >= NUSER) st = 4;
        else if (xstaged != P_COUNT && xstaged != WT_PSTORE) st = 2;
        else if (wpatch_pending) st = 5;
        else {
            int e = 11;
#if WT_NODRUMS
            if (xstaged == WT_PSTORE) xstage[P_A_INTERP] = xstage[P_B_INTERP] = WT_INTERP_SPECTRAL;     /* rc38: an older editor's 206: the two at Spectral */
#endif
            for (i = 0; i < 11; i++) nm[i] = (char)(q[3 + i] ? q[3 + i] : ' ');
            nm[11] = 0;
            while (e > 0 && nm[e - 1] == ' ') e--;
            if (!e) { str_cpy(nm, "PATCH", 12); } else nm[e] = 0;
            if (mode == 0 || mode == 2) { wq_put(WC_ALLOFF, 0, 0); if (user_write(slot, nm, xstage)) st = 6; }
            if (!st && (mode == 1 || mode == 2)) {
                for (i = 0; i < P_COUNT; i++) wpatch[i] = xstage[i];
                str_cpy(wui.pname, nm, 13); wui_set_sname(nm);
                if (mode == 2) wui.patch = (int8_t)(WT_NPATCHES + slot);
                wpatch_pending = 1;
                wq_put(WC_PATCH, 0, 0);
                {   uint32_t t0 = fm1_ms; while (wpatch_pending && fm1_ms - t0 < 100u) fm1_wdt_feed(); }
                wui_sync();
            }
            wui.dirty = 1;
        }
        o[m++] = 5; o[m++] = (uint8_t)st; break; }
    case 6: {
        int slot = n > 4 ? q[1] : 255, off = n > 4 ? q[2] | (q[3] << 7) : 0, cnt = n > 4 ? q[4] : 0, k;
        if (n < 5u || (slot >= NUSER && slot != 127)) st = 4;
        else if (slot != 127 && !uname[slot][0]) st = 1;
        else if (off + cnt > P_COUNT || cnt > 64) st = 3;
        else if (slot == 127) { for (k = 0; k < P_COUNT; k++) xtmp[k] = synth.p[k]; }            /* 127: the sound playing now, as the knobs have it */
        else if (user_read(slot, xtmp)) st = 6;
        o[m++] = 6; o[m++] = (uint8_t)st;
        if (!st) { o[m++] = (uint8_t)(off & 127); o[m++] = (uint8_t)(off >> 7); o[m++] = (uint8_t)cnt; for (k = 0; k < cnt; k++) { sx_wr16(o + m, xtmp[off + k]); m += 3; } }
        break; }
    case 7: {
        int slot = n > 1 ? q[1] : 255;
        if (slot >= NUSER) st = 4; else { wq_put(WC_ALLOFF, 0, 0); if (user_write(slot, 0, 0)) st = 6; }
        o[m++] = 7; o[m++] = (uint8_t)st; break; }
#if WT_NODRUMS
    case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: case 0x15: case 0x16: case 0x17: case 0x18:     /* rc25: user tables (wt_usx.c) */
        m = usx_reply(q, n, o, m); break;
    case 0x19: case 0x1A: {                                                         /* rc38 (card #2464): a drawn shape in / out */
        int slot = n > 1 ? q[1] : 255, k;
        wt_lfoshape_t sh;
        if (q[0] == 0x19 && n != 2u + 3u * (1 + 3 * WT_SHP_PTS)) st = 3;
        else if (n < 2u || slot >= WT_NUSHAPE) st = 4;
        else if (q[0] == 0x19) {
            const uint8_t *v = q + 2;
            sh.n = (uint8_t)ed_clamp(sx_rd16(v), 2, WT_SHP_PTS); v += 3;
            for (k = 0; k < WT_SHP_PTS; k++, v += 3) sh.x[k] = (uint8_t)ed_clamp(sx_rd16(v), 0, 255);
            for (k = 0; k < WT_SHP_PTS; k++, v += 3) sh.y[k] = (int8_t)ed_clamp(sx_rd16(v), -127, 127);
            for (k = 0; k < WT_SHP_PTS; k++, v += 3) sh.c[k] = (int8_t)ed_clamp(sx_rd16(v), -100, 100);
            for (k = 1; k < sh.n; k++) if (sh.x[k] < sh.x[k - 1]) sh.x[k] = sh.x[k - 1];
            ushp[slot] = sh; wt_synth_set_shape(&synth, slot, &ushp[slot]); wui.dirty = 1;
        }
        o[m++] = q[0]; o[m++] = (uint8_t)st; o[m++] = (uint8_t)(slot & 127);
        if (!st && q[0] == 0x1A) {
            const wt_lfoshape_t *g = &ushp[slot];
            sx_wr16(o + m, g->n); m += 3;
            for (k = 0; k < WT_SHP_PTS; k++, m += 3) sx_wr16(o + m, g->x[k]);
            for (k = 0; k < WT_SHP_PTS; k++, m += 3) sx_wr16(o + m, g->y[k]);
            for (k = 0; k < WT_SHP_PTS; k++, m += 3) sx_wr16(o + m, g->c[k]);
        }
        break; }
    case 0x1B:                                                                      /* rc38: the drawn shapes to the flash (with the setup) */
        wq_put(WC_ALLOFF, 0, 0);
        if (drums_save()) st = 6;
        o[m++] = 0x1B; o[m++] = (uint8_t)st; break;
    case 0x1C: {                                                                    /* rc38 (card #2462): LIVE, read only */
        int nv = wt_synth_active_voices(&synth), k;
        int32_t md[2], ps[2];
        for (k = 0; k < 2; k++) {
            md[k] = nv ? synth.mod_view[D_WTPOS + k] : 0;
            ps[k] = ui_p[P_OSC(k, O_WTPOS)] + md[k];
            ps[k] = ps[k] < 0 ? 0 : ps[k] > 1000 ? 1000 : ps[k];
        }
        o[m++] = 0x1C; o[m++] = 0;
        sx_wr16(o + m, nv); m += 3;
        sx_wr16(o + m, md[0]); m += 3; sx_wr16(o + m, md[1]); m += 3;
        for (k = 0; k < 2; k++) { int32_t l = synth.lfo_val[k]; sx_wr16(o + m, l < -32767 ? -32767 : l > 32767 ? 32767 : l); m += 3; }
        sx_wr16(o + m, ps[0]); m += 3; sx_wr16(o + m, ps[1]); m += 3;
        break; }
#if WT_W2
    case 0x29: {                                                                    /* rc41: UI Mirror subscribe / unsubscribe */
        uint8_t en = n > 1 ? q[1] : 0;
        mir_on = en ? 1 : 0;
        if (mir_on) return wui_mirror_emit(o);                                      /* one 0x28 at once, as the answer */
        return 0;                                                                   /* unsubscribe: no answer */
    }
#endif
#endif
    default: o[m++] = 0x7F; o[m++] = q[0]; break;
    }
    o[m++] = 0xF7;
    return m;
}

static void wui_save_press(void)                /* the SAVE page's button: the first press arms, the second does it */
{
    int rc = 0;
    if (!wui.armed) {
        wui.armed = 1; wui.armed_t = fm1_ms; wui.msg = 0; wui.dirty = 1;
#if WT_W2
        wui.toast_t = 0;                        /* rc18 (QA, card #1409): nothing over the confirm's lines (a PATTERN n toast hid what it replaces) */
        wui.arm_cur = (uint8_t)(synth.seq.cur % WT_NPAT);
#endif
        return;
    }
    wui.armed = 0;
#if WT_W2   /* rc18 (QA round 3, card #1409): the confirm named a pattern; if another one is being edited by the time SAVE confirms (a queued
             * pattern came in, even in this very frame), nothing is saved: the confirm just drops, and the page then follows the new pattern */
    if (wui.what == W_PAT && (synth.seq.cur % WT_NPAT) != wui.arm_cur) { wui.dirty = 1; return; }
#endif
    wq_put(WC_ALLOFF, 0, 0);
    if (wui.what == W_ERASE) { rc = user_write(wui.slot, 0, 0); wui.msg = (uint8_t)(rc ? 3 : 2); }
    else {
#if WT_W2
        pat_lost_locks = 0; pat_lost_name = 0;
        if (wui.what == W_PAT) {                /* rc18 (card #1409): the pattern being edited into the chosen slot, named, and only that slot to the flash */
            int src = synth.seq.cur % WT_NPAT, dst = wui.pslot % WT_NPAT;
            pat_copy(src, dst);
            pn_set(dst, wui.qname, PN_LEN);
            rc |= pat_save_one(dst);
        }
#endif
        if (wui.what == W_PATCH || wui.what == W_ALL) {
            char nm[12];
            int e = 11, k;
            while (e > 0 && wui.sname[e - 1] == ' ') e--;
            for (k = 0; k < e; k++) nm[k] = wui.sname[k];
            if (!e) { str_cpy(nm, "PATCH", 12); } else nm[e] = 0;
#if WT_NODRUMS
            {   /* rc33 (QA of rc32, #1689): ui_p keeps the KNOBS of SYN_DRIVE, FX_DRIVE and FX_COMP; what is saved is the playing words (knob | Mix << 8; a knob turned a moment ago is in ui_p, the Mix is in the synth).
                 * The three entries are the words for the write and the knobs again after it (no second 412-byte buffer in the 96 KB of RAM). */
                int16_t kn[WT_XMIX_COUNT];
                int j;
                for (j = 0; j < WT_XMIX_COUNT; j++) { int id = wt_xmix_pid(j); kn[j] = ui_p[id]; ui_p[id] = (int16_t)wt_xm_merge(kn[j], synth.p[id]); }
                rc |= user_write(wui.slot, nm, ui_p);
                for (j = 0; j < WT_XMIX_COUNT; j++) ui_p[wt_xmix_pid(j)] = kn[j];
            }
#else
            rc |= user_write(wui.slot, nm, ui_p);
#endif
            if (!rc) { str_cpy(wui.pname, nm, 13); wui.patch = (int8_t)(WT_NPATCHES + wui.slot); }
        }
        if (wui.what == W_PATS || wui.what == W_ALL) rc |= pat_save();
        if (wui.what == W_SETUP || wui.what == W_ALL) rc |= drums_save();
        wui.msg = (uint8_t)(rc ? 3 : 1);
#if WT_W2   /* rc18 (QA, card #1409): a save that could not keep everything says what it left out, instead of only SAVED */
        if (!rc && pat_lost_locks) { char lb[24]; fmt_int(lb, pat_lost_locks); str_cpy(lb + str_len(lb), " LOCKS LEFT OUT", 16); ui_toast("LOCK SPACE IS FULL", lb); }
        else if (!rc && pat_lost_name) ui_toast("LOCKS FILL THE SPACE", "NAME NOT KEPT");
#endif
    }
    wui.msg_t = fm1_ms; wui.dirty = 1;
}

#if WT_NODRUMS
static void mixer_init(void) { }
static int on_dsteps(void) { return 0; }
static int on_drum_page(void) { return 0; }
#else
static void mixer_init(void);
#endif
#if WT_W2
static void se_init(void);
#endif
static void wui_init(void)
{
    int p, i;
    wui.metro_volume = 60; wui.metro_on = 0; wui.metro_countin = 0;
    wui.batt_thr = BATT_THR_DEF; wui.batt_back = -1; wui.batt_dot = 0;
    usbout_set(WT_USBOUT_DEF);
    wui.splash = (uint8_t)WT_W2; wui.splash_t = 0;
    for (p = 0; p < NPAGE; p++)
        for (i = 0; i < 4; i++) pid[p][i] = PAGES[p].p[i] ? (int16_t)ui_find(PAGES[p].p[i]) : (int16_t)-1;
    for (i = 0; i < NMODMAP; i++) {
        int id = wt_param_find(MODMAP[i].name);
        if (id >= 0) { dest_of[id] = (int8_t)MODMAP[i].dest; dnum[id] = MODMAP[i].num; dden[id] = MODMAP[i].den; }
#if WT_NODRUMS
        if (id >= 0 && !MODMAP[i].num) { dnum[id] = (int16_t)wt_dst_span(MODMAP[i].dest); dden[id] = 1000; }
#endif
    }
    {   int w = 0, bl = 0;                      /* the 27 keys F3..G5: 16 white ones (the steps), 11 black ones (the patterns) */
        for (i = 0; i < NKEYS; i++) {
            int pc = (53 + i) % 12, white = pc == 0 || pc == 2 || pc == 4 || pc == 5 || pc == 7 || pc == 9 || pc == 11;
            if (white && w < 16) slot_key[w] = (int8_t)i;
            if (!white && bl < 11) bslot_key[bl] = (int8_t)i;
            white_slot[i] = (int8_t)(white ? w++ : -1);
            black_slot[i] = (int8_t)(white ? -1 : bl++);
        }
    }
    {   int i2;                                 /* before the audio runs: no queue, set the first patch directly */
        wt_patch_values(wt_patch_names[0], wpatch);
        for (i2 = 0; i2 < P_COUNT; i2++) wt_synth_set_param(&synth, i2, wpatch[i2]);
        wui_sync();
    }
    dmir_init();
#if WT_LFOSHAPES
    lfs_init();
#endif
    mixer_init();
    user_scan();
#if WT_W2
    lk_init();
#endif
    store_stat[2] = (int8_t)(pat_load() > 0 ? 1 : -1);
#if WT_LFOSHAPES
    lfs_load();
#endif
    store_stat[3] = (int8_t)(drums_load() ? 1 : (plat_store_load(OBJ_SET, sbuf, sizeof sbuf) < 0 ? -1 : 0));
    wui_sync();
    str_cpy(wui.pname, wt_patch_names[0], 13);
    wui_set_sname(wt_patch_names[0]);
    wui.patch = 0; wui.page = 0; wui.oct = 0; wui.dirty = 1; wui.mod_src = S_LFO1; wui.held = -1; wui.dheld = -1; wui.cur = 0; wui.ch_step = -1; wui.e_gate = 50; wui.e_len = 1; wui.last_note = 48; wui.rpk = -1;
#if WT_P37
    wui.fpend = 15; wui.ft_id = -1; wui.pheld = -1; wui.pl_pad = -1;             /* the faders do nothing until they meet their parameter's value */
#endif
    wui.gdens = 60; wui.grange = 2; wui.gspice = 30; wui.dgstyle = 0; wui.dgdens = 40; wui.navbtn = -1; wui.rfrom = 1; wui.rcnt = 1;
#if WT_W2
    wui.pslot = 0; qname_load();
    se_init();
#endif
}

/* ---- modulation by hand ---- */
static int wui_slot_for(int src, int dest, int create)      /* the matrix slot holding src -> dest; a free one if create; -1 */
{
    int i, free_slot = -1;
    for (i = 0; i < 8; i++) {
        int s = ui_p[P_MX(i, 0)], d = ui_p[P_MX(i, 1)], a = ui_p[P_MX(i, 2)];
        if (s == src && d == dest) return i;
        if (free_slot < 0 && (s == 0 || d == 0 || a == 0)) free_slot = i;
    }
    if (create && free_slot >= 0) {
        ui_p[P_MX(free_slot, 0)] = (int16_t)src; ui_p[P_MX(free_slot, 1)] = (int16_t)dest; ui_p[P_MX(free_slot, 2)] = 0;
        wq_put(WC_PARAM, (uint8_t)P_MX(free_slot, 0), (int16_t)src);
        wq_put(WC_PARAM, (uint8_t)P_MX(free_slot, 1), (int16_t)dest);
        wq_put(WC_PARAM, (uint8_t)P_MX(free_slot, 2), 0);
        return free_slot;
    }
    return -1;
}

static void wui_mod_knob(int id, int32_t d)     /* hold SEL and turn: the selected source's amount on this parameter */
{
    int dest = dest_of[id], slot, v;
    if (!dest) return;
    slot = wui_slot_for(wui.mod_src, dest, 1);
    if (slot < 0) return;                       /* all eight slots are in use */
    if (d > 1 || d < -1) d *= 2;
    v = ui_p[P_MX(slot, 2)] + (int)d * 10;
    if (v < -1000) v = -1000;
    if (v > 1000) v = 1000;
    ui_p[P_MX(slot, 2)] = (int16_t)v;
    wq_put(WC_PARAM, (uint8_t)P_MX(slot, 2), (int16_t)v);
    wui.dirty = 1;
}

#if WT_NODRUMS
/* every effect parameter, back to the init patch. Not a stored parameter: the FX RESET dial calls this. */
static int fx_effect_param(int id)
{
    if (id >= P_FX0 && id <= P_FX_DLSEND) return 1;
    if (id == P_SYN_DIST || id == P_SYN_DRIVE || id == P_DIST_THR) return 1;
#if WT_LFOSHAPES
    if (id == P_CH_MIX || id == P_CH_RATE || id == P_CH_DEPTH || id == P_DR_DIST) return 1;
#endif
    if (id >= P_EQ_ON && id <= P_EQ_HIGHF) return 1;
    if (id == P_CLIP_TYPE || id == P_CLIP_DRIVE || id == P_CLIP_THR || id == P_CLIP_MIX || id == P_CLIP_OUT) return 1;
    if (id == P_RV_SPACE || id == P_RV_LCUT || id == P_RV_PRE) return 1;
    return 0;
}
static void fx_reset_init(void)
{
    int16_t init[P_COUNT];
    int id;
    wt_patch_values(wt_patch_names[0], init);
    for (id = 0; id < P_COUNT; id++) if (fx_effect_param(id) && ui_p[id] != init[id]) {
        ui_p[id] = init[id];
        wq_put(WC_PARAM, (uint8_t)id, init[id]);
    }
    for (id = 0; id < WT_XMIX_COUNT; id++) wq_put(WC_XMIX, (uint8_t)id, 0);      /* rc32: the Mixes go back to 100 % wet with the rest of the effects */
}
#endif

/* a pattern setting turned on a dial */
static void wui_vset(int id, int v)
{
    wt_pat_t *q = cur_pat();
#if WT_W2
    if (id >= VP_F2_TYPE && id <= VP_F2_F1OUT) {
        int16_t before[7]; int i;
        for (i = 0; i < 7; i++) before[i] = ui_p[P_F2_CFG + i];
        wt_f2_edit(ui_p, id - VP_F2_TYPE, v);
        /* Data first, activation/tag last: audio can never see an enabled F2 with stale fader bytes. */
        for (i = 1; i < 7; i++) if (before[i] != ui_p[P_F2_CFG + i])
            wq_put(WC_PARAM, (uint8_t)(P_F2_CFG + i), ui_p[P_F2_CFG + i]);
        if (before[0] != ui_p[P_F2_CFG]) wq_put(WC_PARAM, P_F2_CFG, ui_p[P_F2_CFG]);
        return;
    }
    if (id == VP_USBOUT) { usbout_set(v); return; }  /* rc37 (card #2390): USB OUT reaches the audio side at once (one word); SAVE > SETUP keeps it */
    if (id == VP_SYN_MIX || id == VP_COMP_MIX) {     /* rc32: the Mix is the high bits of the amount's word: the audio side keeps the knob (and a lock's) and sets the dry share */
        wq_put(WC_XMIX, (uint8_t)(id == VP_SYN_MIX ? WT_XMIX_SYN_DIST : WT_XMIX_FX_COMP), (int16_t)(100 - v));
        return;
    }
    if (id == VP_RV_PREDLY || id == VP_RV_HICUT) {   /* rc16: one word, PRE-DELAY low, HI CUT high; the other half is kept */
        int w = ui_p[P_RV_PRE];
        w = id == VP_RV_PREDLY ? wt_rv_pack(v, wt_rv_hc(w)) : wt_rv_pack(wt_rv_pre_ms(w), WT_RV_HC_MAX - v);
        if (w != ui_p[P_RV_PRE]) { ui_p[P_RV_PRE] = (int16_t)w; wq_put(WC_PARAM, P_RV_PRE, (int16_t)w); }
        return;
    }
#endif
    switch (id) {
    case VP_LEN: q->len = (uint8_t)v; if (wui.sp * 16 >= v) wui.sp = (uint8_t)((v - 1) / 16); break;
    case VP_RATE: q->rate = (uint8_t)v; break;
    case VP_SWING: q->swing = (uint8_t)v; break;
    case VP_DIR: q->dir = (uint8_t)v; break;
    case VP_TRANS: q->trans = (uint8_t)(v + 24); break;
    case VP_PAT: wq_put(WC_QUEUE, (uint8_t)(v - 1), 0); wui.sp = 0; break;
    case VP_GDENS: wui.gdens = (uint8_t)v; break;
    case VP_GRANGE: wui.grange = (uint8_t)v; break;
    case VP_GSPICE: wui.gspice = (uint8_t)v; break;
    case VP_GROLL: if (v) { wt_seq_generate(&synth, synth.seq.cur, wui.gdens, wui.grange, wui.gspice); wui.groll = 1; wui.clear_t = fm1_ms; } break;
    case VP_DGSTYLE: wui.dgstyle = (uint8_t)v; break;
    case VP_LDBL: case VP_LHALF: case VP_RGO: {
        int dr = ops_on_drums(), r = 0, len;
#if WT_W2
        int olen = cur_pat()->len;
#endif
        if (!v) break;
        if (id == VP_LDBL) {
#if WT_NODRUMS
            r = wt_pat_double(cur_pat());
#else
            r = dr ? wt_dpat_double(&drums.pat[drums.cur % WT_NDPAT]) : wt_pat_double(cur_pat());
#endif
            if (r) { wui.opf |= 1; ui_toast_len("DOUBLED", r); } else ui_toast("ALREADY AT THE MOST", "64 STEPS, 4 BARS");
        } else if (id == VP_LHALF) {
#if WT_NODRUMS
            r = wt_pat_halve(cur_pat(), v < 0);
#else
            r = dr ? wt_dpat_halve(&drums.pat[drums.cur % WT_NDPAT], v < 0) : wt_pat_halve(cur_pat(), v < 0);
#endif
            wui.opf |= (uint8_t)(v < 0 ? 4 : 2); ui_toast_len(v < 0 ? "KEPT THE 2ND HALF" : "KEPT THE 1ST HALF", r);
        } else {
#if WT_NODRUMS
            r = wt_pat_remove(cur_pat(), wui.rfrom, wui.rcnt);
#else
            r = dr ? wt_dpat_remove(&drums.pat[drums.cur % WT_NDPAT], wui.rfrom, wui.rcnt) : wt_pat_remove(cur_pat(), wui.rfrom, wui.rcnt);
#endif
            if (r) { wui.opf |= 8; ui_toast_len("BARS REMOVED", r); } else ui_toast("NOTHING REMOVED", "THAT BAR IS NOT THERE");
        }
#if WT_NODRUMS
        len = cur_pat()->len;
        (void)dr;
#else
        len = dr ? drums.pat[drums.cur % WT_NDPAT].len : cur_pat()->len;
#endif
        if (dr) { if (wui.dsp * 16 >= len) wui.dsp = (uint8_t)((len - 1) / 16); } else if (wui.sp * 16 >= len) wui.sp = (uint8_t)((len - 1) / 16);
#if WT_W2
        if (r) lk_after_op(id, olen, r, v);        /* rc12: the locks move with their steps */
#endif
        wui.clear_t = fm1_ms;
        break; }
    case VP_LLOOP: {
#if WT_NODRUMS
        int ok = wt_pat_loop(cur_pat(), v);
#else
        int ok = ops_on_drums() ? wt_dpat_loop(&drums.pat[drums.cur % WT_NDPAT], v) : wt_pat_loop(cur_pat(), v);
#endif
        if (!ok) ui_toast("NO SUCH BAR", "THE PATTERN IS SHORTER");
        break; }
    case VP_RFROM: wui.rfrom = (uint8_t)v; break;
    case VP_RCNT: wui.rcnt = (uint8_t)v; break;
    case VP_DGDENS: wui.dgdens = (uint8_t)v; break;
#if !WT_NODRUMS
    case VP_DGROLL: if (v) { wt_drums_generate(&synth, drums.cur, wui.dgstyle, wui.dgdens); wui.dgroll = 1; wui.clear_t = fm1_ms; } break;
#endif
    case VP_MD0: case VP_MD1: case VP_MD2: case VP_MD3: {
        int sl = src_slot(MSRC[id - VP_MD0], 1);
        if (sl < 0) {                               /* all eight matrix slots are in use */
#if WT_W2   /* rc18 (card #1407): it used to move and spring back to NONE a moment later, with no word why */
            ui_p[id] = 0; ui_toast("MOD MATRIX IS FULL", "FREE A SLOT");
#endif
            break;
        }
        ui_p[P_MX(sl, 1)] = (int16_t)v; wq_put(WC_PARAM, (uint8_t)P_MX(sl, 1), (int16_t)v);
        if (v && ui_p[P_MX(sl, 2)] == 0) { ui_p[P_MX(sl, 2)] = 500; wq_put(WC_PARAM, (uint8_t)P_MX(sl, 2), 500); }     /* a destination with nothing going to it would be silent */
        break; }
    case VP_MA0: case VP_MA1: case VP_MA2: case VP_MA3: {
        int sl = src_slot(MSRC[id - VP_MA0], 0);
        if (sl < 0) {                               /* choose where it goes first */
#if WT_W2   /* rc18 (card #1407) */
            ui_p[id] = 0; ui_toast("NOTHING TO MOVE YET", "SET GOES TO");
#endif
            break;
        }
        ui_p[P_MX(sl, 2)] = (int16_t)v; wq_put(WC_PARAM, (uint8_t)P_MX(sl, 2), (int16_t)v);
        break; }
#if !WT_NODRUMS
    case VP_DPAT: wq_put(WC_DQUEUE, (uint8_t)(v - 1), 0); wui.dsp = 0; break;
    case VP_DLEN: drums.pat[drums.cur % WT_NDPAT].len = (uint8_t)v; if (wui.dsp * 16 >= v) wui.dsp = (uint8_t)((v - 1) / 16); break;
    case VP_DRATE: drums.pat[drums.cur % WT_NDPAT].rate = (uint8_t)v; break;
    case VP_DSWING: drums.pat[drums.cur % WT_NDPAT].swing = (uint8_t)v; break;
    case VP_DCLEAR: if (v) { wt_drums_clear(&drums.pat[drums.cur % WT_NDPAT]); wui.dclear = 1; wui.clear_t = fm1_ms; } break;
#endif
#if WT_W2   /* rc18 (card #1409): with WHAT = PATTERN, K1 is the pattern slot P01..P16 and K3 / K4 type the pattern's name (8 places) */
    case VP_NPOS:
        wui.npos = (uint8_t)(v - 1);
        if (wui.what == W_PAT && wui.npos >= PN_LEN) { wui.npos = PN_LEN - 1; ui_p[VP_NPOS] = PN_LEN; }
        break;
    case VP_NCH:
        if (wui.what == W_PAT) wui.qname[wui.npos % PN_LEN] = NCHARS[v % NNCH]; else wui.sname[wui.npos % 11] = NCHARS[v % NNCH];
        wui.armed = 0; wui.msg = 0; break;
    case VP_SLOT:
        if (wui.what == W_PAT) {
            if (v > WT_NPAT) { v = WT_NPAT; ui_p[VP_SLOT] = (int16_t)v; }
            wui.pslot = (uint8_t)(v - 1); qname_load();
        } else wui.slot = (uint8_t)(v - 1);
        wui.armed = 0; wui.msg = 0; break;
    case VP_WHAT:
        wui.what = (uint8_t)v; wui.armed = 0; wui.msg = 0;
        if (v == W_PAT) { wui.pslot = (uint8_t)(synth.seq.cur % WT_NPAT); qname_load(); if (wui.npos >= PN_LEN) wui.npos = 0; }    /* starts on the pattern being edited: saving it in place */
        break;
#else
    case VP_NPOS: wui.npos = (uint8_t)(v - 1); break;
    case VP_NCH: wui.sname[wui.npos % 11] = NCHARS[v % NNCH]; wui.armed = 0; wui.msg = 0; break;
    case VP_SLOT: wui.slot = (uint8_t)(v - 1); wui.armed = 0; wui.msg = 0; break;
    case VP_WHAT: wui.what = (uint8_t)v; wui.armed = 0; wui.msg = 0; break;
#endif
#if WT_NODRUMS
    case VP_FXRST:                              /* past halfway, so a nudge does not fire it */
        if (v >= 5) { fx_reset_init(); ui_p[VP_FXRST] = 0; ui_toast("EFFECTS", "RESET"); }
        break;
#endif
    default:                                    /* VP_CLEAR: turned up, the pattern is emptied */
        if (v) {
            wt_seq_clear(q); wui.clear_msg = 1; wui.clear_t = fm1_ms;
#if WT_W2
            lk_clear_pat(lk_pat_of(q));         /* rc12: and its locks */
#endif
        }
        break;
    }
}

static int on_mod_page(void) { const char *t = PAGES[wui.page].title; return t[0] == 'M' && t[1] == 'O' && t[2] == 'D'; }   /* the matrix list pages: their knobs edit the slots */

#if !WT_NODRUMS
static void dsound_knob(int k, int32_t d);
#endif
#if WT_LFOSHAPES
/* ---- the LFO shape editor: breakpoints (x, height, curve) of the 8 drawn shapes ---- */
static void lfoed_apply(void) { wt_synth_set_shape(&synth, ed_slot, &ushp[ed_slot]); wui.dirty = 1; }
/* rc38 (card #2464, Manish 2026-12-04, widget t450s1736 "B"): the starter-shape picker on SHAPE DRAW / SHAPE CURVE. PRESETS opens it (one click)
 * and then moves its highlight through the 10 built-in shapes (5 x 2 thumbnails, wrapping); black key 3 (RESET's key) loads the highlighted one
 * into the drawn slot K1 has chosen, with the usual toast; any button (LFO among them) or 3 s without a turn closes it and changes nothing.
 * PRESETS still steps the presets on every other page. */
static struct { uint8_t open, at; uint32_t t; } sp;
#define SP_IDLE_MS 3000u
static void sp_turn(int32_t d)
{
    if (!sp.open) { sp.open = 1; d += d > 0 ? -1 : 1; }
    while (d > 0) { sp.at = (uint8_t)((sp.at + 1) % WT_NFIXSHAPE); d--; }
    while (d < 0) { sp.at = (uint8_t)((sp.at + WT_NFIXSHAPE - 1) % WT_NFIXSHAPE); d++; }
    sp.t = fm1_ms ? fm1_ms : 1; wui.dirty = 1;
}
static void sp_close(void) { if (sp.open) { sp.open = 0; wui.dirty = 1; } }
static void lfoed_knob(int k, int32_t d)
{
    wt_lfoshape_t *sh;
    int step = d > 0 ? 1 : -1, draw = PAGES[wui.page].l[3] != 0, n;
    if (!d) return;
    if (k == 0) { ed_slot = (uint8_t)((ed_slot + step) & (WT_NUSHAPE - 1)); wui.dirty = 1; }
    sh = &ushp[ed_slot]; n = sh->n;
    if (ed_pt >= n) ed_pt = (uint8_t)(n - 1);
    if (k == 1) { ed_pt = (uint8_t)ed_clamp(ed_pt + step, 0, n - 1); wui.dirty = 1; }
    else if (k == 2 && draw) { sh->y[ed_pt] = (int8_t)ed_clamp(sh->y[ed_pt] + (int)d * 4, -127, 127); lfoed_apply(); }
    else if (k == 2) { if (ed_pt == 0) ed_pt = 1; sh->c[ed_pt] = (int8_t)ed_clamp(sh->c[ed_pt] + (int)d * 8, -100, 100); lfoed_apply(); }
    else if (k == 3 && draw && ed_pt > 0 && ed_pt < n - 1) { sh->x[ed_pt] = (uint8_t)ed_clamp(sh->x[ed_pt] + (int)d * 3, sh->x[ed_pt - 1], sh->x[ed_pt + 1]); lfoed_apply(); }
}
static void lfoed_key(int slot)                 /* the black keys: add a point, delete it, reset the shape, flip it, flatten its curves */
{
    wt_lfoshape_t *sh = &ushp[ed_slot];
    int i, b;
    if (sp.open) {                                           /* rc38: the picker is up: key 3 loads the highlighted starter, the others wait */
        if (slot != 2) { sp.t = fm1_ms ? fm1_ms : 1; return; }
        wt_lfofix_points(sp.at, sh); ed_pt = 0; sp.open = 0;
        str_cpy(wui.toast, "USER ", 23); fmt_int(wui.toast + str_len(wui.toast), ed_slot + 1);
        str_cpy(wui.toast2, wt_lfofix_name(sp.at), 23); wui.toast_t = fm1_ms ? fm1_ms : 1;
        lfoed_apply();
        return;
    }
    if (ed_pt >= sh->n) ed_pt = (uint8_t)(sh->n - 1);
    switch (slot) {
    case 0:
        if (sh->n >= WT_SHP_PTS) break;
        b = ed_pt < sh->n - 1 ? ed_pt : sh->n - 2;
        for (i = sh->n; i > b + 1; i--) { sh->x[i] = sh->x[i - 1]; sh->y[i] = sh->y[i - 1]; sh->c[i] = sh->c[i - 1]; }
        sh->x[b + 1] = (uint8_t)((sh->x[b] + sh->x[b + 2]) / 2); sh->y[b + 1] = (int8_t)((sh->y[b] + sh->y[b + 2]) / 2); sh->c[b + 1] = 0;
        sh->n++; ed_pt = (uint8_t)(b + 1); break;
    case 1:
        if (sh->n <= 2 || ed_pt == 0 || ed_pt >= sh->n - 1) break;
        for (i = ed_pt; i < sh->n - 1; i++) { sh->x[i] = sh->x[i + 1]; sh->y[i] = sh->y[i + 1]; sh->c[i] = sh->c[i + 1]; }
        sh->n--; break;
    case 2: wt_lfoshape_default(ed_slot, sh); ed_pt = 0; break;
    case 3: for (i = 0; i < sh->n; i++) sh->y[i] = (int8_t)-sh->y[i]; break;
    case 4: for (i = 0; i < sh->n; i++) sh->c[i] = 0; break;
    case 5: case 6:                                          /* bend the segment that ends at this point: up, down */
        if (ed_pt == 0) ed_pt = 1;
        sh->c[ed_pt] = (int8_t)ed_clamp(sh->c[ed_pt] + (slot == 5 ? 25 : -25), -100, 100); break;
    default:                                                 /* 7, 8: LFO 1 / LFO 2 play this shape */
        ui_p[P_LFO(slot - 7, 0)] = (int16_t)(7 + ed_slot); wq_put(WC_PARAM, (uint8_t)P_LFO(slot - 7, 0), (int16_t)(7 + ed_slot));
        str_cpy(wui.toast, slot == 7 ? "LFO 1" : "LFO 2", 23); str_cpy(wui.toast2, wt_lfoshape_name(ed_slot), 23); wui.toast_t = fm1_ms ? fm1_ms : 1;
        break;
    }
    lfoed_apply();
}
#endif
#if !WT_NODRUMS
static void dsteps_knob(int k, int32_t d);
static void mixer_knob(int k, int32_t d);
#endif

#if WT_W2
static int on_steps_page(void);
static void seq_knob(int k, int32_t d);
static void matrix_knob(int k, int32_t d);
#endif
#if WT_W2
static void metro_knob(int k, int32_t d)        /* the metronome's three settings: the SEL + SEQ pop-up, the METRONOME page, and (K1 only) the grid's K4 */
{
    if (k == 0) { wui.metro_on = d > 0; wq_put(WC_METRO, 0, wui.metro_on); }
    if (k == 1) { int v = wui.metro_volume + d; wui.metro_volume = (uint8_t)(v < 0 ? 0 : v > 100 ? 100 : v); wq_put(WC_METRO, 1, wui.metro_volume); }
    if (k == 2) { wui.metro_countin = d > 0; wq_put(WC_METRO, 2, wui.metro_countin); }
    wui.dirty = 1;
}
#endif
#if WT_W2
/* ---- rc23b (card #1458): the table list. On A TABLE and B TABLE, EDIT held for 0.2 s opens it (a tap is EDIT as ever, now on
 * release; on every other page EDIT held is still its page list). It stays open when EDIT is let go. ALGORITHM, SELECT and K1
 * move the highlight a table a detent and stop at the ends; the highlighted table is that oscillator's TABLE at once (it is
 * built when the highlight rests, like the knob). The keys play. Any button closes the list, and does nothing else. ---- */
static struct { uint8_t open, osc, pend; uint32_t t; } tl;
static int8_t ui_kt, ui_kt_page = -1;               /* rc24: the knob last turned on this page (0..3): its name and value are read out large in the room above the dials */
static uint32_t ui_kt_t;                            /* when that knob was last turned: the studio card stays focused for 1.2 s */
static int title_page(const char *t);
#define TL_ROWS 8
static int tl_on_table_page(void) { return wui.page == title_page("A TABLE") || wui.page == title_page("B TABLE"); }
static int tl_ids(int8_t *ids) { int id, n = 0; for (id = 0; id < WT_TABLE_IDS; id++) if (tab_exists(id)) ids[n++] = (int8_t)id; return n; }
static int tl_at(const int8_t *ids, int n)      /* the row of the oscillator's table (a number with no table: the last one below it) */
{
    int v = ui_p[P_OSC(tl.osc, O_TABLE)], i, at = 0;
    for (i = 0; i < n; i++) if (ids[i] <= v) at = i;
    return at;
}
static const char *tl_group(int id) { return id < 3 ? "CLASSIC" : id < 17 ? "ANALOG" : id < 27 ? "FM+DIGITAL" : id < 32 ? "VOCAL" : "USER"; }
static void tl_move(int d)
{
    int8_t ids[WT_TABLE_IDS];
    int n = tl_ids(ids), at = tl_at(ids, n) + d, id = P_OSC(tl.osc, O_TABLE);
    at = at < 0 ? 0 : at >= n ? n - 1 : at;
    if (ui_p[id] != ids[at]) { ui_p[id] = ids[at]; wq_put(WC_PARAM, (uint8_t)id, ids[at]); }
    wui.dirty = 1;
}
#endif

#if WT_W2
static void se_init(void);
static void se_gen_knob(int k, int32_t d);
static void se_sculpt_knob(int k, int32_t d);
static void se_page_watch(void);
static void se_black(int slot);
static void se_white(int slot, int sel);
static int se_undo(void);
static void se_begin(int gest);
static void se_drop_unused(void);
static void seq_shift(int dir);
static void se_draw_tools(void);
#endif
#if WT_W2
static void chord_knob(int k, int32_t d);
#endif
static void wui_knob(int k, int32_t d)
{
#if WT_W2
    if (wui.popup == 2) {
        if (k == 0) {
            int v = (int)cur_pat()->trans + d;
            cur_pat()->trans = (uint8_t)(v < 0 ? 0 : v > 48 ? 48 : v);
        }
        wui.dirty = 1; return;
    }
    if (wui.popup == 1) { metro_knob(k, d); return; }
    if (wui.armed && PAGES[wui.page].btn == B_SAVE) {   /* rc18 (QA, card #1409): the confirm's NO is K1-K4, whichever knob, wherever it stands (K3, or a knob at its end stop, did not cancel); that turn only cancels */
        wui.armed = 0; wui.dirty = 1;
        if (wui.sel_down) wui.sel_used = 1;
        return;
    }
    if (on_steps_page() && wui.smode) { seq_knob(k, d); return; }      /* STEP EDIT, ENTRY, ACCENT own the knobs */
    if (on_steps_page() && k == 3) { if (wui.seq_arm) wui.seq_used = 1; metro_knob(0, d); return; }    /* rc18 (card #1414): the grid's K4 is the metronome, right for ON, left for OFF */
    if (PAGES[wui.page].kind == K_GEN) { se_gen_knob(k, d); return; }
    if (PAGES[wui.page].kind == K_SCULPT) { se_sculpt_knob(k, d); return; }
    if (PAGES[wui.page].kind == K_CHORD) { chord_knob(k, d); return; }
    if (PAGES[wui.page].kind == K_METRO) { if (wui.sel_down) wui.sel_used = 1; metro_knob(k, d); return; }
    if (PAGES[wui.page].kind == K_MATRIX) { matrix_knob(k, d); return; }  /* rc18: MOD MATRIX: K1 the slot, K2 SOURCE K3 DEST K4 AMOUNT */
    if (PAGES[wui.page].kind == K_BATT) {                               /* rc13 BATTERY: K1 LOW ALERT, OFF or 5..30 % in steps of 5 */
        if (k == 0) { int t = wui.batt_thr / 5 + (int)d;   /* one detent, 5 % */ wui.batt_thr = (uint8_t)((t < 0 ? 0 : t > BATT_THR_MAX / 5 ? BATT_THR_MAX / 5 : t) * 5); }
        if (wui.sel_down) wui.sel_used = 1;
        wui.dirty = 1; return;
    }
#endif

    int id = pid[wui.page][k], span, step, v;
#if WT_W2
    ui_kt = (int8_t)(k & 3); ui_kt_page = wui.page; ui_kt_t = fm1_ms ? fm1_ms : 1;
#endif
#if !WT_NODRUMS
    if (PAGES[wui.page].kind == K_DSOUND) { dsound_knob(k, d); return; }
    if (PAGES[wui.page].kind == K_MIXER) { mixer_knob(k, d); return; }
#endif
#if WT_LFOSHAPES
    if (PAGES[wui.page].kind == K_LFOED) { lfoed_knob(k, d); return; }
#endif
#if !WT_NODRUMS
    if (PAGES[wui.page].kind == K_DSTEPS) { dsteps_knob(k, d); return; }
#endif
#if WT_W2
    if (wui.sel_down) wui.sel_used = 1;         /* SEL is shift: a knob turn is not a tap, so releasing it must not also change page */
#endif
    if (id < 0) return;
#if WT_W2
    if (PAGES[wui.page].kind == K_ENV) { static const uint8_t SEG[4] = {2, 4, 5, 6}; wui.eseg = SEG[k & 3]; wui.eseg_t = fm1_ms ? fm1_ms : 1; }   /* rc15: A D S R lit */
#endif
    if (id == VP_LDBL || id == VP_LHALF || id == VP_RGO) {      /* the pattern edit dials act on every turn (clockwise; HALVE: either way, picking the half to keep) */
        if (id == VP_LHALF) wui_vset(id, d > 0 ? 1 : -1); else if (d > 0) wui_vset(id, 1);
        wui.dirty = 1;
        return;
    }
#if !WT_W2                                          /* WT-2: SEL is shift, not the modulation mode (that would steal the knobs) */
    if (wui.sel_down && (dest_of[id] || !on_mod_page())) { wui.sel_used = 1; wui_mod_knob(id, d); return; }
#endif
    span = pmax(id) - pmin(id);
    step = span >= 200 ? span / 100 : 1;
#if WT_W2
    if (id == P_BPM && on_steps_page()) step = 1;      /* rc18 (card #1406): the grid's BPM knob moves 1 BPM a detent */
#endif
#if WT_NODRUMS
    int32_t dd = d;                                    /* the detents as turned (rc24, QA: a table steps one a detent, whatever the speed) */
#endif
    if (d > 1 || d < -1) d *= 2;
    v = ui_p[id] + (int)d * step;
#if WT_NODRUMS
    if (UI_IS_TABLE(id)) {              /* rc23: a detent is the next table there is (numbers with no table are passed over); it stops at the ends */
        int n = dd > 0 ? (int)dd : (int)-dd, dir = dd > 0 ? 1 : -1;
        for (v = ui_p[id]; n > 0; n--) {
            int nx = v + dir;
            while (nx >= 0 && nx < WT_TABLE_IDS && !tab_exists(nx)) nx += dir;
            if (nx < 0 || nx >= WT_TABLE_IDS) break;
            v = nx;
        }
    }
#endif
    if (id < P_COUNT && ui_p[id] < 0 && wt_param_byp(id)) v = -ui_p[id] + (int)d * step;   /* a bypassed effect: turning it switches it back on from its kept amount */
    /* card #2402 (Manish 2026-12-04 6:34 PM CT, "raising the send or an EQ gain turns the effect back on"): the line above is now the rule on every page,
     * the pill's own knob too (rc15 to rc37 kept the effect OFF on its own page while the knob changed the kept amount). As the app and the editor do. */
    if (v < pmin(id)) v = pmin(id);
    if (v > pmax(id)) v = pmax(id);
#if WT_W2
    fx_wake(id, d, v);                                 /* card #2402: a Mix turned up, or an EQ gain away from 0, switches its effect on */
#endif
    if (id == P_OSC(0, O_WTPOS) || id == P_OSC(1, O_WTPOS)) {   /* WT POS stops on each stored frame (a clean saw, square ...) when the knob passes it */
        const wt_table_t *tb = UI_TAB(ui_p[id - O_WTPOS + O_TABLE]);
        int fi, old = ui_p[id];
        for (fi = 0; UI_TAB_OK(tb) fi < tb->nsrc && tb->nsrc > 1 && (v > old ? v - old : old - v) <= 3 * step; fi++) {        /* (a fast spin passes through) */
            int fp = fi * 1000 / (tb->nsrc - 1);
            if ((old < fp && v >= fp) || (old > fp && v <= fp)) { v = fp; break; }
        }
    }
    if (v == ui_p[id]) return;
    ui_p[id] = (int16_t)v;
    if (id >= P_COUNT) { vp_t[id - P_COUNT] = fm1_ms; wui_vset(id, v); }
    else wq_put(WC_PARAM, (uint8_t)id, (int16_t)v);
    wui.dirty = 1;
}

static int on_steps_page(void) { return PAGES[wui.page].kind == K_STEPS; }
#if WT_W2
static int on_seq_page(void) { return PAGES[wui.page].btn == B_SEQ; }
static int on_gen_page(void) { return PAGES[wui.page].kind == K_GEN; }
static int on_sculpt_page(void) { return PAGES[wui.page].kind == K_SCULPT; }
static int on_tools_page(void) { return on_gen_page() || on_sculpt_page(); }
#endif

/* hold a page button and press a white key: jump straight to one of its pages (the keys light, the screen lists them) */
#if WT_W2
#define NAV_MAX 10                              /* rc18: GLOBAL has ten rows (MOD MATRIX) */
#else
#define NAV_MAX 9
#endif
static const struct { int8_t btn; const char *name; const char *t[NAV_MAX]; } NAV[] = {
#if WT_W2     /* rc17 (card #1187): no SEL list (SEL is only a shift) and no HOME row here: HOME's list is HOME_SCREENS (the jump lists, below) */
    {B_EDIT, "OSC B", {"OSC B", "B WARP", "B TABLE", "B TUNE", "SUB", "SUB 2", "NOISE", "NOISE 2", 0}},     /* rc15: SUB and NOISE with the sources */
    {B_ARP, "ARP", {"ARP", "ARP 2", "CHORD", 0, 0, 0, 0, 0}},
#else
    {B_EDIT, "EDIT", {"OSC A", "OSC B", "FILTER", "SUB", "NOISE", 0, 0, 0}},
#endif
#if WT_NODRUMS
#if WT_LFOSHAPES
    {B_FX, "FX", {"SYNTH FX", "CHORUS", "COMPRESS", "DELAY", "REVERB", "EQ", "FX RESET", "CLIPPER", "FX LEVELS", "REVERB 3"}},
#else
    {B_FX, "FX", {"MASTER FX", "SYNTH FX", "DELAY", "REVERB", "EQ", 0, 0, 0}},
#endif
#else
    {B_FX, "FX", {"MASTER FX", "SYNTH FX", "DRUM FX", "SIDECHAIN", "DELAY", "REVERB", "EQ", 0}},
#endif
#if WT_W2
    {B_ENV, "ENV", {"AMP ENV", "ENV 2", "ENV 3", "ENV HOLD", "ENV DELAY", "ENV 2 GOES TO", 0, 0}},        /* rc17: ENV HOLD after ENV 3; rc36 (card #2389): ENV DELAY after ENV HOLD, ENV 2 GOES TO is key 6 */
#else
    {B_ENV, "ENV", {"AMP ENV", "ENV 2", "ENV 3", "ENV 2 GOES TO", 0, 0, 0, 0}},
#endif
#if WT_W2
    {B_LFO, "LFO", {"LFO 1", "LFO 1 GOES TO", "LFO 2", "LFO 2 GOES TO", "SHAPE DRAW", "SHAPE CURVE", "MOD 1", "MOD 2", "MOD 3"}},
#else
    {B_LFO, "LFO", {"LFO 1", "LFO 1 GOES TO", "LFO 2", "LFO 2 GOES TO", "MOD 1", 0, 0, 0}},
#endif
#if WT_NODRUMS
#else
    {B_HOME, "HOME", {"PERFORM", "MIXER", "DRUMS", "DRUM KIT", "SOUND 1", "DRUM GENERATE", "DRUM ACCENT", "DRUM LENGTH", "DRUM REMOVE BARS"}},
#endif
#if WT_W2
    {B_SEQ, "SEQ", {"STEPS", "PATTERN", "PATTERN LENGTH", "REMOVE BARS", "GENERATE", "PLAY SETUP", "METRONOME", "SCULPT", "PATTERN 2", 0}},
#else
    {B_SEQ, "SEQ", {"STEPS", "PATTERN", "PATTERN LENGTH", "REMOVE BARS", "GENERATE", "PLAY SETUP", 0, 0}},
#endif
#if WT_W2
    {B_GLO, "GLOBAL", {"PERFORM", "MOD MATRIX", "VOICE", "UNISON", "LEVELS", "SCALE", "MIDI", "SYNC", "PERFORMANCE", "ABOUT"}},
#else
    {B_GLO, "GLOBAL", {"VOICE", "LEVELS", "SCALE", "MIDI", "SYNC", "PERFORMANCE", 0, 0}},
#endif
};
#define NNAV ((int)(sizeof NAV / sizeof NAV[0]))
static int nav_index(int btn) { int i; for (i = 0; i < NNAV; i++) if (NAV[i].btn == btn) return i; return -1; }
static int nav_count(int ni) { int n = 0; while (n < NAV_MAX && NAV[ni].t[n]) n++; return n; }
static int title_page(const char *t);
#define NAV_ROWS 7                              /* rows the shortcut list shows at once; longer lists scroll */
static int nav_sel(int ni) { int j, n = nav_count(ni); for (j = 0; j < n; j++) if (title_page(NAV[ni].t[j]) == wui.page) return j; return -1; }
static int nav_top(int ni)                      /* first row shown: keeps the highlighted row in view, centred where it can be */
{
    int n = nav_count(ni), sl = nav_sel(ni), top;
    if (n <= NAV_ROWS || sl < 0) return 0;
    top = sl - NAV_ROWS / 2;
    if (top < 0) top = 0;
    if (top > n - NAV_ROWS) top = n - NAV_ROWS;
    return top;
}
static int title_page(const char *t)
{
    int i;
    for (i = 0; i < NPAGE; i++) { const char *a = PAGES[i].title, *b = t; while (*a && *a == *b) { a++; b++; } if (!*a && !*b) return i; }
    return -1;
}
static int page_or(const char *t) { int p = title_page(t); return p < 0 ? wui.page : p; }      /* a page this build may not have: stay where we are */
#if WT_W2
/* oscillator pages, in the order the header counts them: A, then B, then the rest in page order */
static const char *const OSC_RING[] = {"OSC A", "OSC B", "A WARP", "A TABLE", "A TUNE", "B WARP", "B TABLE", "B TUNE"};
#define OSC_RING_N ((int)(sizeof OSC_RING / sizeof OSC_RING[0]))
static int osc_ring_at(int pg)
{
    int i;
    for (i = 0; i < OSC_RING_N; i++) if (title_page(OSC_RING[i]) == pg) return i;
    return -1;
}
static void osc_header(char *b)                 /* "OSC B  2/8": the page name, two spaces, its place in the ring */
{
    int i = 0, n, pos = osc_ring_at(wui.page) + 1;
    const char *t = PAGES[wui.page].title;
    while (t[i] && i < 14) { b[i] = t[i]; i++; }
    b[i++] = ' '; b[i++] = ' '; b[i] = 0;
    fmt_int(b + i, pos < 1 ? 1 : pos);
    n = (int)str_len(b); b[n++] = '/'; b[n] = 0;
    fmt_int(b + n, OSC_RING_N);
}
/* EDIT's ring on WT2: the sound sources. OSC A, A WARP, A TABLE, A TUNE, OSC B, B WARP, B TABLE, B TUNE, SUB, SUB 2, NOISE, NOISE 2,
 * then back to OSC A (rc10: Sub and Noise were only on HOME, behind the filter pages) */
static const char *const EDIT_RING[] = {"OSC A", "A WARP", "A TABLE", "A TUNE", "OSC B", "B WARP", "B TABLE", "B TUNE", "SUB", "SUB 2", "NOISE", "NOISE 2"};
static void edit_step(void)
{
    int i, n = (int)(sizeof EDIT_RING / sizeof EDIT_RING[0]), at = -1, pg;
    for (i = 0; i < n; i++) if (title_page(EDIT_RING[i]) == wui.page) { at = i; break; }
    for (i = 1; i <= n; i++) {
        pg = title_page(EDIT_RING[at < 0 ? i - 1 : (at + i) % n]);
        if (pg >= 0) { wui.page = (int8_t)pg; wui.held = -1; wui.dheld = -1; wui.dirty = 1; return; }
    }
}
static int is_mod_page(int pg);
#define EDIT_RING_N ((int)(sizeof EDIT_RING / sizeof EDIT_RING[0]))
/* rc34 (card #2184): ALGORITHM steps the current screen's page set and wraps, the same way the page
 * buttons do (EDIT's ring, or the other pages that share that button, in PAGES order; LFO and its
 * MOD pages stay two rings). It no longer loads patches. */
static int title_in_ring(const char *const *ring, int n, int pg)
{
    int i;
    for (i = 0; i < n; i++) if (title_page(ring[i]) == pg) return i;
    return -1;
}
static void wui_goto_page(int pg)
{
    if (pg < 0 || pg == wui.page) return;
    wui.page = (int8_t)pg;
    wui.held = -1; wui.dheld = -1; wui.dirty = 1;
}
static int wui_step_ring(const char *const *ring, int n, int dir)
{
    int at = title_in_ring(ring, n, wui.page), i, k, pg, start = wui.page;
    if (n <= 0) return 0;
    if (at < 0) at = dir > 0 ? -1 : 0;
    for (k = 1; k <= n; k++) {
        i = dir > 0 ? ((at + k) % n + n) % n : ((at - k) % n + n) % n;
        pg = title_page(ring[i]);
        if (pg >= 0 && pg != start) { wui_goto_page(pg); return 1; }
    }
    return 0;
}
static void wui_step_screen_page1(int dir)
{
    int btn = PAGES[wui.page].btn, i, first = -1, last = -1, prev = -1, next = -1, in_mod;
    if (title_in_ring(EDIT_RING, EDIT_RING_N, wui.page) >= 0) {      /* what the EDIT button steps, including OSC A */
        wui_step_ring(EDIT_RING, EDIT_RING_N, dir);
        return;
    }
    in_mod = (btn == B_LFO && is_mod_page(wui.page));
    for (i = 0; i < NPAGE; i++) {
        if (PAGES[i].btn != btn) continue;
        if (btn == B_LFO && is_mod_page(i) != in_mod) continue;
        if (first < 0) first = i;
        last = i;
        if (i < wui.page) prev = i;
        if (next < 0 && i > wui.page) next = i;
    }
    if (first < 0) return;
    if (dir > 0) wui_goto_page(next >= 0 ? next : first);
    else wui_goto_page(prev >= 0 ? prev : last);
}
static void wui_step_screen_page(int dir)
{
    int n = dir > 0 ? dir : -dir;
    if (!dir) return;
    if (n > 16) n = 16;
    dir = dir > 0 ? 1 : -1;
    while (n-- > 0) wui_step_screen_page1(dir);
}
static void cycle_kind(int kind)               /* this kind's pages, in page order: the first one if we are not already on it */
{
    int i, first = -1, next = -1;
    for (i = 0; i < NPAGE; i++) if (PAGES[i].kind == kind) {
        if (first < 0) first = i;
        if (next < 0 && PAGES[wui.page].kind == kind && i > wui.page) next = i;
    }
    if (first < 0) return;
    wui.page = (int8_t)(PAGES[wui.page].kind == kind ? (next >= 0 ? next : first) : first);
    wui.dirty = 1;
}
#endif
static void nav_jump(int slot)
{
    int ni = nav_index(wui.navbtn), pg;
    if (ni < 0 || slot >= nav_count(ni)) return;
    pg = title_page(NAV[ni].t[slot]);
    if (pg >= 0) { wui.page = (int8_t)pg; wui.held = -1; wui.dheld = -1; wui.dirty = 1; }
    wui.nav_used = 1;
}
#if WT_W2
/* ---- rc17 (card #1187): the jump lists. A list is one or more screens of rows; a row is a page title, reached by a white key.
 *  JL_HOME: HOME held. ITS LAYOUT IS HOME_SCREENS, AND ONLY THAT: change its rows, their order, or split it into more screens
 *           ({"NAME", {rows}}, ...), and everything else (keys, lights, the pop-up, the row pitch, the s/n counter) follows.
 *           Manish, Nov 10 8:43 AM: all 13 rows on one screen, the filters first, then the oscillator pages.
 *           HOME_ABS_KEYS 1: key n is row n of the whole list, across screens (16 white keys at most).
 *  JL_ENV:  SEL + ALGORITHM on AMP ENV / ENV 2 / ENV 3: OSC A, OSC B TUNE, SUB, NOISE, FILTER. Its 17 rows are more than the
 *           FM-1's 16 white keys (plat.h NKEYS 27, F3..G5), so its keys count from 1 on each screen and only the shown screen's act.
 * ALGORITHM (and SELECT) move the highlight a row a detent: past a screen's last row to the next screen's first, back past row 1 to
 * the previous screen's last; it stops at both ends. Both lists open on screen 1, row 1, every time (Manish, 8:41 AM).
 * Letting go of HOME / SEL goes to the highlighted page once the highlight has moved (the envelope list: once it is open);
 * a white key goes at once. While a list is open ALGORITHM and SELECT are its cursor only: no patch, no FX pill, no DELAY. */
#define JL_HOME 1
#define JL_ENV 2
static int pop_showing;                         /* (the pop-up drawn last frame; defined with the drawing below) */
#define JL_MAXROWS 13                           /* the most rows a screen can have; the pop-up's rows get closer to fit them */
typedef struct { const char *name; const char *row[JL_MAXROWS]; } jl_screen_t;
typedef struct { const jl_screen_t *scr; uint8_t ns, abs_keys; } jl_list_t;
static const jl_screen_t HOME_SCREENS[] = {
    {"HOME", {"FILTER", "F1 SETUP", "FILTER 2", "F2 SETUP", "FLT ROUTE", "OSC A", "A WARP", "A TABLE", "A TUNE", "OSC B", "B WARP", "B TABLE", "B TUNE"}},
};
#define HOME_ABS_KEYS 1
static const jl_screen_t ENV_SCREENS[] = {
    {"OSC A", {"OSC A", "A WARP", "A TABLE", "A TUNE"}},
    {"OSC B TUNE", {"B TUNE", "OSC B", "B WARP", "B TABLE"}},          /* Manish: the name stays OSC B TUNE, B TUNE first */
    {"SUB", {"SUB", "SUB 2"}},
    {"NOISE", {"NOISE", "NOISE 2"}},
    {"FILTER", {"FILTER", "F1 SETUP", "FILTER 2", "F2 SETUP", "FLT ROUTE"}},
};
static const jl_list_t JLISTS[3] = {
    {0, 0, 0},
    {HOME_SCREENS, (uint8_t)(sizeof HOME_SCREENS / sizeof HOME_SCREENS[0]), HOME_ABS_KEYS},
    {ENV_SCREENS, (uint8_t)(sizeof ENV_SCREENS / sizeof ENV_SCREENS[0]), 0},
};
static int jl_n(const jl_screen_t *sc) { int n = 0; while (n < JL_MAXROWS && sc->row[n]) n++; return n; }
static int jl_base(int l, int s) { int i, b = 0; for (i = 0; i < s; i++) b += jl_n(&JLISTS[l].scr[i]); return b; }     /* rows before screen s */
static int jl_key0(void) { return JLISTS[wui.jl].abs_keys ? jl_base(wui.jl, wui.jl_s) : 0; }     /* the white key of the shown screen's row 1 */
static int jl_maxn(int l) { int s, m = 1; for (s = 0; s < JLISTS[l].ns; s++) if (jl_n(&JLISTS[l].scr[s]) > m) m = jl_n(&JLISTS[l].scr[s]); return m; }
static void jl_open(int l) { wui.jl = (int8_t)l; wui.jl_s = 0; wui.jl_r = 0; wui.jl_moved = 0; wui.jl_used = 0; wui.jl_t = fm1_ms ? fm1_ms : 1; wui.dirty = 1; }
static void jl_close(void) { wui.jl = 0; wui.dirty = 1; }
static int jl_shown(void) { return wui.jl && !wui.jl_used && (wui.jl == JL_ENV || wui.jl_moved || fm1_ms - wui.jl_t > 200u); }
static void jl_move(int d)
{
    const jl_list_t *L = &JLISTS[wui.jl];
    int k = d > 0 ? d : -d;
    while (k-- > 0) {
        if (d > 0) {
            if (wui.jl_r + 1 < jl_n(&L->scr[wui.jl_s])) wui.jl_r++;
            else if (wui.jl_s + 1 < L->ns) { wui.jl_s++; wui.jl_r = 0; }
        } else {
            if (wui.jl_r > 0) wui.jl_r--;
            else if (wui.jl_s > 0) { wui.jl_s--; wui.jl_r = (int8_t)(jl_n(&L->scr[wui.jl_s]) - 1); }
        }
    }
    wui.jl_moved = 1; wui.jl_used = 0; wui.dirty = 1;
}
static void jl_go(void)
{
    int pg = title_page(JLISTS[wui.jl].scr[wui.jl_s].row[wui.jl_r]);
    if (pg >= 0) { wui.page = (int8_t)pg; wui.held = -1; wui.dheld = -1; wui.dirty = 1; }
}
static void jl_key(int slot)                    /* white key slot (0 = the lowest white key) */
{
    const jl_list_t *L = &JLISTS[wui.jl];
    int s;
    if (L->abs_keys) {
        for (s = 0; s < L->ns && slot >= jl_n(&L->scr[s]); s++) slot -= jl_n(&L->scr[s]);
        if (s >= L->ns) return;
    } else {
        s = wui.jl_s;
        if (slot >= jl_n(&L->scr[s])) return;   /* only the lit keys act */
    }
    wui.jl_s = (int8_t)s; wui.jl_r = (int8_t)slot;
    jl_go();
    wui.jl_moved = 0; wui.jl_used = 1;          /* gone there: the list hides, letting go does nothing more */
    if (wui.jl == JL_ENV) jl_close();           /* (off the envelope pages: SEL + ALGORITHM is that page's again) */
}
#endif

#if WT_W2
static int is_mod_page(int pg) { const char *t = PAGES[pg].title; return PAGES[pg].btn == BT_MOD && t[0] == 'M' && t[1] == 'O' && t[2] == 'D'; }   /* MOD 1..8 (not GLOBAL's MOD MATRIX) */
#endif
static void wui_button(int btn)                 /* a button was pressed: its first page, or its next one if it is already showing */
{
    int i, first = -1, next = -1;
#if WT_W2
    int in_mod = btn == B_LFO && is_mod_page(wui.page);      /* LFO's pages and its MOD pages are two rings */
#endif
    for (i = 0; i < NPAGE; i++)
        if (PAGES[i].btn == btn
#if WT_W2
            && (btn != B_LFO || is_mod_page(i) == in_mod)
#endif
            ) {
            if (first < 0) first = i;
            if (next < 0 && i > wui.page && PAGES[wui.page].btn == btn) next = i;
        }
    if (first < 0) return;                      /* ARP, SAVE: not yet */
    wui.page = (int8_t)(PAGES[wui.page].btn == btn ? (next >= 0 ? next : first) : first);
    wui.dirty = 1;
}

/* ---- the step grid ---- */
/* A note's length is stored in its step (flags bits 4..7: 1..16 steps). It sounds that long whatever the steps after it hold, so a long
 * note rings on under later notes (poly mode); the gate says how much of its last step it sounds. */
static int step_len(int r) { return ((cur_pat()->step[r % WT_NSTEP].flags >> 4) & 15) + 1; }
static int step_covered(int i)                  /* a note started before step i is still sounding in it */
{
    const wt_pat_t *q = cur_pat();
    int k;
    for (k = i > 15 ? i - 15 : 0; k < i; k++) { const wt_step_t *st = &q->step[k]; if ((st->flags & SF_ON) && st->note[0] && k + (((st->flags >> 4) & 15) + 1) > i) return 1; }
    return 0;
}
static void step_press(int slot, uint32_t b)    /* a white key went down on the STEPS page */
{
    int i = wui.sp * 16 + slot;
    wt_step_t *st;
    if (i >= WT_NSTEP) return;
    st = &cur_pat()->step[i];
    wui.held = (int8_t)i; wui.held_used = 0;
#if WT_W2
    se_begin(-1);
#endif
#if WT_W2
    wui.held_t = fm1_ms;
#endif
    if (b & (1u << B_ENV)) { st->flags ^= SF_ACCENT; wui.held_used = 1; }                    /* ENV held: accent */
    else if (b & (1u << B_LFO)) { st->flags ^= SF_SLIDE; wui.held_used = 1; }                /* LFO held: slide */
    else if (!st->note[0] && !(st->flags & SF_TIE)) {                                          /* an empty step: on at once, with the last note */
        st->note[0] = wui.last_note; st->vel = 100; st->gate = 60; st->prob = 100; st->flags = SF_ON; wui.held_used = 1;
        wq_put(WC_ON, st->note[0], st->vel); wui.keynote[slot_key[slot < 0 ? 0 : slot % 16]] = st->note[0];
    }
    wui.dirty = 1;
}

#define STEP_TAP_MS 350u                        /* rc18 (card #1406), WT-2: a press shorter than this is a tap (the step on / off); a longer one only edits */
static void step_release(void)
{
    if (wui.held >= 0 && !wui.held_used
#if WT_W2
        && fm1_ms - wui.held_t < STEP_TAP_MS    /* a long press never switches the step off: it is there to edit the note, velocity and length */
#endif
        ) {                                     /* a tap on a step that had a note: switch it (and its ties) on / off */
        wt_step_t *st = &cur_pat()->step[wui.held];
        st->flags ^= SF_ON;
    }
#if WT_W2
    else if (wui.held >= 0 && !wui.held_used) { /* long press with no edit: drop the unused undo snapshot */
        se_drop_unused();
    }
#endif
    if (wui.held >= 0) { int k = slot_key[wui.held % 16]; if (wui.keynote[k]) { wq_put(WC_OFF, wui.keynote[k], 0); wui.keynote[k] = 0; } }
    wui.held = -1; wui.dirty = 1;
}

/* a step is held: K1 pitch, K2 velocity, K3 gate (how much of its last step it sounds; with ARP held, the chance), K4 length (steps the note lasts) */
static void step_knob(int k, int32_t d)
{
    wt_pat_t *q = cur_pat();
    wt_step_t *st = &q->step[wui.held];
    int v;
    wui.held_used = 1;
#if WT_W2
    se_begin(10 + k);
#endif
#if WT_W2                                       /* rc18 (card #1406): K3 is the NOTE LEN the screen shows, K4 the gate (with ARP held: the chance) */
    k = k == 2 ? 3 : k == 3 ? 2 : k;
#endif
    if (k == 3) {                               /* length: clockwise longer, anticlockwise shorter (1..16 steps) */
        int L = step_len(wui.held) + (d > 0 ? 1 : -1) * (int)(d > 0 ? d : -d);
        L = L < 1 ? 1 : L > 16 ? 16 : L;
        st->flags = (uint8_t)((st->flags & 15) | ((L - 1) << 4));
        wui.dirty = 1;
        return;
    }
    if (d > 1 || d < -1) d *= 2;
    if (k == 0) {
        v = st->note[0] ? st->note[0] : wui.last_note;
        if (ui_p[P_SCALE]) { int c2 = d > 0 ? (int)d : (int)-d; while (c2--) v = wt_scale_step(ui_p[P_SCALE], ui_p[P_ROOT], v, d > 0 ? 1 : -1); }       /* scale mode: a detent is the next note of the scale */
        else v += (int)d;
        st->note[0] = (uint8_t)(v < 1 ? 1 : v > 127 ? 127 : v);
        st->flags |= SF_ON; wui.last_note = st->note[0];
        wq_put(WC_ON, st->note[0], st->vel); wq_put(WC_OFF, st->note[0], 0);       /* a blip to hear it */
    } else if (k == 1) { v = st->vel + (int)d * 3; st->vel = (uint8_t)(v < 1 ? 1 : v > 127 ? 127 : v); }
    else if ((wui.bprev >> B_ARP) & 1u) { v = st->prob + (int)d * 5; st->prob = (uint8_t)(v < 5 ? 5 : v > 100 ? 100 : v); }
    else { v = st->gate + (int)d * 5; st->gate = (uint8_t)(v < 5 ? 5 : v > 100 ? 100 : v); }
    wui.dirty = 1;
}

/* REC: a key played goes into the pattern, and how long you hold it is the note's length. Playing: the length is the steps that passed
 * between press and release. Stopped (step by step): the time held in step lengths, then the next note goes after it. */
static int steps_per_beat(void) { static const uint8_t SPB[4] = {4, 6, 8, 3}; return SPB[cur_pat()->rate & 3]; }
static void rec_finish_pending(uint32_t now)    /* the step-by-step note being held ends: its length, and where the next one goes */
{
    wt_pat_t *q = cur_pat();
    uint32_t step_ms, held, L;
    wt_step_t *st;
    if (wui.rpk < 0) return;
    st = &q->step[wui.ri % WT_NSTEP];
    step_ms = 60000u / ((uint32_t)(ui_p[P_BPM] < 20 ? 20 : ui_p[P_BPM]) * (uint32_t)steps_per_beat());
    held = now - wui.rt0;
    L = (held + step_ms / 2u) / (step_ms ? step_ms : 1u);
    L = L < 1u ? 1u : L > 16u ? 16u : L;
    st->flags = (uint8_t)((st->flags & 15u) | ((L - 1u) << 4));
    wui.rec_pos = (uint8_t)((wui.ri + L) % q->len);
    wui.rpk = -1; wui.dirty = 1;
}
static void record_note(int note, int key)
{
    wt_pat_t *q = cur_pat();
    int i;
    wt_step_t *st;
    if (synth.seq.run && synth.seq.pos >= 0) {      /* live: the nearer step (a note a little early belongs to the next one) */
        i = synth.seq.pos + (synth.seq.phase8 > 128 ? 1 : 0);
        if (i >= q->len) i = 0;
        wui.recst[key] = (uint8_t)(i + 1); wui.rec8[key] = (uint32_t)synth.seq.pos * 256u + synth.seq.phase8;
    } else {                                        /* stopped: step by step */
        rec_finish_pending(fm1_ms);                 /* the note still held (a chord of notes pressed one after another) ends here */
        i = wui.rec_pos;
        if (i >= q->len) i = 0;
        wui.rpk = (int8_t)key; wui.ri = (uint8_t)i; wui.rt0 = fm1_ms;
        wui.rec_pos = (uint8_t)(i + 1 >= q->len ? 0 : i + 1);
    }
    st = &q->step[i];
    st->note[0] = (uint8_t)note; st->note[1] = st->note[2] = st->note[3] = 0;
    st->vel = 100; st->gate = 70; st->prob = 100; st->flags = SF_ON;
    wui.last_note = (uint8_t)note;
    wui.dirty = 1;
}
static void rec_release(int key)                    /* a recorded key is let go */
{
    wt_pat_t *q = cur_pat();
    if (wui.rpk == key) { rec_finish_pending(fm1_ms); return; }
    if (wui.recst[key]) {
        int idx = wui.recst[key] - 1;
        uint32_t span = (uint32_t)q->len * 256u, now = (uint32_t)(synth.seq.pos < 0 ? 0 : synth.seq.pos) * 256u + synth.seq.phase8, delta, L;
        wt_step_t *st = &q->step[idx % WT_NSTEP];
        wui.recst[key] = 0;
        if (!synth.seq.run || !span || !(st->flags & SF_ON)) return;
        delta = (now + span - wui.rec8[key] % span) % span;
        L = (delta + 128u) / 256u;
        L = L < 1u ? 1u : L > 16u ? 16u : L;
        st->flags = (uint8_t)((st->flags & 15u) | ((L - 1u) << 4));
        wui.dirty = 1;
    }
}

#if !WT_NODRUMS
/* ---- the drums ---- */
static int on_dsteps(void) { return PAGES[wui.page].kind == K_DSTEPS; }
static int on_drum_page(void) { const wpage_t *g = &PAGES[wui.page]; return g->kind == K_DSTEPS || g->kind == K_DSOUND || g->kind == K_MIXER || (g->title[0] == 'D' && g->title[1] == 'R' && g->title[2] == 'U'); }
static wt_dpat_t *dpat(void) { return &drums.pat[drums.cur % WT_NDPAT]; }

static void dpad(int t, int vel, int write)                       /* a black key on a drum page: select the track, hit it; with REC on and the drums playing, write it */
{
    wui.dtrack = (uint8_t)t; wui.mch = (uint8_t)(t + 2);
    wq_put(WC_DHIT, (uint8_t)t, (int16_t)vel);
    if (write && wui.rec && drums.run && drums.pos >= 0) {
        wt_dpat_t *q = dpat();
        int i = drums.pos + (drums.phase8 > 128 ? 1 : 0);
        if (i >= q->len) i = 0;
        q->st[t][i] = (uint8_t)vel; dx_set(q, t, i, 0);
    }
    wui.dirty = 1;
}
static void dstep_press(int slot, uint32_t b)
{
    int i = wui.dsp * 16 + slot;
    uint8_t *st;
    if (i >= WT_DSTEPS) return;
    st = &dpat()->st[wui.dtrack][i];
    wui.dheld = (int8_t)i; wui.dheld_used = 0;
    if (b & (1u << B_ENV)) { *st = (uint8_t)(*st ? *st ^ DS_ACCENT : 100 | DS_ACCENT); wui.dheld_used = 1; }
    else if (!*st) { *st = 100; wui.dheld_used = 1; }
    wui.dirty = 1;
}
static void dstep_release(void)
{
    if (wui.dheld >= 0 && !wui.dheld_used) dpat()->st[wui.dtrack][wui.dheld] = 0;     /* a tap on a step that was on: off */
    wui.dheld = -1; wui.dirty = 1;
}
static void dsteps_knob(int k, int32_t d)       /* DRUMS page: K1 the track; with a step held K2 its velocity */
{
    if (d > 1 || d < -1) d *= 2;
    if (k == 0 && wui.dheld < 0) { int t = wui.dtrack + (int)d; wui.dtrack = (uint8_t)(t < 0 ? 0 : t >= WT_DTRACKS ? WT_DTRACKS - 1 : t); wui.dirty = 1; }
    else if (k == 1 && wui.dheld >= 0) {
        uint8_t *st = &dpat()->st[wui.dtrack][wui.dheld];
        int v = (*st & 127) + (int)d * 3;
        if (!*st) return;
        *st = (uint8_t)((*st & DS_ACCENT) | (v < 1 ? 1 : v > 127 ? 127 : v));
        wui.dheld_used = 1; wui.dirty = 1;
    }
}
/* ---- the mixer: the synth, the drum machine, and each drum track (its Level and Pan pots) ---- */
static int8_t lvl_idx[2][WT_DTRACKS], pan_idx[2][WT_DTRACKS];
static int pot_named(int kit, int t, const char *nm)
{
    int n = wt_drums_nparams(kit, t), i;
    for (i = 0; i < n; i++) { const char *a = wt_drums_param(kit, t, i)->name, *b = nm; while (*a && ((*a | 32) == (*b | 32))) { a++; b++; } if (!*a && !*b) return i; }
    return -1;
}
static void mixer_init(void)
{
    int k, t;
    for (k = 0; k < 2; k++) for (t = 0; t < WT_DTRACKS; t++) { lvl_idx[k][t] = (int8_t)pot_named(k, t, "level"); pan_idx[k][t] = (int8_t)pot_named(k, t, "pan"); }
}
static int mixer_value(int c)                   /* a channel's level, 0..1000 */
{
    int kit = ui_p[P_DR_KIT] & 1, t = c - 2;
    if (c == 0) return ui_p[P_SYN_LEVEL];
    if (c == 1) return ui_p[P_DR_LEVEL];
    return lvl_idx[kit][t] >= 0 ? dmir[kit][t][lvl_idx[kit][t]] * 1000 / 127 : 0;
}
static int mixer_state(int c)                   /* 0 normal, 1 muted, 2 solo */
{
    return c == 0 ? ui_p[P_SYN_MUTE] : c == 1 ? ui_p[P_DR_MUTE] : drums.mute[c - 2];
}
static void mixer_set_state(int c, int v)
{
    v = v < 0 ? 0 : v > 2 ? 2 : v;
    if (c == 0) { ui_p[P_SYN_MUTE] = (int16_t)v; wq_put(WC_PARAM, P_SYN_MUTE, (int16_t)v); }
    else if (c == 1) { ui_p[P_DR_MUTE] = (int16_t)v; wq_put(WC_PARAM, P_DR_MUTE, (int16_t)v); }
    else { drums.mute[c - 2] = (uint8_t)v; wq_put(WC_DMUTE, (uint8_t)(c - 2), (int16_t)v); }
}
static void mixer_knob(int k, int32_t d)
{
    int kit = ui_p[P_DR_KIT] & 1, c = wui.mch, t = c - 2, v;
    if (k == 0) { c += d > 0 ? 1 : -1; wui.mch = (uint8_t)(c < 0 ? 0 : c > 12 ? 12 : c); if (wui.mch >= 2) wui.dtrack = (uint8_t)(wui.mch - 2); wui.dirty = 1; return; }
    if (k == 3) {                               /* K4: normal -> MUTE -> SOLO (clockwise), and back (anticlockwise) */
        mixer_set_state(c, mixer_state(c) + (d > 0 ? 1 : -1));
        wui.dirty = 1;
        return;
    }
    if (d > 1 || d < -1) d *= 2;
    if (k == 1) {                               /* level */
        if (c < 2) {
            int id = c == 0 ? P_SYN_LEVEL : P_DR_LEVEL;
            v = ui_p[id] + (int)d * 20; v = v < 0 ? 0 : v > 1000 ? 1000 : v;
            if (v != ui_p[id]) { ui_p[id] = (int16_t)v; wq_put(WC_PARAM, (uint8_t)id, (int16_t)v); }
        } else if (lvl_idx[kit][t] >= 0) {
            int i = lvl_idx[kit][t];
            v = dmir[kit][t][i] + (int)d * 2; v = v < 0 ? 0 : v > 127 ? 127 : v;
            if (v != dmir[kit][t][i]) { dmir[kit][t][i] = (int8_t)v; wq_put(WC_DSET, (uint8_t)(kit << 4 | t), (int16_t)(i << 8 | v)); }
        }
    } else if (k == 2 && c >= 2 && pan_idx[kit][t] >= 0) {      /* pan */
        int i = pan_idx[kit][t];
        v = dmir[kit][t][i] + (int)d * 2; v = v < 0 ? 0 : v > 127 ? 127 : v;
        if (v != dmir[kit][t][i]) { dmir[kit][t][i] = (int8_t)v; wq_put(WC_DSET, (uint8_t)(kit << 4 | t), (int16_t)(i << 8 | v)); }
    }
    wui.dirty = 1;
}
static int dsound_first(void) { int i; for (i = 0; i < NPAGE; i++) if (PAGES[i].kind == K_DSOUND) return i; return 0; }
static void dsound_knob(int k, int32_t d)       /* SOUND pages: K1 the track, K2-K4 its pots (3 a page) */
{
    int kit = ui_p[P_DR_KIT] & 1, t = wui.dtrack;
    if (d > 1 || d < -1) d *= 2;
    if (k == 0) { t += (int)d; wui.dtrack = (uint8_t)(t < 0 ? 0 : t >= WT_DTRACKS ? WT_DTRACKS - 1 : t); wui.dirty = 1; return; }
    {   int i = (wui.page - dsound_first()) * 3 + (k - 1), n = wt_drums_nparams(kit, t), v;
        const x0x_param_t *pp;
        if (i >= n || i >= 12) return;
        pp = wt_drums_param(kit, t, i);
        v = dmir[kit][t][i] + (int)d * (pp->max >= 100 ? 2 : 1);
        v = v < 0 ? 0 : v > pp->max ? pp->max : v;
        if (v == dmir[kit][t][i]) return;
        dmir[kit][t][i] = (int8_t)v;
        wq_put(WC_DSET, (uint8_t)(kit << 4 | t), (int16_t)(i << 8 | v));
        wui.dirty = 1;
    }
}
#endif /* !WT_NODRUMS: drum pages */

#if WT_P37
/* ---- the P37: faders in four banks, the wheels, the outer keys, cutoff / resonance knobs ---- */
static int fdr_get(int bank, int slot)          /* the parameter on fader `slot` of bank `bank`, -1 none */
{
    int n = (bank & 3) * 4 + (slot & 3), v = (int)(uint16_t)ui_p[P_FDR0 + n / 2];
    v = (n & 1) ? v >> 8 : v & 255;
    return v ? v - 1 : -1;
}
static void fdr_set(int bank, int slot, int id)  /* id -1 = none */
{
    int n = (bank & 3) * 4 + (slot & 3), r = P_FDR0 + n / 2, v = (int)(uint16_t)ui_p[r], a = id + 1;
    v = (n & 1) ? (v & 255) | (a << 8) : (v & 0xFF00) | a;
    ui_p[r] = (int16_t)(uint16_t)v;
    wq_put(WC_PARAM, (uint8_t)r, ui_p[r]);
}
static int fdr_ok(int id) { return id >= 0 && id < P_FDR0 && pmax(id) > pmin(id); }      /* a parameter a fader may take */
static void ft_show(int id) { wui.ft_id = (int16_t)id; wui.ft_t = fm1_ms ? fm1_ms : 1; wui.dirty = 1; }
static void param_set(int id, int v)
{
    v = v < pmin(id) ? pmin(id) : v > pmax(id) ? pmax(id) : v;
    if (v == ui_p[id]) return;
    ui_p[id] = (int16_t)v;
    wq_put(WC_PARAM, (uint8_t)id, (int16_t)v);
    wui.dirty = 1;
}
static void param_bump(int id, int32_t d)       /* a knob's turn on a parameter that is not on the page (cutoff, resonance) */
{
    int span = pmax(id) - pmin(id), step = span >= 200 ? span / 100 : 1;
    if (d > 1 || d < -1) d *= 2;
    param_set(id, ui_p[id] + (int)d * step);
    ft_show(id);
}
static void fdr_pending_all(void) { wui.fpend = 15; }
/* ---- the pads: they play the drum sounds (the first 8 on the top row, left to right, the rest wrapping to the second row);
 *      > tapped twice (>>) turns them into the drum step entry for the selected sound ---- */
static int pad_of_slot(int slot) { return slot >= 8 ? slot - 8 : slot + 8; }       /* a white key's slot (bottom row first) -> the pad, top row first */
static int acc_level(int st, int ex)            /* the velocity a step sounds at, 1..127 */
{
    int v = st & 127, a;
    if (st & DS_ACCENT) a = ui_p[P_DR_ACCENT]; else if (ex & DX_SOFT) a = ui_p[P_DR_SOFT]; else return v < 1 ? 1 : v;
    a = a >= 128 ? a - 128 : v + a;
    return a < 1 ? 1 : a > 127 ? 127 : a;
}
static void pad_flash(int green) { wui.pflash_t = fm1_ms ? fm1_ms : 1; wui.pflash_g = (uint8_t)green; wui.dirty = 1; }
static void pad_edit(int fader, int raw)        /* a held pad: fader 1 = velocity 1..127, fader 2 = probability 0..100 % (steps of 2) */
{
    wt_dpat_t *q = dpat();
    uint8_t *st = &q->st[wui.dtrack][wui.pstep];
    if (!*st) return;
    if (fader == 0) *st = (uint8_t)((*st & DS_ACCENT) | (raw < 1 ? 1 : raw));
    else dx_set(q, wui.dtrack, wui.pstep, (dx_get(q, wui.dtrack, wui.pstep) & DX_SOFT) | (((100 - raw * 100 / 127) / 2) << 1));
    wui.pheld_used = 1; wui.dirty = 1;
}
static void pad_down(int p, int vel, uint32_t b)
{
    uint32_t now = fm1_ms ? fm1_ms : 1;
    wt_dpat_t *q = dpat();
    wui.plit_t[p] = now; wui.plit_v[p] = (uint8_t)vel; wui.pdown |= (uint16_t)(1u << p);
    if (wui.navbtn >= 0 && nav_index(wui.navbtn) >= 0) { nav_jump(p); return; }
    if (b & (1u << B_NEXT)) { wui.ntap = 0; if (p < WT_DTRACKS) dpad(p, vel, 0); return; }          /* > held: this pad's sound is the one the steps are entered for */
    if (!wui.pmode) { if (p < WT_DTRACKS) dpad(p, vel, 1); return; }
    {   int i = wui.dsp * 16 + p;
        uint8_t *st;
        int ex;
        if (i >= q->len || i >= WT_DSTEPS) return;
        st = &q->st[wui.dtrack][i]; ex = dx_get(q, wui.dtrack, i);
        wui.pheld = (int8_t)p; wui.pstep = (uint8_t)i; wui.pheld_used = 0;
        if (wui.pl_pad == p && wui.pl_step == i && now - wui.pl_t < 350u) {         /* a double tap: undo the single tap, then none -> loud -> soft -> none */
            *st = wui.psave_st; ex = wui.psave_ex;
            if (!*st) { *st = 100 | DS_ACCENT; ex = 0; }
            else if (*st & DS_ACCENT) { *st &= 127; ex |= DX_SOFT; }
            else if (ex & DX_SOFT) ex &= ~DX_SOFT;
            else *st |= DS_ACCENT;
            wui.pheld_used = 1; wui.pl_pad = -1;
        } else {
            wui.psave_st = *st; wui.psave_ex = (uint8_t)ex; wui.pl_pad = (int8_t)p; wui.pl_step = (int8_t)i; wui.pl_t = now;
            if (!*st) { *st = 100; ex = 0; wui.pheld_used = 1; }
        }
        dx_set(q, wui.dtrack, i, ex);
        if (*st) wq_put(WC_DHIT, wui.dtrack, (int16_t)acc_level(*st, ex));
        wui.dirty = 1;
    }
}
static void pad_up(int p)
{
    wui.pdown &= (uint16_t)~(1u << p);
    if (wui.pmode && wui.pheld == p) {          /* a tap on a step that was on: off (unless it was edited, or was the first of a double tap) */
        if (!wui.pheld_used) { wt_dpat_t *q = dpat(); q->st[wui.dtrack][wui.pstep] = 0; dx_set(q, wui.dtrack, wui.pstep, 0); }
        wui.pheld = -1; wui.dirty = 1;
    }
}
static void p37_pads(uint32_t pk, uint32_t b)
{
    uint32_t ch = pk ^ wui.pk_prev;
    int i;
    for (i = 0; i < NKEYS; i++)
        if ((ch >> i) & 1u) {
            int sl = white_slot[i];
            if (sl < 0) continue;
            if ((pk >> i) & 1u) pad_down(pad_of_slot(sl), KEYVEL(i), b); else pad_up(pad_of_slot(sl));
        }
}
static void pad_col(uint8_t *o, int r, int g, int bl, int lvl)    /* a pad colour at a velocity: brightest at 127, dimmer below (and never quite dark) */
{
    int k = 45 + lvl * 210 / 127;
    k = k * 40 / 100;                           /* (the LEDs are bright: a good deal less than full) */
    o[0] = (uint8_t)(r * k / 255); o[1] = (uint8_t)(g * k / 255); o[2] = (uint8_t)(bl * k / 255);
}
static void p37_leds(void)                      /* the 16 pad lights: off by default; a struck pad; in step entry the steps (blue, loud accent magenta, soft accent violet) */
{
    uint8_t rgb[16][3];
    uint32_t now = fm1_ms;
    const wt_dpat_t *q = dpat();
    int p, nexth = (int)((wui.bprev >> B_NEXT) & 1u);
    for (p = 0; p < 16; p++) rgb[p][0] = rgb[p][1] = rgb[p][2] = 0;
    if (wui.pflash_t && now - wui.pflash_t < 480u) {            /* entering (red) / leaving (green) step entry: two quick flashes */
        uint32_t ph = now - wui.pflash_t;
        if (ph < 120u || (ph >= 240u && ph < 360u))
            for (p = 0; p < 16; p++) pad_col(rgb[p], wui.pflash_g ? 0 : 255, wui.pflash_g ? 255 : 0, 0, 127);
    } else if (!on_steps_page()) {
        for (p = 0; p < 16; p++) {
            if (nexth) { if (p < WT_DTRACKS) pad_col(rgb[p], 255, 150, 0, p == wui.dtrack ? 127 : 25); continue; }       /* > held: the sounds, the chosen one bright */
            if (wui.pmode) {
                int i = wui.dsp * 16 + p;
                if (i < q->len && i < WT_DSTEPS && q->st[wui.dtrack][i]) {
                    int st = q->st[wui.dtrack][i], ex = dx_get(q, wui.dtrack, i), lv = acc_level(st, ex);
                    if (st & DS_ACCENT) pad_col(rgb[p], 255, 0, 200, lv); else if (ex & DX_SOFT) pad_col(rgb[p], 130, 70, 255, lv); else pad_col(rgb[p], 0, 90, 255, lv);
                }
            } else if (((wui.pdown >> p) & 1u) || (wui.plit_t[p] && now - wui.plit_t[p] < 140u)) pad_col(rgb[p], 0, 220, 170, wui.plit_v[p]);
        }
    }
    plat_pad_leds(rgb);
}
static void p37_faders(void)
{
    int s;
    for (s = 0; s < 4; s++) {
        int raw = plat_fader(s), id = fdr_get(wui.fbank, s), cur;
        if (s < 2 && wui.pmode && wui.pheld >= 0) {   /* a pad held in step entry: fader 1 is its velocity, fader 2 its probability */
            if (raw - wui.flast[s] > 1 || wui.flast[s] - raw > 1) pad_edit(s, raw);
            wui.flast[s] = (uint8_t)raw; wui.fpend |= (uint8_t)(1u << s);
            continue;
        }
        if (!fdr_ok(id) || wui.fb_down) { wui.flast[s] = (uint8_t)raw; continue; }
        cur = ((ui_p[id] < 0 && wt_param_byp(id) ? -ui_p[id] : ui_p[id]) - pmin(id)) * 127 / (pmax(id) - pmin(id));
        if ((wui.fpend >> s) & 1u) {            /* after a bank change the fader does nothing until it reaches the value */
            if (raw - cur > 3 || cur - raw > 3) { wui.flast[s] = (uint8_t)raw; continue; }
            wui.fpend &= (uint8_t)~(1u << s);
        }
        if (raw - wui.flast[s] > 1 || wui.flast[s] - raw > 1 || (raw != wui.flast[s] && (raw == 0 || raw == 127))) {
            wui.flast[s] = (uint8_t)raw;
            param_set(id, pmin(id) + ((pmax(id) - pmin(id)) * raw + 63) / 127);
            ft_show(id);
        }
    }
}
static void p37_wheels(void)
{
    int w, raw[2];
    raw[0] = plat_wheel(0); raw[1] = plat_wheel(1);
    if (wui.wcal < 30) {                        /* the first frames: where the wheels rest */
        for (w = 0; w < 2; w++) { wui.wrest[w] = (int16_t)(wui.wcal ? (wui.wrest[w] * 3 + raw[w]) / 4 : raw[w]); wui.whi[w] = (int16_t)(wui.wrest[w] + 100); wui.wlo[w] = (int16_t)(wui.wrest[w] - 100); }
        wui.wcal++;
        return;
    }
    for (w = 0; w < 2; w++) { if (raw[w] > wui.whi[w]) wui.whi[w] = (int16_t)raw[w]; if (raw[w] < wui.wlo[w]) wui.wlo[w] = (int16_t)raw[w]; }
    {   int dev = raw[0] - wui.wrest[0], rng = dev > 0 ? wui.whi[0] - wui.wrest[0] : wui.wrest[0] - wui.wlo[0], bend;
        if (dev < 8 && dev > -8) dev = 0;
        bend = dev * 8191 / rng;
        bend = bend < -8192 ? -8192 : bend > 8191 ? 8191 : bend;
        if (bend - wui.bend_sent > 40 || wui.bend_sent - bend > 40 || (bend == 0 && wui.bend_sent != 0)) { wui.bend_sent = (int16_t)bend; wq_put(WC_BEND, 0, (int16_t)bend); }
    }
    {   int dev = raw[1] - wui.wrest[1], a, rng, m;
        a = dev < 0 ? -dev : dev;
        rng = wui.whi[1] - wui.wrest[1]; if (wui.wrest[1] - wui.wlo[1] > rng) rng = wui.wrest[1] - wui.wlo[1];
        m = a < 8 ? 0 : a * 127 / rng;
        m = m > 127 ? 127 : m;
        if (m != wui.mod_sent) { wui.mod_sent = (int16_t)m; wq_put(WC_MOD, 0, (int16_t)m); }
    }
}
#endif

#if WT_W2
/* ---- the WT-2 sequencer's modes on the STEPS page (rc10): GRID, STEP EDIT, STEP ENTRY, ACCENT ----
 * GRID: the white keys are the steps (tap on / off, hold + K1-K4 / ENV / LFO / SAVE), the black keys pick the pattern, SELECT opens STEP EDIT.
 * STEP EDIT (EDIT): a cursor that never changes a step by itself; a key replaces its note (keys within 50 ms: a chord of up to 4),
 *   K1 NOTE K2 VEL K3 GATE K4 COND (chance 5..100 %, then the trig conditions 101..180); a SEL tap flips to K1 LEN K2 SLIDE K3 TIE.
 * STEP ENTRY (REC while stopped): a key writes at the cursor and the cursor moves on by INC; OCT- rest, OCT+ tie.
 * ACCENT (SEL+SEQ): the white keys toggle accents; the keys' lights blink on the accented steps. */
enum { SM_GRID, SM_EDIT, SM_ENTRY, SM_ACCENT };
static const uint8_t E_INC[4] = {1, 2, 4, 8};
#define SEQ_CHORD_MS 50u
static void fmt2(char *b, int v) { b[0] = (char)('0' + (v / 10) % 10); b[1] = (char)('0' + v % 10); b[2] = 0; }
static int seq_len(void) { int L = cur_pat()->len; return L < 1 ? 1 : L > WT_NSTEP ? WT_NSTEP : L; }
static int seq_cur(void) { int L = seq_len(); return wui.cur < 0 ? 0 : wui.cur >= L ? L - 1 : wui.cur; }
static int seq_page_first(void) { int s = wui.sp * 16, L = seq_len(); return s >= L ? L - 1 : s; }
static void seq_follow(void) { wui.sp = (uint8_t)(seq_cur() / 16); }      /* the page follows the cursor */
static void seq_mode(int m, int at)
{
    wui.smode = (uint8_t)m; wui.held = -1; wui.ch_step = -1; wui.ch_n = 0;
    if (m == SM_EDIT) wui.kpage = 0;
    if (at >= 0) { wui.cur = (int8_t)at; wui.cur = (int8_t)seq_cur(); seq_follow(); }
    wui.toast_t = 0; wui.dirty = 1;
}
static void seq_advance(int from) { int L = seq_len(); wui.cur = (int8_t)((from + E_INC[wui.e_inc & 3]) % L); seq_follow(); }
/* STEP EDIT / ENTRY: key i went down. A new note at the cursor, or the next note of the chord whose first key went down < 50 ms ago */
static void seq_key(int i)
{
    wt_pat_t *q = cur_pat();
    int n = ui_snap(53 + wui.oct * 12 + i), k;
    wt_step_t *st;
    if (wui.ch_step >= 0 && fm1_ms - wui.ch_t <= SEQ_CHORD_MS) {          /* (a fifth key of a chord only sounds) */
        st = &q->step[wui.ch_step % WT_NSTEP];
        for (k = 0; k < wui.ch_n; k++) if (st->note[k] == n) break;
        if (k == wui.ch_n && wui.ch_n < 4) st->note[wui.ch_n++] = (uint8_t)n;
    } else {
        int at = seq_cur();
        st = &q->step[at];
        if (wui.smode == SM_ENTRY) {                    /* entry writes a fresh step with the entry settings */
            st->vel = (uint8_t)(wui.e_vel ? wui.e_vel : KEYVEL(i)); st->gate = wui.e_gate; st->prob = 100;
            st->flags = (uint8_t)(SF_ON | ((wui.e_len - 1) << 4));
        } else if (!st->note[0]) {                      /* STEP EDIT on an empty (or tied) step: the note, and the step on */
            st->flags = (uint8_t)((st->flags | SF_ON) & ~SF_TIE);
            if (!st->vel) st->vel = 100;
            if (st->gate < 5) st->gate = 60;
            if (st->prob < 5) st->prob = 100;
        }                                               /* otherwise velocity, gate, condition and flags are kept */
        st->note[0] = (uint8_t)n; st->note[1] = st->note[2] = st->note[3] = 0;
        wui.ch_step = (int8_t)at; wui.ch_t = fm1_ms ? fm1_ms : 1; wui.ch_n = 1;
        if (wui.smode == SM_ENTRY) seq_advance(at);
    }
    wui.last_note = (uint8_t)n;
    if (wui.keynote[i]) wq_put(WC_OFF, wui.keynote[i], 0);
    wq_put(WC_ON, (uint8_t)n, st->vel); wui.keynote[i] = (uint8_t)n;   /* the note sounds while the key is down */
    wui.dirty = 1;
}
static void seq_rest_tie(int tie)                   /* STEP ENTRY: OCT- a rest (the step off), OCT+ a tie (the note before holds through it) */
{
    wt_pat_t *q = cur_pat();
    int at = seq_cur(), k;
    wt_step_t *st = &q->step[at];
    if (tie) {
        uint8_t v = 100;
        for (k = at - 1; k >= 0 && k >= at - 16; k--) if (q->step[k].note[0] && (q->step[k].flags & SF_ON)) { v = q->step[k].vel; break; }
        for (k = 0; k < 4; k++) st->note[k] = 0;
        st->vel = v; st->gate = wui.e_gate; st->prob = 100; st->flags = SF_ON | SF_TIE;
    } else st->flags &= (uint8_t)~(SF_ON | SF_TIE);
    wui.ch_step = -1;
    seq_advance(at);
    wui.dirty = 1;
}
static void seq_accent(int slot)                    /* ACCENT: a white key toggles its step's accent; an empty step ignores it */
{
    int i = wui.sp * 16 + slot;
    wt_step_t *st;
    if (i >= seq_len() || i >= WT_NSTEP) return;
    st = &cur_pat()->step[i];
    if (!st->note[0]) return;
    st->flags ^= SF_ACCENT; wui.dirty = 1;
}
static int cond_step(int v, int dir)                /* COND: 5..100 % chance in steps of 5, then past 100 the trig conditions 101..180 one by one */
{
    if (dir > 0) return v >= 180 ? 180 : v >= 100 ? v + 1 : v + 5 > 100 ? 100 : v + 5;
    return v > 101 ? v - 1 : v == 101 ? 100 : v - 5 < 5 ? 5 : v - 5;
}
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
/* rc18 (card #1408): the MOD MATRIX page. K1 moves the cursor through the eight slots; K2 / K3 / K4 are that slot's source,
 * destination and amount (1 % a detent, 2 % fast): the same parameters the MOD 1-8 pages and the GOES TO pages write */
static void matrix_knob(int k, int32_t d)
{
    int r = wui.mx_row & 7, id, v;
    if (wui.sel_down) wui.sel_used = 1;
    wui.dirty = 1;
    if (k == 0) { wui.mx_row = (uint8_t)clampi(r + (d > 0 ? 1 : -1), 0, 7); return; }
    id = P_MX(r, k - 1);
    if (k == 3) { if (d > 1 || d < -1) d *= 2; v = ui_p[id] + (int)d * 10; }
    else v = ui_p[id] + (int)(d > 64 ? 64 : d < -64 ? -64 : d);      /* a source or destination a detent */
    v = clampi(v, pmin(id), pmax(id));
    if (v == ui_p[id]) return;
    ui_p[id] = (int16_t)v;
    wq_put(WC_PARAM, (uint8_t)id, (int16_t)v);
}
/* STEP EDIT 2/2 K4 (rc12): SEL+K4 picks the parameter; K4 records its lock on the cursor step, about 1 % of the range a detent.
 * OFF (no lock) sits below the bottom of the range: turned right from OFF the lock starts from the sound's own value, turned
 * below the bottom it is OFF again (removed), and left from OFF does nothing. A step needs a note to take a lock */
static void seq_lock_edit(int ls, int dir, int cnt)   /* the lock of parameter LKP[ls] on the cursor step */
{
    int p = synth.seq.cur % WT_NPAT, at = seq_cur(), id, i, lo, hi, stp, v;
    id = lkp_id[ls % NLKP];
    if (id < 0) return;
    if (!cur_pat()->step[at].note[0]) { ui_toast("LOCK NEEDS A NOTE", "PLAY A KEY FIRST"); return; }
    lo = pmin(id); hi = pmax(id); stp = (hi - lo) / 100; if (stp < 1) stp = 1;
    i = lk_find(p, at, id);
    if (i < 0) { if (dir < 0) return; v = clampi(clampi(ui_p[id], lo, hi) + dir * cnt * stp, lo, hi); }
    else {
        v = ui_lk[p][i].value + dir * cnt * stp;
        if (v < lo) { lk_del(p, i); return; }
        v = clampi(v, lo, hi);
    }
    if (lk_set(p, at, id, v)) ui_toast("LOCKS FULL", "CLEAR SOME FIRST");
}
static void seq_lock_knob(int sel, int dir, int cnt)
{
    if (sel) {
        wui.lk_sel = (uint8_t)clampi(wui.lk_sel + dir * cnt, 0, NLKP - 1);
        ui_toast("LOCK PARAMETER", LKP[wui.lk_sel].label);
        return;
    }
    seq_lock_edit(wui.lk_sel, dir, cnt);
}
/* rc18 (card #1406): STEP EDIT has three knob pages, turned with OCT- / OCT+ (a SEL tap still steps on):
 *   1/3 NOTE VEL GATE COND   2/3 NOTE LEN SLIDE TIE LOCK   3/3 this step's own CUTOFF, RESONANCE, DRIVE and A WT POS.
 * Page 3's knobs are parameter locks (rc12) of four fixed parameters: "--" is no lock (the sound's own value), turning right
 * records one from the sound's value, turning below the bottom removes it. KP3[k] is the LKP row of knob k. */
#define SEQ_KPAGES 3
static const uint8_t KP3[4] = {0, 1, 2, 3};          /* F_CUTOFF, F_RESO, F_DRIVE, A_WTPOS in LKP */
static const char *const KP3_LABEL[4] = {"CUTOFF", "RESO", "DRIVE", "WT POS"};
/* rc18 (card #1406): SEL + ALGORITHM on the sequencer moves every step of the pattern one place later (dir 1) or earlier
 * (dir -1), around the pattern's length; a step's parameter locks go with it. Steps past the length stay where they are. */
static void seq_shift(int dir)
{
    wt_pat_t *q = cur_pat();
    int L = seq_len(), i;
    wt_step_t t;
    int8_t src[WT_NSTEP];
    if (L < 2) return;
#if WT_W2
    if (PAGES[wui.page].kind != K_SCULPT) se_begin(-1);
#endif
    if (dir > 0) { t = q->step[L - 1]; for (i = L - 1; i > 0; i--) q->step[i] = q->step[i - 1]; q->step[0] = t; }
    else { t = q->step[0]; for (i = 0; i < L - 1; i++) q->step[i] = q->step[i + 1]; q->step[L - 1] = t; }
    for (i = 0; i < WT_NSTEP; i++) src[i] = (int8_t)(i < L ? (i - dir + L) % L : i);
    lk_remap(lk_pat_of(q), src, WT_NSTEP);
    wui.ch_step = -1; wui.held = -1; wui.dirty = 1;
}
#include "wt_seqedit.c"
#if WT_W2
/* rc41: UI Mirror. Pack 22 7-bit payload bytes from the live UI. No libc beyond memcpy/memcmp.
 * Knob values are signed 14-bit two's complement in [-8192, 8191], so Octave -3 / Semitone -12 / Pan -100 survive. */
static int mir_s14(int v) { return v < -8192 ? -8192 : v > 8191 ? 8191 : v; }
static void mir_wr14(uint8_t *o, int v)
{
    uint16_t u = ((uint16_t)mir_s14(v)) & 0x3FFF;
    o[0] = (uint8_t)((u >> 7) & 0x7F);
    o[1] = (uint8_t)(u & 0x7F);
}
static int mir_knob(int k)
{
    int id, v = 0;
    const wt_pat_t *q = cur_pat();
    if (PAGES[wui.page].kind == K_STEPS && !wui.smode) {
        if (k == 0) v = q->len;
        else if (k == 1) v = q->rate;
        else if (k == 2) v = ui_p[P_BPM];
        else v = wui.metro_on;
    } else if (PAGES[wui.page].kind == K_GEN) {
        if (wui.sel_down || wui.seq_arm) {
            if (k == 0) v = se_oct; else if (k == 1) v = se_span; else if (k == 2) v = se_dens; else v = se_mode;
        } else {
            if (k == 0) v = se_root; else if (k == 1) v = se_scale; else if (k == 2) v = se_rhy; else v = 0;
        }
    } else if (PAGES[wui.page].kind == K_SCULPT) {
        if (wui.sel_down || wui.seq_arm) {
            if (k == 0) v = se_scope; else if (k == 1) v = se_srhy; else if (k == 2) v = q->swing; else v = 0;
        } else {
            if (k == 0) v = se_notes_n; else if (k == 1) v = se_slide_n; else if (k == 2) v = se_sust_n; else v = se_acc_n;
        }
    } else if (PAGES[wui.page].kind == K_METRO) {
        if (k == 0) v = wui.metro_on; else if (k == 1) v = wui.metro_volume; else if (k == 2) v = wui.metro_countin; else v = 0;
    } else if (PAGES[wui.page].kind == K_MATRIX) {
        v = wui.mx_row;
    } else if (PAGES[wui.page].kind == K_BATT) {
        v = k == 0 ? wui.batt_thr : 0;
    } else if (PAGES[wui.page].kind == K_CHORD) {
        if (k == 0) v = synth.chord.mode;
        else if (k == 1) v = synth.chord.inv;
        else if (k == 2) v = synth.chord.strum;
        else v = synth.chord.ext;
    } else {
        id = pid[wui.page][k];
        if (id >= 0) v = ui_p[id];
    }
    return mir_s14(v);
}
static void mir_fill(uint8_t *p)
{
    const wt_pat_t *q = cur_pat();
    int bpm = ui_p[P_BPM], step, len, ta, tb, flags = 0, sub = 0, ov = 0, ovv = 0, i;
    if (bpm < 0) bpm = 0;
    len = q->len; if (len < 1) len = 1; if (len > 64) len = 64;
    if (synth.seq.run) {
        step = synth.seq.pos;
        if (step < 0) step = 0;
        if (step > 63) step = 63;
    } else step = 127;
    ta = ui_p[P_OSC(0, O_TABLE)]; if (ta < 0) ta = 0; if (ta > 63) ta = 63;
    tb = ui_p[P_OSC(1, O_TABLE)]; if (tb < 0) tb = 0; if (tb > 63) tb = 63;
    if (wui.sel_down) flags |= 1;
    if ((wui.bprev >> B_EDIT) & 1u) flags |= 2;
    if (synth.seq.run) flags |= 4;
    if (tl.open || sp.open || jl_shown() || wui.popup || wui.navbtn >= 0 || wui.armed) flags |= 8;
    if (safe_mode) flags |= 16;
    if (PAGES[wui.page].kind == K_STEPS) sub = wui.smode == SM_EDIT || wui.smode == SM_ENTRY ? (wui.cur < 0 ? 0 : wui.cur) : wui.smode;
    else if (PAGES[wui.page].kind == K_MATRIX) sub = wui.mx_row;
    else if (PAGES[wui.page].btn == B_SAVE) sub = wui.slot;
    if (tl.open) { ov = 1; ovv = ui_p[P_OSC(tl.osc, O_TABLE)]; }
    else if (jl_shown()) { ov = 2; ovv = wui.jl_r < 0 ? 0 : wui.jl_r; }
    else if (sp.open) { ov = 3; ovv = sp.at; }
    else if (wui.popup == 1) ov = 4;
    else if (wui.popup == 2) ov = 5;
    else if (wui.armed) ov = 6;
    else if (wui.navbtn >= 0) { ov = 7; ovv = (uint8_t)wui.navbtn; }
    if (ovv < 0) ovv = 0;
    if (ovv > 127) ovv = 127;
    p[0] = 1;
    p[1] = (uint8_t)(wui.page < 0 ? 0 : wui.page > 127 ? 127 : wui.page);
    p[2] = (uint8_t)(sub < 0 ? 0 : sub > 127 ? 127 : sub);
    p[3] = (uint8_t)flags;
    p[4] = (uint8_t)(wui.patch < 0 ? 0 : wui.patch > 127 ? 127 : wui.patch);
    p[5] = (uint8_t)((bpm >> 7) & 127);
    p[6] = (uint8_t)(bpm & 127);
    p[7] = (uint8_t)step;
    p[8] = (uint8_t)len;
    p[9] = (uint8_t)((wui.smode & 3) | (wui.rec ? 4 : 0) | (wui.metro_on ? 8 : 0) | ((q->rate & 3) << 4) | ((q->dir & 1) << 6));
    for (i = 0; i < 4; i++) mir_wr14(p + 10 + 2 * i, mir_knob(i));
    p[18] = (uint8_t)ov;
    p[19] = (uint8_t)ovv;
    p[20] = (uint8_t)ta;
    p[21] = (uint8_t)tb;
}
static uint32_t wui_mirror_emit(uint8_t *o)
{
    uint32_t m = 0;
    o[m++] = 0xF0; o[m++] = 0x7D; o[m++] = 'W'; o[m++] = 'T'; o[m++] = 0x28;
    mir_fill(o + m);
    memcpy(mir_last, o + m, 22);
    m += 22;
    o[m++] = 0xF7;
    mir_t = fm1_ms ? fm1_ms : 1;
    return m;
}
static uint32_t wui_mirror_poll(uint8_t *o)
{
    uint8_t st[22];
    if (!mir_on) return 0;
    mir_fill(st);
    if (!memcmp(st, mir_last, 22)) return 0;
    if (mir_t && fm1_ms - mir_t < 40u) return 0;
    return wui_mirror_emit(o);
}
#endif
static void seq_knob(int k, int32_t d)
{
    wt_pat_t *q = cur_pat();
    int dir = d > 0 ? 1 : -1, cnt = (int)(d > 0 ? d : -d), sel = (int)((wui.bprev >> B_SEL) & 1u), v, j;
    wt_step_t *st;
    if (cnt > 64) cnt = 64;
    if (wui.seq_arm) wui.seq_used = 1;
    wui.dirty = 1;
    if (wui.smode == SM_ACCENT) {                   /* K1: the accent amount (the patch's ACCENT, shown as %) */
        if (k == 0) {
            v = clampi(ui_p[P_ACCENT] + dir * cnt * 10, 0, 1000);
            if (v != ui_p[P_ACCENT]) { ui_p[P_ACCENT] = (int16_t)v; wq_put(WC_PARAM, P_ACCENT, (int16_t)v); }
        }
        return;
    }
    if (wui.smode == SM_ENTRY) {                    /* what the next notes are written with */
        if (k == 0) wui.e_vel = (uint8_t)clampi(wui.e_vel + dir * cnt * (cnt > 1 ? 4 : 1), 0, 127);     /* 0 = PLAY: the key's velocity */
        else if (k == 1) wui.e_gate = (uint8_t)clampi(wui.e_gate + dir * cnt * 5, 5, 100);
        else if (k == 2) wui.e_len = (uint8_t)clampi(wui.e_len + dir * cnt, 1, 16);
        else wui.e_inc = (uint8_t)clampi(wui.e_inc + dir * cnt, 0, 3);
        return;
    }
    st = &q->step[seq_cur()];
    if (wui.kpage == 0) {
        if (k == 2 && sel) { st->flags = (uint8_t)(dir > 0 ? st->flags | SF_SLIDE : st->flags & ~SF_SLIDE); return; }   /* SEL+K3: slide on / off */
        if (k == 0) {                               /* NOTE: the step moves (a chord moves with it); in scale mode a detent is the next scale note */
            if (!st->note[0]) {
                st->note[0] = (uint8_t)ui_snap(wui.last_note); st->note[1] = st->note[2] = st->note[3] = 0;
                st->flags = (uint8_t)((st->flags | SF_ON) & ~SF_TIE);
                if (!st->vel) st->vel = 100;
                if (st->gate < 5) st->gate = 60;
                if (st->prob < 5) st->prob = 100;
            } else {
                int n0 = st->note[0], n = n0, lo = 127, hi = 1, c2 = cnt, delta;
                for (j = 0; j < 4; j++) if (st->note[j]) { if (st->note[j] < lo) lo = st->note[j]; if (st->note[j] > hi) hi = st->note[j]; }
                while (c2--) n = ui_p[P_SCALE] ? wt_scale_step(ui_p[P_SCALE], ui_p[P_ROOT], n, dir) : n + dir;
                delta = n - n0;
                if (lo + delta < 1) delta = 1 - lo;
                if (hi + delta > 127) delta = 127 - hi;
                for (j = 0; j < 4; j++) if (st->note[j]) st->note[j] = (uint8_t)(st->note[j] + delta);
            }
            wui.last_note = st->note[0];
            wq_put(WC_ON, st->note[0], st->vel); wq_put(WC_OFF, st->note[0], 0);       /* a blip to hear it */
        } else if (k == 1) st->vel = (uint8_t)clampi(st->vel + dir * cnt * (cnt > 1 ? 2 : 1), 1, 127);
        else if (k == 2) st->gate = (uint8_t)clampi(st->gate + dir * cnt * 5, 5, 100);
        else { v = st->prob < 5 ? 5 : st->prob > 180 ? 180 : st->prob; for (j = 0; j < cnt; j++) v = cond_step(v, dir); st->prob = (uint8_t)v; }
    } else if (wui.kpage == 1) {
        if (k == 0) { v = clampi(((st->flags >> 4) & 15) + 1 + dir * cnt, 1, 16); st->flags = (uint8_t)((st->flags & 15) | ((v - 1) << 4)); }
        else if (k == 1) st->flags = (uint8_t)(dir > 0 ? st->flags | SF_SLIDE : st->flags & ~SF_SLIDE);
        else if (k == 2) st->flags = (uint8_t)(dir > 0 ? st->flags | SF_TIE | SF_ON : st->flags & ~SF_TIE);
        else seq_lock_knob(sel, dir, cnt);      /* K4 LOCK (rc12) */
    } else seq_lock_edit(KP3[k & 3], dir, cnt); /* rc18, page 3/3: this step's CUTOFF, RESONANCE, DRIVE, A WT POS */
}
static void seq_select(int32_t d)                   /* SELECT on the sequencer: STEP EDIT from GRID, ACCENT step pages, or the cursor (STEP EDIT, ENTRY) */
{
    int dir = d > 0 ? 1 : -1, cnt = (int)(d > 0 ? d : -d), L = seq_len();
    if (wui.seq_arm) wui.seq_used = 1;
    if (cnt > 64) cnt = 64;
    if (wui.smode == SM_GRID && !wui.rec) {         /* rc13 (card 973): the first SELECT detent on the grid opens STEP EDIT on the page's first step (it only selects) */
        seq_mode(SM_EDIT, seq_page_first());
        return;
    }
    if (wui.smode == SM_EDIT || wui.smode == SM_ENTRY) {
        int c = seq_cur() + dir * cnt;
        c = wui.smode == SM_ENTRY ? ((c % L) + L) % L : clampi(c, 0, L - 1);     /* entry wraps as its cursor does */
        wui.cur = (int8_t)c; seq_follow(); wui.ch_step = -1;
    } else wui.sp = (uint8_t)clampi(wui.sp + dir, 0, (L - 1) / 16);
    wui.held = -1; wui.dirty = 1;
}
static void seq_leds(uint32_t *kl, uint32_t *kd)    /* the keys' lights in STEP EDIT / ENTRY (cursor bright, notes dim) and ACCENT (accents blink at 2 Hz, notes dim) */
{
    const wt_pat_t *q = cur_pat();
    int j, L = seq_len(), c = seq_cur(), blink = ((fm1_ms / 250u) & 1u) == 0;
    *kl = 0; *kd = 0;
    for (j = 0; j < 16; j++) {
        int si = wui.sp * 16 + j;
        const wt_step_t *st = &q->step[si % WT_NSTEP];
        int has = si < L && (st->note[0] || (st->flags & (SF_ON | SF_TIE)) == (SF_ON | SF_TIE));
        uint32_t bit = 1u << slot_key[j];
        if (wui.smode == SM_ACCENT) { if (has && st->note[0] && (st->flags & SF_ACCENT)) { if (blink) *kl |= bit; } else if (has) *kd |= bit; }
        else if (si == c) *kl |= bit;
        else if (has) *kd |= bit;
    }
}
#endif

static void wui_input(void)
{
    uint32_t k = plat_keys(), diff = k ^ wui.keys, i, b = plat_buttons(), edge = b & ~wui.bprev, rel = wui.bprev & ~b;
    if (wui.splash) {                           /* the landing screen: any new button or key ends it (and is used up), or about 3.5 s */
        if (!wui.splash_t) wui.splash_t = fm1_ms ? fm1_ms : 1;
        if (edge || (k & ~wui.keys) || fm1_ms - wui.splash_t >= 3500u) { wui.splash = 0; wui.dirty = 1; }
        wui.bprev = b; wui.keys = k;
        return;
    }
    int32_t d;
#if WT_W2
    {   int steps0 = on_steps_page();
        if ((b & (1u << B_SEL)) && (edge & (1u << B_REC))) {        /* SEL+REC: in STEP EDIT it clears the cursor step (the only destructive key there); nothing elsewhere */
            if (steps0 && wui.smode == SM_EDIT && !wui.popup) {
                wt_step_t *st = &cur_pat()->step[seq_cur()];
                int j, lp = synth.seq.cur % WT_NPAT;
                if (wui.kpage) {                                    /* rc12, page 2/2: the step's locks only, the note stays */
                    char sb[12];
                    str_cpy(sb, "STEP ", 12); fmt_int(sb + 5, seq_cur() + 1);
                    if (lk_clear_step(lp, seq_cur())) ui_toast("LOCKS CLEARED", sb); else ui_toast("NO LOCKS", sb);
                } else {
                    for (j = 0; j < 4; j++) st->note[j] = 0;
                    st->flags = 0; st->vel = 100; st->gate = 60; st->prob = 100; wui.ch_step = -1;
                    lk_clear_step(lp, seq_cur());                   /* (rc12: and its locks) */
                }
                wui.dirty = 1;
            }
            wui.seq_used = 1; wui.sel_used = 1;
            edge &= ~(1u << B_REC);
        }
        if ((b & (1u << B_SEL)) && (edge & (1u << B_SEQ)) && steps0 && !wui.popup) {      /* SEL+SEQ on the sequencer: ACCENT, and back to GRID */
            seq_mode(wui.smode == SM_ACCENT ? SM_GRID : SM_ACCENT, -1);
            wui.navbtn = -1; wui.seq_used = 1; wui.sel_used = 1;
            edge &= ~((1u << B_SEQ) | (1u << B_SEL));
        }
        if ((b & (1u << B_SEL)) && on_seq_page() && !wui.popup) {
            if (edge & (1u << B_FX)) {          /* SEL+FX: SCULPT, repeat to STEPS */
                int pg = title_page(on_sculpt_page() ? "STEPS" : "SCULPT");
                if (pg >= 0) { wui.page = (int8_t)pg; wui.held = -1; wui.dirty = 1; }
                wui.seq_used = 1; wui.sel_used = 1;
                edge &= ~((1u << B_FX) | (1u << B_SEL));
            }
            if (edge & (1u << B_LFO)) {         /* SEL+LFO: GENERATE, repeat to STEPS */
                int pg = title_page(on_gen_page() ? "STEPS" : "GENERATE");
                if (pg >= 0) { wui.page = (int8_t)pg; wui.held = -1; wui.dirty = 1; }
                wui.seq_used = 1; wui.sel_used = 1;
                edge &= ~((1u << B_LFO) | (1u << B_SEL));
            }
            if (edge & (1u << B_SAVE)) {        /* SEL+SAVE: undo, from any sequencer page */
                se_undo();
                wui.seq_used = 1; wui.sel_used = 1;
                edge &= ~((1u << B_SAVE) | (1u << B_SEL));
            }
        }
    }
    if ((b & (1u << B_SEL)) && (edge & (1u << B_SEQ))) {
        wui.popup = wui.popup == 1 ? 0 : 1;
        wui.navbtn = -1; wui.sel_used = 1; wui.toast_t = 0; wui.dirty = 1;
        edge &= ~((1u << B_SEQ) | (1u << B_SEL));
    } else if ((b & (1u << B_SEL)) && (edge & (1u << B_PLAY))) {
        wui.popup = wui.popup == 2 ? 0 : 2;
        wui.navbtn = -1; wui.sel_used = 1; wui.toast_t = 0; wui.play_t = 0; wui.dirty = 1;
        edge &= ~((1u << B_PLAY) | (1u << B_SEL));
    } else if (wui.popup && (edge & (1u << B_SEQ))) {
        wui.popup = 0; wui.dirty = 1; edge &= ~(1u << B_SEQ);
    }
    if (wui.popup) {                       /* a modal owns knobs and keys: never edit the page below */
        int j;
        for (j = 0; j < 4; j++) { d = plat_enc(EN_K1 + j); if (d) wui_knob(j, d); }
        (void)plat_enc(EN_SELECT); (void)plat_enc(EN_ALGO); (void)plat_enc(EN_PRESET);
        for (j = 0; j < NKEYS; j++) if (!((k >> j) & 1u) && wui.keynote[j]) { wq_put(WC_OFF, wui.keynote[j], 0); wui.keynote[j] = 0; }
        for (j = 0; j < NKEYS; j++) if ((diff & ~k) & (1u << j)) {
            if (wui.recst[j] || wui.rpk == j) rec_release(j);
        }
        wui.keys = k; wui.bprev = b; wui.sel_down = (b >> B_SEL) & 1u; wui.navbtn = -1;
#if WT_W2
        wui.jl = 0;                            /* rc17: and no jump list under it */
#endif
        wui.seq_arm = 0; wui.seq_used = 0;     /* a modal consumes Sel release too: never leave shift armed */
        goto ui_leds;
    }
#endif
#if WT_NODRUMS
    int steps = on_steps_page(), stepkeys = steps && !wui.rec, dpg = on_dsteps();
#else
    int steps = on_steps_page(), stepkeys = steps && !wui.rec, dpg = on_dsteps(), dany = on_drum_page();
#endif
#if WT_LFOSHAPES
    int lfoed = on_lfoed();
#endif
#if WT_P37
    {   int32_t ev;                             /* the keybed's outer keys (C3 .. E3, G#5 .. C6): plain notes, with their velocity */
        while ((ev = plat_extkey_take()) >= 0) {
            int key = (int)(ev >> 8) % 37, vel = (int)(ev & 255);
            if (vel) {
                int n = 48 + key + wui.oct * 12;
                n = n < 0 ? 0 : n > 127 ? 127 : n;
                if (wui.extnote[key]) wq_put(WC_OFF, wui.extnote[key], 0);
                wui.extnote[key] = (uint8_t)n; wui.lastvel = (uint8_t)vel;
                wq_put(WC_ON, (uint8_t)n, (int16_t)vel);
            } else if (wui.extnote[key]) { wq_put(WC_OFF, wui.extnote[key], 0); wui.extnote[key] = 0; }
        }
        p37_wheels();
        p37_faders();
    }
#endif
#if WT_P37
    {   uint32_t pk = plat_pads();              /* the pads play the drum sounds / enter drum steps; only on the synth's STEPS page do they stay white keys */
        if (!steps) { p37_pads(pk, b); k &= ~(pk | wui.pk_prev); }
        wui.pk_prev = pk;
        diff = k ^ wui.keys;
    }
#endif
    for (i = 0; i < NKEYS; i++)
        if ((diff >> i) & 1u) {
            int down = (k >> i) & 1u;
            if (!down) {                            /* a key let go: whatever it started ends, on whatever page it is now (a note must never be left sounding) */
                if (wui.keynote[i]) { wq_put(WC_OFF, wui.keynote[i], 0); wui.keynote[i] = 0; }
                if (wui.recst[i] || wui.rpk == (int)i) rec_release((int)i);
            }
#if WT_W2
            if (wui.jl && white_slot[i] >= 0) { if (down) jl_key(white_slot[i]); continue; }     /* rc17: a jump list open: the white keys are its rows */
#endif
            if (down && wui.navbtn >= 0 && white_slot[i] >= 0 && nav_index(wui.navbtn) >= 0) { nav_jump(white_slot[i]); continue; }       /* a page button held: this key is a shortcut to one of its pages */
#if WT_W2
            if (steps && wui.smode != SM_GRID && !wui.rec) {        /* STEP EDIT / ENTRY: any key is a note at the cursor; ACCENT: a white key toggles its step's accent */
                if (down && wui.seq_arm) wui.seq_used = 1;
                if (down && wui.navbtn >= 0 && nav_index(wui.navbtn) >= 0) continue;      /* a held page button wins */
                if (down) { if (wui.smode == SM_ACCENT) { if (white_slot[i] >= 0) seq_accent(white_slot[i]); } else seq_key((int)i); }
                continue;
            }
#endif
#if !WT_P37
#if WT_LFOSHAPES
            if (lfoed && black_slot[i] >= 0) { if (down) lfoed_key(black_slot[i]); continue; }
#endif
#if !WT_NODRUMS
            if (dany && black_slot[i] >= 0) { if (down) dpad(black_slot[i], 100, 1); continue; }              /* on the drum pages the black keys are the pads */
#endif
#endif
#if !WT_P37 && !WT_NODRUMS                      /* (the P37's pads are the steps; its keybed plays the synth) */
            if (dpg && white_slot[i] >= 0) { if (down) dstep_press(white_slot[i], b); else if (wui.dheld == wui.dsp * 16 + white_slot[i]) dstep_release(); continue; }
#endif
#if WT_W2
            if (on_tools_page() && black_slot[i] >= 0) { if (down) se_black(black_slot[i]); continue; }
            if (on_sculpt_page() && white_slot[i] >= 0) { if (down) se_white(white_slot[i], (b & (1u << B_SEL)) != 0); continue; }
#endif
            if (stepkeys && wui.held >= 0 && down && (white_slot[i] < 0 || wui.sp * 16 + white_slot[i] != wui.held)) {
                /* a step is held and another key goes down: that key's pitch is the step's note (it sounds, so you hear what you set) */
                wt_step_t *hs = &cur_pat()->step[wui.held];
                int n = ui_snap(53 + wui.oct * 12 + (int)i);
                hs->note[0] = (uint8_t)n; hs->flags |= SF_ON; wui.last_note = (uint8_t)n; wui.held_used = 1; wui.dirty = 1;
                wq_put(WC_ON, (uint8_t)n, hs->vel); wui.keynote[i] = (uint8_t)n;
            } else if (stepkeys) {                  /* on the STEPS page the keys are the steps (white) and the patterns (black) */
                if (white_slot[i] >= 0) { if (down) step_press(white_slot[i], b); else if (wui.held == wui.sp * 16 + white_slot[i]) step_release(); }
                else if (down && black_slot[i] >= 0 && black_slot[i] < WT_NPAT && wui.held < 0) { wq_put(WC_QUEUE, (uint8_t)black_slot[i], 0); wui.sp = 0; wui.dirty = 1; }
            } else if (down) {
                int n = 53 + wui.oct * 12 + (int)i;
                if (n < 0) n = 0;
                if (n > 127) n = 127;
                wui.keynote[i] = (uint8_t)n;
                wq_put(WC_ON, (uint8_t)n, KEYVEL((int)i));
                if (wui.rec && !synth.metro.counting) record_note(ui_snap(n), (int)i);
            }
        }
    wui.keys = k;
#if WT_W2
    if (steps && (wui.smode == SM_ENTRY || wui.smode == SM_EDIT) && (edge & ((1u << B_OCTUP) | (1u << B_OCTDN)))) {
        /* STEP ENTRY: OCT- rest, OCT+ tie. STEP EDIT (rc18, card #1406): OCT- / OCT+ turn the knob pages 1/3 .. 3/3, around.
         * SEL+OCT is the keyboard octave in both. */
        int up = (int)((edge >> B_OCTUP) & 1u);
        if (b & (1u << B_SEL)) { wui.oct = (int8_t)clampi(wui.oct + (up ? 1 : -1), -3, 3); wui.seq_used = 1; wui.dirty = 1; }
        else if (wui.smode == SM_ENTRY) seq_rest_tie(up);
        else { wui.kpage = (uint8_t)((wui.kpage + (up ? 1 : SEQ_KPAGES - 1)) % SEQ_KPAGES); wui.toast_t = 0; wui.dirty = 1; }
        edge &= ~((1u << B_OCTUP) | (1u << B_OCTDN));
    }
    /* On a sequence page, SEL is the shift for Octave: previous / next pattern. SEL alone does nothing.
     * Octave by itself is unchanged (the step grid, a held step's note, or the keyboard octave). */
    if ((edge & (1u << B_SEL)) && PAGES[wui.page].btn == B_SEQ) {
        wui.seq_arm = 1; wui.seq_used = 0;
        edge &= ~(1u << B_SEL);
    }
    if (wui.seq_arm && PAGES[wui.page].btn == B_SEQ && (edge & ((1u << B_OCTUP) | (1u << B_OCTDN)))) {
        int dir = (edge & (1u << B_OCTUP)) && (edge & (1u << B_OCTDN)) ? 0 : (edge & (1u << B_OCTUP)) ? 1 : -1;
        if (dir) {
            int base = (synth.seq.run && synth.seq.next != 255) ? (int)synth.seq.next : (int)synth.seq.cur;
            int nxt = (base + dir + WT_NPAT) % WT_NPAT;
            char nb[8];
            wq_put(WC_QUEUE, (uint8_t)nxt, 0);
            wui.sp = 0; wui.seq_used = 1;
            fmt_int(nb, nxt + 1); ui_toast("PATTERN", nb);
        }
        edge &= ~((1u << B_OCTUP) | (1u << B_OCTDN));
    }
#endif
    if (steps && wui.held >= 0 && !wui.rec) {       /* a step is held: these buttons edit it */
        wt_step_t *st = &cur_pat()->step[wui.held];
        if (edge & (1u << B_ENV)) { st->flags ^= SF_ACCENT; wui.held_used = 1; wui.dirty = 1; }
        if (edge & (1u << B_LFO)) { st->flags ^= SF_SLIDE; wui.held_used = 1; wui.dirty = 1; }
        if (edge & (1u << B_SAVE)) { for (i = 0; i < 4; i++) st->note[i] = 0; st->flags = 0; st->vel = 100; st->gate = 60; st->prob = 100; wui.held_used = 1; wui.dirty = 1; }
        if (edge & (1u << B_OCTUP)) { if (st->note[0] && st->note[0] + 12 <= 127) st->note[0] = (uint8_t)(st->note[0] + 12); wui.held_used = 1; wui.dirty = 1; edge &= ~(1u << B_OCTUP); }
        if (edge & (1u << B_OCTDN)) { if (st->note[0] > 12) st->note[0] = (uint8_t)(st->note[0] - 12); wui.held_used = 1; wui.dirty = 1; edge &= ~(1u << B_OCTDN); }
    }
#if !WT_NODRUMS
    if (dpg && wui.dheld >= 0) {
        uint8_t *st = &dpat()->st[wui.dtrack][wui.dheld];
        if (edge & (1u << B_ENV)) { if (*st) *st ^= DS_ACCENT; wui.dheld_used = 1; wui.dirty = 1; }
        if (edge & (1u << B_SAVE)) { *st = 0; wui.dheld_used = 1; wui.dirty = 1; }
    }
    if (dpg && wui.dheld < 0) {                     /* the drum grid's second page */
        int maxp = (dpat()->len - 1) / 16;
        if ((edge & (1u << B_OCTUP)) && wui.dsp < maxp) { wui.dsp++; wui.dirty = 1; edge &= ~(1u << B_OCTUP); }
        if ((edge & (1u << B_OCTDN)) && wui.dsp > 0) { wui.dsp--; wui.dirty = 1; edge &= ~(1u << B_OCTDN); }
    }
#endif
#if !WT_W2                                          /* WT-2 (rc10): OCT is the keyboard octave on the sequencer too; SELECT opens STEP EDIT from GRID */
    if (steps && wui.held < 0) {                    /* the grid's pages */
        int maxp = (cur_pat()->len - 1) / 16;
        if ((edge & (1u << B_OCTUP)) && wui.sp < maxp) { wui.sp++; wui.dirty = 1; edge &= ~(1u << B_OCTUP); }
        if ((edge & (1u << B_OCTDN)) && wui.sp > 0) { wui.sp--; wui.dirty = 1; edge &= ~(1u << B_OCTDN); }
    }
#endif
    if ((edge & (1u << B_OCTUP)) && wui.oct < 3 && (WT_W2 || !steps) && !dpg) { wui.oct++; wui.dirty = 1; }
    if ((edge & (1u << B_OCTDN)) && wui.oct > -3 && (WT_W2 || !steps) && !dpg) { wui.oct--; wui.dirty = 1; }
    if (edge & (1u << B_PLAY)) {                /* PLAY toggles the transport; a second press within half a second is the panic: everything stops and every voice is cut */
        if (synth.metro.counting) wui.rec = 0;
        if (wui.play_t && fm1_ms - wui.play_t < 450u) {
            wq_put(WC_PANIC, 0, 0); wui.play_t = 0;
            { int kk; for (kk = 0; kk < NKEYS; kk++) { wui.keynote[kk] = 0; wui.recst[kk] = 0; } wui.rpk = -1; wui.held = -1; wui.dheld = -1; }
            str_cpy(wui.toast, "PANIC", 23); str_cpy(wui.toast2, "ALL STOPPED", 23); wui.toast_t = fm1_ms ? fm1_ms : 1; wui.dirty = 1;
#if WT_NODRUMS
        } else { wui.play_t = fm1_ms ? fm1_ms : 1; wq_put(WC_PLAY, (synth.seq.run || synth.metro.counting) ? 0 : 1, 0); }
#else
        } else { wui.play_t = fm1_ms ? fm1_ms : 1; wq_put(WC_PLAY, (synth.seq.run || drums.run) ? 0 : 1, 0); }
#endif
    }
    if (edge & (1u << B_REC)) {
#if WT_W2
        if (steps && wui.smode == SM_ENTRY) {                                                       /* rc18 (card #1406): REC in STEP ENTRY moves on one step, writing nothing (SEQ or EDIT leave) */
            wui.cur = (int8_t)((seq_cur() + 1) % seq_len()); seq_follow(); wui.ch_step = -1; wui.dirty = 1;
        }
        else if (steps && !wui.rec && !synth.metro.counting && !synth.seq.run)                    /* stopped, on the sequencer: STEP ENTRY (from STEP EDIT: at its cursor) */
            seq_mode(SM_ENTRY, wui.smode == SM_EDIT ? seq_cur() : seq_page_first());
        else {
            if (steps) seq_mode(SM_GRID, -1);                                                      /* playing: live record, as before */
#endif
        rec_finish_pending(fm1_ms); wui.rec = (uint8_t)!wui.rec; wui.rec_pos = 0; wui.dirty = 1;
#if WT_W2
        if (wui.rec && wui.metro_countin && !synth.seq.run) wq_put(WC_COUNT, 0, 0);
        else if (!wui.rec && synth.metro.counting) wq_put(WC_PLAY, 0, 0);
        }
#endif
    }
    if (edge & (1u << B_SEL)) {
        if (wui.sel_latched) { wui.sel_latched = 0; wui.sel_down = 0; wui.sel_ignore = 1; }       /* a press while the mode stays on: it ends */
#if !WT_P37 && !WT_W2                           /* (on the P37 KNOB BANK is only a shift: no mode, no page) */
        else { wui.sel_down = 1; wui.sel_used = 0; wui.sel_t0 = fm1_ms; }
#elif WT_W2                                     /* SEL is shift. The page change waits for release, so SEL+EDIT can open OSC B */
        else {
            wui.sel_down = 1; wui.sel_used = 0; wui.sel_t0 = fm1_ms ? fm1_ms : 1;      /* rc17 (card #1187): held, it opens no list: only a shift */
        }
#endif
        wui.dirty = 1;
    }
    for (i = 0; i < (uint32_t)B_OCTDN; i++)
        if ((WT_W2 || i != (uint32_t)B_SEL) && i != (uint32_t)B_PLAY && i != (uint32_t)B_REC && ((edge >> i) & 1u)) {
#if WT_W2
            if (tl.pend && i != (uint32_t)B_EDIT) tl.pend = 0;                /* rc24 (QA): another button while EDIT is held: it is not the table list's gesture */
            if (tl.open) { tl.open = 0; wui.dirty = 1; continue; }            /* rc23b: the table list is open: any button closes it and does nothing else */
#if WT_LFOSHAPES
            if (sp.open) { sp_close(); continue; }                            /* rc38: the starter picker: LFO (any button) closes it, nothing else */
#endif
            if (i == (uint32_t)B_EDIT && !(b & (1u << B_SEL)) && tl_on_table_page()) {       /* rc23b: held, the table list; a tap is EDIT, on release */
                tl.pend = 1; tl.t = fm1_ms ? fm1_ms : 1;
                continue;
            }
            if (i == (uint32_t)B_SEL) continue;                              /* page change is on release, below */
            if (i == (uint32_t)B_HOME && PAGES[wui.page].kind == K_BATT && !(b & (1u << B_SEL))) {     /* rc13 BATTERY: HOME goes back to the page before it */
                int bk = wui.batt_back >= 0 && wui.batt_back < NPAGE && PAGES[wui.batt_back].kind != K_BATT ? wui.batt_back : title_page("PERFORMANCE");
                if (bk >= 0) wui.page = (int8_t)bk;
                wui.held = -1; wui.dirty = 1;
                continue;
            }
            if (steps && !(b & (1u << B_SEL)) && (i == (uint32_t)B_EDIT || (i == (uint32_t)B_SEQ && wui.smode != SM_GRID))) {
                /* the sequencer: EDIT opens STEP EDIT (cursor on the page's first step) and from any mode goes back to GRID; SEQ from a mode goes back to GRID */
                if (i == (uint32_t)B_EDIT && wui.smode == SM_GRID) seq_mode(SM_EDIT, seq_page_first());
                else seq_mode(SM_GRID, -1);
                if (nav_index((int)i) >= 0) { wui.navbtn = (int8_t)i; wui.nav_t = fm1_ms ? fm1_ms : 1; wui.nav_used = 0; }
                continue;
            }
            if (i == (uint32_t)B_EDIT) {                                     /* EDIT steps the A then B pages; SEL held + EDIT opens OSC B */
                if (b & (1u << B_SEL)) { int pg = title_page("OSC B"); wui.sel_used = 1; if (pg >= 0) { wui.page = (int8_t)pg; wui.held = -1; wui.dheld = -1; wui.dirty = 1; } }
                else edit_step();
                if (nav_index(B_EDIT) >= 0) { wui.navbtn = B_EDIT; wui.nav_t = fm1_ms ? fm1_ms : 1; wui.nav_used = 0; wui.dirty = 1; }
                continue;
            }
#endif
            if (((steps && (!WT_W2 || wui.held >= 0)) || (dpg && wui.dheld >= 0)) && (i == (uint32_t)B_ENV || i == (uint32_t)B_LFO || i == (uint32_t)B_ARP || i == (uint32_t)B_SAVE)) continue;   /* modifiers here, not pages */
            if (i == (uint32_t)B_SAVE && PAGES[wui.page].btn == B_SAVE) { wui_save_press(); continue; }
#if WT_W2
            if (i == (uint32_t)B_LFO) {                  /* a fast double tap: the MOD pages (and back to the LFOs from them) */
                if (wui.lfo_t && fm1_ms - wui.lfo_t < 350u) {
                    wui.lfo_t = 0;
                    wui.page = (int8_t)(is_mod_page(wui.page) ? title_page("LFO 1") : title_page("MOD 1"));
                    wui.held = -1; wui.dheld = -1; wui.dirty = 1;
                    wui.navbtn = (int8_t)i; wui.nav_t = fm1_ms ? fm1_ms : 1; wui.nav_used = 1;
                    continue;
                }
                wui.lfo_t = fm1_ms ? fm1_ms : 1;
            }
#endif
            wui_button((int)i);
#if WT_W2
            if (i == (uint32_t)B_HOME) jl_open(JL_HOME);            /* rc17 (card #1187): HOME held is the HOME jump list (HOME_SCREENS) */
#endif
            if (nav_index((int)i) >= 0) { wui.navbtn = (int8_t)i; wui.nav_t = fm1_ms ? fm1_ms : 1; wui.nav_used = 0; wui.dirty = 1; }
        }
    if (wui.navbtn >= 0 && !((b >> wui.navbtn) & 1u)) { wui.navbtn = -1; wui.dirty = 1; }
#if WT_W2
    if (tl.pend && !tl_on_table_page()) tl.pend = 0;                     /* rc24 (QA): the page changed under the held EDIT: no list there */
    if (tl.pend) {                              /* rc23b: EDIT went down on A TABLE / B TABLE */
        if (!((b >> B_EDIT) & 1u)) { tl.pend = 0; edit_step(); }        /* let go before 0.2 s: the tap, as EDIT does it (above) */
        else if (fm1_ms - tl.t > 200u) { tl.pend = 0; tl.open = 1; tl.osc = (uint8_t)(PAGES[wui.page].kind == K_OSC_B); wui.dirty = 1; }
    }
    if (tl.open) {                              /* its cursor: ALGORITHM, SELECT, K1. The other knobs rest while it is open. */
        int32_t mv = plat_enc(EN_ALGO) + plat_enc(EN_SELECT) + plat_enc(EN_K1);
        (void)plat_enc(EN_K2); (void)plat_enc(EN_K3); (void)plat_enc(EN_K4); (void)plat_enc(EN_PRESET);
        if (mv) tl_move((int)mv);
    }
#endif
#if WT_W2
    if ((wui.jl == JL_HOME && !((b >> B_HOME) & 1u)) || (wui.jl == JL_ENV && !((b >> B_SEL) & 1u))) {    /* rc17: let go: to the highlighted page */
        if (wui.jl_moved) jl_go();
        jl_close();
    }
#endif
    if (rel & (1u << B_SEL)) {                  /* SEL held while turning knobs: the mode ends on release. SEL tapped (nothing turned): the mode stays on until SEL is pressed again */
#if WT_W2
        if (wui.seq_arm) {                      /* SEL is a shift on the sequence pages; a tap in STEP EDIT flips its knob page (1/2, 2/2) */
            if (!wui.seq_used && steps && wui.smode == SM_EDIT) { wui.kpage = (uint8_t)((wui.kpage + 1) % SEQ_KPAGES); wui.dirty = 1; }
            wui.seq_arm = 0; wui.seq_used = 0;
        }
#endif
        if (wui.sel_ignore) wui.sel_ignore = 0;
#if !WT_P37 && !WT_W2
        else if (!wui.sel_used && fm1_ms - wui.sel_t0 < 600u) wui.sel_latched = 1;
#endif
#if WT_W2
        else {                                  /* SEL is only a shift: releasing it never changes the page */
            wui.sel_down = 0;
        }
#else
        else wui.sel_down = 0;
#endif
        wui.dirty = 1;
    }
    wui.bprev = b;
#if WT_P37
    if (edge) wui.lastbtn = (uint8_t)(__builtin_ctz(edge) + 1);
    if (edge & (1u << B_SCALE)) { wui.page = (int8_t)page_or("SCALE"); wui.held = -1; wui.dheld = -1; wui.dirty = 1; }
    if (edge & (1u << B_FBANK)) { wui.fb_down = 1; wui.fb_used = 0; wui.fb_t0 = fm1_ms ? fm1_ms : 1; wui.dirty = 1; }
    if (rel & (1u << B_FBANK)) {                /* a tap: the next fader bank; held, with knobs turned: the assignment */
        if (!wui.fb_used && fm1_ms - wui.fb_t0 < 450u) { wui.fbank = (uint8_t)((wui.fbank + 1) & 3); ft_show(-1); }
        wui.fb_down = 0; fdr_pending_all(); wui.dirty = 1;
    }
    if (wui.fb_down) {                          /* FADER BANK held: the four knobs choose what the four faders do (a parameter, in the order of the list) */
        for (i = 0; i < 4u; i++) {
            d = plat_enc(EN_K1 + (int)i);
            if (d) {
                int id = fdr_get(wui.fbank, (int)i), dir = d > 0 ? 1 : -1, n;
                for (n = 0; n < P_FDR0 + 1; n++) { id += dir; if (id >= P_FDR0) id = 0; if (id < 0) id = P_FDR0 - 1; if (fdr_ok(id)) break; }
                fdr_set(wui.fbank, (int)i, id);
                wui.fb_used = 1; wui.dirty = 1;
            }
        }
    } else if (wui.fb_used) wui.fb_used = 0;
    if (edge & (1u << B_PREV)) { wui.page = (int8_t)page_or("OSC A"); wui.held = -1; wui.dheld = -1; wui.dirty = 1; }       /* < : OSC A */
    if (edge & (1u << B_NEXT)) {                /* > : the drum sequencer; tapped twice (>>) the pads' step entry on / off, three times the accent page */
        wui.page = (int8_t)page_or("DRUMS"); wui.held = -1; wui.dheld = -1; wui.dirty = 1;
        wui.ntap = (uint8_t)(wui.ntap && fm1_ms - wui.ntap_t < 400u ? wui.ntap + 1 : 1);
        wui.ntap_t = fm1_ms ? fm1_ms : 1;
    }
    if (wui.ntap && fm1_ms - wui.ntap_t >= 400u) {
        if (wui.ntap == 2) { wui.pmode = (uint8_t)!wui.pmode; wui.pheld = -1; wui.pl_pad = -1; pad_flash(!wui.pmode); }
        else if (wui.ntap >= 3) { wui.page = (int8_t)page_or("DRUM ACCENT"); wui.dirty = 1; }
        wui.ntap = 0;
    }
    {   d = plat_enc(EN_CUT); if (d) param_bump(P_F_CUTOFF, d);
        d = plat_enc(EN_RES); if (d) param_bump(P_F_RESO, d);
    }
    if (wui.ft_t && fm1_ms - wui.ft_t > 1200u && !wui.fb_down) { wui.ft_t = 0; wui.ft_id = -1; wui.dirty = 1; }
    if (!wui.fb_down)
#endif
    for (i = 0; i < 4u; i++) {
        d = plat_enc(EN_K1 + (int)i);
        if (d) {
#if WT_W2
            if (wui.sel_down) wui.sel_used = 1;
            if (wui.seq_arm) wui.seq_used = 1;
#endif
            if (steps && wui.held >= 0 && !wui.rec) step_knob((int)i, d); else wui_knob((int)i, d);
        }
    }
    d = plat_enc(EN_SELECT);
#if WT_P37
    if (d && (b & (1u << B_SEL))) { param_bump(P_MASTER, d); d = 0; }      /* KNOB BANK is the shift: with it, K1 is the master volume */
#endif
    if (d) {
#if WT_W2
        if (wui.sel_down) wui.sel_used = 1;
        if (wui.jl) { jl_move((int)d); wui.held = -1; wui.dheld = -1; wui.dirty = 1; }    /* rc17: a jump list open: SELECT moves its highlight, nothing else */
        else if (wui.navbtn >= 0 && nav_index(wui.navbtn) >= 0) {     /* a page button held: SELECT moves the cursor in its list */
            int ni = nav_index(wui.navbtn), n = nav_count(ni), at = nav_sel(ni), pg;
            at = at < 0 ? (d > 0 ? 0 : n - 1) : (at + (d > 0 ? 1 : n - 1)) % n;
            pg = title_page(NAV[ni].t[at]);
            if (pg >= 0) wui.page = (int8_t)pg;
            wui.held = -1; wui.dheld = -1; wui.dirty = 1;
        } else if (on_steps_page()) {                   /* the sequencer: SELECT opens STEP EDIT from GRID, pages ACCENT, or moves the cursor */
            seq_select(d);
            wui.held = -1; wui.dheld = -1; wui.dirty = 1;
        }
        /* WT-2: SELECT does not turn pages (no oscillator ring, no global wui.page step) */
#else
        wui.page = (int8_t)(((int)wui.page + (d > 0 ? 1 : NPAGE - 1)) % NPAGE);
        wui.held = -1; wui.dheld = -1; wui.dirty = 1;
#endif
    }
    d = plat_enc(EN_ALGO);
    if (d) {
#if !WT_W2
        if (wui.sel_down) {                     /* with SEL held, ALGORITHM chooses the modulation source */
            int s = wui.mod_src + (d > 0 ? 1 : -1);
            wui.sel_used = 1;
            wui.mod_src = (int8_t)(s < 1 ? S_COUNT - 1 : s >= S_COUNT ? 1 : s);
            wui.dirty = 1;
        } else
#endif
#if WT_W2
        if (wui.sel_down) wui.sel_used = 1;
        if (on_steps_page() && (b & (1u << B_SEL)) && !wui.jl) {     /* rc18 (card #1406): SEL + ALGORITHM shifts the pattern's notes, a step a detent */
            int n = (int)(d > 0 ? d : -d);
            if (n > WT_NSTEP) n = WT_NSTEP;
            while (n-- > 0) seq_shift(d > 0 ? 1 : -1);
            wui.seq_used = 1; wui.sel_used = 1;
        } else
        if (wui.jl) jl_move((int)d);                    /* rc17 (card #1187): a jump list open (HOME held, or SEL + ALGORITHM here): ALGORITHM is its cursor only */
        else if (wui.sel_down && PAGES[wui.page].kind == K_ENV) { jl_open(JL_ENV); wui.jl_moved = 1; }    /* rc17: SEL + ALGORITHM opens the envelope jump list, 1/5 row 1 */
        else if (fx_flag_id(wui.page) >= 0 && (b & (1u << B_SEL)))     /* rc15 (card #1052): clockwise ON, counter-clockwise OFF (by direction: a fast spin cannot flicker);
                                                                           * rc35 (card #2389): with SEL held, so that ALGORITHM alone can page the effect screens like every other screen */
            fx_flag_set(fx_flag_id(wui.page), d > 0);
        else
            wui_step_screen_page((int)d);                                 /* rc34 (card #2184): the current screen's pages, not patches */
#else
        wui_step_patch(d > 0 ? 1 : -1);
#endif
    }
    d = plat_enc(EN_PRESET);
#if WT_LFOSHAPES
    if (d && on_lfoed()) { if (wui.sel_down) wui.sel_used = 1; sp_turn(d); d = 0; }        /* rc38: the starter-shape picker */
    if (sp.open && !on_lfoed()) sp_close();
    if (sp.open && fm1_ms - sp.t > SP_IDLE_MS) sp_close();
#endif
#if WT_W2
    if (d) {                                    /* rc13 (card 972): PRESETS cycles the presets (factory, then saved; empty slots skipped) on every
                                                 * page, the sequencer's included. It no longer changes a wavetable: the A TABLE / B TABLE pages do that. */
        char pb[24];
        int n, k;
        if (wui.sel_down) wui.sel_used = 1;
        wui_step_patch(d > 0 ? 1 : -1);
        if (wui.patch < WT_NPATCHES) fmt2(pb, wui.patch + 1);             /* rc13 (UI Designer): the knob is PRESET; its number and name */
        else { pb[0] = 'U'; fmt_int(pb + 1, wui.patch - WT_NPATCHES + 1); }
        n = (int)str_len(pb); pb[n++] = ' ';
        for (k = 0; wui.pname[k] && n < 23; k++) pb[n++] = (char)(wui.pname[k] >= 'a' && wui.pname[k] <= 'z' ? wui.pname[k] - 32 : wui.pname[k]);
        pb[n] = 0;
        ui_toast("PRESET", pb);
        d = 0;
    }
#endif
    if (d) {                                    /* PRESETS: the wavetable of the oscillator whose page this is (OSC B pages: B, anything else: A) */
        int o = PAGES[wui.page].kind == K_OSC_B ? 1 : 0, id = P_OSC(o, O_TABLE), v = (ui_p[id] + (d > 0 ? 1 : 2)) % 3;
#if WT_W2
        if (wui.sel_down) wui.sel_used = 1;
#endif
        ui_p[id] = (int16_t)v;
        wq_put(WC_PARAM, (uint8_t)id, (int16_t)v);
        str_cpy(wui.toast, o ? "OSC B TABLE" : "OSC A TABLE", 23); str_cpy(wui.toast2, E_TABLES[v], 23);
        wui.toast_t = fm1_ms ? fm1_ms : 1;
        wui.dirty = 1;
    }
    if (wui.toast_t && fm1_ms - wui.toast_t > 1500u) { wui.toast_t = 0; wui.dirty = 1; }
#if WT_W2
    if (wui.eseg_t && fm1_ms - wui.eseg_t > 1500u) { wui.eseg_t = 0; wui.eseg = 0; wui.dirty = 1; }   /* rc15: the lit envelope segment goes back to green */
    if (jl_shown() && pop_showing != 4 && !wui.popup) wui.dirty = 1;      /* rc17: HOME held 200 ms: its list shows now, not at the next idle redraw */
#endif
    if (wui.armed && fm1_ms - wui.armed_t > 5000u) { wui.armed = 0; wui.dirty = 1; }
    if (wui.msg && fm1_ms - wui.msg_t > 3000u) { wui.msg = 0; wui.dirty = 1; }
    if (wui.clear_msg && fm1_ms - wui.clear_t > 700u) { wui.clear_msg = 0; wui.dirty = 1; }
#if !WT_NODRUMS
    if (wui.dclear && fm1_ms - wui.clear_t > 700u) { wui.dclear = 0; wui.dirty = 1; }
#endif
    if ((wui.groll || wui.dgroll || wui.opf) && fm1_ms - wui.clear_t > 700u) { wui.groll = wui.dgroll = 0; wui.opf = 0; wui.dirty = 1; }
#if !WT_NODRUMS
    {   uint16_t hit = drums.last_hit;               /* tracks that sounded: their label flashes for a moment */
        int t, any = 0;
        drums.last_hit = 0;
        for (t = 0; t < WT_DTRACKS; t++) { if ((hit >> t) & 1u) dflash[t] = 6; else if (dflash[t]) dflash[t]--; any |= dflash[t]; }
        if (any && on_dsteps()) wui.dirty = 1;
    }
#endif
#if WT_W2
    if (wui.smode && !on_steps_page()) { wui.smode = SM_GRID; wui.ch_step = -1; }      /* any other page leaves the sequencer's modes */
    if (wui.held >= 0 && !on_steps_page()) { wui.held = -1; wui.dirty = 1; }           /* rc18 (card #1438): and ends a step's hold (a page button pressed with its key down left it "held") */
    {   /* rc18 (QA, card #1409): SAVE with WHAT = PATTERN follows the pattern being edited. Coming to the page, the slot is that
         * pattern (it kept the last one). A pattern change while the page shows (a queued pattern coming in) drops the confirm,
         * which named the old pattern, and takes the slot along if it was still on the old pattern (a slot picked by hand stays). */
        int sv = PAGES[wui.page].btn == B_SAVE, cur = synth.seq.cur % WT_NPAT;
        if (sv && wui.what == W_PAT && (!wui.save_open || cur != wui.save_cur)) {
            if (!wui.save_open || wui.pslot == wui.save_cur) { wui.pslot = (uint8_t)cur; qname_load(); if (wui.npos >= PN_LEN) wui.npos = 0; }
            wui.armed = 0; wui.dirty = 1;
        }
        wui.save_open = (uint8_t)sv; wui.save_cur = (uint8_t)cur;
    }
ui_leds:
#endif
    wui_vsync();
    {   uint32_t lit = PAGES[wui.page].btn >= 0 ? 1u << PAGES[wui.page].btn : 0u;   /* the page's button is lit, and the keys held */
        if (wui.sel_down || wui.bprev & (1u << B_SEL)) lit |= 1u << B_SEL;
#if WT_P37
        if (wui.fbank) lit |= 1u << B_FBANK;
        if (PAGES[wui.page].title[0] == 'S' && PAGES[wui.page].title[1] == 'C' && !PAGES[wui.page].title[5]) lit |= 1u << B_SCALE;
#endif
#if WT_NODRUMS
        if (synth.seq.run) lit |= 1u << B_PLAY;
#else
        if (synth.seq.run || drums.run) lit |= 1u << B_PLAY;
#endif
        if (wui.rec) lit |= 1u << B_REC;
#if WT_W2
        if (on_steps_page() && wui.smode == SM_ENTRY) lit |= 1u << B_REC;
#endif
        if (ui_p[P_ARP_ON] && !WT_W2) lit |= 1u << B_ARP;
        {   uint32_t kl = k, kd = 0;                   /* the keys' lights: on the grid pages a key is lit when its step has a note */
            if ((on_steps_page()
#if WT_W2
                 || on_tools_page()
#endif
                ) && !wui.rec) {
                const wt_pat_t *q = cur_pat();
                int pos = synth.seq.run ? synth.seq.pos : -1, j;
                kl = 0;
                for (j = 0; j < 16; j++) {
                    int si = wui.sp * 16 + j;
                    const wt_step_t *st = &q->step[si % WT_NSTEP];
                    int on = si < q->len && (st->flags & SF_ON) && st->note[0], tie = si < q->len && step_covered(si);
                    if (si == pos) kd |= 1u << slot_key[j];             /* the step playing dips to dim (or shows dim if it is empty) */
                    else if (on) kl |= 1u << slot_key[j];
                    else if (tie) kd |= 1u << slot_key[j];              /* a note ringing over this step: dim */
                }
                if (wui.held >= 0 && wui.held / 16 == wui.sp) kl |= 1u << slot_key[wui.held % 16];
#if WT_W2
                if (on_tools_page()) {
                    int hb;
                    for (hb = 0; hb < 4; hb++) kd |= 1u << bslot_key[hb];     /* Undo Redo Revert Capture */
                } else
#endif
                if ((synth.seq.next != 255 ? synth.seq.next : synth.seq.cur) < 11) kd |= 1u << bslot_key[(synth.seq.next != 255 ? synth.seq.next : synth.seq.cur)];
#if WT_W2
                if (on_steps_page() && wui.smode != SM_GRID) seq_leds(&kl, &kd);
#endif
#if !WT_NODRUMS
            } else if (on_dsteps()) {
                const wt_dpat_t *q = dpat();
                int pos = drums.run ? drums.pos : -1, j;
                kl = 0;
                for (j = 0; j < 16; j++) {
                    int si = wui.dsp * 16 + j;
                    int on = si < q->len && si < WT_DSTEPS && q->st[wui.dtrack][si];
                    if (si == pos) kd |= 1u << slot_key[j];
                    else if (on) kl |= 1u << slot_key[j];
                }
                kd |= 1u << bslot_key[wui.dtrack % 11];
#endif
            }
            if (wui.navbtn >= 0 && nav_index(wui.navbtn) >= 0) {       /* a page button held: the keys that jump to its pages light */
                int ni = nav_index(wui.navbtn), j;
                kl = 0; kd = 0;
                for (j = 0; j < nav_count(ni); j++) kl |= 1u << slot_key[j];
            }
#if WT_W2
            if (wui.jl) {                                               /* rc17: a jump list open: the keys of the screen shown light */
                int j, n = jl_n(&JLISTS[wui.jl].scr[wui.jl_s]), k0 = jl_key0();
                kl = 0; kd = 0;
                for (j = 0; j < n && k0 + j < 16; j++) kl |= 1u << slot_key[k0 + j];
            }
#endif
            plat_keys_dim(kd);
            plat_leds(lit, kl);
        }
    }
}

/* ---- drawing: the screen is drawn in four 240 x 60 bands (the canvas is small: the pool holds the wavetables and the effects);
 * every band draws the whole picture and what falls outside it is clipped ---- */
static int pop_showing;             /* a confirm or list picker is up: the sub-header is left off so the sheet does not cut it */
#define C_MODB RGB(90, 170, 255)                /* modulation: blue (the marker and the amount) */
#define C_MODD RGB(40, 100, 200)                /* the range ring */

#if WT_W2
/* ---- rc24 (cards #1489, #1494 to #1496): smooth shapes. Written for WT-2; the idea is the one SHRUB's knobs use (card #1452):
 * no pictures, each pixel coloured by how far its centre lies inside the shape's edge. Lengths are in sixteenths of a pixel;
 * a pixel's cover goes from 0 to 16 across one pixel at the edge. The canvas is drawn a band at a time, so every shape
 * looks only at the rows the band holds. ---- */
static int32_t aa_amax = 16;                                            /* the most cover a shape gets (16: opaque) */
static void aa_px(int32_t x, int32_t y, uint16_t c, int32_t a)          /* a: cover, 0..16 */
{
    uint16_t *p;
    y += cv_oy;
    a = a * aa_amax / 16;
    if (a <= 0 || (uint32_t)x >= cv_w || y < cv_y0 || y >= cv_y1) return;
    p = &cv_px[(uint32_t)y * cv_w + (uint32_t)x];
    if (a >= 16) { *p = swap16(c); return; }
    {   /* red and blue in one word, green in another half: one multiply mixes all three */
        uint32_t bg = swap16(*p), f = (c | ((uint32_t)c << 16)) & 0x07E0F81Fu, b = (bg | (bg << 16)) & 0x07E0F81Fu;
        b = (b + (((f - b) * (uint32_t)(a * 2)) >> 5)) & 0x07E0F81Fu;
        *p = swap16((uint16_t)(b | (b >> 16)));
    }
}
static int32_t aa_sqrt(uint32_t v)
{
    uint32_t r = 0, b = 1u << 30;
    while (b > v) b >>= 2;
    while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; }
    return (int32_t)r;
}
/* the rows of the band a shape of height h16 around cy16 can touch */
static void aa_rows(int32_t cy16, int32_t h16, int32_t *y0, int32_t *y1)
{
    *y0 = (cy16 - h16) / 16 - 1; *y1 = (cy16 + h16) / 16 + 1;
    if (*y0 < cv_y0 - cv_oy) *y0 = cv_y0 - cv_oy;
    if (*y1 > cv_y1 - cv_oy - 1) *y1 = cv_y1 - cv_oy - 1;
}
/* a filled disc: centre and radius in 1/16 px */
static void aa_disc(int32_t cx16, int32_t cy16, int32_t r16, uint16_t c)
{
    int32_t x, y, y0, y1, x0 = (cx16 - r16) / 16 - 1, x1 = (cx16 + r16) / 16 + 1;
    aa_rows(cy16, r16, &y0, &y1);
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++) {
            int32_t dx = x * 16 + 8 - cx16, dy = y * 16 + 8 - cy16, d2 = dx * dx + dy * dy, a;
            if (r16 > 8 && d2 <= (r16 - 8) * (r16 - 8)) a = 16;                         /* well inside: no root */
            else a = r16 + 8 - aa_sqrt((uint32_t)d2);
            if (a > 0) aa_px(x, y, c, a > 16 ? 16 : a);
        }
}
/* a disc whose colour runs from ctop at its top edge to cbot at its bottom edge (RGB565 channels mixed straight) */
static uint16_t aa_mix(uint16_t a, uint16_t b, int32_t t)               /* t: 0..256, 0 is a */
{
    int32_t r = (a >> 11) + (((b >> 11) - (a >> 11)) * t >> 8), g = ((a >> 5) & 63) + ((((b >> 5) & 63) - ((a >> 5) & 63)) * t >> 8), bl = (a & 31) + (((b & 31) - (a & 31)) * t >> 8);
    return (uint16_t)((r << 11) | (g << 5) | bl);
}
static void aa_discg(int32_t cx16, int32_t cy16, int32_t r16, uint16_t ctop, uint16_t cbot)
{
    int32_t x, y, y0, y1, x0 = (cx16 - r16) / 16 - 1, x1 = (cx16 + r16) / 16 + 1;
    aa_rows(cy16, r16, &y0, &y1);
    for (y = y0; y <= y1; y++) {
        int32_t t = ((y * 16 + 8) - (cy16 - r16)) * 256 / (2 * r16);
        uint16_t c = aa_mix(ctop, cbot, t < 0 ? 0 : t > 256 ? 256 : t);
        for (x = x0; x <= x1; x++) {
            int32_t dx = x * 16 + 8 - cx16, dy = y * 16 + 8 - cy16, d2 = dx * dx + dy * dy, a;
            if (r16 > 8 && d2 <= (r16 - 8) * (r16 - 8)) a = 16;
            else a = r16 + 8 - aa_sqrt((uint32_t)d2);
            if (a > 0) aa_px(x, y, c, a > 16 ? 16 : a);
        }
    }
}
/* a line with round ends (a pointer): from (x0, y0) to (x1, y1), half width hw, all in 1/16 px */
static void aa_stroke(int32_t ax, int32_t ay, int32_t bx, int32_t by, int32_t hw, uint16_t c)
{
    int32_t x, y, y0, y1, xa = (ax < bx ? ax : bx) - hw, xb = (ax > bx ? ax : bx) + hw, vx = bx - ax, vy = by - ay, vv = vx * vx + vy * vy;
    aa_rows((ay + by) / 2, (ay > by ? ay - by : by - ay) / 2 + hw, &y0, &y1);
    for (y = y0; y <= y1; y++)
        for (x = xa / 16 - 1; x <= xb / 16 + 1; x++) {
            int32_t px = x * 16 + 8 - ax, py = y * 16 + 8 - ay, t = vv ? (px * vx + py * vy) * 256 / vv : 0, a;
            t = t < 0 ? 0 : t > 256 ? 256 : t;
            px -= vx * t / 256; py -= vy * t / 256;
            a = hw + 8 - aa_sqrt((uint32_t)(px * px + py * py));
            if (a > 0) aa_px(x, y, c, a > 16 ? 16 : a);
        }
}
/* a piece of a ring with round ends: centre, mid radius r16 and half width hw (1/16 px), from d0 to d1 degrees clockwise from
 * 12 o'clock (d1 >= d0; 360 or more apart: the whole ring) */
static void aa_ring(int32_t cx16, int32_t cy16, int32_t r16, int32_t hw, int32_t d0, int32_t d1, uint16_t c)
{
    int32_t i0 = ((d0 * 1024) / 360) & 1023, i1 = ((d1 * 1024) / 360) & 1023, sweep = d1 - d0;
    int32_t u0x = wt_sin1024[i0], u0y = -wt_sin1024[(i0 + 256) & 1023], u1x = wt_sin1024[i1], u1y = -wt_sin1024[(i1 + 256) & 1023];
    int32_t e0x = (r16 * u0x) / 32768, e0y = (r16 * u0y) / 32768, e1x = (r16 * u1x) / 32768, e1y = (r16 * u1y) / 32768;
    int32_t out = r16 + hw + 16, in = r16 - hw - 16, x, y, y0, y1;
    if (sweep < 0) return;
    aa_rows(cy16, r16 + hw, &y0, &y1);
    for (y = y0; y <= y1; y++)
        for (x = (cx16 - r16 - hw) / 16 - 1; x <= (cx16 + r16 + hw) / 16 + 1; x++) {
            int32_t dx = x * 16 + 8 - cx16, dy = y * 16 + 8 - cy16, d2 = dx * dx + dy * dy, a = 0, inside = 1;
            if (d2 > out * out || (in > 0 && d2 < in * in)) continue;
            if (sweep < 360) {
                int32_t c0 = (u0x * dy - u0y * dx) >> 8, c1 = (dx * u1y - dy * u1x) >> 8;      /* clockwise of the start, anticlockwise of the end */
                inside = sweep <= 180 ? (c0 >= 0 && c1 >= 0) : !(c0 < 0 && c1 < 0);
            }
            if (inside) {
                if (hw > 8 && d2 >= (r16 - hw + 8) * (r16 - hw + 8) && d2 <= (r16 + hw - 8) * (r16 + hw - 8)) a = 16;      /* well inside the band: no root */
                else { int32_t d = aa_sqrt((uint32_t)d2) - r16; a = hw + 8 - (d < 0 ? -d : d); }
            }
            else {
                int32_t ax = dx - e0x, ay = dy - e0y, bx = dx - e1x, by = dy - e1y;
                int32_t da = aa_sqrt((uint32_t)(ax * ax + ay * ay)), db = aa_sqrt((uint32_t)(bx * bx + by * by));
                a = hw + 8 - (da < db ? da : db);
            }
            if (a > 0) aa_px(x, y, c, a > 16 ? 16 : a);
        }
}
#endif

static void arc_dot(int32_t cx, int32_t cy, int32_t r, int32_t deg, int32_t sz, uint16_t c)    /* deg: clockwise from 12 o'clock */
{
    int32_t idx = ((deg * 1024) / 360) & 1023;
    int32_t sx = wt_sin1024[idx], cs = wt_sin1024[(idx + 256) & 1023];
    cv_rect(cx + (r * sx) / 32768 - sz / 2, cy - (r * cs) / 32768 - sz / 2, sz, sz, c);
}
static void arc(int32_t cx, int32_t cy, int32_t r, int32_t d0, int32_t d1, int32_t sz, uint16_t c)
{
    int32_t d;
    if (d1 < d0) return;
    for (d = d0; d <= d1; d += 2) arc_dot(cx, cy, r, d, sz, c);
    arc_dot(cx, cy, r, d1, sz, c);
}
static int32_t frac_deg(int32_t f) { return -135 + (f < 0 ? 0 : f > 1000 ? 1000 : f) * 270 / 1000; }     /* per mille -> degrees */

/* one dial of the page: id, its label, the cell's centre */
#if WT_W2
static int dial_xs;                             /* rc15 envelope pages: the value and the label in XS, the label white with its top at cy + 19 */
#else
#define dial_xs 0
#endif
#if WT_W2
static int dial_strip;                          /* rc24: the dials sit on the knob strip (a dark groove shows on it) */
static int dial_compact;                        /* rc24: the SAVE page: no cap, the value inside the ring, the name under it (its text fills the rows below) */

/* SHRUB's knob strip: the bottom 92 rows, a dark gradient with a top line (card #1493: y 148..239, lines at 148 and 149) */
static void wui_knob_strip(void)
{
    dial_strip = 1;                             /* studio cards sit on the page ground; no gradient strip */
}
#if WT_W2
static void studio_box(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t fill, uint16_t border)
{
    cv_rect(x, y, w, h, fill);
    cv_rect(x, y, w, 1, border); cv_rect(x, y + h - 1, w, 1, border);
    cv_rect(x, y, 1, h, border); cv_rect(x + w - 1, y, 1, h, border);
}
static void studio_card(int slot, const char *label, const char *val, int f, int bipolar)
{
    int32_t x = 6 + slot * 58, y = 188;
    int focus = ui_kt_page == wui.page && ui_kt == slot && ui_kt_t && fm1_ms - ui_kt_t < 1200u;
    const felucca_font_t *lf, *vf;
    char lab[16], vv[16];
    int i, n;
    if (slot < 0 || slot > 3) return;
    studio_box(x, y, 54, 48, focus ? C_SURFACE_HI : C_SURFACE, focus ? C_ACCENT : C_BORDER);
    cv_rect(x + 4, y + 4, 46, 2, C_BORDER);
    if (f < 0) f = 0;
    if (f > 1000) f = 1000;
    if (bipolar) {
        int mid = x + 4 + 23, w = (f - 500) * 23 / 500;
        if (w >= 0) cv_rect(mid, y + 4, w ? w : 1, 2, C_ACCENT);
        else cv_rect(mid + w, y + 4, -w, 2, C_ACCENT);
    } else if (f > 0) cv_rect(x + 4, y + 4, 46 * f / 1000, 2, C_ACCENT);
    str_cpy(lab, label ? label : "", 15);
    lf = text_w(&FONT_XS, lab) <= 50 ? &FONT_XS : &FONT_T;
    for (i = (int)str_len(lab); i > 0 && text_w(lf, lab) > 50; ) lab[--i] = 0;
    cv_text(x + 27 - text_w(lf, lab) / 2, y + 12, lf, lab, focus ? C_ACCENT : C_MUTED);
    str_cpy(vv, val ? val : "", 15);
    vf = text_w(&FONT_M, vv) <= 48 ? &FONT_M : text_w(&FONT_B, vv) <= 48 ? &FONT_B : text_w(&FONT_XS, vv) <= 48 ? &FONT_XS : &FONT_T;
    for (n = (int)str_len(vv); n > 0 && text_w(vf, vv) > 48; ) vv[--n] = 0;
    cv_text(x + 27 - text_w(vf, vv) / 2, y + 26, vf, vv, C_INK);
    if (focus) wui.anim = 1;
}
static const char *studio_badge(const char *t)
{
    if (t[0] == 'L' && t[1] == 'F' && t[2] == 'O' && t[3] == ' ') return t[4] == '1' ? "LFO 1" : "LFO 2";
    if (t[0] == 'M' && t[1] == 'O' && t[2] == 'D' && t[3] == ' ') return t;
    if (t[0] == 'M' && t[1] == 'O' && t[2] == 'D' && t[3] == ' ') return t;
    if (str_eq(t, "MOD MATRIX")) return "MATRIX";
    if (str_eq(t, "PATTERN LENGTH")) return "PAT LEN";
    if (str_eq(t, "REMOVE BARS")) return "REMOVE";
    if (str_eq(t, "PLAY SETUP")) return "PLAY";
    if (str_eq(t, "METRONOME")) return "METRO";
    return t;
}
static void studio_header(const char *badge, const char *name, int amber)
{
    char st[16];
    int32_t bw, nx, rx;
    const felucca_font_t *nf = &FONT_B;
    uint16_t bc = amber ? C_AMBER : C_ACCENT;
    bw = text_w(&FONT_B, badge) + 12;
    if (bw < 36) bw = 36;
    if (bw > 110) bw = 110;
    studio_box(8, 4, bw, 20, bc, bc);
    cv_text(8 + (bw - text_w(&FONT_B, badge)) / 2, 6, &FONT_B, badge, C_ACCENT_INK);
    fmt_int(st, ui_p[P_BPM]);
    rx = 232;
    if (wui.rec) {
        cv_rect(rx - 28, 10, 5, 5, C_REC);
        cv_text(rx - 20, 7, &FONT_XS, "REC", C_REC);
        rx -= 36;
    } else if (synth.seq.run) {
        cv_rect(rx - text_w(&FONT_XS, st) - 10, 11, 1, 6, C_INK);
        cv_rect(rx - text_w(&FONT_XS, st) - 9, 12, 1, 4, C_INK);
        cv_rect(rx - text_w(&FONT_XS, st) - 8, 13, 1, 2, C_INK);
    }
    if (wui.batt_dot) { cv_text(rx - text_w(&FONT_XS, st) - 28, 7, &FONT_XS, "BAT", C_AMBER); }
    cv_text(rx - text_w(&FONT_XS, st), 7, &FONT_XS, st, C_MUTED);
    nx = 8 + bw + 8;
    if (text_w(nf, name) > rx - nx - 8 - text_w(&FONT_XS, st)) nf = &FONT_XS;
    if (text_w(nf, name) > rx - nx - 8 - text_w(&FONT_XS, st)) nf = &FONT_T;
    cv_text(nx, nf == &FONT_B ? 6 : 8, nf, name, C_INK);
    cv_rect(0, 26, 240, 1, C_BORDER);
}
#endif
/* rc25 (Manish: "stylize the knobs like the Oscillator page" everywhere): the knob drawing every dial of the UI shares. A groove with its two end dots, the position arc
 * from f0 to f (per mille; arc_col), the modulation ring (lo, hi, now: per mille, -1 for none) and the cap. compact: the cap alone, dark, for a value written on it;
 * otherwise a cap with a lighter top, a rim and a white pointer. Proportions are SHRUB's (card #1493): every size is given for a ring radius of 21.5 px. */
static void knob_art(int32_t cx, int32_t cy, int32_t r, int f, int f0, int lo, int hi, int now, int compact, uint16_t arc_col)
{
    int32_t R = r * 16 + 8, cx16 = cx * 16 + 8, cy16 = cy * 16 + 8, ang = frac_deg(f);
#define KS(v) ((v) * R / 344)
    int32_t idx = ((ang * 1024) / 360) & 1023, sx = wt_sin1024[idx], sc = wt_sin1024[(idx + 256) & 1023], da = ((144 * 1024) / 360) & 1023;
    aa_ring(cx16, cy16, R, KS(26), -135, 135, dial_strip ? RGB(14, 14, 14) : C_KTRACK);
    aa_disc(cx16 + R * wt_sin1024[da] / 32768, cy16 - R * wt_sin1024[(da + 256) & 1023] / 32768, KS(20), RGB(96, 96, 96));      /* the groove's end dots */
    aa_disc(cx16 - R * wt_sin1024[da] / 32768, cy16 - R * wt_sin1024[(da + 256) & 1023] / 32768, KS(20), RGB(96, 96, 96));
    if (f >= f0) { if (f > f0) aa_ring(cx16, cy16, R, KS(18), frac_deg(f0), ang, arc_col); }
    else aa_ring(cx16, cy16, R, KS(18), ang, frac_deg(f0), arc_col);
    if (lo >= 0 || hi >= 0) {
        int32_t MR = R + KS(80);
        aa_ring(cx16, cy16, MR, KS(38), frac_deg(lo), frac_deg(hi), RGB(0, 70, 24));
        aa_amax = 14; aa_ring(cx16, cy16, MR, KS(11), frac_deg(lo), frac_deg(hi), C_KRANGE); aa_amax = 16;
        if (now >= 0) { int32_t ni = ((frac_deg(now) * 1024) / 360) & 1023, mx = cx16 + MR * wt_sin1024[ni] / 32768, my = cy16 - MR * wt_sin1024[(ni + 256) & 1023] / 32768;
            aa_disc(mx, my, KS(52), C_KRANGE); aa_disc(mx, my, KS(30), C_WHITE); }
    }
    aa_amax = 8; aa_disc(cx16, cy16 + KS(28), KS(300), C_BLACK); aa_amax = 16;                         /* a shadow under the cap */
    aa_discg(cx16, cy16, KS(284), RGB(42, 42, 42), RGB(5, 5, 5));                                      /* the cap ... */
    if (compact) return;
    aa_discg(cx16, cy16, KS(220), RGB(96, 96, 96), RGB(44, 44, 44));                                   /* ... its top ... */
    aa_amax = 8; aa_ring(cx16, cy16, KS(214), KS(8), 0, 360, RGB(140, 140, 140)); aa_amax = 16;       /* ... and its rim */
    aa_stroke(cx16 + KS(88) * sx / 32768, cy16 - KS(88) * sc / 32768, cx16 + KS(190) * sx / 32768, cy16 - KS(190) * sc / 32768, KS(22), RGB(247, 247, 247));
#undef KS
}
#endif
#if WT_W2
/* ---- rc24 (cards #1494, #1493): the FILTER page's response curve, in the room the one-row dials leave (SHRUB's filter page has one). A drawing of
 * the filter's shape from its type, cutoff and resonance (a two-pole state-variable filter, as the synth's; drive, mix and key tracking are not
 * in it), not a measurement. Integer only: frequencies as the synth's own pitch table gives them, magnitudes in Q16, decibels by a log2 fit. ---- */
static int32_t fp_log2q8(uint64_t v)                     /* log2(v) in 1/256 (v >= 1); the part after the leading one by f (1.3466 - 0.3466 f) */
{
    int n = 63;
    int64_t f, l;
    if (!v) return -4096;
    while (!((v >> n) & 1u)) n--;
    f = (int64_t)(n >= 16 ? (v >> (n - 16)) - 65536u : (v << (16 - n)) - 65536u);       /* 0..65535 */
    l = f * (88249 - ((22715 * f) >> 16)) >> 16;                                         /* Q16 */
    return n * 256 + (int32_t)(l >> 8);
}
static int32_t fp_db16(uint64_t m2)                      /* 10 log10(m2 / 2^32), m2 a Q32 power: in 1/16 dB */
{
    return (fp_log2q8(m2 ? m2 : 1) - 32 * 256) * 6020 / 32000;           /* 3.0103 dB a doubling, in 1/16 dB: 48.165 / 256 a log2 step */
}
static int32_t fp_resp(int type, int32_t cut, int32_t pitch, int32_t res)   /* 1/16 dB: cut is the cutoff in 0.1 semitones, pitch the frequency in 0.1 semitones */
{
    uint64_t r, x2, k2, a, den, num;
    int32_t k, d;
    if (type <= 0) return 0;
    cut = cut < 0 ? 0 : cut > 1350 ? 1350 : cut; pitch = pitch < 0 ? 0 : pitch > 1350 ? 1350 : pitch;
    r = ((uint64_t)wt_g_tbl[pitch] << 16) / (wt_g_tbl[cut] ? wt_g_tbl[cut] : 1);          /* tan(pi f / fs) over tan(pi fc / fs): the frequency as the synth's filter sees it, Q16 */
    x2 = (r * r) >> 16;                                                                   /* squared, Q16 */
    if (x2 > (1ull << 31)) x2 = 1ull << 31;                                               /* x over 181: every response is under the plot's floor or flat there; keeps the products inside 64 bits */
    k = 131072 - ((res * 32884) >> 8);                                                    /* the damping as the synth has it (2 - 0.00196 res), Q16: 2 down to 0.04 */
    if (k < 2600) k = 2600;
    k2 = ((uint64_t)k * (uint64_t)k) >> 16;
    a = x2 > 65536 ? x2 - 65536 : 65536 - x2;
    den = a * a + k2 * x2;                                                                /* (1 - x^2)^2 + k^2 x^2, Q32 */
    switch (type) {
    case 1: case 2: num = 1ull << 32; break;                                              /* low pass */
    case 3: num = x2 * x2; break;                                                         /* high pass */
    case 4: num = k2 * x2; break;                                                         /* band pass */
    default: num = a * a; break;                                                          /* notch */
    }
    /* the ratio in the log domain: both are Q32, so the offset cancels, and a zero (the notch's bottom) is a very deep floor */
    d = (fp_log2q8(num ? num : 1) - fp_log2q8(den ? den : 1)) * 6020 / 32000;
    return type == 2 ? d * 2 : d;                                                         /* LP24: two of them */
}
/* rc24 (QA): a dial's name and value must stay inside its 60 px column. A few long names have a short form; any other is drawn in the smallest face and, if
 * it still does not fit, loses its end. */
static const char *dial_abbrev(const char *l)
{
    static const char *const M[][2] = {{"SYNC TO TEMPO", "SYNC TEMPO"}, {"TOP NOTE ONLY", "TOP NOTE"}, {"HOLD SEQ TO IT", "HOLD SEQ"}};
    int i, j;
    for (i = 0; i < 3; i++) {
        for (j = 0; M[i][0][j] && M[i][0][j] == l[j]; j++) ;
        if (!M[i][0][j] && !l[j]) return M[i][1];
    }
    return l;
}
static const felucca_font_t *dial_fit(char *out, const char *in, int w)       /* out (16 bytes) gets in, cut to fit w px in the face returned */
{
    const felucca_font_t *f = text_w(&FONT_S, in) <= w ? &FONT_S : text_w(&FONT_XS, in) <= w ? &FONT_XS : &FONT_T;
    int k;
    str_cpy(out, in, 15);
    for (k = (int)str_len(out); k > 0 && text_w(f, out) > w; ) out[--k] = 0;
    return f;
}
static void wui_filter_plot(int32_t y0, int32_t h)
{
    int x, type = ui_p[P_F_TYPE], i;
    int32_t sc = ui_p[P_F_CUTOFF], lasty = -1, lastx = 0, ybase = y0 + h - 3, yz = y0 + h - 3 - 40 * (h - 6) / 60;
    studio_box(8, y0, 224, h, C_SURFACE, C_BORDER);
    for (i = 0; i < 3; i++) cv_rect(64 + i * 56, y0 + 4, 1, h - 8, C_GRID);
    for (i = 0; i < 3; i++) cv_rect(12, y0 + 12 + i * ((h - 24) / 2), 216, 1, C_GRID);
    cv_rect(12, yz, 216, 1, C_BORDER);
    cv_text(8, 32, &FONT_B, E_FILT[type < 0 ? 0 : type > 6 ? 6 : type], C_INK);
    for (x = 0; x < 224; x++) {
        int32_t sf = 155 + x * 1190 / 223, d, y;                                                      /* 20 Hz to 20 kHz in 0.1 semitones */
        if (type == 6) break;                                                                         /* VOWEL: the formants move with the cutoff: no curve drawn */
        d = fp_resp(type, sc, sf, ui_p[P_F_RESO]);
        y = ybase - (d / 16 + 40) * (h - 6) / 60;
        y = y < y0 + 1 ? y0 + 1 : y > ybase ? ybase : y;
        if (type > 0) cv_rect(8 + x, y, 1, ybase - y + 1, C_PLOT_FILL);
        if (lasty >= 0) { cv_line(8 + lastx, lasty, 8 + x, y, C_ACCENT); cv_line(8 + lastx, lasty + 1, 8 + x, y + 1, C_ACCENT); }
        lastx = x; lasty = y;
    }
}
#endif
static void wui_dial(int id, const char *label, int32_t cx, int32_t cy, int32_t r)
{
    char b[16] = {0};
    int32_t span = pmax(id) - pmin(id), mn = pmin(id), v = ui_p[id], f, f0, lo = -1, hi = -1, now = -1;
#if WT_W2
    if (v < 0 && id == fx_flag_id(wui.page)) v = -v;      /* rc15: switched off by the pill: the knob still shows (and turns) the amount */
#endif
    int dest = dest_of[id], i;
    int shown = v, modmode = wui.sel_down && !WT_W2;   /* WT-2 holds SEL as shift; it does not redraw the dial as a modulation amount */
    const char *e = wui_enum(id, v);
    if (span <= 0) span = 1;
    if (dest) {
        int32_t depth = 0, slot_amt = 0;
        for (i = 0; i < 8; i++)
            if (ui_p[P_MX(i, 0)] && ui_p[P_MX(i, 1)] == dest && ui_p[P_MX(i, 2)]) {
                int32_t a = ui_p[P_MX(i, 2)];
                depth += a < 0 ? -a : a;
                if (ui_p[P_MX(i, 0)] == wui.mod_src) slot_amt = a;
            }
        if (modmode) {
            fmt_pct(b, slot_amt / 10);
            depth = slot_amt < 0 ? -slot_amt : slot_amt;
            e = 0;
        }
        if (depth) {
            int32_t off = depth * dnum[id] / dden[id], vm = synth.mod_view[dest] * dnum[id] / dden[id];
            lo = (v - off - mn) * 1000 / span;
            hi = (v + off - mn) * 1000 / span;
            now = (v + vm - mn) * 1000 / span;
            wui.anim = 1;
        }
    }
    f = (v - mn) * 1000 / span;
    f0 = mn < 0 ? 500 : 0;                      /* a bipolar value's arc starts at 12 o'clock */
#if WT_W2
    if (mn < 0 && pmax(id) > 0) f0 = -mn * 1000 / span;      /* rc24 (QA): from where zero is (CLIP_OUT runs -23..37) */
#endif
#if WT_W2
    {   /* studio value card: 54 x 48, top meter, label, value. The old circular dial is gone on WT-2. */
        int slot = (cx - 30) / 60;
        if (slot < 0) slot = 0;
        if (slot > 3) slot = 3;
        if (!(modmode && dest)) wui_value(b, id, shown);
        studio_card(slot, label, b, f, mn < 0);
        (void)cy; (void)r; (void)f0; (void)lo; (void)hi; (void)now;
        return;
    }
    {   /* unreachable on WT-2: kept so the WT-1 path below stays the original dial */
        knob_art(cx, cy, r, f, f0, lo, hi, now, dial_compact, C_KORANGE);
        if (dial_compact) {
            if (!(modmode && dest)) wui_value(b, id, shown);
            {   int32_t mw = r * 3 / 2;
                const felucca_font_t *ft = text_w(&FONT_B, b) <= mw ? &FONT_B : text_w(&FONT_S, b) <= mw ? &FONT_S : text_w(&FONT_XS, b) <= 58 ? &FONT_XS : &FONT_T;
                int kk;
                for (kk = (int)str_len(b); kk > 0 && text_w(ft, b) > 58; ) b[--kk] = 0;           /* SETUP+SHAPES, ALL PATTERNS: cut to the column (QA) */
                cv_text(cx - text_w(ft, b) / 2, cy - ft->h / 2 + 1, ft, b, C_HI);
            }
            {   char lab[16];
                const felucca_font_t *lf = dial_fit(lab, dial_abbrev(label), 58);
                cv_text(cx - text_w(lf, lab) / 2, cy + r + 6, lf, lab, RGB(205, 205, 205));
            }
            return;
        }
        if (!(modmode && dest)) wui_value(b, id, shown);
        if (dial_xs) { cv_text(cx - text_w(&FONT_XS, label) / 2, cy + 19, &FONT_XS, label, C_WHITE); return; }
        {   char lab[16];
            const felucca_font_t *lf = dial_fit(lab, dial_abbrev(label), 58);
            cv_text(cx - text_w(lf, lab) / 2, cy + r + (lf == &FONT_T ? 6 : 3), lf, lab, RGB(205, 205, 205));
        }
        {   char tg[12] = {0};
            int n = 0, first = 0, k = 0, vw, tw = 0;
            const felucca_font_t *vf;
            if (dest && (lo >= 0 || hi >= 0)) {
                for (i = 0; i < 8; i++) if (mx_used(i) && ui_p[P_MX(i, 1)] == dest) { if (!n) first = ui_p[P_MX(i, 0)]; n++; }
                if (n) { str_cpy(tg, wt_src_names[first % S_COUNT], 8); k = (int)str_len(tg); if (n > 1) { tg[k++] = '+'; tg[k] = 0; } tw = text_w(&FONT_XS, tg) + 4; }
            }
            vf = text_w(&FONT_XS, b) <= 58 ? &FONT_XS : &FONT_T;                   /* a long word value: the smaller face, then cut */
            { int kk; for (kk = (int)str_len(b); kk > 0 && text_w(vf, b) > 58; ) b[--kk] = 0; }
            vw = text_w(vf, b);
            while (tw && vw + tw > 62 && k > 1) {       /* too wide: the name loses letters, a trailing + is kept (QA1, card #1408) */
                if (tg[k - 1] == '+') { tg[k - 2] = '+'; tg[--k] = 0; } else tg[--k] = 0;
                tw = text_w(&FONT_XS, tg) + 4;
            }
            cv_text(cx - (vw + tw) / 2, cy + r + 19 + (vf == &FONT_T ? 2 : 0), vf, b, C_HI);
            if (tw) cv_text(cx - (vw + tw) / 2 + vw + 4, cy + r + 19, &FONT_XS, tg, C_KRANGE);
        }
        return;
    }
#endif
    {   int32_t track = WT_W2 || r > 25 ? 4 : 3;         /* the track and the value arc (WT-2: always 4 px) */
        arc(cx, cy, r, -135, 135, track, WT_W2 ? C_KTRACK : C_LINE);
        if (f >= f0) arc(cx, cy, r, frac_deg(f0), frac_deg(f), track, C_AMB); else arc(cx, cy, r, frac_deg(f), frac_deg(f0), track, C_AMB);
    }
    arc_dot(cx, cy, r, frac_deg(f), r > 25 ? 7 : 5, C_HI);
    if (lo >= 0 || hi >= 0) {
#if WT_W2
        arc(cx, cy, r + 4, frac_deg(lo), frac_deg(hi), 2, C_KRANGE);
        if (now >= 0) arc_dot(cx, cy, r + 4, frac_deg(now), 4, C_KNOW);
#else
        arc(cx, cy, r + (r > 25 ? 7 : 5), frac_deg(lo), frac_deg(hi), 3, modmode ? C_MODB : C_MODD);
        if (now >= 0 && !modmode) arc_dot(cx, cy, r + (r > 25 ? 7 : 5), frac_deg(now), r > 25 ? 7 : 5, RGB(170, 215, 255));
#endif
    }
    if (!(modmode && dest)) wui_value(b, id, shown);
    if (modmode && !dest) { b[0] = '-'; b[1] = '-'; b[2] = 0; }
    {   int32_t mw = r * 3 / 2;              /* the value inside the dial, in the biggest face that fits */
        const felucca_font_t *ft = dial_xs ? &FONT_XS : r > 25 && text_w(&FONT_B, b) <= mw ? &FONT_B : text_w(&FONT_S, b) <= mw ? &FONT_S : &FONT_XS;
        cv_text(cx - text_w(ft, b) / 2, cy - ft->h / 2 + 1, ft, b, modmode && dest ? C_MODB : C_HI);
    }
    (void)e;
#if WT_W2
    if (dest && !dial_xs && (lo >= 0 || hi >= 0)) {     /* rc18 (card #1408): what is moving this knob: the source's name in the ring's green, under the value; a + when more than one */
        char tg[12];
        int n = 0, first = 0, k;
        for (i = 0; i < 8; i++) if (mx_used(i) && ui_p[P_MX(i, 1)] == dest) { if (!n) first = ui_p[P_MX(i, 0)]; n++; }
        if (n) {
            str_cpy(tg, wt_src_names[first % S_COUNT], 8); k = (int)str_len(tg);
            if (n > 1) { tg[k++] = '+'; tg[k] = 0; }
            /* a big dial: inside the arc, under the value. A small one (r 21, the oscillator pages): below the arc's ends and above the
             * label, where the whole name and its + fit (QA: 30 px between the ends cut the + off LFO1+, ENV2+, MAC4+ ...) */
            while (k > 2 && text_w(&FONT_XS, tg) > (r > 25 ? 44 : 56)) tg[--k] = 0;
            cv_text(cx - text_w(&FONT_XS, tg) / 2, cy + (r > 25 ? 10 : 14), &FONT_XS, tg, C_KRANGE);
        }
    }
#endif
    if (dial_xs) { cv_text(cx - text_w(&FONT_XS, label) / 2, cy + 19, &FONT_XS, label, C_WHITE); return; }
    {   const felucca_font_t *lf = text_w(&FONT_S, label) <= (r > 25 ? 110 : 58) ? &FONT_S : &FONT_XS;
        cv_text(cx - text_w(lf, label) / 2, cy + r + (r > 25 ? 6 : 8), lf, label, C_GRAY);
    }
}

/* an oscillator's table at its WT POS, where modulation has it right now (it moves with the LFO, as in Serum) */
#if WT_W2
#if WT_W2
#define C_PANEL C_SURFACE
#define C_WARN C_AMBER
#define C_OFFTXT C_MUTED
#else
#define C_PANEL C_BLACK
#define C_WARN C_AMB
#define C_OFFTXT C_WHITE
#endif
#else
#define C_PANEL RGB(12, 12, 18)
#define C_WARN RGB(255, 80, 70)
#define C_OFFTXT RGB(255, 120, 90)
#endif
static void wui_wave(int o, int32_t y0, int32_t h)
{
    const wt_table_t *t = UI_TAB(ui_p[P_OSC(o, O_TABLE)]);
    int32_t pos = ui_p[P_OSC(o, O_WTPOS)], fp, f0, fr, f1, x, py, lastx = 0, lasty = 0;
    int on = o == 0 || ui_p[P_OSC(1, O_ON)];
    uint16_t col = on ? C_HI : WT_W2 ? C_LINE : C_DIM;
    int i;
    for (i = 0; i < 8; i++)
        if (ui_p[P_MX(i, 0)] && ui_p[P_MX(i, 1)] == D_WTPOS + o && ui_p[P_MX(i, 2)]) {
            pos += synth.mod_view[D_WTPOS + o];
            wui.anim = 1;
            break;
        }
    pos = pos < 0 ? 0 : pos > 1000 ? 1000 : pos;
#if WT_NODRUMS
    if (!t) {                           /* rc23: the table is not in RAM yet: say why, and keep looking */
        int id = ui_p[P_OSC(o, O_TABLE)], pc = tab_progress(id);
        char b[24];
#if WT_W2
        studio_box(8, y0, 224, h, C_SURFACE, C_BORDER);
#else
        cv_rect(6, y0, 228, h, C_PANEL);
#endif
        if (tabs.full == id) str_cpy(b, "NO ROOM FOR A 4TH TABLE", sizeof b);
        else if (!pc) str_cpy(b, "BUILDING", sizeof b);    /* not begun: the knob has only just come to rest, or another table is ahead of it */
        else { int n = 9; str_cpy(b, "BUILDING ", sizeof b); if (pc >= 10) b[n++] = (char)('0' + pc / 10); b[n++] = (char)('0' + pc % 10); b[n++] = ' '; b[n++] = '%'; b[n] = 0; }
        cv_text(6 + (228 - text_w(&FONT_S, b)) / 2, y0 + h / 2 - 8, &FONT_S, b, tabs.full == id ? C_WARN : col);
        wui.anim = 1;
        return;
    }
#endif
    fp = pos * (t->nframes - 1) * 256 / 1000; f0 = fp >> 8; fr = fp & 255;
    if (f0 >= t->nframes - 1) { f0 = t->nframes - 1; fr = 0; }
    f1 = f0 + 1 < t->nframes ? f0 + 1 : f0;
#if WT_W2
    studio_box(8, y0, 224, h, C_SURFACE, C_BORDER);
    cv_line(16, y0 + h / 2, 223, y0 + h / 2, C_BORDER);
    for (i = 0; i < 5; i++) cv_rect(16 + i * 52, y0 + 6, 1, h - 12, C_GRID);
    col = on ? (o ? C_AMBER : C_ACCENT) : C_DIM;
    for (x = 0; x < 208; x++) {
        int32_t k = x * WT_N / 208, a = t->lev[0][f0 * WT_N + k], c = t->lev[0][f1 * WT_N + k];
        int32_t y = (a * (256 - fr) + c * fr) >> 8;
        py = y0 + h / 2 - ((y * 36) >> 15);
        if (on) {
            int32_t mid = y0 + h / 2, top = py < mid ? py : mid, bot = py < mid ? mid : py;
            cv_rect(16 + x, top, 1, bot - top + 1, o ? C_AMBER_FILL : C_PLOT_FILL);
        }
        if (x) { cv_line(16 + lastx, lasty, 16 + x, py, col); cv_line(16 + lastx, lasty + 1, 16 + x, py + 1, col); }
        lastx = x; lasty = py;
    }
#else
    cv_rect(6, y0, 228, h, C_PANEL);
    cv_line(8, y0 + h / 2, 231, y0 + h / 2, C_LINE);
    for (x = 0; x < 224; x++) {
        int32_t k = x * WT_N / 224, a = t->lev[0][f0 * WT_N + k], c = t->lev[0][f1 * WT_N + k];
        int32_t y = (a * (256 - fr) + c * fr) >> 8;
        py = y0 + h / 2 - ((y * (h / 2 - 3)) >> 15);
        if (x) cv_line(8 + lastx, lasty, 8 + x, py, col);
        lastx = x; lasty = py;
    }
#endif
}

#if WT_LFOSHAPES
static void wui_lfoed(void)
{
    static int16_t tb[WT_LTAB];
    const wt_lfoshape_t *sh = &ushp[ed_slot];
    const int y0 = 44, h = 100;
    int i, draw = PAGES[wui.page].l[3] != 0, lx = 0, ly = 0, pt = ed_pt >= sh->n ? sh->n - 1 : ed_pt;
    char b[24];
    wt_lfoshape_table(sh, tb);
    cv_rect(6, y0, 228, h, C_PANEL);
    cv_line(8, y0 + h / 2, 231, y0 + h / 2, C_LINE);
    for (i = 0; i < WT_LTAB; i++) {
        int x = 8 + i * 222 / (WT_LTAB - 1), y = y0 + h / 2 - ((tb[i] * (h / 2 - 5)) >> 15);
        if (i) cv_line(lx, ly, x, y, !draw && pt > 0 && i * 255 / (WT_LTAB - 1) > sh->x[pt - 1] && i * 255 / (WT_LTAB - 1) <= sh->x[pt] ? C_AMB : C_HI);
        lx = x; ly = y;
    }
    for (i = 0; i < sh->n; i++) {
        int x = 8 + sh->x[i] * 222 / 255, y = y0 + h / 2 - (sh->y[i] * (h / 2 - 5)) / 127;
        if (i == pt) cv_rect(x - 3, y - 3, 7, 7, C_AMB); else cv_rect(x - 2, y - 2, 5, 5, C_WHITE);
    }
    str_cpy(b, "USER ", 8); fmt_int(b + str_len(b), ed_slot + 1);
    cv_text(6, 152, &FONT_S, b, C_GRAY); cv_text(60, 152, &FONT_S, wt_lfoshape_name(ed_slot), C_HI);
    str_cpy(b, "POINT ", 8); fmt_int(b + str_len(b), pt + 1); { int n = (int)str_len(b); b[n++] = '/'; fmt_int(b + n, sh->n); }
    cv_text(150, 152, &FONT_S, b, C_WHITE);
    if (draw) {
        str_cpy(b, "HEIGHT ", 10); fmt_int(b + str_len(b), sh->y[pt]); cv_text(6, 172, &FONT_S, b, C_WHITE);
        str_cpy(b, "TIME ", 10); fmt_int(b + str_len(b), sh->x[pt] * 100 / 255); { int n = (int)str_len(b); b[n++] = '%'; b[n] = 0; } cv_text(120, 172, &FONT_S, b, C_WHITE);
    } else {
        str_cpy(b, "CURVE ", 10); fmt_int(b + str_len(b), pt ? sh->c[pt] : 0); cv_text(6, 172, &FONT_S, pt ? b : "K2: PICK POINT 2 OR MORE", pt ? C_AMB : C_DIM);
    }
    cv_text(6, 190, &FONT_XS, "BLACK KEYS FROM THE LEFT:", C_GRAY);
    cv_text(6, 204, &FONT_XS, "ADD DEL RESET FLIP FLAT BEND+ BEND-", C_GRAY);
    cv_text(6, 218, &FONT_XS, "THEN LFO 1 / LFO 2 PLAY THIS SHAPE", C_GRAY);
    if (ui_p[P_LFO(0, 0)] == 7 + ed_slot) cv_text(212, 152 - 14, &FONT_XS, "L1", C_HI);
    if (ui_p[P_LFO(1, 0)] == 7 + ed_slot) cv_text(224, 152 - 14, &FONT_XS, "L2", C_HI);
}
#endif

static void note_name(char *b, int n)
{
    static const char *const NN[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    n = n < 0 ? 0 : n > 127 ? 127 : n;
    str_cpy(b, NN[n % 12], 4);
    fmt_int(b + str_len(b), n / 12 - 1);
}

/* the 16 steps of the page: note, velocity bar, accent bar, slide / tie / chance marks, the playhead in blue, the held step outlined */
static void wui_steps(void)
{
    const wt_pat_t *q = cur_pat();
    char b[24];
    int j, len = q->len, pos = synth.seq.run ? synth.seq.pos : -1, held = wui.held;
    for (j = 0; j < 16; j++) {
        int i = wui.sp * 16 + j, x = (j & 7) * 30, y = 44 + (j >> 3) * 64;
        const wt_step_t *st = &q->step[i % WT_NSTEP];
        int in = i < len, outside = in && q->rsv[1] && (i < q->rsv[0] || i >= q->rsv[0] + q->rsv[1]);          /* outside the bar being looped: it does not play */
        int on = in && !outside && (st->flags & SF_ON) && (st->note[0] || (st->flags & SF_TIE));
        uint16_t edge = !in ? C_BG : i == pos ? C_YEL : i == held ? C_WHITE : on ? C_VIOLET : C_LINE;
        cv_rect(x + 2, y + 1, 26, 60, !in || outside ? C_BG : on ? C_VTINT : C_CELL);           /* a card: tinted when it has a note */
        cv_rect(x + 2, y + 1, 26, 2, edge);
        if (i == pos || i == held) { cv_rect(x + 2, y + 59, 26, 2, edge); cv_rect(x + 2, y + 1, 2, 60, edge); cv_rect(x + 26, y + 1, 2, 60, edge); }
        if (in && !outside && step_covered(i)) cv_rect(x + 2, y + 56, 26, 3, C_MINT);                 /* ... and through the steps it lasts over */
        if (!in) continue;
        if (!on) {
            fmt_int(b, i + 1);
            cv_text(x + 15 - text_w(&FONT_XS, b) / 2, y + 44, &FONT_XS, b, outside ? C_LINE : C_DIM);
            continue;
        }
        if (st->flags & SF_ACCENT) cv_rect(x + 4, y + 5, 22, 3, C_AMB);
        if (st->note[0]) {
            const felucca_font_t *ft;
            note_name(b, st->note[0] + (int)q->trans - 24);
            ft = text_w(&FONT_S, b) <= 26 ? &FONT_S : &FONT_XS;
            cv_text(x + 15 - text_w(ft, b) / 2, y + 9, ft, b, C_INK);
            {   int hgt = 6 + (st->vel * 30) / 127;
                cv_rect(x + 7, y + 54 - hgt, 16, hgt, (st->flags & SF_ACCENT) ? C_AMB : C_MINT);
            }
        }
        if (st->flags & SF_SLIDE) { cv_line(x + 4, y + 57, x + 26, y + 51, C_MODB); cv_line(x + 4, y + 58, x + 26, y + 52, C_MODB); }
        if ((st->flags & SF_ON) && st->note[0] && ((st->flags >> 4) & 15)) cv_rect(x + 14, y + 56, 16, 3, C_YEL);      /* a long note: a bar along the bottom ... */
        if (st->prob < 100) cv_rect(x + 23, y + 10, 4, 4, C_MODB);
    }
    if (held >= 0) {                                    /* the held step's values */
        const wt_step_t *st = &q->step[held % WT_NSTEP];
        int n;
        note_name(b, st->note[0] ? st->note[0] : wui.last_note);
        cv_text(6, 176, &FONT_S, b, C_HI);
        n = 44; cv_text(n, 176, &FONT_S, "VEL", C_GRAY); fmt_int(b, st->vel); cv_text(n + 30, 176, &FONT_S, b, C_HI);
        n = 100; cv_text(n, 176, &FONT_S, "GATE", C_GRAY); fmt_pct(b, st->gate); cv_text(n + 38, 176, &FONT_S, b, C_HI);
        n = 172; cv_text(n, 176, &FONT_S, "LEN", C_GRAY); fmt_int(b, step_len(held)); cv_text(n + 30, 176, &FONT_S, b, C_HI);
        cv_text(6, 194, &FONT_XS, "PRESS A KEY: THAT PITCH", C_HI);
        cv_text(6, 208, &FONT_XS, "K1 PITCH  K2 VEL  K3 GATE  K4 LENGTH", C_GRAY);
        cv_text(6, 222, &FONT_XS, "ENV ACCENT   LFO SLIDE   SAVE CLEAR", C_GRAY);
    } else if (wui.rec) {
        cv_text(6, 176, &FONT_S, "REC", RGB(255, 80, 70));
        cv_text(46, 176, &FONT_S, synth.seq.run ? "LIVE: KEYS WRITE THE NEAREST STEP" : "KEYS WRITE STEP BY STEP", C_HI);
        fmt_int(b, wui.rec_pos + 1); cv_text(6, 200, &FONT_XS, "NEXT STEP", C_GRAY); cv_text(70, 200, &FONT_XS, b, C_HI);
    } else {
        fmt_int(b, synth.seq.cur + 1);
        cv_text(6, 176, &FONT_S, "PATTERN", C_GRAY); cv_text(76, 176, &FONT_S, b, C_HI);
        cv_text(100, 176, &FONT_S, "LEN", C_GRAY); fmt_int(b, len); cv_text(132, 176, &FONT_S, b, C_HI);
        cv_text(160, 176, &FONT_S, "BPM", C_GRAY); fmt_int(b, ui_p[P_BPM]); cv_text(194, 176, &FONT_S, b, C_HI);
        if (q->rsv[1]) { fmt_int(b, wt_pat_loop_bar(q)); cv_text(6, 200, &FONT_XS, "LOOPING BAR", C_AMB); cv_text(80, 200, &FONT_XS, b, C_HI); cv_text(98, 200, &FONT_XS, "OF THE PATTERN", C_GRAY); }
        else cv_text(6, 200, &FONT_XS, "TAP A STEP  HOLD IT AND TURN K1-K4", C_GRAY);
        cv_text(6, 214, &FONT_XS, "BLACK KEYS PICK A PATTERN  PLAY STARTS", C_GRAY);
        if (len > 16) { fmt_int(b, wui.sp + 1); cv_text(200, 200, &FONT_XS, "PAGE", C_GRAY); cv_text(226 - text_w(&FONT_XS, b) + 6, 214, &FONT_XS, b, C_HI); }
    }
}

#if WT_W2
/* ---- the WT-2 sequencer screens (rc10): green terminal; colour only in the knobs, the velocity bars and red accents ---- */
#if WT_W2
#define C_SEQ_RED C_ACCENT                          /* accents: orange, not red (red is recording only) */
#else
#define C_SEQ_RED RGB(255, 48, 48)
#endif
#define C_KARC RGB(246, 161, 65)                    /* a knob's value arc */
static uint16_t vel_col(int v) { return v >= 127 ? C_SEQ_RED : v >= 104 ? RGB(255, 144, 32) : v >= 80 ? RGB(255, 224, 32) : v >= 48 ? RGB(176, 232, 48) : RGB(48, 208, 80); }
static void seq_box(int32_t x, int32_t y, int32_t w, int32_t h, int32_t t, uint16_t c)
{ cv_rect(x, y, w, t, c); cv_rect(x, y + h - t, w, t, c); cv_rect(x, y, t, h, c); cv_rect(x + w - t, y, t, h, c); }
static void seq_ctext(int32_t cx, int32_t y, const felucca_font_t *f, const char *s, uint16_t c) { cv_text(cx - text_w(f, s) / 2, y, f, s, c); }
static void seq_rtext(int32_t rx, int32_t y, const felucca_font_t *f, const char *s, uint16_t c) { cv_text(rx - text_w(f, s), y, f, s, c); }
/* rc13 (card 973, UI Designer's spec): the compressed sequencer layout. 48 x 22 cells at columns x 12 / 68 / 124 / 180 and rows
 * y 40 / 66 / 92 / 118; knobs centred at y 164 (r 18, 4 px); the hint rule at y 198 and two hint rows at y 204 / 222 */
#if WT_W2
#define SQ_CW 26
#define SQ_CH 48
#define SQ_X(j) (8 + ((j) & 7) * 28 + ((((j) & 7) >= 4) ? 2 : 0))
#define SQ_Y(j) (52 + ((j) >> 3) * 52)
#define SQ_KY 188
#else
#define SQ_CW 48
#define SQ_CH 22
#define SQ_X(j) (12 + ((j) & 3) * 56)
#define SQ_Y(j) (40 + ((j) >> 2) * 26)
#define SQ_KY 164
#endif
static void seq_dial(int32_t cx, const char *label, const char *val, int f)      /* a small knob: 4 px arc over 270 degrees, value inside, label below */
{
#if WT_W2
    { int slot = cx >= 180 ? 3 : cx >= 120 ? 2 : cx >= 70 ? 1 : 0; studio_card(slot, label, val, f, 0); }
    return;
#else
    arc(cx, SQ_KY, 18, -135, 135, 4, C_KTRACK);
    if (f > 0) arc(cx, SQ_KY, 18, -135, frac_deg(f), 4, C_KARC);
#endif
    seq_ctext(cx, SQ_KY - FONT_XS.h / 2, &FONT_XS, val, C_WHITE);
    seq_ctext(cx, SQ_KY + 19, &FONT_XS, label, C_WHITE);           /* label top y 183 */
}
#if WT_W2
/* GENERATE / SCULPT: spec bands on the existing terminal palette.
 * y 0-27 header, y 28-147 two rows of eight, y 148-171 status, y 172-239 knobs. */
static const char *se_scale_short(int s)
{
    static const char *const N[WT_NSCALES] = {"CHROM", "MAJOR", "MINOR", "DORIAN", "PHRYG", "LYDIAN", "MIXO", "LOCR",
                                              "HARM", "MEL", "MAJ P", "MIN P", "BLUES", "WHOLE", "PH DOM", "IN"};
    return N[s < 0 || s >= WT_NSCALES ? 0 : s];
}
static void se_knob(int32_t cx, const char *label, const char *val, int f)
{
    int slot = cx >= 180 ? 3 : cx >= 120 ? 2 : cx >= 70 ? 1 : 0;
    studio_card(slot, label, val, f, 0);
}
static void se_draw_tools(void)
{
    const wt_pat_t *q = cur_pat();
    char b[28], v[12];
    int j, len = se_len(), pos = synth.seq.run ? synth.seq.pos : -1, sel = wui.sel_down || wui.seq_arm;
    int lo, nn, gen = on_gen_page();
    se_scope_range(&lo, &nn);
    se_refresh_counts();
    b[0] = 'P'; fmt2(b + 1, synth.seq.cur + 1);
    studio_header(gen ? "GENERATE" : "SCULPT", b, 0);
    if (gen) {
        str_cpy(b, SE_ROOT_NAME[se_root], 4);
        { int n = (int)str_len(b); b[n++] = ' '; str_cpy(b + n, se_scale_short(se_scale), 8); }
    } else str_cpy(b, SE_SCOPE_NAME[se_scope], 8);
    seq_rtext(232, 34, &FONT_XS, b, C_MUTED);
    for (j = 0; j < 16; j++) {
        int i = wui.sp * 16 + j, x = 8 + (j & 7) * 28 + ((j & 7) >= 4 ? 2 : 0), y = 52 + (j >> 3) * 52;
        const wt_step_t *st = &q->step[i % WT_NSTEP];
        int in = i < len, note = in && se_is_note(st), tie = in && (se_is_tie(st) || (in && step_covered(i) && !note));
        uint16_t edge = i == pos ? C_INK : se_changed(i) ? C_ACCENT : note ? C_ACCENT_FILL : C_SURFACE;
        cv_rect(x, y, 26, 48, note ? C_ACCENT_FILL : C_SURFACE);
        if (i == pos || se_changed(i)) seq_box(x, y, 26, 48, 1, edge);
        if (!in) continue;
        if (note) {
            int h = 10 + (st->note[0] % 22);
            note_name(v, st->note[0] + (int)q->trans - 24);
            cv_text(x + 14 - text_w(&FONT_XS, v) / 2, y + 2, &FONT_XS, v, C_WHITE);
            cv_rect(x + 12, y + 48 - h, 3, h, C_TERM_FG);
            if (se_step_len(st) > 1) cv_rect(x + 3, y + 47, 10 + se_step_len(st) * 2, 2, C_WHITE);
            if (st->flags & SF_SLIDE) cv_line(x + 18, y + 42, x + 26, y + 34, C_WHITE);
            if (st->flags & SF_ACCENT) { cv_line(x + 3, y + 16, x + 7, y + 10, C_SEQ_RED); cv_line(x + 7, y + 10, x + 11, y + 16, C_SEQ_RED); }
        } else if (tie) {
            cv_rect(x + 2, y + 30, 23, 3, C_WHITE);
            cv_text(x + 6, y + 16, &FONT_XS, "SUS", C_GRAY);
        } else {
            fmt_int(v, i + 1);
            cv_text(x + 14 - text_w(&FONT_XS, v) / 2, y + 20, &FONT_XS, v, C_DIM);
        }
        if (se_pinned(i)) cv_rect(x + 22, y + 2, 3, 3, C_YEL);
        if (se_scope == SE_SCOPE_RANGE && i >= (se_r0 < se_r1 ? se_r0 : se_r1) && i <= (se_r0 < se_r1 ? se_r1 : se_r0))
            cv_rect(x, y + 50, 27, 2, C_YEL);
        (void)nn; (void)lo;
    }
    if (se_msg_t) str_cpy(b, se_msg, 16);
    else if (ui_p[P_SCALE_SEQ] && ui_p[P_SCALE] && ui_p[P_SCALE] != se_scale) str_cpy(b, "FM-1 SCALE WILL CHANGE", 24);
    else if (q->trans != 24) str_cpy(b, "PLAYBACK IS TRANSPOSED", 24);
    else {
        str_cpy(b, SE_ROOT_NAME[se_root], 4);
        { int n = (int)str_len(b); b[n++] = ' '; str_cpy(b + n, se_scale_short(se_scale), 8);
          n = (int)str_len(b); b[n++] = ' '; fmt_int(b + n, se_notes_n); n = (int)str_len(b); str_cpy(b + n, " NOTES", 8); }
    }
    cv_text(8, 160, &FONT_XS, b, C_INK);
    cv_text(8, 174, &FONT_XS, gen ? (sel ? "SEL: OCTAVE SPAN DENSITY MODE" : "K4 TURN GENERATES")
                                  : (sel ? "SEL: SCOPE RHYTHM SWING ROTATE" : "WHITE PIN  BLACK 1-4 HISTORY"), C_MUTED);

    if (gen) {
        if (!sel) {
            se_knob(36, "ROOT", SE_ROOT_NAME[se_root], se_root * 1000 / 11);
            se_knob(92, "SCALE", se_scale_short(se_scale), se_scale * 1000 / (WT_NSCALES - 1));
            se_knob(148, "RHYTHM", SE_RHY_NAME[se_rhy], se_rhy * 1000 / (SE_RHY_N - 1));
            se_knob(204, "ROLL", "TURN >", 0);
        } else {
            fmt_int(v, se_oct); se_knob(36, "OCTAVE", v, se_oct * 1000 / 5);
            fmt_int(v, se_span); se_knob(92, "SPAN", v, (se_span - 1) * 1000 / 2);
            fmt_int(v, se_dens); se_knob(148, "DENSITY", v, (se_dens - 1) * 1000 / 15);
            se_knob(204, "MODE", SE_MODE_NAME[se_mode], se_mode * 1000 / (SE_MODE_N - 1));
        }
    } else {
        if (!sel) {
            fmt_int(v, se_notes_n); se_knob(36, "NOTES", v, se_notes_n * 1000 / (len ? len : 1));
            fmt_int(v, se_slide_n); se_knob(92, "SLIDES", v, se_slide_n * 1000 / (len ? len : 1));
            fmt_int(v, se_sust_n); se_knob(148, "SUSTAIN", v, se_sust_n > 16 ? 1000 : se_sust_n * 1000 / 16);
            fmt_int(v, se_acc_n); se_knob(204, "ACCENTS", v, se_acc_n * 1000 / (len ? len : 1));
        } else {
            se_knob(36, "SCOPE", SE_SCOPE_NAME[se_scope], se_scope * 1000 / (SE_SCOPE_N - 1));
            se_knob(92, "RHYTHM", SE_RHY_NAME[se_srhy], se_srhy * 1000 / (SE_RHY_N - 1));
            fmt_pct(v, q->swing); se_knob(148, "SWING", v, (q->swing - 50) * 1000 / 25);
            se_knob(204, "ROTATE", "TURN", 0);
        }
    }
}
#endif
/* ---- hints (rc13): a button is a bright green chip with black text, a combo two chips joined by a white +, a knob a 12 px
 * hollow green circle and its green name (SELECT, K1..K4), the keyboard an outlined KEYS chip; the action in white after it ---- */
enum { H_BTN, H_COMBO, H_KNOB, H_KEYS };
typedef struct { uint8_t kind; const char *a, *b, *act; } hint_t;
static int32_t hint_chip(int32_t x, int32_t y, const char *name, int filled, int draw)
{
    int32_t w = text_w(&FONT_XS, name) + 8;
    if (draw) {
        if (filled) cv_rect(x, y, w, 16, C_TERM_FG); else seq_box(x, y, w, 16, 1, C_TERM_FG);
        cv_text(x + 4, y + 1, &FONT_XS, name, filled ? C_BLACK : C_TERM_FG);
    }
    return w;
}
static void hint_ring(int32_t x, int32_t y)             /* a 12 px circle, 2 px stroke, at x..x+11, y+2..y+13 */
{
    int i, j;
    for (j = 0; j < 12; j++)
        for (i = 0; i < 12; i++) {
            int dx = 2 * i - 11, dy = 2 * j - 11, d2 = dx * dx + dy * dy;
            if (d2 <= 144 && d2 > 64) cv_rect(x + i, y + 2 + j, 1, 1, C_TERM_FG);
        }
}
static int32_t hint_one(int32_t x, int32_t y, const hint_t *h, int draw)       /* draws one hint (or only measures it): its width */
{
    int32_t w;
    if (h->kind == H_KNOB) {
        if (draw) { hint_ring(x, y); cv_text(x + 14, y + 1, &FONT_XS, h->a, C_TERM_FG); }
        w = 14 + text_w(&FONT_XS, h->a);
    } else if (h->kind == H_COMBO) {
        w = hint_chip(x, y, h->a, 1, draw);
        if (draw) cv_text(x + w, y + 1, &FONT_XS, "+", C_WHITE);
        w += text_w(&FONT_XS, "+");
        w += hint_chip(x + w, y, h->b, 1, draw);
    } else w = hint_chip(x, y, h->kind == H_KEYS ? "KEYS" : h->a, h->kind == H_BTN, draw);
    if (draw) cv_text(x + w + 4, y + 1, &FONT_XS, h->act, C_WHITE);
    return w + 4 + text_w(&FONT_XS, h->act);
}
static int32_t hint_row(int32_t y, const hint_t *r, int n, int gap, int draw)   /* a row from x 4: its right edge */
{
    int32_t x = 4;
    int k;
    for (k = 0; k < n; k++) { if (k) x += gap; x += hint_one(x, y, &r[k], draw); }
    return x;
}
static void hint_rows(const hint_t *r1, int n1, const hint_t *r2, int n2, int gap)     /* the dim rule at y 198, rows at y 204 and 222 */
{
    cv_rect(0, 198, 240, 1, C_TERM_TRACK);
    (void)hint_row(204, r1, n1, gap, 1);
    (void)hint_row(222, r2, n2, gap, 1);
}
/* the hints of each screen (tests check every row fits: right edge <= 236) */
/* rc18 (card #1406): GRID says what a key does (tap: on / off, hold: edit) and where STEP EDIT and STEP ENTRY are; a held
 * step lists its buttons; STEP EDIT's knob pages are on OCT- / OCT+; STEP ENTRY's REC is the next step, SEQ leaves */
static const hint_t HG1[] = {{H_KEYS, 0, 0, "TAP ON/OFF  HOLD EDIT"}};
static const hint_t HG2[] = {{H_KNOB, "SELECT", 0, "STEP EDIT"}, {H_BTN, "REC", 0, "ENTRY"}};
static const hint_t HR1[] = {{H_KEYS, 0, 0, "WRITE THE NEAREST STEP"}};                             /* GRID, recording live (rc18, card #1414) */
static const hint_t HR2[] = {{H_KNOB, "K4", 0, "METRONOME"}, {H_BTN, "REC", 0, "DONE"}};
static const hint_t HR0[] = {{H_KEYS, 0, 0, "WRITE STEP BY STEP"}};                                 /* GRID, REC on with the sequencer stopped */
static const hint_t HH1[] = {{H_BTN, "ENV", 0, "ACCENT"}, {H_BTN, "LFO", 0, "SLIDE"}};              /* GRID with a step held */
static const hint_t HH2[] = {{H_BTN, "SAVE", 0, "CLEAR"}, {H_BTN, "OCT -/+", 0, "OCTAVE"}};
static const hint_t HE1[] = {{H_KNOB, "SELECT", 0, "STEP"}, {H_KEYS, 0, 0, "NOTE"}};
static const hint_t HE2[] = {{H_BTN, "OCT -/+", 0, "KNOBS"}, {H_COMBO, "SEL", "REC", "CLEAR"}};
static const hint_t HL1[] = {{H_KNOB, "SELECT", 0, "STEP"}, {H_KNOB, "K4", 0, "LOCK"}};             /* STEP EDIT 2/3 */
static const hint_t HL2[] = {{H_BTN, "OCT -/+", 0, "KNOBS"}, {H_COMBO, "SEL", "REC", "UNLOCK"}};
static const hint_t HK1[] = {{H_KNOB, "SELECT", 0, "STEP"}, {H_KNOB, "K1-K4", 0, "THIS STEP"}};     /* STEP EDIT 3/3 */
static const hint_t HN1[] = {{H_KEYS, 0, 0, "WRITE NOTE"}, {H_BTN, "REC", 0, "NEXT STEP"}};
static const hint_t HN2[] = {{H_BTN, "OCT-", 0, "REST"}, {H_BTN, "OCT+", 0, "TIE"}, {H_BTN, "SEQ", 0, "DONE"}};
static const hint_t HA1[] = {{H_KEYS, 0, 0, "TOGGLE ACCENT"}, {H_KNOB, "SELECT", 0, "PAGE"}};
static const hint_t HA2[] = {{H_BTN, "SEQ", 0, "DONE"}};
static const hint_t HB1[] = {{H_KNOB, "K1", 0, "LOW ALERT"}, {H_BTN, "HOME", 0, "BACK"}};
#define NH(a) ((int)(sizeof a / sizeof a[0]))
static void seq_cursor(int cur, int sp)                 /* the white cursor: 3 px outside the cell, or on the cell's edge (2 px inside an accent's red outline). Drawn last */
{
    const wt_pat_t *q = cur_pat();
    int j = cur - sp * 16;
    int32_t x, y;
    const wt_step_t *st;
    if (cur < 0 || j < 0 || j > 15 || cur >= seq_len()) return;
    x = SQ_X(j); y = SQ_Y(j); st = &q->step[cur % WT_NSTEP];
    if (st->note[0] && (st->flags & SF_ACCENT) && !(q->rsv[1] && (cur < q->rsv[0] || cur >= q->rsv[0] + q->rsv[1]))) seq_box(x, y, SQ_CW, SQ_CH, 1, C_INK);
    else seq_box(x - 1, y - 1, SQ_CW + 2, SQ_CH + 2, 1, C_INK);
}
static void seq_note_label(char *b, const wt_step_t *st, int trans)     /* "C3", a chord "C3+2" */
{
    int k, more = 0, n;
    note_name(b, st->note[0] + trans);
    for (k = 1; k < 4; k++) if (st->note[k]) more++;
    if (more) { n = (int)str_len(b); b[n++] = '+'; b[n++] = (char)('0' + more); b[n] = 0; }
}
static void seq_cell(const wt_pat_t *q, int sp, int j, int pos, int cur)
{
    int i = sp * 16 + j, len = seq_len();
    int32_t x = SQ_X(j), y = SQ_Y(j);
    const wt_step_t *st = &q->step[i % WT_NSTEP];
    int outside, note, on, tie, acc, play, filled;
    uint16_t ink;
    char b[12];
    if (i >= len) return;                                               /* past the pattern's end: nothing */
    outside = q->rsv[1] && (i < q->rsv[0] || i >= q->rsv[0] + q->rsv[1]);      /* outside the bar being looped: it does not play */
    note = !outside && st->note[0];
    on = note && (st->flags & SF_ON);
    tie = !outside && !st->note[0] && (st->flags & (SF_ON | SF_TIE)) == (SF_ON | SF_TIE);
    acc = note && (st->flags & SF_ACCENT);
    play = i == pos;
    filled = on || tie;
#if WT_W2
    cv_rect(x, y, SQ_CW, SQ_CH, play ? C_INK : filled ? C_ACCENT_FILL : ((i & 3) == 0 ? C_SURFACE_HI : C_SURFACE));
    if (play) seq_box(x, y, SQ_CW, SQ_CH, 1, C_INK);
    ink = play ? C_ACCENT_INK : C_INK;
#else
    cv_rect(x, y, SQ_CW, SQ_CH, play ? C_TERM_FG : filled ? C_TERM_TRACK : C_BLACK);
    seq_box(x, y, SQ_CW, SQ_CH, 1, filled || play ? C_TERM_FG : C_TERM_TRACK);
    if (acc) seq_box(x - 2, y - 2, SQ_CW + 4, SQ_CH + 4, 2, C_SEQ_RED);  /* an accent: a 2 px red outline around the cell (the playhead fills the cell inside it) */
    ink = play ? C_BLACK : C_WHITE;
#endif
    if (note) {
        const felucca_font_t *ft;
        seq_note_label(b, st, (int)q->trans - 24);
        ft = text_w(&FONT_S, b) <= (WT_W2 ? 24 : 32) ? &FONT_S : text_w(&FONT_XS, b) <= (WT_W2 ? 24 : 32) ? &FONT_XS : &FONT_T;
        cv_text(x + SQ_CW / 2 - text_w(ft, b) / 2, y + (WT_W2 ? 16 : 2), ft, b, on ? ink : play ? (WT_W2 ? C_ACCENT_INK : C_BLACK) : (WT_W2 ? C_MUTED : C_TERM_FG));
    } else if (tie) cv_text(x + SQ_CW / 2 - text_w(&FONT_XS, "TIE") / 2, y + (WT_W2 ? 16 : 2), &FONT_XS, "TIE", ink);
#if WT_W2
    if (acc) { cv_rect(x + SQ_CW - 6, y + 3, 5, 1, C_INK); cv_rect(x + SQ_CW - 5, y + 4, 3, 1, C_INK); cv_rect(x + SQ_CW - 4, y + 5, 1, 1, C_INK); }
    if (tie) {
        if (j & 7) cv_rect(x - 2, y + 40, 2, 3, C_ACCENT);
        cv_rect(x, y + 40, SQ_CW, 3, C_ACCENT);
    }
    if (filled && lk_on_step(lk_pat_of(q), i)) cv_rect(x + 8, y + 13, 3, 3, C_AMBER);
#else
    if (tie) {                                                          /* a tie: a white connector from the gap before it (never red; black on the playhead's fill) */
        if (j & 3) cv_rect(x - 8, y + 18, 8, 3, C_WHITE);
        cv_rect(x, y + 18, 40, 3, play ? C_BLACK : C_WHITE);
    }
#endif
    else if (filled) {                                                  /* the velocity bar, inside its own cell (4..36), y+18..y+20 */
        int v = st->vel, w;
        w = ((WT_W2 ? 18 : 32) * v + 63) / 127; if (w < 4) w = 4; if (w > (WT_W2 ? 18 : 32)) w = WT_W2 ? 18 : 32;
        cv_rect(x + 4, y + (WT_W2 ? 40 : 18), w, 3, WT_W2 ? C_ACCENT : vel_col(v));
    }
    if (filled && st->prob != 100) seq_box(x + 3, y + (WT_W2 ? 12 : 4), 4, 4, 1, ink);  /* a chance or a trig condition */
#if !WT_W2
    if (filled && lk_on_step(lk_pat_of(q), i)) cv_rect(x + 40, y + 17, 4, 4, ink);     /* rc12: parameter locks on the step */
    if (note && (st->flags & SF_SLIDE)) cv_line(x + 39, y + 9, x + 44, y + 4, ink);
#else
    if (note && (st->flags & SF_SLIDE)) cv_line(x + 18, y + 36, x + 24, y + 32, C_INK);
#endif
    (void)cur;
}
static void wui_seq(void)
{
    static const char *const TITLE[4] = {"STEPS", "STEP EDIT", "STEP ENTRY", "ACCENT"};
    const wt_pat_t *q = cur_pat();
    char b[24], t[16];
    int j, len = seq_len(), maxp = (len - 1) / 16, sp = wui.sp > maxp ? maxp : wui.sp, m = wui.smode & 3, n;
    int pos = synth.seq.run ? synth.seq.pos : -1, cur = (m == SM_EDIT || m == SM_ENTRY) ? seq_cur() : m == SM_GRID ? wui.held : -1;     /* (GRID: the held step gets the white box) */
    /* the header: the mode, the pattern and the page, then what the mode needs */
#if WT_W2
    { char pn[8]; pn[0] = 'P'; fmt2(pn + 1, synth.seq.cur + 1); studio_header(TITLE[m], pn, 0); }
#else
    cv_text(8, 4, &FONT_M, TITLE[m], C_WHITE);
#endif
    b[0] = 'P'; fmt2(b + 1, synth.seq.cur + 1);
    if (m != SM_GRID) { n = (int)str_len(b); b[n++] = ' '; b[n++] = 'P'; b[n++] = 'G'; fmt_int(b + n, sp + 1); n = (int)str_len(b); b[n++] = '/'; fmt_int(b + n, maxp + 1); }
#if !WT_W2
    seq_rtext(232, 2, &FONT_S, b, C_WHITE);
#endif
    if (m == SM_GRID) {                                                 /* rc18: "PG 1/4", after REC LIVE or LOOP BAR 2 when that is so (the knobs' row is the four dials now) */
        b[0] = 0;
        if (wui.rec) str_cpy(b, synth.seq.run ? "REC LIVE  " : "REC  ", 12);    /* (stopped, the keys write step by step) */
        else if (q->rsv[1]) { str_cpy(b, "LOOP BAR ", 12); fmt_int(b + 9, wt_pat_loop_bar(q)); n = (int)str_len(b); b[n++] = ' '; b[n++] = ' '; b[n] = 0; }
        n = (int)str_len(b); b[n++] = 'P'; b[n++] = 'G'; b[n++] = ' '; fmt_int(b + n, sp + 1); n = (int)str_len(b); b[n++] = '/'; fmt_int(b + n, maxp + 1);
    }
    else if (m == SM_EDIT) {                                            /* "S05  C4" or "S05  ---" */
        const wt_step_t *st = &q->step[cur % WT_NSTEP];
        b[0] = 'S'; fmt2(b + 1, cur + 1); b[3] = ' '; b[4] = ' ';
        if (st->note[0]) seq_note_label(b + 5, st, (int)q->trans - 24); else str_cpy(b + 5, "---", 4);
        n = (int)str_len(b); b[n++] = ' '; b[n++] = ' '; b[n++] = (char)('1' + wui.kpage % SEQ_KPAGES); b[n++] = '/'; b[n++] = (char)('0' + SEQ_KPAGES); b[n] = 0;   /* rc13 review: the knob page here, "S05  C4  1/3", not on the knob row */
    }
    else if (m == SM_ENTRY) { str_cpy(b, "INC ", 8); fmt_int(b + 4, E_INC[wui.e_inc & 3]); n = (int)str_len(b); b[n++] = ' '; b[n++] = ' '; b[n++] = 'S'; fmt2(b + n, cur + 1); }
    else { int a = 0; for (j = 0; j < 16; j++) { int si = sp * 16 + j; if (si < len && q->step[si].note[0] && (q->step[si].flags & SF_ACCENT)) a++; } fmt_int(b, a); str_cpy(b + str_len(b), " ON", 4); }
#if WT_W2
    if (m == SM_EDIT) {
        char kp[8]; kp[0] = (char)('1' + wui.kpage % SEQ_KPAGES); kp[1] = '/'; kp[2] = (char)('0' + SEQ_KPAGES); kp[3] = 0;
        cv_text(8, 32, &FONT_B, b, C_INK);
        seq_rtext(232, 34, &FONT_XS, kp, C_MUTED);
    } else {
        cv_text(8, 32, &FONT_B, ui_p[P_SCALE] ? wt_scale_names[ui_p[P_SCALE] % WT_NSCALES] : "CHROMATIC", C_INK);
        { char bar[12]; str_cpy(bar, "BAR ", 8); fmt_int(bar + 4, sp + 1); seq_rtext(232, 34, &FONT_XS, bar, C_MUTED); }
    }
#else
    seq_rtext(232, 18, &FONT_S, b, C_WHITE);
    cv_rect(0, 36, 240, 2, C_TERM_FG);
#endif
    for (j = 0; j < 16; j++) seq_cell(q, sp, j, pos, cur);
    seq_cursor(cur, sp);
    if (m == SM_GRID) {
        if (wui.held >= 0) {                                            /* rc18 (card #1406): a step held: K1 NOTE K2 VEL K3 NOTE LEN K4 GATE, as dials */
            const wt_step_t *st = &q->step[wui.held % WT_NSTEP];
            int L = step_len(wui.held), nn = st->note[0] ? st->note[0] : wui.last_note;
            note_name(b, nn + (int)q->trans - 24); seq_dial(36, "NOTE", b, nn * 1000 / 127);
            fmt_int(b, st->vel); seq_dial(92, "VEL", b, st->vel * 1000 / 127);
            fmt_int(b, L); seq_dial(148, "NOTE LEN", b, (L - 1) * 1000 / 15);
            fmt_pct(b, st->gate); seq_dial(204, "GATE", b, st->gate * 10);
#if !WT_W2
            hint_rows(HH1, NH(HH1), HH2, NH(HH2), 8);
#endif
        } else {                                                        /* rc18: nothing held: K1 PAT LEN K2 RATE K3 BPM K4 METRONOME (the knobs set them) */
            fmt_int(b, len); seq_dial(36, "PAT LEN", b, (len - 1) * 1000 / (WT_NSTEP - 1));
            seq_dial(92, "RATE", E_RATE[q->rate & 3], (q->rate & 3) * 1000 / 3);
            fmt_int(b, ui_p[P_BPM]); seq_dial(148, "BPM", b, (ui_p[P_BPM] - pmin(P_BPM)) * 1000 / (pmax(P_BPM) - pmin(P_BPM)));
            seq_dial(204, "METRONOME", wui.metro_on ? "ON" : "OFF", wui.metro_on ? 1000 : 0);
#if !WT_W2
            if (wui.rec && synth.seq.run) hint_rows(HR1, NH(HR1), HR2, NH(HR2), 8);     /* recording live: what the keys write, and where the metronome is */
            else if (wui.rec) hint_rows(HR0, NH(HR0), HR2, NH(HR2), 8);
            else hint_rows(HG1, NH(HG1), HG2, NH(HG2), 8);
#endif
        }
    } else if (m == SM_EDIT) {
        const wt_step_t *st = &q->step[cur % WT_NSTEP];
        if (wui.kpage == 0) {
            if (st->note[0]) seq_note_label(b, st, (int)q->trans - 24); else str_cpy(b, "--", 4);
            seq_dial(36, "NOTE", b, st->note[0] ? st->note[0] * 1000 / 127 : 0);
            fmt_int(b, st->vel); seq_dial(92, "VEL", b, st->vel * 1000 / 127);
            fmt_pct(b, st->gate); seq_dial(148, "GATE", b, st->gate * 10);
            if (st->prob > 100) wt_tc_name(st->prob, t); else fmt_pct(t, st->prob);
            seq_dial(204, "COND", t, ((st->prob < 5 ? 5 : st->prob > 180 ? 180 : st->prob) - 5) * 1000 / 175);
        } else if (wui.kpage == 1) {
            int L = ((st->flags >> 4) & 15) + 1;
            fmt_int(b, L); seq_dial(36, "NOTE LEN", b, (L - 1) * 1000 / 15);
            seq_dial(92, "SLIDE", (st->flags & SF_SLIDE) ? "ON" : "OFF", (st->flags & SF_SLIDE) ? 1000 : 0);
            seq_dial(148, "TIE", (st->flags & SF_TIE) ? "ON" : "OFF", (st->flags & SF_TIE) ? 1000 : 0);
            {   /* rc12 K4 LOCK: the parameter's tag and its locked value as % of its range (signed for a centred one), or OFF:
                 * "C 62" in the dial as drawn in the spec; when that is wider than the dial, the number alone and "LOCK XA" below */
                int lp = lk_pat_of(q), ls = wui.lk_sel % NLKP, id = lkp_id[ls], li = id >= 0 ? lk_find(lp, cur, id) : -1, f = 0, k2;
                char lb[12];
                str_cpy(t, LKP[ls].tag, 8); k2 = (int)str_len(t); t[k2++] = ' ';
                if (li >= 0) {
                    int v = ui_lk[lp][li].value, lo = pmin(id), hi = pmax(id);
                    fmt_int(t + k2, lo < 0 ? v * 100 / hi : (v - lo) * 100 / (hi - lo));
                    f = (v - lo) * 1000 / (hi - lo); if (f < 1) f = 1;
                } else str_cpy(t + k2, "OFF", 4);
                if (text_w(&FONT_XS, t) <= 30) seq_dial(204, "LOCK", t, f);
                else { str_cpy(lb, "LOCK ", 12); str_cpy(lb + 5, LKP[ls].tag, 6); seq_dial(204, lb, t + k2, f); }
            }
        } else {                                                        /* rc18, 3/3: this step's own CUTOFF, RESONANCE, DRIVE, A WT POS (locks): "--" = the sound's value */
            int lp = lk_pat_of(q), k3;
            for (k3 = 0; k3 < 4; k3++) {
                int id = lkp_id[KP3[k3]], li = id >= 0 ? lk_find(lp, cur, id) : -1, f = 0;
                if (li >= 0) {
                    int v = ui_lk[lp][li].value, lo = pmin(id), hi = pmax(id);
                    fmt_int(b, lo < 0 ? v * 100 / hi : (v - lo) * 100 / (hi - lo));
                    f = (v - lo) * 1000 / (hi - lo); if (f < 1) f = 1;
                } else str_cpy(b, "--", 4);
                seq_dial(36 + k3 * 56, KP3_LABEL[k3], b, f);
            }
        }
#if !WT_W2
        if (wui.kpage == 0) hint_rows(HE1, NH(HE1), HE2, NH(HE2), 8);
        else if (wui.kpage == 1) hint_rows(HL1, NH(HL1), HL2, NH(HL2), 8);
        else hint_rows(HK1, NH(HK1), HL2, NH(HL2), 8);
#endif
    } else if (m == SM_ENTRY) {
        if (wui.e_vel) fmt_int(b, wui.e_vel); else str_cpy(b, "PLAY", 8);
        seq_dial(36, "VEL", b, wui.e_vel * 1000 / 127);
        fmt_pct(b, wui.e_gate); seq_dial(92, "GATE", b, wui.e_gate * 10);
        fmt_int(b, wui.e_len); seq_dial(148, "NOTE LEN", b, (wui.e_len - 1) * 1000 / 15);
        fmt_int(b, E_INC[wui.e_inc & 3]); seq_dial(204, "INC", b, (wui.e_inc & 3) * 1000 / 3);
#if !WT_W2
        hint_rows(HN1, NH(HN1), HN2, NH(HN2), 8);
#endif
    } else {
        fmt_pct(b, ui_p[P_ACCENT] / 10); seq_dial(36, "AMOUNT", b, ui_p[P_ACCENT]);
        seq_box(68, 148, 164, 43, 1, C_TERM_TRACK);
        seq_ctext(150, 158, &FONT_XS, "WHITE KEY 1-16", C_WHITE);
        seq_ctext(150, 174, &FONT_XS, "TOGGLES ACCENT", C_WHITE);
#if !WT_W2
        hint_rows(HA1, NH(HA1), HA2, NH(HA2), 6);
#endif
    }
}

/* ---- rc18 (card #1408): MOD MATRIX (GLOBAL, after PERFORM) and PERFORM's macro rows ----
 * MOD MATRIX: the eight slots as rows: number, source > destination, amount. The cursor row is a green bar; a slot doing
 * nothing (no source, no destination or no amount) is dim. K1 moves the cursor, K2 / K3 / K4 edit that slot.
 * PERFORM: one row per macro: a small dial with its value, its name, and under the name every destination the matrix
 * sends it to ("NOT ASSIGNED" when none), so what a macro does is on the screen where its knob is. */
#define MX_Y0 42
#define MX_PITCH 19
static const hint_t HM1[] = {{H_KNOB, "K1", 0, "SLOT"}, {H_KNOB, "K2", 0, "SOURCE"}};
static const hint_t HM2[] = {{H_KNOB, "K3", 0, "DEST"}, {H_KNOB, "K4", 0, "AMOUNT"}};
static const hint_t HP1[] = {{H_KNOB, "K1-K4", 0, "MACROS"}, {H_BTN, "GLO", 0, "MOD MATRIX"}};
static void wui_matrix(void)
{
    char b[16];
    int i;
    for (i = 0; i < 8; i++) {
        int32_t y = MX_Y0 + i * MX_PITCH;
        int on = i == (wui.mx_row & 7), used = mx_used(i), sv = ui_p[P_MX(i, 0)], dv = ui_p[P_MX(i, 1)], a = ui_p[P_MX(i, 2)], n = 0;
        uint16_t c = on ? C_BLACK : used ? C_WHITE : C_TERM_FG;
        if (on) cv_rect(4, y, 232, MX_PITCH - 1, C_TERM_FG);
        b[0] = (char)('1' + i); b[1] = 0;
        cv_text(10, y + 1, &FONT_XS, b, on ? C_BLACK : C_TERM_FG);
        cv_text(28, y + 1, &FONT_XS, wt_src_names[(sv < 0 ? 0 : sv) % S_COUNT], c);
        cv_text(76, y + 1, &FONT_XS, ">", on ? C_BLACK : C_TERM_FG);
        cv_text(90, y + 1, &FONT_XS, wt_dst_names[(dv < 0 ? 0 : dv) % D_COUNT], c);
        if (a > 0) b[n++] = '+';
        fmt_pct(b + n, a / 10);
        seq_rtext(230, y + 1, &FONT_XS, b, c);
    }
#if !WT_W2
    hint_rows(HM1, NH(HM1), HM2, NH(HM2), 8);
#endif
}
/* rc18 (card #1414): the METRONOME page (SEQ's last): the pop-up's three settings as the page's dials */
static void raw_dial(int32_t cx, int32_t cy, const char *label, const char *val, int f)
{
    const felucca_font_t *ft = text_w(&FONT_B, val) <= 51 ? &FONT_B : text_w(&FONT_S, val) <= 51 ? &FONT_S : &FONT_XS;
#if WT_W2
    (void)ft; (void)cy;
    studio_card(cx < 100 ? 0 : cx < 160 ? 1 : 2, label, val, f, 0);
#else
    arc(cx, cy, 34, -135, 135, 4, C_KTRACK);
    arc(cx, cy, 34, -135, frac_deg(f), 4, C_AMB);
    arc_dot(cx, cy, 34, frac_deg(f), 7, C_HI);
    cv_text(cx - text_w(ft, val) / 2, cy - ft->h / 2 + 1, ft, val, C_HI);
    cv_text(cx - text_w(&FONT_S, label) / 2, cy + 40, &FONT_S, label, C_GRAY);
#endif
}
static void wui_metro(void)
{
    char b[8];
    const wpage_t *pg = &PAGES[wui.page];
#if WT_W2
    raw_dial(60, 78, pg->l[0], wui.metro_on ? "ON" : "OFF", wui.metro_on ? 1000 : 0);
    fmt_int(b, wui.metro_volume); raw_dial(122, 78, pg->l[1], b, wui.metro_volume * 10);
    raw_dial(180, 168, pg->l[2], wui.metro_countin ? "1 BAR" : "OFF", wui.metro_countin ? 1000 : 0);
#else
    raw_dial(60, 84, pg->l[0], wui.metro_on ? "ON" : "OFF", wui.metro_on ? 1000 : 0);
    fmt_int(b, wui.metro_volume); raw_dial(180, 84, pg->l[1], b, wui.metro_volume * 10);
    raw_dial(60, 184, pg->l[2], wui.metro_countin ? "1 BAR" : "OFF", wui.metro_countin ? 1000 : 0);
#endif
    cv_text(8, 80, &FONT_XS, "CLICKS WHILE PLAY RUNS", C_MUTED);
    cv_text(8, 98, &FONT_XS, "4/4, ACCENT ON 1", C_INK);
    cv_text(124, 204, &FONT_XS, "COUNT-IN: REC", C_TERM_FG);
    cv_text(124, 220, &FONT_XS, "FROM STOP.", C_TERM_FG);
}
static void wui_macros(void)
{
    char b[16];
    int m, i;
    for (m = 0; m < 4; m++) {
        int id = pid[wui.page][m], n = 0;
        int32_t cy = 62 + m * 42, x = 58;
        if (id < 0) continue;
        wui_value(b, id, ui_p[id]);
#if WT_W2
        knob_art(28, cy, 18, (ui_p[id] - pmin(id)) * 1000 / (pmax(id) - pmin(id)), 0, -1, -1, -1, 0, C_KORANGE);       /* rc25: the Oscillator page's knob, kept in its column */
        cv_text(232 - text_w(&FONT_S, b), cy - 17, &FONT_S, b, C_KORANGE);                                          /* the value beside the name, no longer inside the ring */
#else
        arc(28, cy, 18, -135, 135, 4, C_KTRACK);
        if (ui_p[id] > pmin(id)) arc(28, cy, 18, -135, frac_deg((ui_p[id] - pmin(id)) * 1000 / (pmax(id) - pmin(id))), 4, C_KARC);
        seq_ctext(28, cy - FONT_XS.h / 2, &FONT_XS, b, C_WHITE);
#endif
        cv_text(58, cy - 17, &FONT_S, PAGES[wui.page].l[m], C_WHITE);
        for (i = 0; i < 8; i++)
            if (mx_used(i) && ui_p[P_MX(i, 0)] == S_MAC1 + m) {
                const char *dn = wt_dst_names[ui_p[P_MX(i, 1)] % D_COUNT];
                int32_t w = text_w(&FONT_XS, dn);
                if (x + w > 214) { cv_text(x, cy + 1, &FONT_XS, "...", C_TERM_FG); break; }     /* more than fit: the matrix page has them all */
                cv_text(x, cy + 1, &FONT_XS, dn, C_TERM_FG);
                x += w + 8; n++;
            }
        if (!n) cv_text(58, cy + 1, &FONT_XS, "NOT ASSIGNED", C_KTRACK);
    }
    cv_rect(0, 216, 240, 1, C_TERM_TRACK);
    (void)hint_row(222, HP1, NH(HP1), 8, 1);
}

/* ---- rc13 (card 970, UI Designer's spec): the BATTERY page (GLOBAL, after PERFORMANCE) and the low-battery dot ---- */
static int32_t rr_inset(int32_t r, int32_t t)           /* a rounded corner of radius r: how far row t (from the edge) starts in */
{
    int32_t i;
    if (t >= r) return 0;
    for (i = 0; i < r; i++) { int32_t a = 2 * r - 2 * i - 1, c = 2 * r - 2 * t - 1; if (a * a + c * c <= 4 * r * r) return i; }
    return r;
}
static void rr_outline(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, int32_t th, uint16_t c)   /* a rounded rectangle's outline, th px */
{
    int32_t row;
    for (row = 0; row < h; row++) {
        int32_t t = row < h - 1 - row ? row : h - 1 - row, o = rr_inset(r, t);
        if (row < th || row >= h - th) { cv_rect(x + o, y + row, w - 2 * o, 1, c); continue; }
        {   int32_t ti = t - th, ri = r - th, ii = th + (ri > 0 ? rr_inset(ri, ti) : 0);
            cv_rect(x + o, y + row, ii - o, 1, c);
            cv_rect(x + w - ii, y + row, ii - o, 1, c);
        }
    }
}
static void wui_batt(void)
{
    char b[8];
    int pct = batt_pct(), usb = batt_usb_power(), thr = wui.batt_thr, low = !usb && pct >= 0 && thr > 0 && pct <= thr;   /* red as the dot: not on USB power */
    int32_t lw, pw, lx;
    cv_text(8, 4, &FONT_M, "BATTERY", C_WHITE);
    cv_rect(0, 36, 240, 2, C_TERM_FG);
    rr_outline(48, 56, 128, 56, 8, 3, C_WHITE);                         /* the body 128 x 56, 3 px, radius 8; the nub */
    cv_rect(176, 72, 6, 24, C_WHITE);
    if (pct > 0 && !usb) { int32_t fw = (116 * pct + 50) / 100;   /* rc13 review3: on USB the level is unknown, so the outline stays empty */
        cv_rect(54, 62, fw, 44, low ? C_AMBER : C_ACCENT); }   /* the fill, inset 6 px */
    if (pct >= 0 && !usb) fmt_int(b, pct); else str_cpy(b, "--", 4);   /* rc13 review: on USB the reading is the charging voltage, so --% */
    lw = text_w(&FONT_L, b); pw = text_w(&FONT_M, "%"); lx = 120 - (lw + 2 + pw) / 2;
    cv_text(lx, 114, &FONT_L, b, C_WHITE);                              /* L digits and an M %, on one baseline */
    cv_text(lx + lw + 2, 114 + FONT_L.h - FONT_M.h - 2, &FONT_M, "%", C_WHITE);
    seq_ctext(120, 154, &FONT_S, usb ? "ON USB POWER" : pct < 0 ? "NO READING" : "ON BATTERY", C_WHITE);   /* (charging cannot be detected: no bolt, no CHARGING / FULL) */
    if (thr) fmt_pct(b, thr); else str_cpy(b, "OFF", 4);
    seq_dial(36, "LOW ALERT", b, thr * 1000 / BATT_THR_MAX);
#if !WT_W2
    hint_rows(HB1, NH(HB1), 0, 0, 8);
#endif
}
static void batt_dot(void)                              /* low battery: amber BAT in the header, drawn last */
{
    cv_text(168, 7, &FONT_XS, "BAT", C_AMBER);
}
#endif

#if !WT_NODRUMS
/* a dial drawn from a text and a fraction (per mille): the drum pots */
static void wui_dial_raw(const char *label, const char *val, int f, int bipolar, int32_t cx, int32_t cy, int32_t r, uint16_t col)
{
    int f0 = bipolar ? 500 : 0;
    arc(cx, cy, r, -135, 135, 4, C_LINE);       /* track and value arc, one pixel thicker */
    if (f >= f0) arc(cx, cy, r, frac_deg(f0), frac_deg(f), 4, C_AMB); else arc(cx, cy, r, frac_deg(f), frac_deg(f0), 4, C_AMB);
    arc_dot(cx, cy, r, frac_deg(f), 7, C_HI);
    {   int32_t mw = r * 3 / 2;
        const felucca_font_t *ft = text_w(&FONT_B, val) <= mw ? &FONT_B : text_w(&FONT_S, val) <= mw ? &FONT_S : &FONT_XS;
        cv_text(cx - text_w(ft, val) / 2, cy - ft->h / 2 + 1, ft, val, col);
    }
    {   const felucca_font_t *lf = text_w(&FONT_S, label) <= 110 ? &FONT_S : &FONT_XS;
        cv_text(cx - text_w(lf, label) / 2, cy + r + 6, lf, label, C_GRAY);
    }
}

static void wui_dsound(void)                    /* SOUND pages: the track, then three of its pots */
{
    int kit = ui_p[P_DR_KIT] & 1, t = wui.dtrack, k, n = wt_drums_nparams(kit, t);
    char b[16];
    wui_dial_raw("TRACK", wt_drums_track_name(kit, t), t * 1000 / (WT_DTRACKS - 1), 0, 60, 84, 34, C_HI);
    for (k = 0; k < 3; k++) {
        int i = (wui.page - dsound_first()) * 3 + k;
        int32_t cx = 60 + ((k + 1) & 1) * 120, cy = 84 + ((k + 1) >> 1) * 100;
        if (i < n && i < 12) {
            const x0x_param_t *pp = wt_drums_param(kit, t, i);
            int v = dmir[kit][t][i];
            if (pp->names && v <= pp->max) str_cpy(b, pp->names[v], 15);
            else if (pp->max == 127) fmt_pct(b, v * 100 / 127);
            else fmt_int(b, v);
            wui_dial_raw(pp->name, b, pp->max ? v * 1000 / pp->max : 0, 0, cx, cy, 34, C_HI);
        }
    }
}

/* the drum grid: 11 tracks x 16 steps, the playhead blue, the selected track marked, a track's label flashes when it sounds */
static void wui_dsteps(void)
{
    const wt_dpat_t *q = dpat();
    int kit = ui_p[P_DR_KIT] & 1, t, j, pos = drums.run ? drums.pos : -1, len = q->len;
    char b[24];
    for (t = 0; t < WT_DTRACKS; t++) {
        int y = 44 + t * 13, sel = t == wui.dtrack, mute = drums.mute[t] == 1, solo = drums.mute[t] == 2;
        const char *nm = wt_drums_track_name(kit, t);
        if (sel) cv_rect(0, y, 28, 12, C_DIM);
        cv_text(3, y - 1, &FONT_XS, nm, dflash[t] ? C_WHITE : solo ? RGB(120, 255, 140) : sel ? C_HI : mute ? C_LINE : C_GRAY);
        for (j = 0; j < 16; j++) {
            int i = wui.dsp * 16 + j, x = 30 + j * 13, in = i < len && i < WT_DSTEPS, v = in ? q->st[t][i] : 0;
            int outside = in && q->llen && (i < q->lstart || i >= q->lstart + q->llen);                       /* outside the bar being looped */
            uint16_t c = !in || outside ? RGB(14, 14, 18) : (i & 3) == 0 ? RGB(34, 34, 42) : RGB(24, 24, 30);
            if (outside) v = 0;
            if (v) c = (v & DS_ACCENT) ? C_HI : dx_get(q, t, i) & DX_SOFT ? RGB(130, 90, 230) : C_AMB;
            cv_rect(x, y, 12, 11, c);
            if (v) cv_rect(x + 1, y + 10 - (((v & 127) * 8) >> 7), 10, 1, C_WHITE);               /* its velocity, a line */
            if (i == pos) cv_rect(x, y + 11, 12, 1, C_MODB);
            if (i == wui.dheld && t == wui.dtrack) { cv_rect(x - 1, y - 1, 14, 1, C_WHITE); cv_rect(x - 1, y + 11, 14, 1, C_WHITE); }
        }
    }
    if (pos >= wui.dsp * 16 && pos < wui.dsp * 16 + 16) cv_rect(30 + (pos - wui.dsp * 16) * 13, 42, 12, 2, C_MODB);
    str_cpy(b, E_KIT[kit], 6); cv_text(6, 192, &FONT_S, b, C_AMB);
    cv_text(40, 192, &FONT_S, wt_drums_track_name(kit, wui.dtrack), C_HI);
    fmt_int(b, (drums.next != 255 ? drums.next : drums.cur) + 1); cv_text(76, 192, &FONT_S, "PAT", C_GRAY); cv_text(104, 192, &FONT_S, b, C_HI);
    cv_text(130, 192, &FONT_S, "LEN", C_GRAY); fmt_int(b, len); cv_text(158, 192, &FONT_S, b, C_HI);
    if (len > 16) { fmt_int(b, wui.dsp + 1); cv_text(184, 192, &FONT_S, "PG", C_GRAY); cv_text(204, 192, &FONT_S, b, C_HI); }
#if WT_P37
    if (wui.pmode && wui.pheld >= 0) {
        int v = q->st[wui.dtrack][wui.pstep], pr = 100 - (dx_get(q, wui.dtrack, wui.pstep) >> 1) * 2;
        cv_text(6, 214, &FONT_XS, "FADER 1 VELOCITY  FADER 2 PROBABILITY", C_GRAY);
        if (v) { fmt_int(b, v & 127); cv_text(190, 192, &FONT_S, b, C_HI); fmt_pct(b, pr); cv_text(214, 192, &FONT_XS, b, C_AMB); }
    } else
#endif
    if (wui.dheld >= 0) {
        int v = q->st[wui.dtrack][wui.dheld];
        cv_text(6, 214, &FONT_XS, v ? "K2 VELOCITY  ENV ACCENT  SAVE CLEAR" : "RELEASE: OFF", C_GRAY);
        if (v) { fmt_int(b, v & 127); cv_text(190, 192, &FONT_S, b, C_HI); if (v & DS_ACCENT) cv_text(214, 192, &FONT_S, "ACC", C_HI); }
    } else if (q->llen) { fmt_int(b, wt_dpat_loop_bar(q)); cv_text(6, 214, &FONT_XS, "LOOPING BAR", C_AMB); cv_text(80, 214, &FONT_XS, b, C_HI); cv_text(96, 214, &FONT_XS, "(HOME > DRUM LENGTH)", C_GRAY); }
#if WT_P37
    else if (wui.pmode) cv_text(6, 214, &FONT_XS, "STEP ENTRY: TAP PADS  > + PAD: SOUND  >> EXIT", C_AMB);
    else cv_text(6, 214, &FONT_XS, "PADS PLAY THE SOUNDS   >> STEP ENTRY", C_GRAY);
#else
    else cv_text(6, 214, &FONT_XS, wui.rec ? "REC: HIT THE PADS WHILE IT PLAYS" : "BLACK KEYS: PADS   WHITE KEYS: STEPS", C_GRAY);
#endif
}
#endif /* !WT_NODRUMS: drum dials and the drum grid */

/* the performance page: where the audio time goes (the shares are of the time the audio block takes, scaled to the CPU % shown) */
static void wui_perf(void)
{
    static uint32_t acc[4], last_t, cpu_peak;
    static int pct[4], lanes_shown;
    char b[24];
    int i, cpu = (int)plat_cpu_pct();
    uint32_t tot = 0;
    if (fm1_ms - last_t > 500u) {                           /* twice a second: what the synth timed since last time */
        for (i = 0; i < 4; i++) { acc[i] = synth.prof[i]; synth.prof[i] = 0; tot += acc[i]; }
        for (i = 0; i < 4; i++) pct[i] = tot ? (int)((uint64_t)acc[i] * cpu / tot) : 0;
        { uint32_t pk = plat_cpu_peak_pct(); cpu_peak = pk > cpu_peak * 7 / 8 ? pk : cpu_peak * 7 / 8; }
        lanes_shown = (int)synth.lane_budget;
        last_t = fm1_ms;
    }
    {   static const char *const NM[4] = {"VOICES",
#if WT_NODRUMS
            "2ND CORE",
#else
            "DRUMS (WAIT)",
#endif
            "EFFECTS + EQ", "CONTROL"};
        for (i = 0; i < 4; i++) {
            int y = 56 + i * 24, w = pct[i] * 120 / 100;
            cv_text(6, y, &FONT_S, NM[i], C_GRAY);
            cv_rect(120, y + 3, w > 110 ? 110 : w, 10, i == 0 ? C_AMB : C_DIM);
            fmt_pct(b, pct[i]); cv_text(236 - text_w(&FONT_S, b), y, &FONT_S, b, C_HI);
        }
    }
    fmt_pct(b, cpu); cv_text(6, 156, &FONT_M, "CPU", C_GRAY); cv_text(66, 156, &FONT_M, b, cpu >= 90 ? (WT_W2 ? C_WARN : RGB(255, 90, 70)) : C_HI);
    fmt_pct(b, (int)cpu_peak); cv_text(134, 160, &FONT_S, "PEAK", C_GRAY); cv_text(180, 160, &FONT_S, b, C_HI);
    fmt_int(b, synth.nact); cv_text(6, 190, &FONT_S, "VOICES", C_GRAY); cv_text(70, 190, &FONT_S, b, C_HI);
    fmt_int(b, lanes_shown); { int n = (int)str_len(b); b[n++] = '/'; fmt_int(b + n, WT_NVOICES * 2 * WT_MAXUNI); }
    cv_text(104, 190, &FONT_S, "LANES", C_GRAY); cv_text(150, 190, &FONT_S, b, C_HI);
    cv_text(6, 214, &FONT_S, "2ND CORE", C_GRAY); cv_text(80, 214, &FONT_S, plat_cpu2_on() && ui_p[P_CORE2] ? "ON" : "OFF", C_HI);
    cv_text(116, 214, &FONT_S, "MODE", C_GRAY); cv_text(160, 214, &FONT_S, E_CPU[ui_p[P_CPUMODE] % 3], C_HI);
    wui.anim = 1;
}

#if WT_NODRUMS
#ifndef FELUCCA_ID
#define FELUCCA_ID "FM-1_730"          /* the device build sets this from the package identity; a --release build passes the release form */
#endif
#ifdef X0X_VERSION
#define WT_FW_VER X0X_VERSION
#elif WT_W2                             /* rc20 (card #1447): the build's name, on the landing screen and on ABOUT. Set it with each build (a --release build's version wins) */
#ifndef WT2_VERSION
#define WT2_VERSION "rc41"
#endif
#define WT_FW_VER WT2_VERSION
#else
#define WT_FW_VER "dev"
#endif
static const char *const ABOUT_LINE[4] = {"WT-2 by Dedrich", "Web Editor at thatsoundshot.com", WT_FW_VER, FELUCCA_ID};
static void wui_about(void)
{
    cv_text(120 - text_w(&FONT_S, ABOUT_LINE[0]) / 2, 78, &FONT_S, ABOUT_LINE[0], C_HI);
    cv_text(120 - text_w(&FONT_S, ABOUT_LINE[1]) / 2, 104, &FONT_S, ABOUT_LINE[1], C_WHITE);
    cv_text(120 - text_w(&FONT_XS, "VERSION") / 2, 146, &FONT_XS, "VERSION", C_GRAY);
    cv_text(120 - text_w(&FONT_S, ABOUT_LINE[2]) / 2, 164, &FONT_S, ABOUT_LINE[2], C_HI);
    cv_text(120 - text_w(&FONT_XS, "IDENTITY") / 2, 196, &FONT_XS, "IDENTITY", C_GRAY);
    cv_text(120 - text_w(&FONT_S, ABOUT_LINE[3]) / 2, 214, &FONT_S, ABOUT_LINE[3], C_HI);
}
#endif

#if !WT_NODRUMS
/* the mixer: 13 faders (synth, drums, the 11 tracks), the selected one outlined, a muted track dimmed, a track flashes when it sounds */
static void wui_mixer(void)
{
    int kit = ui_p[P_DR_KIT] & 1, c;
    char b[24];
    for (c = 0; c < 13; c++) {
        int x = 4 + c * 18, lv = mixer_value(c), t = c - 2, sel = c == wui.mch, st = mixer_state(c);
        int h = lv * 96 / 1000;
        uint16_t col = st == 1 ? C_LINE : c == 0 ? C_HI : c == 1 ? C_AMB : (dflash[t] ? C_WHITE : C_AMB);
        const char *nm = c == 0 ? "SY" : c == 1 ? "DR" : wt_drums_track_name(kit, t);
        cv_rect(x + 3, 62, 10, 98, RGB(16, 16, 22));
        cv_rect(x + 3, 160 - h, 10, h, col);
        cv_rect(x + 1, 160 - h - 1, 14, 2, sel ? C_WHITE : col);                          /* the fader cap */
        if (sel) { cv_rect(x, 44, 16, 1, C_WHITE); cv_rect(x, 161, 16, 1, C_WHITE); cv_rect(x, 44, 1, 118, C_WHITE); cv_rect(x + 15, 44, 1, 118, C_WHITE); }
        if (st) cv_text(x + 8 - text_w(&FONT_S, st == 1 ? "M" : "S") / 2, 44, &FONT_S, st == 1 ? "M" : "S", st == 1 ? RGB(255, 90, 70) : RGB(120, 255, 140));
        cv_text(x + 8 - text_w(&FONT_XS, nm) / 2, 164, &FONT_XS, nm, sel ? C_HI : st == 1 ? C_LINE : C_GRAY);
    }
    {   int c2 = wui.mch, t = c2 - 2;
        cv_text(6, 186, &FONT_S, c2 == 0 ? "SYNTH" : c2 == 1 ? "DRUMS" : wt_drums_track_name(kit, t), C_HI);
        fmt_pct(b, mixer_value(c2) / 10); cv_text(62, 186, &FONT_S, b, C_HI);
        if (c2 >= 2) {
            int pi = pan_idx[kit][t], pv = pi >= 0 ? dmir[kit][t][pi] : 64;
            if (pv == 64) str_cpy(b, "C", 3); else if (pv < 64) { b[0] = 'L'; fmt_int(b + 1, (64 - pv) * 100 / 64); } else { b[0] = 'R'; fmt_int(b + 1, (pv - 64) * 100 / 63); }
            cv_text(112, 186, &FONT_S, "PAN", C_GRAY); cv_text(144, 186, &FONT_S, b, C_HI);
        }
        { int st = mixer_state(c2); if (st) cv_text(190, 186, &FONT_S, st == 1 ? "MUTED" : "SOLO", st == 1 ? RGB(255, 90, 70) : RGB(120, 255, 140)); }
    }
    cv_text(6, 210, &FONT_XS, "K1 CHANNEL  K2 LEVEL  K3 PAN  K4 MUTE / SOLO", C_GRAY);
    cv_text(6, 224, &FONT_XS, "BLACK KEYS: HIT AND SELECT A DRUM TRACK", C_GRAY);
}
#endif /* !WT_NODRUMS: the mixer page */

#if WT_P37
static void wui_p37page(void);
#endif
#if WT_W2
/* ---- rc15 (card #1050, UI Designer's rc15 spec): an envelope's page. Its shape across x 8..231, peak y 46, baseline y 128:
 * DLY flat on the baseline, A up to the peak, HLD flat on it, D down to the sustain level, a fixed 32 px SUS plateau, R down.
 * A time segment is its knob's share of the range x 64 px (2 px at least when not 0); past 223 px only the time segments
 * shrink. 2 px bright green over a dim green fill, 4 x 4 white corners; the segment last turned white for 1.5 s.
 * A D S R on four r18 knobs (cy 158). rc36: DELAY is the ENV DELAY page, ALGORITHM steps the ENV ring. rc17 (card #1187): the second hint row is
 * [SEL] + ALG JUMP LIST (UI Designer); HOLD is set on the ENV HOLD page and still drawn here (the HLD segment). */
#define EG_X0 8
#define EG_X1 231
#define EG_TOP 46
#define EG_BASE 128
static void eg_thick(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c)       /* a 2 px segment */
{
    int32_t dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y1 - y0 : y0 - y1;
    cv_line(x0, y0, x1, y1, c);
    if (dx >= dy) cv_line(x0, y0 - 1, x1, y1 - 1, c); else cv_line(x0 + 1, y0, x1 + 1, y1, c);
}
static void env_shape(int n, int32_t *xs, int32_t *ys)             /* the 7 points (start, after DLY, A, HLD, D, SUS, R) */
{
    static const int8_t T[6] = {E_DLY, E_ATK, E_HLD, E_DEC, -1, E_REL};
    int32_t w[6], tot = 0, k, sus = ui_p[P_ENV(n, E_SUS)], lv[6];
    for (k = 0; k < 6; k++) {
        if (T[k] < 0) w[k] = 32;
        else { int32_t v = ui_p[P_ENV(n, T[k])]; v = v < 0 ? 0 : v > 1000 ? 1000 : v; w[k] = v ? (v * 64 + 500) / 1000 : 0; if (v && w[k] < 2) w[k] = 2; }
        tot += w[k];
    }
    if (tot > EG_X1 - EG_X0) {                                     /* full: only the time segments shrink, in proportion */
        int32_t avail = EG_X1 - EG_X0 - 32, t = tot - 32, sum = 0;
        for (k = 0; k < 6; k++) if (k != 4) { w[k] = (w[k] * avail * 2 + t) / (2 * t); sum += w[k]; }
        for (k = 5; sum > avail && k >= 0; k--) if (k != 4 && w[k] > 0) { w[k]--; sum--; }     /* rounding never pushes R past x 231 */
    }
    sus = sus < 0 ? 0 : sus > 1000 ? 1000 : sus;
    lv[0] = EG_BASE; lv[1] = EG_TOP; lv[2] = EG_TOP; lv[3] = EG_BASE - (sus * (EG_BASE - EG_TOP) + 500) / 1000; lv[4] = lv[3]; lv[5] = EG_BASE;
    xs[0] = EG_X0; ys[0] = EG_BASE;
    for (k = 0; k < 6; k++) { xs[k + 1] = xs[k] + w[k]; ys[k + 1] = lv[k]; }
}
static void wui_env(void)
{
    int n = (pid[wui.page][0] - P_ENV0) / E_SIZE, k, i;
    int32_t xs[7], ys[7], x;
    hint_t h;
    env_shape(n, xs, ys);
    for (k = 0; k < 6; k++)                                        /* the fill under the curve, column by column */
        if (xs[k + 1] > xs[k])
            for (x = xs[k]; x < xs[k + 1] || (k == 5 && x == xs[6]); x++) {
                int32_t y = ys[k] + (ys[k + 1] - ys[k]) * (x - xs[k]) / (xs[k + 1] - xs[k]);
                if (y < EG_BASE) cv_rect(x, y, 1, EG_BASE - y, C_PLOT_FILL);
            }
    cv_rect(EG_X0, EG_BASE, EG_X1 - EG_X0 + 1, 1, C_BORDER);
    for (k = 0; k < 6; k++) eg_thick(xs[k], ys[k], xs[k + 1], ys[k + 1], wui.eseg == k + 1 ? C_INK : C_ACCENT);
    for (k = 1; k < 6; k++) cv_rect(xs[k] - 2, ys[k] - 2, 4, 4, C_WHITE);
    dial_xs = 1;
    for (i = 0; i < 4; i++) if (pid[wui.page][i] >= 0) wui_dial(pid[wui.page][i], PAGES[wui.page].l[i], 30 + i * 60, 158, 18);
    dial_xs = 0;
#if !WT_W2
    cv_rect(0, 198, 240, 1, C_TERM_TRACK);
    h.kind = H_KNOB; h.a = "ALG"; h.b = 0;                         /* rc36 (card #2389, UI Designer): the ALG DELAY line is gone (DELAY is the ENV DELAY page), nothing replaces it */
    x = 4 + hint_chip(4, 222, "SEL", 1, 1);
    cv_text(x, 223, &FONT_XS, "+", C_WHITE); x += text_w(&FONT_XS, "+");
    h.act = "JUMP LIST"; (void)hint_one(x, 222, &h, 1);
#else
    (void)h; (void)x;
#endif
}
/* ---- rc15 (card #1052): the header's ON / OFF pill. 46 x 16, 8 px right of the title, centred on the title's capital letters
 * (measured from FONT_M's 'H' ink: cap top and baseline, not the font box). ON: bright green, black power glyph and ON.
 * OFF: a 1 px green outline on black, green glyph and OFF. ---- */
static int32_t m_cap_mid2(void)                 /* 2 x the cap ink's middle row, from the text's top */
{
    static int32_t c = -1;
    if (c < 0) {
        uint32_t gi = glyph(&FONT_M, 'H'), w = FONT_M.bw[gi], bpr = (w + 1u) / 2u, gy, gx;
        const uint8_t *gd = FONT_M.data + FONT_M.off[gi];
        int32_t top = -1, bot = -1;
        for (gy = 0; gy < FONT_M.h; gy++)
            for (gx = 0; gx < w; gx++) {
                uint32_t a = gd[gy * bpr + gx / 2u];
                a = (gx & 1u) ? (a & 15u) : (a >> 4);
                if (a >= 8u) { if (top < 0) top = (int32_t)gy; bot = (int32_t)gy; }     /* half coverage or more: the ink's edge */
            }
        c = top < 0 ? (int32_t)FONT_M.h : top + bot;
    }
    return c;
}
#define PILL_W 46
#define PILL_H 16
static int32_t pill_y(void) { return 3 + (m_cap_mid2() - (PILL_H - 1) + 1) / 2; }   /* the pill's middle (y + 7.5) on the caps' middle */
static void fx_pill(int32_t x, int32_t y, int on)
{
    uint16_t ink = on ? C_ACCENT_INK : C_MUTED;
    int32_t cx = x + 10, cy = y + 8, i, j;
    cv_rect(x, y, PILL_W, PILL_H, on ? C_ACCENT : C_SURFACE_HI);
    if (!on) seq_box(x, y, PILL_W, PILL_H, 1, C_BORDER);
    for (j = 0; j < 12; j++)                    /* the power glyph: a 2 px ring of r 5 open at the top (about 40 degrees each side) */
        for (i = 0; i < 12; i++) {
            int dx = 2 * i - 11, dy = 2 * j - 11, d2 = dx * dx + dy * dy, ax = dx < 0 ? -dx : dx;
            if (d2 > 144 || d2 <= 64) continue;
            if (dy < 0 && 5 * ax < 4 * -dy) continue;
            cv_rect(cx - 6 + i, cy - 6 + j, 1, 1, ink);
        }
    cv_rect(cx - 1, cy - 7, 2, 7, ink);         /* and its stroke */
    cv_text(x + 18, y + 1, &FONT_XS, on ? "ON" : "OFF", ink);
}
#endif
#define HDR_R 226                               /* rc13 review: right-aligned header-band text ends here (ink at x 224), clear of the low-battery dot */
#if WT_W2
#endif
#define SYO (WT_W2 ? -88 : 0)                   /* rc24: the SYNC page's text moves up out of the dials' way on WT-2 only */
#if WT_W2
static const char *const CH_MODE_UI[CH_NMODE] = {"OFF", "DIATONIC", "MAJ", "MIN", "MAJ7", "MIN7", "DOM7", "SUS2", "SUS4", "DIM", "AUG", "ADD9", "MIN9", "MAJ9"};
static const char *const CH_INV_UI[CV_NVOICE] = {"ROOT", "1ST INV", "2ND INV", "DROP 2", "SPREAD", "BASS+"};
static const char *const CH_EXT_UI[CX_NEXT] = {"NONE", "+7", "+MAJ7", "+9", "+6", "+OCT"};
static void chord_knob(int k, int32_t d)
{
    int v, field = k & 3;
    if (d > 1 || d < -1) d *= 2;
    if (field == 0) v = synth.chord.mode + (int)d;
    else if (field == 1) v = synth.chord.inv + (int)d;
    else if (field == 2) v = synth.chord.strum + (int)d;
    else v = synth.chord.ext + (int)d;
    wt_chord_set(&synth, field, v);                         /* the screen reads the setting at once */
    v = field == 0 ? synth.chord.mode : field == 1 ? synth.chord.inv : field == 2 ? synth.chord.strum : synth.chord.ext;
    wq_put(WC_CHORD, (uint8_t)field, (int16_t)v);           /* the audio side takes the same value */
    if (wui.sel_down) wui.sel_used = 1;
    ui_kt = (int8_t)(k & 3); ui_kt_page = wui.page; ui_kt_t = fm1_ms ? fm1_ms : 1;
    wui.dirty = 1;
}
static void wui_chord(void)
{
    char lab[24], val[16];
    int k, f;
    wt_chord_label(&synth, lab, 24);
    cv_text(120 - text_w(&FONT_B, lab) / 2, 78, &FONT_B, lab, C_ACCENT);
    wui_knob_strip();
    for (k = 0; k < 4; k++) {
        if (k == 0) { str_cpy(val, CH_MODE_UI[synth.chord.mode < CH_NMODE ? synth.chord.mode : 0], 16); f = synth.chord.mode * 1000 / (CH_NMODE - 1); }
        else if (k == 1) { str_cpy(val, CH_INV_UI[synth.chord.inv < CV_NVOICE ? synth.chord.inv : 0], 16); f = synth.chord.inv * 1000 / (CV_NVOICE - 1); }
        else if (k == 2) { fmt_int(val, synth.chord.strum); { int n = (int)str_len(val); val[n++] = 'M'; val[n++] = 'S'; val[n] = 0; } f = synth.chord.strum * 10; }
        else { str_cpy(val, CH_EXT_UI[synth.chord.ext < CX_NEXT ? synth.chord.ext : 0], 16); f = synth.chord.ext * 1000 / (CX_NEXT - 1); }
        studio_card(k, PAGES[wui.page].l[k], val, f, 0);
    }
    dial_strip = 0;
}
#endif
static void wui_content_page(void)
{
    char b[16] = {0};
    const wpage_t *pg = &PAGES[wui.page];
    int i;
#if WT_W2
    if (pg->kind == K_STEPS) { wui_seq(); if (synth.seq.run) wui.anim = 1; return; }       /* the sequencer draws its own header */
    if (pg->kind == K_GEN || pg->kind == K_SCULPT) { se_draw_tools(); if (synth.seq.run) wui.anim = 1; return; }
    if (pg->kind == K_BATT) { wui_batt(); return; }                                         /* rc13: so does BATTERY */
#endif
    if (wui.sel_down && !WT_W2) {               /* modulation by hand: the source is on show (WT-2 uses SEL as shift, so this stays off) */
        cv_text(6, 3, &FONT_M, "MOD", C_MODB);
        cv_text(66, 3, &FONT_M, wt_src_names[wui.mod_src], C_HI);
        if (!pop_showing) cv_text(6, 26, &FONT_XS, wui.sel_latched ? "TURN ANY KNOB  SEL ENDS" : "TURN ANY KNOB WHILE HOLDING SEL", C_GRAY);
    } else {
#if WT_W2
        studio_header(studio_badge(pg->title), wui.pname, pg->kind == K_OSC_B);
        { int fid = fx_flag_id(wui.page); if (fid >= 0) fx_pill(188, 30, fx_flag_on(fid)); }
        if (0) {
        cv_text(6, 3, &FONT_M, pg->title, C_HI);
        {   int fid = fx_flag_id(wui.page);
            int32_t px = 6 + text_w(&FONT_M, pg->title) + 8, left = px;
            if (fid >= 0) { fx_pill(px, pill_y(), fx_flag_on(fid)); left = px + PILL_W + 6; }
            if (!pop_showing && !wui.popup) {                                    /* (the metronome and transpose pop-ups do not set pop_showing: their sheet starts at y 27, under the top of the name: QA of rc24e) */
                char cnt[16], sc[16], pc[8];
                const char *cm = ui_p[P_CPUMODE] == 2 ? "SAVE" : synth.lane_budget < WT_NVOICES * 2 * WT_MAXUNI ? "LIMIT" : "";
                int32_t pw = text_w(&FONT_XS, "100%"), cpw = text_w(&FONT_XS, "CPU"), full = pw + 4 + cpw + (cm[0] ? 4 + text_w(&FONT_XS, cm) : 0), avail = HDR_R - left;
                int32_t rw, room;
                const felucca_font_t *pf = &FONT_M;
                char nm[16];
                int k;
                fmt_pct(pc, (int32_t)plat_cpu_pct());
                if (avail >= full) {                                            /* the corner: SAVE / LIMIT, CPU, and the percentage, as they were on row 2 */
                    int32_t cx = HDR_R - pw - 4 - cpw;
                    cv_text(cx - 4 - text_w(&FONT_XS, cm), 9, &FONT_XS, cm, C_AMB);
                    cv_text(cx, 9, &FONT_XS, "CPU", C_DIM);
                    cv_text(HDR_R - text_w(&FONT_XS, pc), 9, &FONT_XS, pc, C_GRAY);
                } else if (avail >= pw) cv_text(HDR_R - text_w(&FONT_XS, pc), 9, &FONT_XS, pc, C_GRAY);       /* a long title and the switch: the percentage alone */
                if (osc_ring_at(wui.page) >= 0) { fmt_int(cnt, osc_ring_at(wui.page) + 1); k = (int)str_len(cnt); cnt[k] = '/'; fmt_int(cnt + k + 1, OSC_RING_N); }      /* the place in EDIT's ring */
                else { fmt_int(cnt, wui.page + 1); k = (int)str_len(cnt); cnt[k] = '/'; fmt_int(cnt + k + 1, NPAGE); }
                sc[0] = 0;
                if (ui_p[P_SCALE]) { str_cpy(sc, E_ROOT[ui_p[P_ROOT] % 12], 3); { int ln = (int)str_len(sc); sc[ln++] = ' '; str_cpy(sc + ln, wt_scale_names[ui_p[P_SCALE] % WT_NSCALES], 14 - ln); } }
                rw = text_w(&FONT_XS, cnt) + (sc[0] ? 8 + text_w(&FONT_XS, sc) : 0);
                cv_text(HDR_R - text_w(&FONT_XS, cnt), 26, &FONT_XS, cnt, C_DIM);
                if (sc[0]) cv_text(HDR_R - text_w(&FONT_XS, cnt) - 8 - text_w(&FONT_XS, sc), 26, &FONT_XS, sc, C_AMB);
                room = HDR_R - 6 - rw - 8;                                      /* the name: the largest face that fits left of the counter and the scale */
                str_cpy(nm, wui.pname, 15);
                if (text_w(pf, nm) > room) pf = &FONT_B;
                if (text_w(pf, nm) > room) pf = &FONT_S;
                if (text_w(pf, nm) > room) pf = &FONT_XS;
                for (k = (int)str_len(nm); k > 0 && text_w(pf, nm) > room; ) nm[--k] = 0;
                cv_text(6, pf == &FONT_M ? 22 : pf == &FONT_B || pf == &FONT_S ? 26 : 29, pf, nm, C_KORANGE);
            }
        }
        }
#else
        cv_text(6, 3, &FONT_M, pg->title, C_HI);
        cv_text(234 - text_w(&FONT_S, wui.pname), 8, &FONT_S, wui.pname, C_GRAY);
        if (!pop_showing) {
        fmt_int(b, wui.page + 1); i = (int)str_len(b); b[i] = '/'; fmt_int(b + i + 1, NPAGE);
        cv_text(6, 26, &FONT_XS, b, C_DIM);
        if (ui_p[P_SCALE]) { str_cpy(b, E_ROOT[ui_p[P_ROOT] % 12], 3); { int ln = (int)str_len(b); b[ln++] = ' '; str_cpy(b + ln, wt_scale_names[ui_p[P_SCALE] % WT_NSCALES], 14 - ln); } cv_text(60, 26, &FONT_XS, b, C_AMB); }
        fmt_pct(b, (int32_t)plat_cpu_pct());
        {   /* rc13 review: the readout ends at x 224 on every page (clear of the low-battery dot at 229..234); the % right-aligned,
             * CPU left of the widest "100%", SAVE / LIMIT left of CPU, so nothing jumps and nothing overlaps */
            const char *cm = ui_p[P_CPUMODE] == 2 ? "SAVE" : synth.lane_budget < WT_NVOICES * 2 * WT_MAXUNI ? "LIMIT" : "";
            int32_t px = HDR_R - text_w(&FONT_XS, "100%"), cx = px - 4 - text_w(&FONT_XS, "CPU");
            cv_text(cx - 4 - text_w(&FONT_XS, cm), 26, &FONT_XS, cm, C_AMB);
            cv_text(cx, 26, &FONT_XS, "CPU", C_DIM); cv_text(HDR_R - text_w(&FONT_XS, b), 26, &FONT_XS, b, C_GRAY);
        }
        }
#endif
    }
    if (pg->kind == K_STEPS) { wui_steps(); if (synth.seq.run) wui.anim = 1; return; }
    if (pg->kind == K_PERF) { wui_perf(); return; }
#if WT_W2
    if (pg->kind == K_MATRIX) { wui_matrix(); return; }     /* rc18 (card #1408) */
    if (pg->kind == K_METRO) { wui_metro(); return; }       /* rc18 (card #1414) */
    if (pg->kind == K_MACROS) { wui_macros(); wui.anim = 1; return; }
    if (pg->kind == K_CHORD) { wui_chord(); return; }
#endif
#if WT_NODRUMS
    if (pg->kind == K_ABOUT) { wui_about(); return; }
#endif
#if WT_P37
    if (pg->kind == K_P37) { wui_p37page(); wui.anim = 1; return; }
#endif
#if WT_LFOSHAPES
    if (pg->kind == K_LFOED) { wui_lfoed(); return; }
#endif
#if !WT_NODRUMS
    if (pg->kind == K_MIXER) { wui_mixer(); return; }
    if (pg->kind == K_DSTEPS) { wui_dsteps(); if (drums.run) wui.anim = 1; return; }
    if (pg->kind == K_DSOUND) { wui_dsound(); return; }
#endif
    if (pg->kind == K_OSC_A || pg->kind == K_OSC_B) {       /* the oscillator's own waveform on every one of its pages, its dials below */
        int o = pg->kind == K_OSC_B;
        cv_text(6, 44, &FONT_S, UI_TABNAME(ui_p[P_OSC(o, O_TABLE)]), C_AMB);
        if (UI_TAB_BASIC(ui_p[P_OSC(o, O_TABLE)])) {      /* BASIC SHAPES: the shape at this WT POS */
            int fr = (ui_p[P_OSC(o, O_WTPOS)] * 8 + 500) / 1000;
            cv_text(8 + text_w(&FONT_S, E_TABLES[0]) + 10, 44, &FONT_S, SHAPE_NAME[fr < 0 ? 0 : fr > 8 ? 8 : fr], C_HI);
        }
        if (o && !ui_p[P_OSC(1, O_ON)]) { const char *off = "OFF"; cv_text(234 - text_w(&FONT_S, off), 44, &FONT_S, off, C_OFFTXT); }
        wui_wave(o, 62, WT_W2 ? 80 : 84);
#if WT_W2
        wui_knob_strip();
#endif
        for (i = 0; i < 4; i++)
            if (pid[wui.page][i] >= 0) wui_dial(pid[wui.page][i], pg->l[i], 30 + i * 60, WT_W2 ? 181 : 184, 21);
#if WT_W2
        dial_strip = 0;
#endif
        return;
    }
#if WT_W2
    if (pg->kind == K_ENV) { wui_env(); return; }
#endif
    if (pg->btn == B_SAVE) {
#if WT_W2
        dial_compact = 1;
#endif
        for (i = 0; i < 4; i++) if (pid[wui.page][i] >= 0) wui_dial(pid[wui.page][i], pg->l[i], 30 + i * 60, 112, 21);
#if WT_W2
        dial_compact = 0;
#endif
    } else {
#if WT_W2
    if (pid[wui.page][0] == P_F_TYPE) wui_filter_plot(62, 80);          /* rc24: the room above the dials shows the filter */
    wui_knob_strip();
    for (i = 0; i < 4; i++)                     /* rc24 (card #1494): all four in one row, as on the oscillator pages (the same size) */
        if (pid[wui.page][i] >= 0) wui_dial(pid[wui.page][i], pg->l[i], 30 + i * 60, 181, 21);
    dial_strip = 0;
    if (pid[wui.page][0] != P_F_TYPE && !(pid[wui.page][0] >= VP_MD0 && pid[wui.page][0] <= VP_MD3) && !(pg->title[0] == 'S' && pg->title[1] == 'Y' && pg->title[2] == 'N' && pg->title[3] == 'C' && !pg->title[4])) {
        /* rc24 (cards #1489, #1495): the room above the dials reads out the knob last turned, large: its name, and its value in the biggest face */
        int kt = ui_kt_page == wui.page ? ui_kt : 0, vid, vv;
        char big[16] = {0};
        if (pid[wui.page][kt] < 0) kt = 0;
        vid = pid[wui.page][kt];
        if (vid >= 0) {
            const felucca_font_t *bf;
            vv = ui_p[vid];
            if (vv < 0 && vid < P_COUNT && wt_param_byp(vid)) vv = -vv;
            wui_value(big, vid, vv);
            {   int k, digits = 1;          /* the big face has the figures and the signs only */
                for (k = 0; big[k]; k++) if (!((big[k] >= '0' && big[k] <= '9') || big[k] == '%' || big[k] == '.' || big[k] == '+' || big[k] == '-' || big[k] == ' ')) digits = 0;
                bf = digits && text_w(&FONT_L, big) <= 216 ? &FONT_L : &FONT_M;
            }
            cv_text(120 - text_w(&FONT_S, pg->l[kt]) / 2, 74, &FONT_S, pg->l[kt], RGB(205, 205, 205));
            cv_text(120 - text_w(bf, big) / 2, 98, bf, big, C_KORANGE);
        }
    }
#else
    for (i = 0; i < 4; i++)
        if (pid[wui.page][i] >= 0) wui_dial(pid[wui.page][i], pg->l[i], 60 + (i & 1) * 120, 84 + (i >> 1) * 100, 34);
#endif
    }
#if WT_W2
    if (pid[wui.page][0] >= VP_MD0 && pid[wui.page][0] <= VP_MD3) {     /* rc18 (card #1407): a GOES TO page is one matrix slot: which one, and how many are left */
        int src = MSRC[pid[wui.page][0] - VP_MD0], sl = src_slot(src, 0), n = 0, fr = mx_free(), k;
        char tb[24];
        for (i = 0; i < 8; i++) n += mx_used(i) && ui_p[P_MX(i, 0)] == src;
        if (sl >= 0 && mx_used(sl)) { str_cpy(tb, "MOD SLOT ", 12); fmt_int(tb + 9, sl + 1); cv_text(6, 64, &FONT_XS, tb, C_WHITE); }
        else cv_text(6, 64, &FONT_XS, "NOT ASSIGNED", C_WHITE);
        if (n > 1) { tb[0] = '+'; fmt_int(tb + 1, n - 1); k = (int)str_len(tb); str_cpy(tb + k, " MORE", 8); cv_text(6, 82, &FONT_XS, tb, C_WHITE); }
        if (fr) { fmt_int(tb, fr); k = (int)str_len(tb); str_cpy(tb + k, " OF 8 FREE", 12); cv_text(6, 100, &FONT_XS, tb, C_TERM_FG); }
        else cv_text(6, 100, &FONT_XS, "MATRIX FULL 8/8", C_WARN);
        cv_text(6, 118, &FONT_XS, "GLO: MOD MATRIX", C_TERM_FG);
    }
#endif
    if (pg->title[0] == 'S' && pg->title[1] == 'Y' && pg->title[2] == 'N' && pg->title[3] == 'C' && !pg->title[4]) {      /* the SYNC page: what the clock is doing */
        char tb[24];
        if (!ui_p[P_CLK_SRC]) cv_text(6, 150 + SYO, &FONT_S, "OWN TEMPO (PLAY SETUP)", C_GRAY);
        else if (!synth.clk.seen) { cv_text(6, 150 + SYO, &FONT_S, "WAITING FOR CLOCK ...", WT_W2 ? C_WHITE : RGB(255, 190, 70)); wui.anim = 1; }
        else { int bt = (int)(synth.clk.bpm * 10.0f + 0.5f); fmt_int(tb, bt / 10); { int n = (int)str_len(tb); tb[n++] = '.'; tb[n++] = (char)('0' + bt % 10); tb[n] = 0; }
               cv_text(6, 150 + SYO, &FONT_S, "LOCKED", C_HI); cv_text(76, 150 + SYO, &FONT_M, tb, C_HI); cv_text(76 + text_w(&FONT_M, tb) + 6, 156 + SYO, &FONT_S, "BPM", C_GRAY); wui.anim = 1; }
        cv_text(6, 190 + SYO, &FONT_XS, "MIDI IN: THE TRS JACK.  USB: THE USB-C PORT.", C_GRAY);
        cv_text(6, 204 + SYO, &FONT_XS, "START / STOP ON: START, CONTINUE AND STOP", C_GRAY);
        cv_text(6, 218 + SYO, &FONT_XS, "FROM THE CLOCK CONTROL THE SEQUENCERS.", C_GRAY);
    }
#if WT_W2
    if (pg->btn == B_SAVE && wui.what == W_PAT) {                                     /* rc18 (card #1409): the pattern's name, the pattern slots with their names, what SAVE will do */
        int k, x = 6, top = wui.pslot > 0 ? wui.pslot - 1 : 0, cur = synth.seq.cur % WT_NPAT;
        char c1[2], pb[8];
        cv_text(6, 40, &FONT_XS, "PATTERN NAME", C_DIM);
        for (k = 0; k < PN_LEN; k++) {
            c1[0] = wui.qname[k] == ' ' ? '_' : wui.qname[k]; c1[1] = 0;
            cv_text(x, 52, &FONT_M, c1, k == wui.npos ? C_HI : C_WHITE);
            if (k == wui.npos) cv_rect(x, 72, 16, 2, C_HI);
            x += 20;
        }
        if (top > WT_NPAT - 4) top = WT_NPAT - 4;
        for (k = 0; k < 4; k++) {
            int sl = top + k, on = sl == wui.pslot, has = ((pat_saved >> sl) & 1u) || pat_has_notes(&synth.seq.pat[sl]);
            int32_t y = 158 + k * 16;
            uint16_t c = on ? C_BLACK : C_WHITE;
            const char *st = sl == cur ? "EDITING" : has && !((pat_saved >> sl) & 1u) ? "UNSAVED" : "";
            if (on) cv_rect(4, y, 232, 15, C_TERM_FG);
            pb[0] = 'P'; pb[1] = (char)('0' + (sl + 1) / 10); pb[2] = (char)('0' + (sl + 1) % 10); pb[3] = 0;
            cv_text(10, y, &FONT_XS, pb, on ? C_BLACK : C_TERM_FG);
            cv_text(46, y, &FONT_XS, pat_name[sl][0] ? pat_name[sl] : has ? "NO NAME" : "EMPTY", pat_name[sl][0] || on ? c : C_KTRACK);
            cv_text(230 - text_w(&FONT_XS, st), y, &FONT_XS, st, on ? C_BLACK : C_TERM_FG);
        }
        if (wui.armed) { /* the confirm pop-up is drawn over the page */ }
        else if (wui.msg) cv_text(6, 224, &FONT_S, wui.msg == 1 ? "PATTERN SAVED" : "FAILED", wui.msg == 3 ? C_WARN : C_HI);
        else { pb[0] = 'P'; pb[1] = (char)('0' + (cur + 1) / 10); pb[2] = (char)('0' + (cur + 1) % 10); pb[3] = 0;
               cv_text(6, 225, &FONT_XS, "SAVE: PATTERN", C_DIM); cv_text(6 + text_w(&FONT_XS, "SAVE: PATTERN ") , 225, &FONT_XS, pb, C_HI);
               cv_text(6 + text_w(&FONT_XS, "SAVE: PATTERN P00 "), 225, &FONT_XS, "TO THE SLOT", C_DIM); }
        if (wui.armed || wui.msg) wui.anim = 1;
        return;                                                                       /* (the four dials are drawn above, as on every SAVE page) */
    }
#endif
    if (pg->btn == B_SAVE) {                                                          /* what the flash held at power-on (to see what an update left behind) */
        static const char *const SN[3] = {"NONE", "BAD", "OK"};
        char sb[40];
        { uint32_t n; const char *p1 = "PATCH STORE ", *p2;
          n = 0; for (p2 = p1; *p2; p2++) sb[n++] = *p2;
          for (p2 = SN[store_stat[0] + 1]; *p2; p2++) sb[n++] = *p2;
          sb[n++] = ' '; for (p2 = SN[store_stat[1] + 1]; *p2; p2++) sb[n++] = *p2;
          sb[n] = 0; }
        cv_text(6, 200, &FONT_XS, sb, C_DIM);
        {   char ib[40]; uint32_t n = 0; const char *p2; char t2[8];
            for (p2 = "OBJ A: "; *p2; p2++) ib[n++] = *p2;
            fmt_int(t2, store_np[0]); for (p2 = t2; *p2; p2++) ib[n++] = *p2;
            for (p2 = " PARAMS  "; *p2; p2++) ib[n++] = *p2;
            fmt_int(t2, store_named[0]); for (p2 = t2; *p2; p2++) ib[n++] = *p2;
            for (p2 = " / "; *p2; p2++) ib[n++] = *p2;
            fmt_int(t2, store_nrec[0]); for (p2 = t2; *p2; p2++) ib[n++] = *p2;
            for (p2 = " NAMED  "; *p2; p2++) ib[n++] = *p2;
            fmt_int(t2, store_len[0]); for (p2 = t2; *p2; p2++) ib[n++] = *p2;
            ib[n++] = 'B'; ib[n] = 0;
            cv_text(6, 226, &FONT_XS, ib, C_DIM); }
        { uint32_t n = 0; const char *p2;
          for (p2 = "PATTERNS "; *p2; p2++) sb[n++] = *p2;
          for (p2 = SN[store_stat[2] + 1]; *p2; p2++) sb[n++] = *p2;
#if WT_NODRUMS
          for (p2 = "   SETUP "; *p2; p2++) sb[n++] = *p2;
#else
          for (p2 = "   DRUMS "; *p2; p2++) sb[n++] = *p2;
#endif
          for (p2 = SN[store_stat[3] + 1]; *p2; p2++) sb[n++] = *p2;
          sb[n] = 0; }
        cv_text(6, 214, &FONT_XS, sb, C_DIM);
    }
    if (pg->btn == B_SAVE) {
        const char *nm = uname[wui.slot % NUSER];
        if (wui.what == W_PATCH || wui.what == W_ALL) {     /* the name being typed, the place being edited underlined */
            int k, x = 6; char c1[2];
            cv_text(6, 40, &FONT_XS, "NAME", C_DIM);
            for (k = 0; k < 11; k++) {
                c1[0] = wui.sname[k] == ' ' ? '_' : wui.sname[k]; c1[1] = 0;
                cv_text(x, 52, &FONT_M, c1, k == wui.npos ? C_HI : C_WHITE);
                if (k == wui.npos) cv_rect(x, 72, 16, 2, C_HI);
                x += 20;
            }
        }
        cv_text(6, 160, &FONT_XS, wui.what == W_PATS ? "STORES ALL 16 PATTERNS" : wui.what == W_SETUP ? 
#if WT_NODRUMS
            "STORES MIDI, SCALE, CLOCK, SHAPES"
#else
            "STORES DRUMS, KITS, MIDI SETUP"
#endif
            : wui.what == W_ERASE ? "EMPTIES THE SLOT" : nm[0] ? "SLOT IN USE:" : "SLOT IS EMPTY", C_GRAY);
        if (nm[0] && (wui.what == W_PATCH || wui.what == W_ALL || wui.what == W_ERASE)) cv_text(100, 160, &FONT_XS, nm, C_HI);
        if (wui.armed) { /* the confirm pop-up is drawn over the page */ }
        else if (wui.msg) cv_text(6, 176, &FONT_M, wui.msg == 1 ? "SAVED" : wui.msg == 2 ? "ERASED" : "FAILED", wui.msg == 3 ? C_WARN : C_HI);
        else cv_text(6, 176, &FONT_S, "SAVE TWICE TO CONFIRM", C_DIM);
        if (wui.armed || wui.msg) wui.anim = 1;
    }
}

#if WT_P37
static void p37_row(int y, const char *label, int a, int b2, int c, int d, int n)      /* a label and up to four numbers */
{
    char t[12];
    int v[4], i, x = 104;
    v[0] = a; v[1] = b2; v[2] = c; v[3] = d;
    cv_text(6, y, &FONT_S, label, C_GRAY);
    for (i = 0; i < n; i++) { fmt_int(t, v[i]); cv_text(x, y, &FONT_S, t, C_HI); x += 34; }
}
static void wui_p37page(void)                   /* what the controls report: the faders, the wheels, the pedal, the pads, the last button and key */
{
    int p, mx = 0;
    for (p = 0; p < 16; p++) { int q = plat_pad_press(p); if (q > mx) mx = q; }
    p37_row(46, "FADERS", plat_fader(0), plat_fader(1), plat_fader(2), plat_fader(3), 4);
    p37_row(66, "WHEEL RAW", plat_wheel(0), plat_wheel(1), 0, 0, 2);
    p37_row(86, "BEND MOD", wui.bend_sent, wui.mod_sent, 0, 0, 2);
    p37_row(106, "PEDAL", plat_pedal(), 0, 0, 0, 1);
    p37_row(126, "PAD PRESS", mx, 0, 0, 0, 1);
    p37_row(146, "LAST KEY V", wui.lastvel, 0, 0, 0, 1);
    p37_row(166, "LAST BUTTON", wui.lastbtn, 0, 0, 0, 1);
    p37_row(186, "FADER BANK", wui.fbank + 1, 0, 0, 0, 1);
    cv_text(6, 214, &FONT_XS, "THE BUTTON NUMBER IS ITS ROLE + 1", C_DIM);
}
static void wui_p37overlay(void)                 /* the fader assignment while FADER BANK is held, or the readout of a fader / cutoff knob just moved */
{
    char b[16];
    if (wui.fb_down && fm1_ms - wui.fb_t0 > 450u) wui.anim = 1;   /* the fader list is the shared pop-up, drawn with the others */
    else if (wui.ft_t) {
        if (wui.ft_id >= 0 && wui.ft_id < P_COUNT) {
            wui_value(b, wui.ft_id, ui_p[wui.ft_id]);
            cv_rect(0, 214, 240, 26, RGB(10, 10, 16)); cv_rect(0, 214, 240, 2, C_HI);
            cv_text(8, 220, &FONT_S, pname(wui.ft_id), C_GRAY); cv_text(232 - text_w(&FONT_S, b), 220, &FONT_S, b, C_HI);
        } else {                                                 /* a bank change: the four assignments */
            int k;
            cv_rect(0, 196, 240, 44, RGB(10, 10, 16)); cv_rect(0, 196, 240, 2, C_HI);
            fmt_int(b, wui.fbank + 1);
            cv_text(8, 200, &FONT_XS, "FADERS", C_GRAY); cv_text(54, 200, &FONT_XS, b, C_AMB);
            for (k = 0; k < 4; k++) { int id = fdr_get(wui.fbank, k); cv_text(8 + (k & 1) * 118, 214 + (k >> 1) * 12, &FONT_XS, id >= 0 ? pname(id) : "-", C_WHITE); }
        }
        wui.anim = 1;
    }
}
#endif

#if WT_W2
/* Solid modal panel over a checker-dimmed page, band-safe. All glyphs keep the existing fonts. */
static void modal_panel(uint16_t fill, uint16_t ink)
{
    int x, y;
    for (y = 0; y < (int)cv_h; y++) for (x = 0; x < (int)cv_w; x++)
        if ((x + y - cv_oy) & 1) cv_px[y * cv_w + x] = 0;
    cv_rect(6, 30, 228, 198, C_BLACK);
    cv_rect(8, 32, 224, 194, fill);
    cv_rect(10, 34, 220, 1, ink); cv_rect(10, 223, 220, 1, ink);
    cv_rect(10, 34, 1, 190, ink); cv_rect(229, 34, 1, 190, ink);
    cv_rect(0, 225, 240, 15, fill);           /* opaque footer: never black text over a dark page */
}
static void modal_text(int y, const felucca_font_t *font, const char *t, uint16_t ink)
{ cv_text(120 - text_w(font, t) / 2, y, font, t, ink); }
static void modal_knob(int x, int y, const char *label, const char *value, int v, int max, uint16_t ink)
{
#if WT_W2
    knob_art(x, y, 23, max ? v * 1000 / max : 0, 0, -1, -1, -1, 1, ink);          /* rc25: the Oscillator page's knob, in the pop-up's ink, the value on its cap */
#else
    arc(x, y, 23, 225, 495, 2, C_KTRACK);
    arc(x, y, 23, 225, 225 + (max ? v * 270 / max : 0), 3, ink);
#endif
    cv_text(x - text_w(&FONT_XS, value) / 2, y - 6, &FONT_XS, value, ink);
    cv_text(x - text_w(&FONT_XS, label) / 2, y + 28, &FONT_XS, label, ink);
}
static void wui_popup(void)
{
    char nb[16];
    if (!wui.popup) return;
    if (wui.popup == 2) {
        static const char *const ROOT[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        int trans = (int)cur_pat()->trans - 24;
        int root = (ui_p[P_ROOT] + trans + 24) % 12;
        modal_panel(C_TERM_BG, C_TERM_FG);
        modal_text(48, &FONT_M, "TRANSPOSE", C_TERM_FG);
        modal_text(80, &FONT_XS, "WHOLE PATTERN / HALF STEPS", C_TERM_FG);
        fmt_int(nb, trans);
        modal_knob(64, 136, "K1 SEMITONES", nb, trans + 24, 48, C_TERM_FG);
        cv_text(156, 108, &FONT_XS, "ROOT", C_TERM_FG);
        cv_text(176 - text_w(&FONT_M, ROOT[root]) / 2, 132, &FONT_M, ROOT[root], C_TERM_FG);
        modal_text(188, &FONT_XS, "NOTES KEPT - RANGE +/-24", C_TERM_FG);
        modal_text(225, &FONT_XS, "SEQ: CLOSE", C_TERM_FG);
    }
    if (wui.popup == 1) {
        uint16_t green = C_TERM_FG;
        modal_panel(C_TERM_BG, green);
        modal_text(44, &FONT_M, "METRONOME", green);
        modal_text(72, &FONT_XS, "4/4  -  ACCENT ON BEAT 1", green);
        modal_knob(62, 116, "K1 ON/OFF", wui.metro_on ? "ON" : "OFF", wui.metro_on, 1, green);
        fmt_int(nb, wui.metro_volume);
        modal_knob(178, 116, "K2 VOLUME", nb, wui.metro_volume, 100, green);
        modal_knob(62, 180, "K3 COUNT-IN", wui.metro_countin ? "1 BAR" : "OFF", wui.metro_countin, 1, green);
        cv_text(112, 172, &FONT_XS, "REC FROM STOP:", green);
        cv_text(112, 188, &FONT_XS, "4 BEATS FIRST", green);
        modal_text(225, &FONT_XS, "SEQ: CLOSE", green);
    }
}
#endif

/* ---- pop-ups. One chrome for every confirm and every list picker. A pattern-number pop-up or an effects-reset
 * pop-up can call pop_dim, pop_panel, pop_confirm or pop_list: the behaviour of those screens lives with them.
 * The FM-1 panel is RGB565 (lcd.c COLMOD 0x55), so the page behind a pop-up is mixed with grey. A 1-bit panel
 * would checkerboard every other pixel instead (pop_grey returns 0).
 * From the outside of the panel: 2px margin, 1px border, 8px padding. The bottom row is the keys
 * that already work while the pop-up is open.
 * Colours are the metronome pop-up on origin/cursor/wt2j-rc3 (commit 36d602d and later): black fill,
 * green ink RGB(64, 255, 96), and the dim track green RGB(0, 80, 16) for unselected rows. */
#define POP_PAD 8
#define POP_FRAME 3                 /* 2px margin + 1px border */
#define POP_IN (POP_FRAME + POP_PAD)
#define POP_TOP 27                  /* under the page title, so that line is dimmed and not cut */
#define POP_FOOT_Y 213              /* S, then 8px pad, then the 3px edge at the bottom of the screen */
#define POP_CX POP_IN
#define POP_CW (240 - 2 * POP_IN)
#define POP_CY (POP_TOP + POP_IN)
#define POP_FILL 1                  /* selected choice: solid bar, inverted text. 0 draws a 2px underline instead */
#if WT_W2
#define POP_GREEN C_ACCENT
#define POP_DIMG C_SURFACE
#else
#define POP_GREEN RGB(64, 255, 96)
#define POP_DIMG RGB(0, 80, 16)
#endif

static int pop_grey(void)
{
    /* RGB565. A 1-bit framebuffer returns 0 and gets the checkerboard.
     * rc14: WT-2 keeps its solid-black pages, so its pop-ups dim with the same black checkerboard as the metronome,
     * transpose and count-in pop-ups (modal_panel) instead of the grey wash. */
    return !WT_W2;
}
/* three parts grey (176) to one part of the pixel: a dark page lands near RGB(140), light enough for black type */
static uint16_t pop_mix(uint16_t c)
{
    uint32_t r = c >> 11, g = (c >> 5) & 63u, b = c & 31u;
    r = (r + 22u * 3u) >> 2;
    g = (g + 44u * 3u) >> 2;
    b = (b + 22u * 3u) >> 2;
    return (uint16_t)((r << 11) | (g << 5) | b);
}
static void pop_dim(void)
{
    uint32_t i, n = cv_w * cv_h;
    for (i = 0; i < n; i++) {
        if (pop_grey()) cv_px[i] = swap16(pop_mix(swap16(cv_px[i])));
        else if (((int)(i % cv_w) + (int)(i / cv_w) - cv_oy) & 1) cv_px[i] = 0;     /* the modal_panel checker: same phase in every band */
    }
}
/* The sheet starts under the title and runs to the bottom edge, so body text is covered whole and the title stays.
 * x,y,w,h are the outer box, including the 2px margin and the 1px border. */
static void pop_panel(int x, int y, int w, int h)
{
    cv_rect(x, y, w, h, POP_GREEN);
#if WT_W2
    cv_rect(x + POP_FRAME, y + POP_FRAME, w - 2 * POP_FRAME, h - 2 * POP_FRAME, C_SURFACE_HI);
#else
    cv_rect(x + POP_FRAME, y + POP_FRAME, w - 2 * POP_FRAME, h - 2 * POP_FRAME, C_BLACK);
#endif
}
static void pop_sheet(void)
{
    pop_panel(0, POP_TOP, 240, 240 - POP_TOP);
}
/* room for a block centred above the footer, on a 4px grid */
static int pop_place(int block_h)
{
    int room = POP_FOOT_Y - 8 - POP_CY, cy;
    if (block_h > room) block_h = room;
    cy = POP_CY + (room - block_h) / 2;
    cy &= ~3;
    if (cy < POP_CY) cy = POP_CY;
    return cy;
}
static void pop_center(int x, int y, int w, const felucca_font_t *f, const char *s, uint16_t c)
{
    int tw = text_w(f, s), tx = x + (w - tw) / 2;
    if (tx < 2) tx = 2;
    cv_text(tx, y, f, s, c);
}
static void pop_footer(const char *s)
{
    pop_center(POP_CX, POP_FOOT_Y, POP_CW, &FONT_S, s, POP_GREEN);
}
/* key hint in XS, then NO or YES in S. on: the choice that the keys will do. */
static void pop_choice(int x, int y, int w, const char *key, const char *label, int on)
{
    int lw = text_w(&FONT_S, label), bw = lw + 16, bx, tx;
    if (bw < 48) bw = 48;
    if (bw > w) bw = w;
    bx = x + (w - bw) / 2;
    tx = bx + (bw - lw) / 2;
    if (key && key[0]) pop_center(x, y, w, &FONT_XS, key, POP_GREEN);
    y += (int)FONT_XS.h + 4;
#if POP_FILL
    if (on) { cv_rect(bx, y, bw, 24, POP_GREEN); cv_text(tx, y + 4, &FONT_S, label, C_BLACK); }
    else cv_text(tx, y + 4, &FONT_S, label, POP_GREEN);
#else
    cv_text(tx, y + 4, &FONT_S, label, POP_GREEN);
    if (on) cv_rect(tx, y + 4 + (int)FONT_S.h, lw, 2, POP_GREEN);
#endif
}
static int pop_body_h(const char *b)
{
    return (int)FONT_M.h + 8 + (int)FONT_XS.h + (b && b[0] ? 4 + (int)FONT_XS.h : 0) + 16 + (int)FONT_XS.h + 4 + 24;
}
static void pop_confirm(const char *title, const char *a, const char *b, const char *lk, const char *rk,
                        const char *left, const char *right, int sel, const char *foot)
{
    int cx = POP_CX, cw = POP_CW, cy = pop_place(pop_body_h(b)), col;
    pop_sheet();
    pop_center(cx, cy, cw, &FONT_M, title, POP_GREEN); cy += (int)FONT_M.h + 8;
    if (a && a[0]) { pop_center(cx, cy, cw, &FONT_XS, a, POP_GREEN); cy += (int)FONT_XS.h; }
    if (b && b[0]) { cy += 4; pop_center(cx, cy, cw, &FONT_XS, b, POP_GREEN); cy += (int)FONT_XS.h; }
    cy += 16;
    col = (cw - 16) / 2;
    pop_choice(cx, cy, col, lk, left, sel == 0);
    pop_choice(cx + col + 16, cy, col, rk, right, sel == 1);
    pop_footer(foot);
    wui.anim = 1;
}
static void pop_num_name(char *d, int n, int num, const char *name)
{
    int k;
    fmt_int(d, num);
    k = (int)str_len(d);
    if (k + 2 < n) { d[k++] = ' '; d[k++] = ' '; d[k] = 0; }
    str_cpy(d + k, name ? name : "-", (unsigned)(n - k));
}
#if WT_W2
/* rc18 (card #1409): the confirm says exactly what SAVE will store and what it replaces, for every WHAT */
static void pop_save(void)
{
    const char *title = "SAVE PATCH?", *nm = uname[wui.slot % NUSER];
    char a[32], b[32];
    int n;
    a[0] = b[0] = 0;
    if (wui.what == W_PATCH || wui.what == W_ALL || wui.what == W_ERASE) {       /* the patch slot's line */
        if (nm[0]) { str_cpy(b, wui.what == W_ERASE ? "ERASES: " : "REPLACES: ", 12); str_cpy(b + str_len(b), nm, 12); }
        else { str_cpy(b, "SLOT U", 8); fmt_int(b + 6, wui.slot + 1); str_cpy(b + str_len(b), " IS EMPTY", 12); }
    }
    if (wui.what == W_PATCH) { str_cpy(a, "THIS SOUND ONLY, TO U", 24); fmt_int(a + str_len(a), wui.slot + 1); }
    else if (wui.what == W_PAT) {
        int src = synth.seq.cur % WT_NPAT, dst = wui.pslot % WT_NPAT;
        int used = ((pat_saved >> dst) & 1u) || (dst != src && pat_has_notes(&synth.seq.pat[dst]));
        title = "SAVE PATTERN?";
        str_cpy(a, "PATTERN P", 12); n = (int)str_len(a); a[n++] = (char)('0' + (src + 1) / 10); a[n++] = (char)('0' + (src + 1) % 10);
        str_cpy(a + n, " TO SLOT P", 12); n = (int)str_len(a); a[n++] = (char)('0' + (dst + 1) / 10); a[n++] = (char)('0' + (dst + 1) % 10); a[n] = 0;
        if (used) { str_cpy(b, "REPLACES: ", 12); str_cpy(b + 10, pat_name[dst][0] ? pat_name[dst] : "NO NAME", 12); }
        else str_cpy(b, "SLOT IS EMPTY", 16);
    }
    else if (wui.what == W_PATS) { title = "SAVE ALL PATTERNS?"; str_cpy(a, "ALL 16 PATTERN SLOTS", 24); }
    else if (wui.what == W_SETUP) { title = "SAVE SETUP?"; str_cpy(a, "MIDI, SCALE, CLOCK, SHAPES", 30); }
    else if (wui.what == W_ALL) { title = "SAVE ALL?"; str_cpy(a, "PATCH + ALL PATTERNS + SETUP", 30); }
    else if (wui.what == W_ERASE) { title = "ERASE SLOT?"; str_cpy(a, "EMPTIES PATCH SLOT U", 24); fmt_int(a + str_len(a), wui.slot + 1); }
    /* K1-K4 already drop the arm; SAVE does the thing. YES is that key. */
    pop_confirm(title, a, b[0] ? b : 0, "K1-K4", "SAVE", "NO", "YES", 1, "K1-K4  SAVE");
}
#else
static void pop_save(void)
{
    const char *title = "SAVE PATCH?", *a = "SLOT IS EMPTY", *b = 0;
    const char *nm = uname[wui.slot % NUSER];
    if (wui.what == 1) { title = "SAVE PATTERNS?"; a = "STORES ALL 16 PATTERNS"; }
    else if (wui.what == 2) {
        title = "SAVE SETUP?";
#if WT_NODRUMS
        a = "STORES MIDI, SCALE, CLOCK, SHAPES";
#else
        a = "STORES DRUMS, KITS, MIDI SETUP";
#endif
    } else if (wui.what == 3) title = "SAVE ALL?";
    else if (wui.what == 4) { title = "ERASE SLOT?"; a = "EMPTIES THE SLOT"; }
    if (wui.what == 0 || wui.what == 3) a = nm[0] ? "SLOT IN USE:" : "SLOT IS EMPTY";
    if (nm[0] && (wui.what == 0 || wui.what == 3 || wui.what == 4)) b = nm;
    /* K1-K4 already drop the arm; SAVE does the thing. YES is that key. */
    pop_confirm(title, a, b, "K1-K4", "SAVE", "NO", "YES", 1, "K1-K4  SAVE");
}
#endif
/* rows of S. More than nine keeps the selected row in the middle and shows the ones next to it.
 * sel < 0: nothing is the current row, so every row is the dim green bar. */
static void pop_list(const char *const *rows, int n, int sel, const char *foot)
{
    int cx = POP_CX, cw = POP_CW, cy, vis, start, i, k, block;
    char ctr[16];
    if (n < 1) return;
    vis = n > 9 ? 9 : n;
    start = 0;
    if (n > vis) {
        start = (sel < 0 ? 0 : sel) - vis / 2;
        if (start < 0) start = 0;
        if (start > n - vis) start = n - vis;
    }
    block = vis * (int)FONT_S.h + 8 + (int)FONT_XS.h;
    pop_sheet();
    cy = pop_place(block);
    for (i = 0; i < vis; i++) {
        int idx = start + i, on = idx == sel;
        if (idx < 0 || idx >= n || !rows[idx]) { cy += (int)FONT_S.h; continue; }
        cv_rect(cx, cy, cw, (int)FONT_S.h, on ? POP_GREEN : POP_DIMG);
        pop_center(cx, cy, cw, &FONT_S, rows[idx], on ? C_BLACK : POP_GREEN);
        cy += (int)FONT_S.h;
    }
    cy += 8;
    if (sel >= 0) fmt_int(ctr, sel + 1); else { ctr[0] = '0'; ctr[1] = 0; }
    k = (int)str_len(ctr);
    ctr[k++] = ' '; ctr[k++] = '/'; ctr[k++] = ' '; ctr[k] = 0;
    fmt_int(ctr + k, n);
    pop_center(cx, cy, cw, &FONT_XS, ctr, POP_GREEN);
    pop_footer(foot);
    wui.anim = 1;
}
static void pop_nav(void)
{
    int ni = nav_index(wui.navbtn), n = nav_count(ni), j, sel = -1;
    char store[NAV_MAX][28];
    const char *rows[NAV_MAX];
    for (j = 0; j < n && j < NAV_MAX; j++) {
        pop_num_name(store[j], 28, j + 1, NAV[ni].t[j]);
        rows[j] = store[j];
        if (title_page(NAV[ni].t[j]) == wui.page) sel = j;
    }
    pop_list(rows, j, sel, "WHITE KEY  RELEASE");
}
#if WT_W2
/* rc17 (card #1187, UI Designer's review): a jump list's pop-up. The rc12 green-terminal sheet; under its top edge one sub-header
 * line (the screen's name on the left, PRESS A WHITE KEY: in the middle, s/n on the right when there is more than one screen;
 * right-aligned ink at x 224, clear of the low-battery dot), a dim green rule, then the rows: key number, name; the highlighted
 * row a solid bright green bar with black type, the others green on black. The row pitch is 20 px, closer when a screen of the
 * list has more rows than fit (HOME's 13: 14 px), so a list never scrolls. */
#define JL_HY (POP_TOP + POP_FRAME + 3)         /* the sub-header's text */
#define JL_RULE (JL_HY + (int)FONT_XS.h + 2)
#define JL_Y0 (JL_RULE + 2)                     /* the first row */
#define JL_Y1 (240 - POP_FRAME - 1)             /* under the last row */
static int jl_pitch(int l) { int p = (JL_Y1 - JL_Y0) / jl_maxn(l); return p > 20 ? 20 : p; }
static void pop_jl(void)
{
    const jl_list_t *L = &JLISTS[wui.jl];
    const jl_screen_t *sc = &L->scr[wui.jl_s];
    int n = jl_n(sc), pitch = jl_pitch(wui.jl), k0 = jl_key0(), j, x0, x1, w;
    const char *ask = "PRESS A WHITE KEY:";
    char pos[8];
    pop_sheet();
    cv_text(POP_FRAME + 7, JL_HY, &FONT_XS, sc->name, POP_GREEN);
    x0 = POP_FRAME + 7 + text_w(&FONT_XS, sc->name);
    x1 = HDR_R;
    if (L->ns > 1) {
        fmt_int(pos, wui.jl_s + 1); j = (int)str_len(pos); pos[j++] = '/'; pos[j] = 0; fmt_int(pos + j, L->ns);
        x1 = HDR_R - text_w(&FONT_XS, pos);
        cv_text(x1, JL_HY, &FONT_XS, pos, C_WHITE);
    }
    w = text_w(&FONT_XS, ask);
    if (x1 - x0 < w + 12) ask = "WHITE KEY:", w = text_w(&FONT_XS, ask);     /* a long name: the short prompt */
    if (x1 - x0 >= w + 12) cv_text(x0 + (x1 - x0 - w) / 2, JL_HY, &FONT_XS, ask, POP_GREEN);
    cv_rect(POP_FRAME, JL_RULE, 240 - 2 * POP_FRAME, 1, POP_DIMG);
    for (j = 0; j < n; j++) {
        int y = JL_Y0 + j * pitch, on = j == wui.jl_r, ty = y + (pitch - (int)FONT_XS.h + 1) / 2;
        char num[6];
        uint16_t c = on ? C_BLACK : POP_GREEN;
        if (on) cv_rect(POP_FRAME + 3, y, 240 - 2 * POP_FRAME - 6, pitch, POP_GREEN);
        fmt_int(num, k0 + j + 1);
        cv_text(POP_FRAME + 9, ty, &FONT_XS, num, c);
        cv_text(POP_FRAME + 33, ty, &FONT_XS, sc->row[j], c);
    }
    wui.anim = 1;
}
#endif
#if WT_W2
/* rc23b (card #1458): the table list, on the jump lists' sheet: whose table, n/all; then eight rows of number, name and
 * group, the oscillator's table a solid bar; the footer says how to leave, or that the table is still being built */
#if WT_LFOSHAPES
/* rc38 (card #2464, sketch 04 B): the 10 starters as a 5 x 2 grid of thumbnails drawn from the tables the LFO reads, the picked one a solid
 * green cell with black ink; under it its name and the drawn slot it replaces, and the two keys */
#define SP_X0 7
#define SP_Y0 (POP_TOP + POP_FRAME + 4)
#define SP_CW 45
#define SP_CH 62
static void pop_sp(void)
{
    char b[32];
    int k, i, n;
    pop_sheet();
    for (k = 0; k < WT_NFIXSHAPE; k++) {
        int x = SP_X0 + (k % 5) * SP_CW, y = SP_Y0 + (k / 5) * (SP_CH + 2), on = k == sp.at, lx = 0, ly = 0;
        const int16_t *tb = wt_lfofix_table(k);
        uint16_t ink = on ? C_BLACK : POP_GREEN;
        const int gy = y + 16, gh = SP_CH - 20;
        char num[4];
        cv_rect(x + 1, y, SP_CW - 2, SP_CH, on ? POP_GREEN : POP_DIMG);
        fmt_int(num, k + 1);
        cv_text(x + 4, y + 2, &FONT_XS, num, ink);
        for (i = 0; i < WT_LTAB; i += 2) {
            int px = x + 4 + i * (SP_CW - 10) / (WT_LTAB - 1), py = gy + gh / 2 - ((tb[i] * (gh / 2)) >> 15);
            if (i) cv_line(lx, ly, px, py, ink);
            lx = px; ly = py;
        }
        {   int px = x + SP_CW - 6, py = gy + gh / 2 - ((tb[WT_LTAB - 1] * (gh / 2)) >> 15); cv_line(lx, ly, px, py, ink); }
    }
    str_cpy(b, wt_lfofix_name(sp.at), sizeof b); n = (int)str_len(b);
    str_cpy(b + n, "  REPLACES USER ", sizeof b - (size_t)n); fmt_int(b + str_len(b), ed_slot + 1);
    cv_text(120 - text_w(&FONT_S, b) / 2, SP_Y0 + 2 * SP_CH + 10, &FONT_S, b, POP_GREEN);
    cv_text(120 - text_w(&FONT_S, "KEY 3 LOAD  LFO EXIT") / 2, SP_Y0 + 2 * SP_CH + 36, &FONT_S, "KEY 3 LOAD  LFO EXIT", POP_GREEN);
}
#endif
static void pop_tl(void)
{
    int8_t ids[WT_TABLE_IDS];
    int n = tl_ids(ids), at = tl_at(ids, n), top = at - 3, j, pc;
    char pos[12], foot[24];
    top = top > n - TL_ROWS ? n - TL_ROWS : top; top = top < 0 ? 0 : top;
    pop_sheet();
    cv_text(POP_FRAME + 7, JL_HY, &FONT_XS, tl.osc ? "OSC B TABLE" : "OSC A TABLE", POP_GREEN);
    fmt_int(pos, at + 1); j = (int)str_len(pos); pos[j++] = '/'; pos[j] = 0; fmt_int(pos + j, n);
    cv_text(HDR_R - text_w(&FONT_XS, pos), JL_HY, &FONT_XS, pos, C_WHITE);
    cv_rect(POP_FRAME, JL_RULE, 240 - 2 * POP_FRAME, 1, POP_DIMG);
    for (j = 0; j < TL_ROWS && top + j < n; j++) {
        int id = ids[top + j], y = JL_Y0 + j * 20, on = top + j == at, ty = y + (20 - (int)FONT_XS.h + 1) / 2;
        const char *g = tl_group(id);
        char num[6], raw[12];
        const char *lab;
#if WT_W2
        uint16_t c = C_INK;
        if (on) { cv_rect(POP_FRAME + 3, y, 240 - 2 * POP_FRAME - 6, 20, C_ACCENT_FILL); seq_box(POP_FRAME + 3, y, 240 - 2 * POP_FRAME - 6, 20, 1, C_ACCENT); }
        else cv_rect(POP_FRAME + 3, y, 240 - 2 * POP_FRAME - 6, 19, C_SURFACE);
#else
        uint16_t c = on ? C_BLACK : POP_GREEN;
        if (on) cv_rect(POP_FRAME + 3, y, 240 - 2 * POP_FRAME - 6, 20, POP_GREEN);
#endif
        if (id >= 32) { num[0] = 'U'; fmt_int(num + 1, id); tab_name(id, raw); lab = raw[0] ? raw : "EMPTY"; }
        else { fmt_int(num, id + 1); lab = UI_TABNAME(id); }
        cv_text(POP_FRAME + 9, ty, &FONT_XS, num, c);
        cv_text(POP_FRAME + 33, ty, &FONT_XS, lab, c);
#if WT_W2
        cv_text(240 - POP_FRAME - 9 - text_w(&FONT_XS, g), ty, &FONT_XS, g, on ? C_INK : C_MUTED);
#else
        cv_text(240 - POP_FRAME - 9 - text_w(&FONT_XS, g), ty, &FONT_XS, g, on ? C_BLACK : POP_DIMG);
#endif
    }
    pc = tab_progress(ids[at]);
    if (tabs.full == ids[at]) str_cpy(foot, "NO ROOM FOR A 4TH TABLE", sizeof foot);
    else if (pc >= 100 || tab_ptr(ids[at])) str_cpy(foot, "ANY BUTTON CLOSES", sizeof foot);
    else if (!pc) str_cpy(foot, "BUILDING", sizeof foot);
    else { int k = 9; str_cpy(foot, "BUILDING ", sizeof foot); if (pc >= 10) foot[k++] = (char)('0' + pc / 10); foot[k++] = (char)('0' + pc % 10); foot[k++] = ' '; foot[k++] = '%'; foot[k] = 0; }
    cv_text(POP_FRAME + (240 - 2 * POP_FRAME - text_w(&FONT_XS, foot)) / 2, JL_Y0 + TL_ROWS * 20 + 4, &FONT_XS, foot, POP_GREEN);
    wui.anim = 1;
}
#endif
#if WT_P37
static void pop_faders(void)
{
    int i, k, cx = POP_CX, cw = POP_CW, cy;
    char store[4][24], title[16];
    str_cpy(title, "FADER BANK ", 16);
    k = (int)str_len(title);
    fmt_int(title + k, wui.fbank + 1);
    pop_sheet();
    cy = pop_place((int)FONT_M.h + 8 + 4 * 20);
    pop_center(cx, cy, cw, &FONT_M, title, POP_GREEN);
    cy += (int)FONT_M.h + 8;
    for (i = 0; i < 4; i++) {
        int id = fdr_get(wui.fbank, i);
        pop_num_name(store[i], 24, i + 1, id >= 0 ? pname(id) : "-");
        cv_rect(cx, cy + 2, cw, (int)FONT_S.h, POP_DIMG);
        pop_center(cx, cy + 2, cw, &FONT_S, store[i], POP_GREEN);
        cy += 20;
    }
    pop_footer("K5-K8  RELEASE");
    wui.anim = 1;
}
#endif

static void wui_content(void)
{
    int kind = 0;
    if (wui.navbtn >= 0 && !wui.nav_used && fm1_ms - wui.nav_t > 200u && nav_index(wui.navbtn) >= 0) kind = 1;
    else if (wui.armed && PAGES[wui.page].btn == B_SAVE) kind = 2;
#if WT_P37
    else if (wui.fb_down && fm1_ms - wui.fb_t0 > 450u) kind = 3;
#endif
#if WT_W2
    if (jl_shown()) kind = 4;                   /* rc17: a jump list */
    if (tl.open) kind = 5;                      /* rc23b: the table list */
#if WT_LFOSHAPES
    if (sp.open && on_lfoed()) kind = 6;        /* rc38: the starter-shape picker */
#endif
    if (wui.popup) kind = 0;                    /* rc14: the metronome / transpose pop-up owns the screen (rc13: no shortcut list under it) */
#endif
    pop_showing = kind;
    wui_content_page();
#if WT_P37
    wui_p37overlay();
#endif
    if (kind) pop_dim();
    if (kind == 1) pop_nav();
    else if (kind == 2) pop_save();
#if WT_W2
    else if (kind == 4) pop_jl();
    else if (kind == 5) pop_tl();
#if WT_LFOSHAPES
    else if (kind == 6) pop_sp();
#endif
#endif
#if WT_P37
    else if (kind == 3) pop_faders();
#endif
    if (wui.toast_t) {                          /* the table PRESETS just chose, over the picture */
        const char *tn = wui.toast2;
        cv_rect(10, 84, 220, 66, (WT_W2 ? C_TERM_BG : RGB(10, 10, 16))); cv_rect(10, 84, 220, 2, (WT_W2 ? C_TERM_FG : C_HI)); cv_rect(10, 148, 220, 2, (WT_W2 ? C_TERM_FG : C_HI));
        cv_text(120 - text_w(&FONT_S, wui.toast) / 2, 92, &FONT_S, wui.toast, (WT_W2 ? C_TERM_FG : C_GRAY));
        cv_text(120 - text_w(&FONT_M, tn) / 2, 112, &FONT_M, tn, (WT_W2 ? C_TERM_FG : C_HI));
        wui.anim = 1;
    }
}

#if WT_W2
/* rc20 (card #1447, Manish's reference picture): the WT-2 landing screen, one 60-row band (also drawn by the boot code, so there
 * is one screen, not two). Black; WT-2 large in green, two green lines, the address in orange, and the version at the bottom.
 * The two faces are in wt2_landing.h (tools/gen_wt2_landing.py): the firmware's own Barlow Bold, 60 px and 19 px */
#include "wt2_landing.h"
#define LAND_GREEN C_INK
#define LAND_ORANGE C_ACCENT
#define LAND_BG C_BG
/* the boot code's notices over this screen (main_wt.c: RESTARTED AFTER A CRASH + PC, TABLE BUILD FAILED) are FONT_S lines (16 rows):
 * they go in the rows the screen leaves free between the address and the version line (154..191) */
#define LAND_NOTE_Y1 156
#define LAND_NOTE_Y2 174
#define LAND_FAIL_Y 172
static void land_line(const char *s, int base, uint16_t c)     /* a centred line with its baseline on row base */
{
    const felucca_font_t *f = &WT2_LAND;
    int b = WT2_LAND_BASE;
    if (text_w(f, s) > 236) { f = &FONT_B; b = 13; }            /* a long release version: the smaller faces (their baseline rows: tools/gen_font.py) */
    if (text_w(f, s) > 236) { f = &FONT_XS; b = 12; }
    cv_text(120 - text_w(f, s) / 2, base - b, f, s, c);
}
/* ---- rc24c (card #1490): the landing screen animates in. A small shader, as the visualizer's are, in integer arithmetic: an interference field of
 * four sine waves (the synth's own sine table) over a grid of 2 x 2 pixel cells, in green with orange at its hottest, that swells, then drains away
 * while WT-2 and the four lines come up one after another, ending on exactly the screen of rc20b. land_t is the time in ms since the screen
 * came up: 0 at power-on (the boot code draws that first frame while the tables build: nearly black), then the main loop's clock. From
 * LAND_END on the frame is the final one. ---- */
#define LAND_END 2100u
static uint32_t land_t;
static uint16_t land_ramp(int v)                       /* charcoal field with a warm orange ridge */
{
    int r = 13 + v * 80 / 255, g = 14 + v * 40 / 255, b = 16 + v * 20 / 255;
    return (uint16_t)RGB(r, g, b);
}
static int land_env(uint32_t t)                        /* how strong the field is, 0..256: swells over the first 0.5 s, holds, drains away by 1.9 s */
{
    if (t >= 1900u) return 0;
    if (t < 500u) return (int)(t * 256u / 500u);
    if (t < 1100u) return 256;
    return (int)((1900u - t) * 256u / 800u);
}
static uint16_t land_fade(uint16_t c, uint32_t t, uint32_t t0)        /* a final colour, faded up from black over 350 ms from t0 */
{
    int k = t <= t0 ? 0 : t >= t0 + 350u ? 256 : (int)((t - t0) * 256u / 350u);
    return aa_mix(LAND_BG, c, k);
}
static void land_plasma(int band, uint32_t t, int env)
{
    int x, y, y0 = band * 60;
    int32_t tt = (int32_t)(t * 3 / 8);
    for (y = 0; y < 60; y += 2) {
        int cy = (y0 + y) / 2, row;
        for (x = 0; x < 240; x += 2) {
            int cx = x / 2, dx = cx - 60, dy = cy - 60;
            int32_t d = (dx * dx + dy * dy) >> 3;
            int32_t sum = wt_sin1024[((cx * 9 + tt) & 1023)] + wt_sin1024[((cy * 11 - tt * 5 / 4) & 1023)] + wt_sin1024[(((cx + cy) * 6 + tt * 2) & 1023)] + wt_sin1024[((d * 3 - tt * 3) & 1023)];
            int v = (sum + 131068) >> 10;                                    /* 0..255 */
            uint16_t c;
            v = (v * v) >> 8;                                                /* more contrast: the bright ridges stand out */
            v = v * env >> 8;
            c = swap16(land_ramp(v));
            for (row = 0; row < 2; row++) { cv_px[(y + row) * 240 + x] = c; cv_px[(y + row) * 240 + x + 1] = c; }
        }
    }
}
static void landing_band(int band)
{
    uint32_t t = land_t;
    cv_begin(240, 60, LAND_BG);
    if (t < LAND_END) {
        int env = land_env(t);
        if (env > 0) land_plasma(band, t, env);
    }
    cv_oy = -band * 60;
    if (t >= LAND_END) {
        cv_text(120 - text_w(&WT2_LOGO, "WT-2") / 2, 15, &WT2_LOGO, "WT-2", LAND_GREEN);
        land_line("Firmware for FM-1", 86, LAND_GREEN);
        land_line("Manual & Editor At", 126, LAND_GREEN);
        land_line("thatsoundshot.com/wt-2/", 150, LAND_ORANGE);
        land_line("version " WT_FW_VER, 208, LAND_GREEN);
    } else {                                                                 /* each comes up in turn over the dying field */
        if (t > 500u) cv_text(120 - text_w(&WT2_LOGO, "WT-2") / 2, 15, &WT2_LOGO, "WT-2", land_fade(LAND_GREEN, t, 500u));
        if (t > 850u) land_line("Firmware for FM-1", 86, land_fade(LAND_GREEN, t, 850u));
        if (t > 1050u) land_line("Manual & Editor At", 126, land_fade(LAND_GREEN, t, 1050u));
        if (t > 1250u) land_line("thatsoundshot.com/wt-2/", 150, land_fade(LAND_ORANGE, t, 1250u));
        if (t > 1500u) land_line("version " WT_FW_VER, 208, land_fade(LAND_GREEN, t, 1500u));
    }
    cv_oy = 0;
    cv_blit(0, (uint32_t)band * 60u);
}
#else
/* the landing screen, one 60-row band: black on white (also drawn by the boot code, so there is one screen, not two) */
static void landing_band(int band)
{
    static const char *const L4 = "thatsoundshot.com/wt-2/";
    const felucca_font_t *f4 = text_w(&FONT_S, L4) <= 232 ? &FONT_S : &FONT_XS;
    cv_begin(240, 60, C_WHITE);
    cv_oy = -band * 60;
    cv_text(120 - text_w(&FONT_M, "WT-2") / 2, 66, &FONT_M, "WT-2", 0);
    cv_text(120 - text_w(&FONT_S, "Firmware for FM-1") / 2, 104, &FONT_S, "Firmware for FM-1", 0);
    cv_text(120 - text_w(&FONT_S, "Manual & Editor At") / 2, 136, &FONT_S, "Manual & Editor At", 0);
    cv_text(120 - text_w(f4, L4) / 2, 156, f4, L4, 0);
    cv_oy = 0;
    cv_blit(0, (uint32_t)band * 60u);
}
#endif
#if WT_W2
static void boot_landing_at(uint32_t t) { int band; land_t = t; for (band = 0; band < 4; band++) landing_band(band); lcd_sync(); }
static void boot_landing(void) { boot_landing_at(0); }                       /* power-on: the animation's first frame, while the tables build */
#else
static void boot_landing(void) { int band; for (band = 0; band < 4; band++) landing_band(band); lcd_sync(); }
#endif

static void wui_draw(void)
{
    int band;
    wui.anim = 0;
#if WT_W2
    if (wui.splash) {                           /* rc24c (card #1490): the landing screen animates in; it redraws every frame until it is final */
        land_t = wui.splash_t ? fm1_ms - wui.splash_t : 0;
        if (land_t < LAND_END) wui.anim = 1;
    }
#endif
    for (band = 0; band < 4; band++) {
        if (wui.splash) { landing_band(band); continue; }
        cv_begin(240, 60, C_BG);
        cv_oy = -band * 60;
        wui_content();
#if WT_W2
        wui_popup();
        if (synth.metro.counting && !wui.popup) {
            char cb[8]; modal_panel(C_TERM_BG, C_TERM_FG);
            modal_text(72, &FONT_M, "COUNT IN", C_TERM_FG);
            fmt_int(cb, synth.metro.beat + 1); modal_text(116, &FONT_M, cb, C_TERM_FG);
            modal_text(180, &FONT_XS, "REC / PLAY: CANCEL", C_TERM_FG);
            wui.anim = 1;
        }
        if (wui.batt_dot) batt_dot();          /* rc13: the low-battery dot, last, over pages, lists, toasts and pop-ups */
#endif
        cv_oy = 0;
        cv_blit(0, (uint32_t)band * 60u);
    }
    lcd_sync();
}

static void wui_frame(void)
{
    wui_input();
#if WT_W2
    se_page_watch();
#endif
#if WT_NODRUMS
    {   /* rc23: what the table loader has to say (wt_tabs.c; the main loop runs it) */
        static int8_t full_said = -1;
        if (tabs.missing >= 0) { ui_toast("NO SUCH TABLE", "PLAYING BASIC SHP"); tabs.missing = -1; }
        if (tabs.full != full_said) { full_said = tabs.full; if (full_said >= 0) ui_toast("TABLE MEMORY FULL", "NO ROOM FOR A 4TH"); }
    }
#endif
#if WT_W2
    {   int low = batt_low(wui.batt_thr);       /* rc13: the dot comes and goes with the reading (and LOW ALERT, and USB power) */
        if (low != wui.batt_dot) { wui.batt_dot = (uint8_t)low; wui.dirty = 1; }
        if (PAGES[wui.page].kind != K_BATT) wui.batt_back = wui.page;
    }
#endif
#if WT_P37
    p37_leds();
#endif
    if (wui.dirty || fm1_ms - wui.last_draw > (wui.anim ? 70u : 250u)) {
        wui.dirty = 0;
        wui.last_draw = fm1_ms;
        wui_draw();
    }
}
