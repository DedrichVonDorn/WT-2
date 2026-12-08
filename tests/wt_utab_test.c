/* SPDX-License-Identifier: GPL-3.0-only
 * WT-2 user wavetables in the flash (rc23, card #1461): core/wt_utab.c, the directory, against a model of the flash (a byte
 * written can only lose bits; the area is a block of exactly its size, so the memory checker sees any read outside it).
 *   - an area that is not ours holds no tables and offers no room
 *   - add, replace, delete: what the reader finds is byte for byte what was written, by id
 *   - power cut after every single byte of an add, with other tables present: the others are untouched, the new one is
 *     absent or whole, nothing is flagged damaged, and adding again afterwards works
 *   - filling the area until no room is left
 *   - 20,000 areas of rubbish and of damaged copies: never a read outside the area, never a table that fails wt_pack_check
 *   wt_utab_test [factory/wt2-tables.wtp] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wt_core.h"
#include "wt_int.h"

static int checks, failed;
static void ok(int cond, const char *what, double v) { checks++; if (!cond) { failed++; if (failed < 30) printf("FAIL %s (%g)\n", what, v); } }
static uint32_t rs = 0x9E3779B9u;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }

static uint8_t file[1 << 20];
static const uint8_t *fac[29];
static int flen[29];

static uint8_t *area;
static uint32_t asize;
static long budget;                 /* byte writes left before the power goes; < 0: no limit */
static int nor(uint32_t off, uint8_t v)            /* 1: written; 0: the power went first */
{
    if (budget == 0) return 0;
    if (budget > 0) budget--;
    if (off < asize) area[off] &= v;
    return 1;
}
static void fresh(uint32_t size)
{
    free(area); area = (uint8_t *)malloc(size); asize = size;
    memset(area, 0xFF, size); memcpy(area, "WTU1", 4); budget = -1;
}
/* the writer core/wt_utab.c describes; 1: done, 0: the power went, -1: refused (no room, not a table) */
static int add(int id, const uint8_t *blob, int len)
{
    wt_utab_t u;
    uint8_t h[WTU_ENT];
    uint32_t at, i, old;
    wt_utab_scan(area, asize, &u);
    if ((uint32_t)len > wt_utab_room(&u, asize) || wt_utab_header(h, id, blob, len)) return -1;
    at = u.end; old = u.blob[id] ? u.at[id] : 0;
    for (i = 0; i < WTU_ENT; i++) if (!nor(at + i, h[i])) return 0;
    if (!nor(at + 2, WTU_ST_BODY)) return 0;
    for (i = 0; i < (uint32_t)len; i++) if (!nor(at + WTU_ENT + i, blob[i])) return 0;
    if (!nor(at + 2, WTU_ST_VALID)) return 0;
    if (old && !nor(old + 2, WTU_ST_GONE)) return 0;
    return 1;
}
static int del(int id)
{
    wt_utab_t u;
    uint32_t at[64];
    int n, i;
    wt_utab_scan(area, asize, &u);
    if (!u.blob[id]) return -1;
    n = wt_utab_entries(area, asize, id, at, 64);                     /* every valid entry of the id, not only the latest */
    for (i = 0; i < n; i++) if (!nor(at[i] + 2, WTU_ST_GONE)) return 0;          /* oldest first: a cut between two marks leaves the newer table, not the older (QA) */
    return 1;
}
static int holds(const wt_utab_t *u, int id, int t)     /* id holds factory table t, byte for byte, inside the area */
{
    return u->blob[id] && u->len[id] == flen[t] && u->blob[id] >= area && u->blob[id] + u->len[id] <= area + asize && !memcmp(u->blob[id], fac[t], (size_t)flen[t]);
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "factory/wt2-tables.wtp";
    FILE *fp = fopen(path, "rb");
    long n;
    int t, i;
    wt_utab_t u;
    if (!fp) { perror(path); return 1; }
    n = (long)fread(file, 1, sizeof file, fp); fclose(fp);
    if (n < 6 || memcmp(file, "WTP1", 4) || file[4] != 29) { puts("not the packed table file"); return 1; }
    for (t = 0; t < 29; t++) {
        uint32_t o = file[6 + 4 * t] | (file[7 + 4 * t] << 8) | (file[8 + 4 * t] << 16) | ((uint32_t)file[9 + 4 * t] << 24);
        uint32_t e = t + 1 < 29 ? (uint32_t)(file[10 + 4 * t] | (file[11 + 4 * t] << 8) | (file[12 + 4 * t] << 16) | ((uint32_t)file[13 + 4 * t] << 24)) : (uint32_t)n;
        fac[t] = file + o; flen[t] = (int)(e - o);
    }
    /* not ours: erased flash, another firmware's samples */
    fresh(4096); memset(area, 0xFF, 4);
    ok(wt_utab_scan(area, asize, &u) == 0 && !u.present && wt_utab_room(&u, asize) == 0, "an erased area is taken for ours", u.present);
    memcpy(area, "FSMP", 4);
    ok(wt_utab_scan(area, asize, &u) == 0 && !u.present && wt_utab_room(&u, asize) == 0, "another firmware's area is taken for ours", u.present);
    ok(wt_utab_scan(area, 3, &u) == 0, "a 3-byte area", 0);
    /* add, replace, delete */
    fresh(0x3C000);
    ok(wt_utab_scan(area, asize, &u) == 0 && u.present && u.end == WTU_HDR && wt_utab_room(&u, asize) > 200000, "a fresh area is not empty with room", u.end);
    for (i = 0; i < 5; i++) ok(add(i * 3, fac[i], flen[i]) == 1, "a table was refused", i);
    ok(wt_utab_scan(area, asize, &u) == 5 && !u.damaged, "five tables added are not five tables found", u.count);
    for (i = 0; i < 5; i++) ok(holds(&u, i * 3, i), "a table is not found as written", i);
    ok(!u.blob[1] && !u.blob[31], "an id with no table has one", 0);
    ok(add(3, fac[20], flen[20]) == 1 && wt_utab_scan(area, asize, &u) == 5 && holds(&u, 3, 20), "replacing a table does not give the new one", u.count);
    ok(del(6) == 1 && wt_utab_scan(area, asize, &u) == 4 && !u.blob[6] && holds(&u, 0, 0) && holds(&u, 9, 3) && holds(&u, 12, 4), "deleting one table touched another", u.count);
    ok(add(40, fac[0], flen[0]) == -1 && add(5, fac[0], flen[0] - 1) == -1, "an id out of range or a cut table was accepted", 0);
    /* a replace cut off before the old entry was marked deleted leaves both valid; a delete must then remove the table, not show the old one (QA of rc23b) */
    fresh(16384); add(4, fac[1], flen[1]);
    budget = WTU_ENT + 1 + flen[2] + 1;                                 /* header, body started, body, valid: cut before the old entry is marked deleted */
    ok(add(4, fac[2], flen[2]) == 0, "the replace was not cut off where the old entry is still valid", 0);
    budget = -1; wt_utab_scan(area, asize, &u);
    ok(holds(&u, 4, 2), "after that cut the newer table is not the table", 0);
    { uint8_t save[16384]; memcpy(save, area, asize);                    /* a delete cut off after its first mark: it must leave the NEWER table, never bring the older one back */
      budget = 1; ok(del(4) == 0, "the delete was not cut off after its first mark", 0); budget = -1;
      wt_utab_scan(area, asize, &u); ok(holds(&u, 4, 2), "a delete cut off after the first of two marks left the older table, not the newer", 0);
      memcpy(area, save, asize); }
    ok(del(4) == 1 && wt_utab_scan(area, asize, &u) == 0 && !u.blob[4], "a delete after a replace cut off before the old entry was marked deleted brings the old table back", 0);
    /* the power goes after every single byte of an add */
    {
        int cuts = 0, whole = 0;
        long k, total = WTU_ENT + 1 + flen[7] + 1 + 1;
        for (k = 0; k <= total; k++) {
            int r;
            fresh(16384);                           /* room for the three, a cut-off entry and the table again */
            add(0, fac[13], flen[13]); add(1, fac[14], flen[14]); add(2, fac[10], flen[10]);       /* three tables already there */
            budget = k; r = add(1, fac[7], flen[7]); budget = -1;                                   /* replace id 1; the power goes after k bytes */
            wt_utab_scan(area, asize, &u);
            ok(!u.damaged && holds(&u, 0, 13) && holds(&u, 2, 10), "a cut-off write damaged another table", (double)k);
            ok(holds(&u, 1, 14) || holds(&u, 1, 7), "after a cut-off replace the id holds neither the old nor the new table", (double)k);
            if (!r) cuts++;
            whole += holds(&u, 1, 7);
            ok(add(1, fac[7], flen[7]) == 1 && wt_utab_scan(area, asize, &u) == 3 && holds(&u, 1, 7) && holds(&u, 0, 13) && holds(&u, 2, 10) && !u.damaged, "writing again after a cut-off write does not work", (double)k);
        }
        ok(cuts == total && whole >= 2, "the power-cut loop did not cut at every byte", cuts);
    }
    /* fill it */
    {
        int added = 0;
        fresh(0x3C000);
        for (i = 0; i < 400; i++) { int id = i % 32, t2 = (i * 7) % 29; if (add(id, fac[t2], flen[t2]) != 1) break; added++; }
        wt_utab_scan(area, asize, &u);
        ok(added > 50 && u.count == 32 && !u.damaged && wt_utab_room(&u, asize) < 4200 && u.end <= asize, "filling the area", added);
        for (i = 0; i < 32; i++) ok(u.blob[i] && wt_pack_check(u.blob[i], u.len[i]) == u.len[i], "a table in the full area is not whole", i);
        printf("a 240 KiB area took %d writes before it was full; %d ids in use at the end\n", added, u.count);
    }
    /* an entry that runs past the end */
    fresh(64); area[8] = WTU_MARK; area[9] = 0; area[10] = WTU_ST_VALID; area[12] = 0x00; area[13] = 0x10;
    ok(wt_utab_scan(area, asize, &u) == 0 && u.damaged && wt_utab_room(&u, asize) == 0, "an entry longer than the area is not flagged", u.damaged);
    /* rubbish, and damaged copies of a good area */
    {
        int trial, found = 0;
        uint8_t *good;
        uint32_t gsize = 12288;
        fresh(gsize); for (i = 0; i < 6; i++) add(i, fac[10 + i], flen[10 + i]);
        good = (uint8_t *)malloc(gsize); memcpy(good, area, gsize);
        for (trial = 0; trial < 20000; trial++) {
            uint32_t size = trial % 3 == 0 ? 8 + rnd() % 600 : gsize - rnd() % 64, k;
            free(area); area = (uint8_t *)malloc(size); asize = size;
            if (trial % 3 == 0) { for (k = 0; k < size; k++) area[k] = (uint8_t)rnd(); if (size >= 4 && trial % 2) memcpy(area, "WTU1", 4); if (size > 12 && trial % 4 == 1) { area[8] = WTU_MARK; area[10] = WTU_ST_VALID; } }
            else { memcpy(area, good, size); for (k = 0; k < 1 + rnd() % 6; k++) area[rnd() % size] &= (uint8_t)rnd(); }
            wt_utab_scan(area, asize, &u);
            for (i = 0; i < WTU_IDS; i++) if (u.blob[i]) {
                found++;
                ok(u.blob[i] >= area && u.blob[i] + u.len[i] <= area + asize && wt_pack_check(u.blob[i], u.len[i]) == u.len[i], "rubbish gave a table that is not whole or not inside the area", trial);
            }
            ok(u.end <= asize + WTU_ENT && wt_utab_room(&u, asize) <= asize, "rubbish gave room outside the area", trial);
        }
        free(good);
        ok(found > 20000, "the damaged-copy test found too few surviving tables to mean anything", found);
    }
    free(area);
    printf("wt_utab_test: %d checks, %d failed\n", checks, failed);
    return failed != 0;
}
