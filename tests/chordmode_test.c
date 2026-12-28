/* SPDX-License-Identifier: GPL-3.0-only */
/* Orchid-style Chord Mode: voiced notes, strum stagger, and clean key-up. */
#include <stdio.h>
#include "wt_core.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static int gated(wt_synth_t *s)
{
    int i, n = 0;
    for (i = 0; i < WT_NVOICES; i++) n += s->v[i].gate != 0;
    return n;
}

int main(void)
{
    static wt_synth_t s;
    static int16_t buf[32];
    uint8_t n[5];
    int nn, k, g;

    wt_synth_init(&s);
    CHECK(s.chord.mode == CH_OFF, "power-on MODE is OFF");
    wt_synth_key_on(&s, 60, 100);
    CHECK(gated(&s) == 1, "MODE OFF: a key is one note (%d)", gated(&s));
    wt_synth_key_off(&s, 60);
    CHECK(gated(&s) == 0, "MODE OFF: key-up releases");

    wt_chord_set(&s, 0, CH_MAJ);
    nn = wt_chord_build(&s, 60, n, 5);
    CHECK(nn == 3 && n[0] == 60 && n[1] == 64 && n[2] == 67, "C MAJ is C E G (%d: %d %d %d)", nn, n[0], n[1], n[2]);
    wt_synth_key_on(&s, 60, 100);
    CHECK(gated(&s) == 3, "C MAJ sounds 3 notes (%d)", gated(&s));
    wt_synth_key_off(&s, 60);
    CHECK(gated(&s) == 0, "C MAJ key-up releases all (%d)", gated(&s));

    wt_chord_set(&s, 1, CV_INV1);
    nn = wt_chord_build(&s, 60, n, 5);
    CHECK(nn == 3 && n[0] == 64 && n[1] == 67 && n[2] == 72, "1ST INV of C MAJ is E G C (%d %d %d)", n[0], n[1], n[2]);
    wt_chord_set(&s, 1, CV_ROOT);

    wt_chord_set(&s, 0, CH_DIATONIC);
    wt_synth_set_param(&s, P_SCALE, 1); wt_synth_set_param(&s, P_ROOT, 0);
    nn = wt_chord_build(&s, 62, n, 5);
    CHECK(nn == 3 && n[0] == 62 && n[1] == 65 && n[2] == 69, "D in C major is D F A (%d %d %d)", n[0], n[1], n[2]);

    wt_chord_set(&s, 0, CH_MAJ);
    wt_chord_set(&s, 2, 20);
    wt_synth_key_on(&s, 60, 100);
    CHECK(gated(&s) == 1, "STRUM starts with the first note (%d)", gated(&s));
    wt_synth_key_off(&s, 60);
    CHECK(gated(&s) == 0, "early key-up cancels the rest of the strum (%d)", gated(&s));
    wt_synth_key_on(&s, 60, 100);
    for (k = 0; k < 150; k++) wt_synth_render(&s, buf, 16);
    g = gated(&s);
    CHECK(g == 3, "STRUM 20 ms finishes the C MAJ chord (%d)", g);
    wt_synth_key_off(&s, 60);
    CHECK(gated(&s) == 0, "strummed chord releases on key-up (%d)", gated(&s));

    printf("chordmode_test: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
