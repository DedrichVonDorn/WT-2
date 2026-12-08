/* SPDX-License-Identifier: GPL-3.0-only
 * WT-2 packed wavetables (rc23, cards #1456, #1457, #1459): core/wt_pack.c and what the engine does with table numbers
 * beyond the first three. Built twice by tests/run_tests.sh, both with -DWT_NODRUMS=1 and under the memory checker:
 *   host: reads factory/wt2-tables.wtp; device path (-DWT_DEVICE=1): takes the same bytes from the generated wt_data.c
 * Checks: every factory table passes wt_pack_check and builds; all their levels together have the pinned hash (the same in
 * both builds: the firmware's tables are the file's tables); a damaged table is refused or, if it still passes the check,
 * unpacks without reading outside its bytes (20,000 damaged copies, each in a block of exactly its size); a table number
 * with nothing loaded plays silence and is noted in table_miss; loading it makes sound.
 *   wt_pack_test [factory/wt2-tables.wtp] [--print] */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wt_core.h"
#include "wt_int.h"
#include "wt_patch.h"
#ifdef WT_DEVICE
#include "wt_data.h"
#endif

#define NPACK 29
static const uint64_t LEVELS = 0x316c4df986f3a55dull;     /* FNV-1a of every level of the 29 tables, in order */

static int checks, failed;
static void ok(int cond, const char *what, double v) { checks++; if (!cond) { failed++; printf("FAIL %s (%g)\n", what, v); } }
static uint64_t fnv(uint64_t h, const int16_t *p, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++) { h = (h ^ (uint8_t)(p[i] & 255)) * 1099511628211ull; h = (h ^ (uint8_t)((p[i] >> 8) & 255)) * 1099511628211ull; }
    return h;
}
static uint32_t rs = 0x2545F491u;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }

static int16_t mem[16 * 1152];
static wt_synth_t synth;

int main(int argc, char **argv)
{
    static uint8_t file[1 << 20];
    const uint8_t *blob[NPACK];
    int len[NPACK], t, f, L, i, print = 0, count;
    uint64_t h = 14695981039346656037ull;
    long total = 0;
#ifdef WT_DEVICE
    (void)file;
    for (i = 1; i < argc; i++) if (!strcmp(argv[i], "--print")) print = 1;
    count = WT_PACK_COUNT;
    for (t = 0; t < count && t < NPACK; t++) { blob[t] = wt_pack_data + wt_pack_off[t]; len[t] = (int)(wt_pack_off[t + 1] - wt_pack_off[t]); }
#else
    const char *path = "factory/wt2-tables.wtp";
    FILE *fp;
    long n;
    for (i = 1; i < argc; i++) { if (!strcmp(argv[i], "--print")) print = 1; else path = argv[i]; }
    fp = fopen(path, "rb");
    if (!fp) { perror(path); return 1; }
    n = (long)fread(file, 1, sizeof file, fp); fclose(fp);
    count = n > 6 && !memcmp(file, "WTP1", 4) ? file[4] : 0;
    for (t = 0; t < count && t < NPACK; t++) {
        uint32_t o = file[6 + 4 * t] | (file[7 + 4 * t] << 8) | (file[8 + 4 * t] << 16) | ((uint32_t)file[9 + 4 * t] << 24);
        uint32_t e = t + 1 < count ? (uint32_t)(file[10 + 4 * t] | (file[11 + 4 * t] << 8) | (file[12 + 4 * t] << 16) | ((uint32_t)file[13 + 4 * t] << 24)) : (uint32_t)n;
        blob[t] = file + o; len[t] = (int)(e - o);
    }
    wt_global_init();
#endif
    ok(count == NPACK, "the file does not hold 29 tables", count);
    if (count != NPACK) return 1;
    for (t = 0; t < NPACK; t++) {
        wt_table_t tb;
        char name[12];
        ok(wt_pack_check(blob[t], len[t]) == len[t], "a factory table does not pass wt_pack_check", t);
        ok(wt_pack_check(blob[t], len[t] - 1) == 0, "a table one byte short passes wt_pack_check", t);
        ok(wt_pack_frames(blob[t]) == 16, "a factory table does not have 16 frames", t);
        wt_pack_name(blob[t], name);
        ok(name[0] >= 'A' && name[0] <= 'Z' && strlen(name) <= 11, "a factory table has no name", t);
        ok(wt_table_build_packed(&tb, blob[t], mem, 16 * 1152) == 0 && tb.nframes == 16 && tb.nlev == 7, "a factory table does not build", t);
        for (L = 0; L < tb.nlev; L++) h = fnv(h, tb.lev[L], (size_t)16 << tb.lg[L]);
        { int pk = 0; for (i = 0; i < 16 * 512; i++) if (abs(tb.lev[0][i]) > pk) pk = abs(tb.lev[0][i]);
          ok(pk > 20000 && pk <= 32767, "a factory table's level 0 has an odd peak", pk); }
        total += len[t];
    }
    if (print) printf("29 tables, %ld bytes; LEVELS 0x%016llxull\n", total, (unsigned long long)h);
    ok(h == LEVELS, "the built tables are not the pinned ones", 0);
    /* damaged tables: a copy in a block of exactly its size (the memory checker sees any read outside it), a few bytes changed
     * or the end cut off; whatever still passes the check is unpacked in full */
    {
        int32_t a[WT_N / 2 + 1], b[WT_N / 2 + 1];
        int trial, passed = 0;
        for (trial = 0; trial < 20000; trial++) {
            int src = (int)(rnd() % NPACK), n = len[src], cut = rnd() % 4 == 0 ? (int)(rnd() % (uint32_t)n) : n, hits = 1 + (int)(rnd() % 3);
            uint8_t *d = (uint8_t *)malloc((size_t)(cut ? cut : 1));
            memcpy(d, blob[src], (size_t)cut);
            for (i = 0; i < hits && cut; i++) {
                int at = rnd() % 3 ? (int)(rnd() % (uint32_t)(cut < 64 ? cut : 64)) : (int)(rnd() % (uint32_t)cut);     /* mostly the header and the frame table */
                d[at] = (uint8_t)rnd();
            }
            if (wt_pack_check(d, cut) > 0) {
                passed++;
                for (f = 0; f < wt_pack_frames(d); f++) wt_pack_frame(d, f, a, b, 127);
            }
            free(d);
        }
        if (print) printf("20000 damaged tables: %d still pass the check and unpack inside their bytes\n", passed);
        ok(passed > 100 && passed < 19000, "the damaged-table test is not testing both sides", passed);
    }
#ifndef WT_DEVICE
    /* a table number with nothing loaded: silence, and the miss is noted; loaded: sound */
    {
        static int16_t buf[2 * 256];
        static wt_table_t t0, t7;
        static int16_t mem7[16 * 1152];
        long e = 0;
        wt_gen_basic_shapes(&t0);
        wt_synth_init(&synth);
        wt_synth_set_table(&synth, 0, &t0);
        wt_synth_set_param(&synth, P_OSC(0, O_ON), 1); wt_synth_set_param(&synth, P_OSC(1, O_ON), 0);
        wt_synth_set_param(&synth, P_OSC(0, O_TABLE), 7);
        ok(synth.p[P_OSC(0, O_TABLE)] == 7, "table number 7 is not accepted", synth.p[P_OSC(0, O_TABLE)]);
        wt_synth_set_param(&synth, P_OSC(0, O_TABLE), 99);
        ok(synth.p[P_OSC(0, O_TABLE)] == WT_TABLE_IDS - 1, "a table number over the top is not held to the top", synth.p[P_OSC(0, O_TABLE)]);
        wt_synth_set_param(&synth, P_OSC(0, O_TABLE), 7);
        wt_synth_note_on(&synth, 57, 100);
        for (i = 0; i < 40; i++) { int k; wt_synth_render(&synth, buf, 256); for (k = 0; k < 512; k++) e += abs(buf[k]); }
        ok(e == 0, "an oscillator with no table loaded is not silent", (double)e);
        ok((synth.table_miss[0] >> 7) & 1, "the missing table was not noted", synth.table_miss[0]);
        ok((synth.table_miss[0] & ~((1u << 7) | 1u)) == 0 && synth.table_miss[1] == 0, "other tables were noted as missing", synth.table_miss[0]);
        wt_table_build_packed(&t7, blob[7 - 3], mem7, 16 * 1152);
        wt_synth_set_table(&synth, 7, &t7);
        for (e = 0, i = 0; i < 40; i++) { int k; wt_synth_render(&synth, buf, 256); for (k = 0; k < 512; k++) e += abs(buf[k]); }
        ok(e > 100000, "the oscillator does not sound once its table is loaded", (double)e);
    }
#endif
    printf("wt_pack_test (%s): %d checks, %d failed\n",
#ifdef WT_DEVICE
           "device path",
#else
           "host",
#endif
           checks, failed);
    return failed != 0;
}
