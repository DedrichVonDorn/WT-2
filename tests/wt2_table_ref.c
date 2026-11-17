/* SPDX-License-Identifier: GPL-3.0-only
 * WT-2 editor (rc26, card #1460): the reference for web/test_wasm2.mjs. For every table number 0..31 the Mac build of the core plays
 * the same note as the editor's wasm will (patch "pad", A_TABLE = id, A_WTPOS 500, note 57, 8 blocks of 128 frames) and prints a hash of
 * the samples. The tables come from the same factory/wt2-tables.wtp, unpacked by core/wt_pack.c: the editor and the keyboard share both.
 *   wt2_table_ref [factory/wt2-tables.wtp] > build/wt2_table_ref.txt */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wt_core.h"
#include "wt_patch.h"
#include "wt_int.h"

static wt_synth_t S;
static wt_table_t T[WT_TABLE_IDS];
static int16_t *mem[WT_TABLE_IDS];
static uint8_t file[1 << 20];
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
int main(int argc, char **argv)
{
    FILE *fp = fopen(argc > 1 ? argv[1] : "factory/wt2-tables.wtp", "rb");
    long n;
    int i, t, cnt;
    if (!fp) { perror("wtp"); return 1; }
    n = (long)fread(file, 1, sizeof file, fp); fclose(fp);
    if (n < 6 || memcmp(file, "WTP1", 4)) return 1;
    cnt = file[4];
    wt_global_init();
    for (t = 0; t < 32; t++) {
        uint32_t h = 2166136261u;
        int16_t out[256];                       /* stereo */
        int blk;
        wt_synth_init(&S);
        if (wt_gen_basic_shapes(&T[0]) || wt_gen_fold_sine(&T[1]) || wt_gen_odd_even(&T[2])) return 2;
        for (i = 0; i < 3; i++) wt_synth_set_table(&S, i, &T[i]);
        for (i = 3; i < 3 + cnt; i++) {
            uint32_t o = file[6 + 4 * (i - 3)] | (file[7 + 4 * (i - 3)] << 8) | (file[8 + 4 * (i - 3)] << 16) | ((uint32_t)file[9 + 4 * (i - 3)] << 24);
            if (!mem[i]) mem[i] = (int16_t *)malloc(16 * 1152 * sizeof(int16_t));
            if (wt_table_build_packed(&T[i], file + o, mem[i], 16 * 1152)) return 3;
            wt_synth_set_table(&S, i, &T[i]);
        }
        patch_apply("pad", wpatch_set, NULL);
        wt_synth_set_param(&S, wt_param_find("A_TABLE"), t);
        wt_synth_set_param(&S, wt_param_find("A_WTPOS"), 500);
        wt_synth_key_on(&S, 57, 100);
        for (blk = 0; blk < 8; blk++) {
            wt_synth_render(&S, out, 128);
            for (i = 0; i < 512; i++) { h ^= (uint8_t)((uint8_t *)out)[i]; h *= 16777619u; }
        }
        printf("%d %08x\n", t, h);
    }
    return 0;
}
