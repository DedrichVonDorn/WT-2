/* SPDX-License-Identifier: GPL-3.0-only
 * rc38 (card #2464): the points of the 10 built-in LFO shapes, LFO SHAPE 15..24. Our own drawings of generic forms (not copied from any
 * product's shape files). Same format as a drawn shape (wt_lfoshape_t): x 0..255 along the cycle, y -127..127, c = the bend (-100..100) of
 * the segment that ENDS at the point. The tables the LFO reads are core/wt_lfofix_tab.inc, made from these by tools/gen_lfofix.c.
 * Changing a point here means re-running the generator (tests/lfo_test.c fails until the tables match). */
#ifndef WT_LFOFIX_H
#define WT_LFOFIX_H
#include <stdint.h>
typedef struct { const char *name; uint8_t n; uint8_t x[16]; int8_t y[16], c[16]; } wt_lfofix_pts_t;
static const wt_lfofix_pts_t WT_LFOFIX_PTS[10] = {
    {"SHARK FIN", 3, {0, 225, 255}, {-127, 127, -127}, {0, -80, 0}},   /* 15: a curved climb, then the drop (as drawn slot 1's factory drawing) */
    {"2 FINS", 5, {0, 112, 128, 240, 255}, {-127, 127, -127, 127, -127}, {0, -80, 0, -80, 0}},   /* 16: two fins a cycle */
    {"3 FINS", 7, {0, 75, 85, 160, 170, 245, 255}, {-127, 127, -127, 127, -127, 127, -127}, {0, -80, 0, -80, 0, -80, 0}},   /* 17: three fins a cycle */
    {"4 FINS", 9, {0, 56, 64, 120, 128, 184, 191, 247, 255}, {-127, 127, -127, 127, -127, 127, -127, 127, -127}, {0, -80, 0, -80, 0, -80, 0, -80, 0}},   /* 18: four fins a cycle */
    {"REV FIN", 3, {0, 8, 255}, {-127, 127, -127}, {0, 0, 70}},   /* 19: a jump to the top, then a curved fall */
    {"PUMP", 3, {0, 6, 255}, {-127, -127, 127}, {0, 0, 70}},   /* 20: a sidechain-style duck: drop, then a curved recovery */
    {"STAIRS UP 4", 8, {0, 63, 64, 127, 128, 190, 191, 255}, {-127, -127, -42, -42, 42, 42, 127, 127}, {0, 0, 0, 0, 0, 0, 0, 0}},   /* 21: four rising steps */
    {"STAIRS DN 4", 8, {0, 63, 64, 127, 128, 190, 191, 255}, {127, 127, 42, 42, -42, -42, -127, -127}, {0, 0, 0, 0, 0, 0, 0, 0}},   /* 22: four falling steps */
    {"TRAPEZOID", 5, {0, 40, 100, 140, 255}, {-127, 127, 127, -127, -127}, {0, 0, 0, 0, 0}},   /* 23: rise, hold, fall, rest */
    {"PULSE 12", 4, {0, 31, 32, 255}, {127, 127, -127, -127}, {0, 0, 0, 0}},   /* 24: a 12.5 % pulse */
};
#endif
