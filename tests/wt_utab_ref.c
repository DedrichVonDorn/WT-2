/* SPDX-License-Identifier: GPL-3.0-only
 * WT-2 editor (rc30, card #1529): the reference for web/test_ktab.mjs. What the KEYBOARD plays for every table number 0..63, when its flash holds
 * the user-table area FLASH.img (the file tests/wt_usx_link.c keeps): the area is read the way the firmware reads it (core/wt_utab.c wt_utab_scan), every
 * table is unpacked by core/wt_pack.c, and a number with no table behind it plays table 0, as on the keyboard (firmware/src/app/wt_tabs.c). Two notes
 * per number, as tests/wt2_table_ref.c plays them (patch "pad", note 57, 8 blocks of 128 frames, an FNV hash of the samples):
 *   A: A_TABLE = n, A_WTPOS 500          M: A_TABLE = 0, A_TABLE2 = n, A_MORPH 500, A_WTPOS 500
 *   wt_utab_ref FLASH.img [factory/wt2-tables.wtp] > lines "n hashA hashM present"        (present: 1 = a table is behind the number) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wt_core.h"
#include "wt_patch.h"
#include "wt_int.h"

static wt_synth_t S;
static wt_table_t T[WT_TABLE_IDS];
static int16_t *mem[WT_TABLE_IDS];
static uint8_t file[1 << 20], area[0x3C000];
static int wpatch_set(void *ctx, const char *name, const char *val)
{
    int id = wt_param_find(name), v = atoi(val), i;
    (void)ctx;
    if (id < 0) return -1;
    if (id >= P_MX0 && (id - P_MX0) % 3 == 0) for (i = 0; i < S_COUNT; i++) if (!strcmp(wt_src_names[i], val)) v = i;
    if (id >= P_MX0 && (id - P_MX0) % 3 == 1) for (i = 0; i < D_COUNT; i++) if (!strcmp(wt_dst_names[i], val)) v = i;
    wt_synth_set_param(&S, id, v);
    return 0;
}
static uint32_t play(int scene, int n, const int *have)
{
    uint32_t h = 2166136261u;
    int16_t out[256];
    int i, blk;
    wt_synth_init(&S);
    for (i = 0; i < WT_TABLE_IDS; i++) wt_synth_set_table(&S, i, have[i] ? &T[i] : &T[0]);
    patch_apply("pad", wpatch_set, NULL);
    if (scene == 0) wt_synth_set_param(&S, wt_param_find("A_TABLE"), n);
    else { wt_synth_set_param(&S, wt_param_find("A_TABLE"), 0); wt_synth_set_param(&S, wt_param_find("A_TABLE2"), n); wt_synth_set_param(&S, wt_param_find("A_MORPH"), 500); }
    wt_synth_set_param(&S, wt_param_find("A_WTPOS"), 500);
    wt_synth_key_on(&S, 57, 100);
    for (blk = 0; blk < 8; blk++) {
        wt_synth_render(&S, out, 128);
        for (i = 0; i < 512; i++) { h ^= (uint8_t)((uint8_t *)out)[i]; h *= 16777619u; }
    }
    return h;
}
int main(int argc, char **argv)
{
    FILE *fp;
    long n;
    int i, cnt, have[WT_TABLE_IDS];
    wt_utab_t u;
    if (argc < 2) { fprintf(stderr, "usage: wt_utab_ref FLASH.img [factory/wt2-tables.wtp]\n"); return 1; }
    memset(area, 0xFF, sizeof area);
    if ((fp = fopen(argv[1], "rb")) != NULL) { n = (long)fread(area, 1, sizeof area, fp); (void)n; fclose(fp); }
    fp = fopen(argc > 2 ? argv[2] : "factory/wt2-tables.wtp", "rb");
    if (!fp) { perror("wtp"); return 1; }
    n = (long)fread(file, 1, sizeof file, fp); fclose(fp);
    if (n < 6 || memcmp(file, "WTP1", 4)) return 1;
    cnt = file[4];
    wt_global_init();
    if (wt_gen_basic_shapes(&T[0]) || wt_gen_fold_sine(&T[1]) || wt_gen_odd_even(&T[2])) return 2;
    for (i = 0; i < 3; i++) have[i] = 1;
    for (i = 3; i < 3 + cnt; i++) {
        uint32_t o = file[6 + 4 * (i - 3)] | (file[7 + 4 * (i - 3)] << 8) | (file[8 + 4 * (i - 3)] << 16) | ((uint32_t)file[9 + 4 * (i - 3)] << 24);
        mem[i] = (int16_t *)malloc(16 * 1152 * sizeof(int16_t));
        if (wt_table_build_packed(&T[i], file + o, mem[i], 16 * 1152)) return 3;
        have[i] = 1;
    }
    for (; i < 32; i++) have[i] = 0;
    for (i = 32; i < WT_TABLE_IDS; i++) have[i] = 0;
    wt_utab_scan(area, sizeof area, &u);
    for (i = 0; i < WTU_IDS; i++) {
        if (!u.blob[i]) continue;
        mem[32 + i] = (int16_t *)malloc(16 * 1152 * sizeof(int16_t));
        if (wt_pack_check(u.blob[i], u.len[i]) != u.len[i] || wt_table_build_packed(&T[32 + i], u.blob[i], mem[32 + i], 16 * 1152)) return 4;
        have[32 + i] = 1;
    }
    for (i = 0; i < WT_TABLE_IDS; i++) printf("%d %08x %08x %d\n", i, play(0, i, have), play(1, i, have), have[i]);
    return 0;
}
