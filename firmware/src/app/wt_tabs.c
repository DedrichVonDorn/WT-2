/* SPDX-License-Identifier: GPL-3.0-only
 * WT-2 from rc23 (cards #1457, #1459): the wavetables in RAM. Up to rc22 the three tables were built at power-on and stayed.
 * Now a patch can name 32 factory tables (and user tables later), and RAM holds only the ones in use.
 *
 * Included by wt_app.c on the keyboard and by the Mac test hosts. Whoever includes it provides, before the #include:
 *   synth                                   the wt_synth_t
 *   TAB_POOL                                the attribute that puts the table memory in the pool (empty on the Mac)
 *   tab_port_set(id, t)                     make the audio side play table number id from t (NULL: silence) and return
 *                                           only once no audio block can still be reading what id played before
 *   tab_port_old(i, &nint, &nsrc, &expand)  the internal frames of the first three tables (i = 0..2)
 *   tab_port_pack(id, &len)                 the packed table for number id (3..63), or NULL if there is none
 *   tab_port_ms()                           a millisecond clock
 *
 * Memory: six units of 36,864 bytes (a 16-frame table: every packed table). The first three tables have in-between frames
 * (25 and 31 internal frames) and take two units side by side, units 0+1, 2+3 or 4+5. Everything a patch can ask for fits
 * (four tables: TABLE and MORPH TO on each oscillator) except all three of the first tables with a fourth: then the fourth
 * stays silent and tabs.full says which.
 *
 * A table is built a frame at a time by wt_tabs_poll() from the main loop, so the screen and the sound carry on; an
 * oscillator whose table is not ready yet plays silence (the engine's doing: core/wt_synth.c, table_miss). A table nobody
 * names any more stays loaded until its room is needed (the one not named for longest goes first). */
#include "wt_int.h"

extern void (*wt_idle)(void);          /* core/wt_build.c */

#define TAB_UNITS 6
#define TAB_UNIT_SAMPLES (16 * 1152)
#define TAB_HOLD_MS 150u                /* a table a knob is passing through is not built: the number has to rest this long */

enum { TAB_FREE, TAB_BUILDING, TAB_READY };
typedef struct {
    int8_t id;                          /* table number, -1: free */
    uint8_t unit, units, state;
    uint8_t frame;                      /* frames built so far */
    uint32_t used;                      /* tabs.clock when a patch last named it */
    wt_table_t t;
} tab_ent;

static struct {
    tab_ent e[TAB_UNITS];
    int8_t owner[TAB_UNITS];            /* which entry holds each unit, -1: free */
    uint32_t clock;
    int8_t want[4];                     /* what the four table parameters named at the last poll */
    uint32_t since[4];                  /* and since when (ms) */
    int8_t full;                        /* a table that found no room, -1: none */
    int8_t missing;                     /* a number with no table behind it that a patch named, -1: none (it plays table 0) */
    uint32_t alias[2];                  /* numbers with no table behind them that now play table 0 */
    uint32_t builds, evictions, moves;  /* counters (tests, PERFORMANCE) */
} tabs;
static int16_t tab_mem[TAB_UNITS][TAB_UNIT_SAMPLES] TAB_POOL;

static const char *const TAB_OLD_NAME[3] = {"BASIC SHP", "FOLD-SINE", "ODD-EVEN"};

static int tab_exists(int id)
{
    int len;
    if (id < 0 || id >= WT_TABLE_IDS) return 0;
    return id < 3 || tab_port_pack(id, &len) != NULL;
}

static void tab_name(int id, char name[12])
{
    int len, i;
    const uint8_t *b;
    for (i = 0; i < 12; i++) name[i] = 0;
    if (id >= 0 && id < 3) { for (i = 0; TAB_OLD_NAME[id][i]; i++) name[i] = TAB_OLD_NAME[id][i]; return; }
    b = tab_port_pack(id, &len);
    if (b) wt_pack_name(b, name);
}

static tab_ent *tab_find(int id)
{
    int i;
    for (i = 0; i < TAB_UNITS; i++) if (tabs.e[i].id == id) return &tabs.e[i];
    return NULL;
}

/* the table for number id if it is built and playing, else NULL (the screens draw from it) */
static const wt_table_t *tab_ptr(int id)
{
    tab_ent *e = tab_find(id);
    if (!e && id >= 3 && id < WT_TABLE_IDS && ((tabs.alias[id >> 5] >> (id & 31)) & 1)) e = tab_find(0);
    return e && e->state == TAB_READY ? &e->t : NULL;
}

/* 0: not loaded, 1..99: building (percent, at least 1), 100: ready */
static int tab_progress(int id)
{
    tab_ent *e = tab_find(id);
    int p;
    if (!e) return 0;
    if (e->state == TAB_READY) return 100;
    p = e->frame * 100 / (e->t.nframes ? e->t.nframes : 1);
    return p < 1 ? 1 : p > 99 ? 99 : p;
}

/* a number with no table behind it stands for table 0 */
static int tab_eff(int id) { return id >= 3 && id < WT_TABLE_IDS && ((tabs.alias[id >> 5] >> (id & 31)) & 1) ? 0 : id; }

static int tab_wanted(int id)
{
    int i;
    for (i = 0; i < 4; i++) if (tabs.want[i] >= 0 && tab_eff(tabs.want[i]) == id) return 1;
    return 0;
}

/* table 0 also plays for the numbers with no table behind them: they follow it in and out */
static void tab_play(int id, const wt_table_t *t)
{
    tab_port_set(id, t);
    if (id == 0) {
        int a;
        for (a = 3; a < WT_TABLE_IDS; a++) if ((tabs.alias[a >> 5] >> (a & 31)) & 1) tab_port_set(a, t);
    }
}

static void tab_drop(tab_ent *e)
{
    int u;
    if (e->state == TAB_READY) tab_play(e->id, NULL);       /* returns when the audio side has let go of it */
    for (u = e->unit; u < e->unit + e->units; u++) tabs.owner[u] = -1;
    e->id = -1; e->state = TAB_FREE; e->units = 0;
    tabs.evictions++;
}

/* The flash now holds something else (or nothing) behind table number id: a user table was sent, deleted, or the area wiped. What was
 * built from the old bytes goes (silence until the new table is built, which the next poll starts); a number that had no table and
 * played table 0 is asked again. */
static void wt_tabs_forget(int id)
{
    tab_ent *e = tab_find(id);
    if (e) tab_drop(e);
    if (id >= 3 && id < WT_TABLE_IDS && ((tabs.alias[id >> 5] >> (id & 31)) & 1)) { tab_port_set(id, NULL); tabs.alias[id >> 5] &= ~(1u << (id & 31)); }
    if (tabs.missing == id) tabs.missing = -1;
    if (tabs.full == id) tabs.full = -1;
}

static int tab_free_units(void)
{
    int u, n = 0;
    for (u = 0; u < TAB_UNITS; u++) n += tabs.owner[u] < 0;
    return n;
}

/* a unit for a one-unit table: beside another one-unit table if it can be (whole pairs stay free for the big ones) */
static int tab_place_small(void)
{
    int p;
    for (p = 0; p < TAB_UNITS; p += 2) {
        if (tabs.owner[p] < 0 && tabs.owner[p + 1] >= 0) return p;
        if (tabs.owner[p] >= 0 && tabs.owner[p + 1] < 0) return p + 1;
    }
    for (p = 0; p < TAB_UNITS; p += 2) if (tabs.owner[p] < 0 && tabs.owner[p + 1] < 0) return p;
    return -1;
}

static int tab_place_big(void)
{
    int p;
    for (p = 0; p < TAB_UNITS; p += 2) if (tabs.owner[p] < 0 && tabs.owner[p + 1] < 0) return p;
    return -1;
}

/* Two units are free but in different pairs, each beside a one-unit table: move one of those tables into the other pair's
 * free unit, and its pair is free. The copy is whole before the table's pointers change, and the old unit is reused only
 * after the audio side has passed a block boundary (tab_port_set does not return before), so a block in flight reads good
 * samples from one place or the other. */
static int tab_make_pair(void)
{
    int p, half[TAB_UNITS / 2], n = 0, from, to, L;
    tab_ent *e;
    for (p = 0; p < TAB_UNITS; p += 2) if ((tabs.owner[p] < 0) != (tabs.owner[p + 1] < 0)) half[n++] = p;
    if (n < 2) return -1;
    from = tabs.owner[half[0]] < 0 ? half[0] + 1 : half[0];             /* the table in the first such pair ... */
    to = tabs.owner[half[1]] < 0 ? half[1] : half[1] + 1;               /* ... goes to the free unit of the second */
    e = &tabs.e[tabs.owner[from]];
    if (e->state != TAB_READY || e->units != 1) return -1;
    for (L = 0; L < TAB_UNIT_SAMPLES; L++) tab_mem[to][L] = tab_mem[from][L];
    for (L = 0; L < e->t.nlev; L++) e->t.lev[L] = tab_mem[to] + (e->t.lev[L] - tab_mem[from]);
    e->t.mem = tab_mem[to];
    tabs.owner[to] = tabs.owner[from]; e->unit = (uint8_t)to;
    tab_play(e->id, &e->t);                                 /* the same table again: only to wait for the block boundary */
    tabs.owner[from] = -1;
    tabs.moves++;
    return half[0];
}

/* room for a table of `units` units: frees tables no patch names (the one unnamed for longest first), moves one if it must.
 * Returns the first unit, or -1. */
static int tab_room(int units)
{
    for (;;) {
        int u = units == 1 ? tab_place_small() : tab_place_big(), i, lru = -1;
        if (u >= 0) return u;
        if (units == 2 && tab_free_units() >= 2 && (u = tab_make_pair()) >= 0) return u;
        for (i = 0; i < TAB_UNITS; i++)
            if (tabs.e[i].id >= 0 && tabs.e[i].state == TAB_READY && !tab_wanted(tabs.e[i].id) && (lru < 0 || tabs.e[i].used < tabs.e[lru].used)) lru = i;
        if (lru < 0) return -1;
        tab_drop(&tabs.e[lru]);
    }
}

/* start building table number id; 0: started, -1: no room, -2: no such table */
static int tab_start(int id)
{
    int units = id < 3 ? 2 : 1, u, i, len = 0, nint = 16, nsrc = 16, expand = 1;
    const uint8_t *blob = NULL;
    tab_ent *e = NULL;
    char name[12];
    if (id < 3) (void)tab_port_old(id, &nint, &nsrc, &expand);
    else {
        blob = tab_port_pack(id, &len);
        if (!blob || wt_pack_check(blob, len) != len) return -2;
        nint = nsrc = wt_pack_frames(blob);
    }
    u = tab_room(units);
    if (u < 0) return -1;
    for (i = 0; i < TAB_UNITS; i++) if (tabs.e[i].id < 0) { e = &tabs.e[i]; break; }
    if (!e) return -1;
    tab_name(id, name);
    if (wt_table_begin(&e->t, name, nint, nsrc, expand, id < 3, tab_mem[u], units * TAB_UNIT_SAMPLES)) return -1;
    e->id = (int8_t)id; e->unit = (uint8_t)u; e->units = (uint8_t)units; e->state = TAB_BUILDING; e->frame = 0; e->used = tabs.clock;
    for (i = u; i < u + units; i++) tabs.owner[i] = (int8_t)(e - tabs.e);
    return 0;
}

/* one frame of the table being built; when it was the last, the table starts to play */
static void tab_build_step(tab_ent *e)
{
    if (e->id < 3) {
        int nint, nsrc, expand;
        const int16_t *fr = tab_port_old(e->id, &nint, &nsrc, &expand);
        wt_table_frame_wave(&e->t, e->frame, fr + (uint32_t)e->frame * WT_N);
    } else {
        int32_t a[WT_N / 2 + 1], b[WT_N / 2 + 1];
        int len;
        const uint8_t *blob = tab_port_pack(e->id, &len);
        wt_pack_frame(blob, e->frame, a, b, e->t.H[0]);
        wt_table_frame_harm(&e->t, e->frame, a, b);
    }
    if (++e->frame >= e->t.nframes) {
        e->state = TAB_READY;
        tabs.builds++;
        tab_play(e->id, &e->t);
    }
}

static void tab_alias(int id)           /* a number with no table behind it plays table 0 from now on */
{
    tab_ent *e0 = tab_find(0);
    tabs.alias[id >> 5] |= 1u << (id & 31);
    tabs.missing = (int8_t)id;
    if (e0 && e0->state == TAB_READY) tab_port_set(id, &e0->t);
}

/* From the main loop, as often as it likes: at most one frame of building a call. Returns 1 while a table is being built. */
static int wt_tabs_poll(void)
{
    static const uint8_t PAR[4] = {P_OSC(0, O_TABLE), P_OSC(0, O_TABLE2), P_OSC(1, O_TABLE), P_OSC(1, O_TABLE2)};
    uint32_t now = tab_port_ms(), miss[2];
    int i, id, next = -1, r;
    tab_ent *e;
    tabs.clock++;
    for (i = 0; i < 4; i++) {
        id = synth.p[PAR[i]];
        if (id != tabs.want[i]) { tabs.want[i] = (int8_t)id; tabs.since[i] = now; }
        if ((e = tab_find(tab_eff(id))) != NULL) e->used = tabs.clock;
    }
    /* what the voices asked for and did not find since the last call. Taken (and cleared) every call, so what is acted on
     * is what is being asked for now, not every number a knob passed while the last table was building. */
    miss[0] = synth.table_miss[0]; miss[1] = synth.table_miss[1];
    synth.table_miss[0] = 0; synth.table_miss[1] = 0;
    for (i = 0; i < TAB_UNITS; i++) if (tabs.e[i].state == TAB_BUILDING) { tab_build_step(&tabs.e[i]); return 1; }
    /* what to build next: a table a voice is asking for now (a note held, a step's lock) before one a knob rests on */
    for (id = 0; id < WT_TABLE_IDS && next < 0; id++)
        if (((miss[id >> 5] >> (id & 31)) & 1) && !tab_find(tab_eff(id))) next = tab_eff(id);
    for (i = 0; i < 4 && next < 0; i++) {
        id = tabs.want[i];
        if (id < 0 || tab_find(tab_eff(id))) continue;
        if (now - tabs.since[i] >= TAB_HOLD_MS) next = tab_eff(id);
    }
    if (next < 0) {
        if (tabs.full >= 0 && (tab_find(tabs.full) || !tab_wanted(tabs.full))) tabs.full = -1;
        return 0;
    }
    if (!tab_exists(next)) { tab_alias(next); return 0; }
    r = tab_start(next);
    if (r == -2) { tab_alias(next); return 0; }             /* a damaged table: as if it were not there */
    if (r == -1) { tabs.full = (int8_t)next; return 0; }
    if (tabs.full == next) tabs.full = -1;
    return 1;
}

/* build table number id now, all of it (power-on); 0 if it is playing when this returns */
static int wt_tabs_load_now(int id)
{
    tab_ent *e = tab_find(id);
    if (!e) { if (tab_start(id)) return -1; e = tab_find(id); }
    while (e->state == TAB_BUILDING) { if (wt_idle) wt_idle(); tab_build_step(e); }
    return 0;
}

static void wt_tabs_init(void)
{
    int i;
    for (i = 0; i < (int)sizeof tabs; i++) ((char *)&tabs)[i] = 0;
    for (i = 0; i < TAB_UNITS; i++) { tabs.e[i].id = -1; tabs.owner[i] = -1; }
    for (i = 0; i < 4; i++) tabs.want[i] = -1;
    tabs.full = tabs.missing = -1;
}
