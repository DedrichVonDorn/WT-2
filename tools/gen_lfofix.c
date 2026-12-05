/* SPDX-License-Identifier: GPL-3.0-only
 * rc38 (card #2464): makes core/wt_lfofix_tab.inc, the constant tables of the 10 built-in LFO shapes (LFO SHAPE 15..24), from their points
 * (core/wt_lfofix.h) with the core's own wt_lfoshape_table, so a built-in shape is exactly what a drawn shape of the same points plays.
 *   cc -O1 -std=gnu99 -ffp-contract=off -DWT_NODRUMS=1 -DWT_LFOFIX_GEN -Icore -o build/gen_lfofix tools/gen_lfofix.c \
 *      core/wt_patch.c core/wt_tables.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_synth.c -lm && ./build/gen_lfofix > core/wt_lfofix_tab.inc
 * tests/lfo_test.c checks the file against the points on every run. */
#include <stdio.h>
#include "wt_core.h"
int main(void)
{
    int k, i;
    printf("/* SPDX-License-Identifier: GPL-3.0-only\n * Made by tools/gen_lfofix.c from core/wt_lfofix.h: do not edit (rc38, card #2464). The 128-entry tables of the built-in\n * LFO shapes, LFO SHAPE 15..24, as wt_lfoshape_table makes them from the points. */\n");
    printf("static const int16_t wt_lfofix_tab[WT_NFIXSHAPE][WT_LTAB] = {\n");
    for (k = 0; k < WT_NFIXSHAPE; k++) {
        wt_lfoshape_t sh; int16_t tb[WT_LTAB];
        wt_lfofix_points(k, &sh); wt_lfoshape_table(&sh, tb);
        printf("    { /* %d %s */\n", WT_FIXSHAPE0 + k, wt_lfofix_name(k));
        for (i = 0; i < WT_LTAB; i++) printf("%s%d,%s", i % 16 ? " " : "        ", tb[i], i % 16 == 15 ? "\n" : "");
        printf("    },\n");
    }
    printf("};\n");
    return 0;
}
