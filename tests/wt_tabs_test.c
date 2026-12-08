/* SPDX-License-Identifier: GPL-3.0-only
 * WT-2 wavetables in RAM (rc23, cards #1457, #1459): firmware/src/app/wt_tabs.c on the Mac, under the memory checker.
 *   - the first three tables built a frame at a time are bit for bit the tables wt_table_build_levels makes
 *   - 6,000 random patch changes over 0..63 (numbers with and without a table), settling or not in between. After every
 *     poll: no two tables share a unit; nothing the audio side can read lies in a unit being built or copied into;
 *     a table a patch names is never dropped. After settling: every table that plays holds exactly its reference samples;
 *     every named table plays whenever the four fit (the one case that does not fit, the three first tables and a
 *     fourth, leaves the fourth silent and says so); a number with no table plays table 0
 *   - a knob passing through numbers builds only where it rests; a held note gets its table at once
 *   wt_tabs_test [factory/wt2-tables.wtp] */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wt_core.h"
#include "wt_int.h"
#include "wt_patch.h"

extern void (*wt_idle)(void);
static wt_synth_t synth;
static uint32_t now_ms, sets;
static uint8_t file[1 << 20];
static const uint8_t *blob[29];
static int blen[29];
static int16_t oldfr[3][WT_MAXFRAMES * WT_N];
static int old_nint[3], old_nsrc[3], old_exp[3];

#define TAB_POOL
static void tab_check_free(int id);
static void tab_port_set(int id, const wt_table_t *t) { tab_check_free(id); wt_synth_set_table(&synth, id, t); sets++; }
static const int16_t *tab_port_old(int i, int *nint, int *nsrc, int *expand) { *nint = old_nint[i]; *nsrc = old_nsrc[i]; *expand = old_exp[i]; return oldfr[i]; }
static const uint8_t *tab_port_pack(int id, int *len) { if (id < 3 || id > 31) return NULL; *len = blen[id - 3]; return blob[id - 3]; }
static uint32_t tab_port_ms(void) { return now_ms; }
#include "../firmware/src/app/wt_tabs.c"
static void tab_check_free(int id) { (void)id; }

static int checks, failed;
static void ok(int cond, const char *what, double v) { checks++; if (!cond) { failed++; if (failed < 30) printf("FAIL %s (%g)\n", what, v); } }
static uint64_t fnv(uint64_t h, const int16_t *p, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++) { h = (h ^ (uint8_t)(p[i] & 255)) * 1099511628211ull; h = (h ^ (uint8_t)((p[i] >> 8) & 255)) * 1099511628211ull; }
    return h;
}
static uint64_t tab_hash(const wt_table_t *t)
{
    uint64_t h = 14695981039346656037ull;
    int L;
    for (L = 0; L < t->nlev; L++) h = fnv(h, t->lev[L], (size_t)t->nframes << t->lg[L]);
    return h;
}
static uint32_t rs = 0x1234567u;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }

static uint64_t ref[32];
static const uint8_t PAR[4] = {P_OSC(0, O_TABLE), P_OSC(0, O_TABLE2), P_OSC(1, O_TABLE), P_OSC(1, O_TABLE2)};

/* everything that must hold after any poll (deep: also that every playing table holds its samples, which is slow) */
static void invariants(int deep)
{
    int i, j, u, seen[TAB_UNITS] = {0};
    for (i = 0; i < TAB_UNITS; i++) {
        tab_ent *e = &tabs.e[i];
        if (e->id < 0) continue;
        for (u = e->unit; u < e->unit + e->units; u++) { ok(u < TAB_UNITS && !seen[u] && tabs.owner[u] == i, "two tables share a unit, or a unit's owner is wrong", e->id); if (u < TAB_UNITS) seen[u] = 1; }
        ok(e->units == (e->id < 3 ? 2 : 1) && (e->units == 1 || !(e->unit & 1)), "a table has the wrong room", e->id);
        ok(e->t.mem == tab_mem[e->unit], "a table's samples are not in its unit", e->id);
        if (e->state == TAB_READY) {
            ok(synth.table[e->id] == &e->t, "a built table is not what the audio side plays", e->id);
            if (deep) ok(tab_hash(&e->t) == ref[e->id], "a playing table does not hold its samples", e->id);
        } else ok(synth.table[e->id] == NULL, "the audio side can read a table that is still being built", e->id);
        for (j = 0; j < i; j++) ok(tabs.e[j].id != e->id, "a table is loaded twice", e->id);
    }
    for (u = 0; u < TAB_UNITS; u++) if (!seen[u]) ok(tabs.owner[u] < 0, "a free unit has an owner", u);
    for (i = 0; i < WT_TABLE_IDS; i++) {
        tab_ent *e = tab_find(i);
        if (i >= 3 && ((tabs.alias[i >> 5] >> (i & 31)) & 1)) { tab_ent *e0 = tab_find(0); ok(synth.table[i] == (e0 && e0->state == TAB_READY ? &e0->t : NULL), "a number with no table does not follow table 0", i); }
        else if (!e) ok(synth.table[i] == NULL, "the audio side plays a table that is not loaded", i);
    }
}

static void settle(void)        /* until nothing has been built for 300 ms */
{
    int quiet = 0;
    while (quiet < 30) { now_ms += 10; quiet = wt_tabs_poll() ? 0 : quiet + 1; invariants(0); }
    invariants(1);
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "factory/wt2-tables.wtp";
    FILE *fp = fopen(path, "rb");
    long n;
    int t, i, step;
    static int16_t mem[31 * 1152];
    if (!fp) { perror(path); return 1; }
    n = (long)fread(file, 1, sizeof file, fp); fclose(fp);
    if (n < 6 || memcmp(file, "WTP1", 4) || file[4] != 29) { puts("not the packed table file"); return 1; }
    for (t = 0; t < 29; t++) {
        uint32_t o = file[6 + 4 * t] | (file[7 + 4 * t] << 8) | (file[8 + 4 * t] << 16) | ((uint32_t)file[9 + 4 * t] << 24);
        uint32_t e = t + 1 < 29 ? (uint32_t)(file[10 + 4 * t] | (file[11 + 4 * t] << 8) | (file[12 + 4 * t] << 16) | ((uint32_t)file[13 + 4 * t] << 24)) : (uint32_t)n;
        blob[t] = file + o; blen[t] = (int)(e - o);
    }
    wt_global_init();
    for (t = 0; t < 3; t++) {
        wt_table_t r;
        old_nint[t] = wt_gen_internal(t, 1, oldfr[t], &old_nsrc[t], &old_exp[t]);
        wt_table_build_levels(&r, "T", oldfr[t], old_nint[t], old_nsrc[t], old_exp[t], 1, mem, 31 * 1152);
        ref[t] = tab_hash(&r);
    }
    for (t = 3; t < 32; t++) { wt_table_t r; wt_table_build_packed(&r, blob[t - 3], mem, 16 * 1152); ref[t] = tab_hash(&r); }

    /* power-on: the first three tables, each exactly the table the one-call builder makes */
    wt_synth_init(&synth);
    wt_tabs_init();
    for (t = 0; t < 3; t++) ok(wt_tabs_load_now(t) == 0, "a first table did not load at power-on", t);
    invariants(1);
    for (t = 0; t < 3; t++) ok(tab_ptr(t) && tab_hash(tab_ptr(t)) == ref[t], "a first table built a frame at a time is not the one-call table", t);
    ok(tab_free_units() == 0, "the three first tables do not fill the six units", tab_free_units());

    /* the one case with no room: the three first tables and a fourth */
    wt_synth_set_param(&synth, PAR[0], 0); wt_synth_set_param(&synth, PAR[1], 1); wt_synth_set_param(&synth, PAR[2], 2); wt_synth_set_param(&synth, PAR[3], 5);
    settle();
    ok(tabs.full == 5 && !tab_ptr(5) && tab_ptr(0) && tab_ptr(1) && tab_ptr(2), "three first tables and a fourth: the fourth is not the one left out", tabs.full);
    wt_synth_set_param(&synth, PAR[2], 5);
    settle();
    ok(tabs.full < 0 && tab_ptr(5) && tab_ptr(0) && tab_ptr(1), "the fourth did not load once there was room", tabs.full);

    /* a number with no table behind it plays table 0, and says so */
    wt_synth_set_param(&synth, PAR[3], 40);
    settle();
    ok(tabs.missing == 40 && tab_ptr(40) == tab_ptr(0) && tab_ptr(0), "a number with no table does not play table 0", tabs.missing);

    /* a knob passing through: only where it rests is built */
    {
        uint32_t b0;
        wt_synth_set_param(&synth, PAR[0], 0); wt_synth_set_param(&synth, PAR[1], 0); wt_synth_set_param(&synth, PAR[2], 0); wt_synth_set_param(&synth, PAR[3], 0);
        settle(); b0 = tabs.builds;
        for (t = 10; t <= 20; t++) { wt_synth_set_param(&synth, PAR[0], t); for (i = 0; i < 5; i++) { now_ms += 10; wt_tabs_poll(); invariants(0); } }
        settle();
        ok(tabs.builds == b0 + 1 && tab_ptr(20), "a knob turned through 11 tables did not build just the last", (double)(tabs.builds - b0));
    }
    /* a held note asks at once: no waiting for the number to rest */
    {
        static int16_t buf[512];
        long e = 0;
        wt_synth_set_param(&synth, P_OSC(0, O_ON), 1); wt_synth_set_param(&synth, PAR[0], 25);
        wt_synth_note_on(&synth, 57, 100);
        wt_synth_render(&synth, buf, 256);
        now_ms += 1; ok(wt_tabs_poll() == 1 && tab_find(25), "a table a voice asked for did not start building at once", now_ms);
        for (i = 0; i < 40; i++) { now_ms += 1; wt_tabs_poll(); invariants(0); }
        for (i = 0; i < 20; i++) { int k; wt_synth_render(&synth, buf, 256); for (k = 0; k < 512; k++) e += abs(buf[k]); }
        ok(tab_ptr(25) && e > 100000, "the held note does not sound once its table is built", (double)e);
        wt_synth_all_off(&synth);
    }

    /* random patch changes */
    {
        static const int8_t POOLID[] = {0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 12, 17, 20, 25, 29, 31, 40, 63};
        int unfit = 0, fit = 0;
        for (step = 0; step < 6000; step++) {
            int w[4], units = 0, d, k, nw = 1 + (int)(rnd() % 4);
            for (k = 0; k < nw; k++) wt_synth_set_param(&synth, PAR[rnd() % 4], POOLID[rnd() % sizeof POOLID]);
            if (rnd() % 3 == 0) { for (i = 0; i < (int)(rnd() % 30); i++) { now_ms += 10; wt_tabs_poll(); invariants(0); } continue; }
            settle();
            for (k = 0; k < 4; k++) w[k] = tab_eff(synth.p[PAR[k]]);
            for (k = 0; k < 4; k++) { for (d = 0; d < k; d++) if (w[d] == w[k]) break; if (d == k) units += w[k] < 3 ? 2 : 1; }
            if (units <= TAB_UNITS) {
                fit++;
                for (k = 0; k < 4; k++) ok(tab_ptr(w[k]) != NULL, "a named table that fits is not playing after settling", w[k]);
                ok(tabs.full < 0, "no room is reported though everything fits", tabs.full);
            } else {
                int playing = 0;
                unfit++;
                for (k = 0; k < 4; k++) playing += tab_ptr(w[k]) != NULL;
                ok(tabs.full >= 0 && playing == 3, "the case that does not fit: not exactly one table left out, and reported", playing);
            }
            for (k = 0; k < 4; k++) if (synth.p[PAR[k]] >= 32) ok(tab_ptr(synth.p[PAR[k]]) == tab_ptr(0), "a number with no table does not play table 0", synth.p[PAR[k]]);
        }
        printf("6000 random patch changes: %d settled with everything fitting, %d with the three first tables and a fourth; %u tables built, %u dropped, %u moved\n",
               fit, unfit, (unsigned)tabs.builds, (unsigned)tabs.evictions, (unsigned)tabs.moves);
        ok(fit > 1500 && unfit > 10 && tabs.moves > 10, "the random walk did not reach the cases it is for", (double)tabs.moves);
    }
    printf("wt_tabs_test: %d checks, %d failed\n", checks, failed);
    return failed != 0;
}
