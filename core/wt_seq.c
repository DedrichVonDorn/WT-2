/* SPDX-License-Identifier: GPL-3.0-only
 * WT-1 core: the step sequencer. Integer only, no libc. The model is X0X's (seq/sequencer.c, GPL-3.0): a pattern of up to 64
 * steps with its own length, rate, swing, direction and transposition; each step has its note (here up to four, a chord), a
 * velocity, a gate length, accent, slide and tie flags and a chance. It runs once per control block (16 samples) inside the
 * synth's render, so a step lands within one block of its exact time and never drifts.
 *
 *   NOTE   starts the step's notes; they are released after the gate (a % of the step).
 *   TIE    the notes of the step before are held through this one (no new attack), released after this step's gate.
 *   SLIDE  the notes are held until the next step; if that is a note, the pitch glides into it (no new attack).
 *   chance the step is skipped (a rest) when the dice say so.                                                         */
#include "wt_core.h"
#if !WT_NODRUMS
#include "wt_drums.h"
#endif

void (*wt_seq_log)(int kind, int note, int vel, int accent, uint32_t t);

static const uint8_t RATE_PER_BEAT[SR_N] = {4, 6, 8, 3};      /* steps per beat: 16th, 16th triplet, 32nd, 8th triplet */

void wt_seq_clear(wt_pat_t *p)
{
    int i;
    for (i = 0; i < WT_NSTEP; i++) {
        wt_step_t *st = &p->step[i];
        st->note[0] = st->note[1] = st->note[2] = st->note[3] = 0;
        st->vel = 100; st->gate = 60; st->flags = 0; st->prob = 100;
    }
    p->len = 16; p->rate = SR_16; p->swing = 50; p->dir = SD_FWD; p->trans = 24; p->rsv[0] = p->rsv[1] = p->rsv[2] = 0;
}

void wt_seq_init(wt_seq_t *q)
{
    static const uint8_t NOTE[16] = {48, 0, 51, 0, 55, 60, 0, 55, 48, 0, 46, 0, 48, 51, 55, 0};
    static const uint8_t FLAG[16] = {SF_ON | SF_ACCENT, 0, SF_ON, 0, SF_ON | SF_SLIDE, SF_ON, 0, SF_ON, SF_ON | SF_ACCENT, 0, SF_ON, 0,
                                     SF_ON, SF_ON | SF_SLIDE, SF_ON, 0};
    int i;
    for (i = 0; i < (int)sizeof *q; i++) ((uint8_t *)q)[i] = 0;
    for (i = 0; i < WT_NPAT; i++) wt_seq_clear(&q->pat[i]);
    for (i = 0; i < 16; i++) {                  /* pattern 1: a bass line to hear the sequencer with */
        q->pat[0].step[i].note[0] = NOTE[i];
        q->pat[0].step[i].flags = NOTE[i] ? FLAG[i] : 0;
        q->pat[0].step[i].vel = (uint8_t)(NOTE[i] ? (FLAG[i] & SF_ACCENT ? 110 : 85) : 100);
    }
    q->next = 255; q->pos = -1; q->pp = 1; q->slide_from = -1; q->rng = 0x2545F491u;
}

static uint32_t seq_rand(wt_seq_t *q)
{
    uint32_t x = q->rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return q->rng = x;
}

/* length of the next step, samples << 8: the beat, split by the rate, with swing on every second step */
static uint32_t step_len_q8(const wt_synth_t *s, const wt_pat_t *p, uint32_t n)
{
    uint32_t beat_q8 = (uint32_t)(((uint64_t)2646000u << 12) / wt_bpm_x16(s));            /* 60 s * 44100 / bpm, << 8 */
    uint32_t base = beat_q8 / RATE_PER_BEAT[p->rate % SR_N];
    uint32_t sw = p->swing < 50 ? 50 : p->swing > 75 ? 75 : p->swing;
    return (n & 1u) ? (uint32_t)(((uint64_t)base * 2u * (100u - sw)) / 100u) : (uint32_t)(((uint64_t)base * 2u * sw) / 100u);
}

static void seq_note_off_all(wt_synth_t *s)
{
    wt_seq_t *q = &s->seq;
    int i;
    for (i = 0; i < 8; i++)
        if (q->held[i].used) {
            wt_synth_note_off(s, q->held[i].note);
            if (wt_seq_log) wt_seq_log(0, q->held[i].note, 0, 0, q->t);
            q->held[i].used = 0;
        }
}

/* only the notes held "until the next step" (a slide's, a tie's): the timed ones end on their own, so a long note rings on while later steps play (poly mode) */
static void seq_off_open(wt_synth_t *s)
{
    wt_seq_t *q = &s->seq;
    int i;
    for (i = 0; i < 8; i++)
        if (q->held[i].used && q->held[i].off_in < 0) {
            wt_synth_note_off(s, q->held[i].note);
            if (wt_seq_log) wt_seq_log(0, q->held[i].note, 0, 0, q->t);
            q->held[i].used = 0;
        }
}

static void held_add(wt_synth_t *s, int note, int32_t off_in)
{
    wt_seq_t *q = &s->seq;
    int i, oldest = 0;
    for (i = 0; i < 8; i++)
        if (!q->held[i].used) { q->held[i].used = 1; q->held[i].note = (uint8_t)note; q->held[i].off_in = off_in; return; }
    for (i = 1; i < 8; i++) if (q->held[i].off_in >= 0 && (q->held[oldest].off_in < 0 || q->held[i].off_in < q->held[oldest].off_in)) oldest = i;
    wt_synth_note_off(s, q->held[oldest].note);                     /* all eight slots busy: the one that would end first ends now (never a note nobody will release) */
    q->held[oldest].note = (uint8_t)note; q->held[oldest].off_in = off_in;
}

static int held_has(const wt_seq_t *q, int note)
{
    int i;
    for (i = 0; i < 8; i++) if (q->held[i].used && q->held[i].note == note) return 1;
    return 0;
}

/* a slide: the notes held "until the next step" end, except the one that slides on */
static void seq_off_open_but(wt_synth_t *s, int keep)
{
    wt_seq_t *q = &s->seq;
    int i;
    for (i = 0; i < 8; i++)
        if (q->held[i].used && q->held[i].off_in < 0 && q->held[i].note != keep) {
            wt_synth_note_off(s, q->held[i].note);
            if (wt_seq_log) wt_seq_log(0, q->held[i].note, 0, 0, q->t);
            q->held[i].used = 0;
        }
}

static int held_count(const wt_seq_t *q)
{
    int i, n = 0;
    for (i = 0; i < 8; i++) n += q->held[i].used;
    return n;
}

/* the step that follows pos is a tie (the note before it is then held through the boundary, as on a 303); only forward and reverse know their next step */
/* the part of the pattern that plays: all of it, or the one bar set to loop (rsv[0] = its first step, rsv[1] = its length; 0 = all) */
static void loop_range(const wt_pat_t *p, int len, int *lo, int *n)
{
    int ls = p->rsv[0], ll = p->rsv[1];
    if (ll == 0 || ls >= len) { *lo = 0; *n = len; return; }
    *lo = ls; *n = ll > len - ls ? len - ls : ll;
}

int wt_tc_ab(int a, int b)
{
    if (b < 2 || b > 8 || a < 1 || a > b) return 0;
    return TC_AB + (b * (b - 1)) / 2 - 1 + (a - 1);            /* B = 2 starts at 101, B = 3 at 103, ... 8:8 = 135 */
}
int wt_tc_nab(int a, int b) { int c = wt_tc_ab(a, b); return c ? c - TC_AB + TC_NAB : 0; }

static int tc_ab_hit(uint16_t loops, int k)                     /* k = 0..34 in A:B order: is this pass A of B */
{
    int b = 2;
    while (k >= b) { k -= b; b++; }
    return (int)(loops % (uint16_t)b) == k;
}

void wt_seq_set_ext(wt_synth_t *s, int pat, const wt_patx_t *x) { if (pat >= 0 && pat < WT_NPAT) s->seq.ext[pat] = x; }
void wt_seq_set_fill(wt_synth_t *s, int on) { s->seq.fill = (uint8_t)(on != 0); }

/* a trig condition (prob 101..143): does the step play this time */
static int tc_pass(wt_seq_t *q, int c)
{
    int r;
    if (c >= TC_AB && c <= TC_AB_LAST) r = tc_ab_hit(q->loops, c - TC_AB);
    else if (c >= TC_NAB && c <= TC_NAB_LAST) r = !tc_ab_hit(q->loops, c - TC_NAB);
    else switch (c) {
        case TC_FILL: r = q->fill; break;
        case TC_NFILL: r = !q->fill; break;
        case TC_PRE: return q->pre;                                 /* PRE / NEI read the last result, they do not set it */
        case TC_NPRE: return !q->pre;
        case TC_NEI: return 0;
        case TC_NNEI: return 1;
        case TC_FIRST: r = q->loops == 0; break;
        case TC_NFIRST: r = q->loops != 0; break;
        case TC_LAST: r = q->next != 255; break;                     /* a pattern is queued: this pass is the last */
        case TC_NLAST: r = q->next == 255; break;
        default: return 1;                                          /* unknown: plays (as old firmware does with prob > 100) */
    }
    q->pre = (uint8_t)r;
    return r;
}

/* the names of the conditions tc_pass() plays, in the same order and decoding (A:B as wt_tc_ab / tc_ab_hit): the device's COND knob shows these */
const char *wt_tc_name(int c, char *b)
{
    static const char *const LOGIC[TC_NAB - TC_FILL] = {"FILL", "!FILL", "PRE", "!PRE", "NEI", "!NEI", "1ST", "!1ST"};
    int n = 0, k, a, bb = 2;
    b[0] = 0;
    if (c >= TC_FILL && c < TC_NAB) { const char *s = LOGIC[c - TC_FILL]; while ((b[n] = s[n]) != 0) n++; return b; }
    if (c == TC_LAST || c == TC_NLAST) { const char *s = c == TC_LAST ? "LST" : "!LST"; while ((b[n] = s[n]) != 0) n++; return b; }
    if (c >= TC_AB && c <= TC_AB_LAST) k = c - TC_AB;
    else if (c >= TC_NAB && c <= TC_NAB_LAST) { k = c - TC_NAB; b[n++] = '!'; }
    else return b;
    while (k >= bb) { k -= bb; bb++; }
    a = k + 1;
    b[n++] = (char)('0' + a); b[n++] = ':'; b[n++] = (char)('0' + bb); b[n] = 0;
    return b;
}

static void locks_restore(wt_synth_t *s)
{
    wt_seq_t *q = &s->seq;
    while (q->nlk) { q->nlk--; wt_synth_set_param(s, q->lk_par[q->nlk], q->lk_base[q->nlk]); }
}

static void locks_apply(wt_synth_t *s, const wt_patx_t *x, int pos, int played)
{
    wt_seq_t *q = &s->seq;
    int i;
    for (i = 0; i < x->nlock; i++) {
        const wt_lock_t *l = &x->lock[i];
        int k;
        if ((l->step & 63) != pos || l->param >= P_COUNT) continue;
        if (!played && !(l->step & WT_LOCK_TRIGLESS)) continue;
        for (k = 0; k < q->nlk && q->lk_par[k] != l->param; k++) {}
        if (k == q->nlk) {
            if (q->nlk >= WT_SEQ_LKSTEP) continue;
            q->lk_par[k] = l->param; q->lk_base[k] = s->p[l->param]; q->nlk++;
        }
#if WT_NODRUMS
        wt_synth_set_param_knob(s, l->param, l->value);                      /* rc32: a lock sets a knob; the mix in SYN_DRIVE / FX_DRIVE / FX_COMP stays (the word it replaced is put back whole) */
#else
        wt_synth_set_param(s, l->param, l->value);
#endif
    }
}

static int next_is_tie(const wt_pat_t *p, int pos, int lo, int hi)
{
    int n;
    if (p->dir == SD_FWD) n = pos + 1 >= hi ? lo : pos + 1;
    else if (p->dir == SD_REV) n = pos - 1 < lo ? hi - 1 : pos - 1;
    else return 0;
    return (p->step[n % WT_NSTEP].flags & (SF_ON | SF_TIE)) == (SF_ON | SF_TIE);
}

static int seq_pitch(const wt_synth_t *s, int raw, int trans, int snap)
{
#if WT_NODRUMS
    /* Quantise the source note first: transpose must remain exact half steps,
     * even when HOLD SEQ TO SCALE is on. The scale travels with the pattern. */
    if (snap) raw = wt_scale_snap(s->p[P_SCALE], s->p[P_ROOT], raw);
    raw += trans;
    return raw < 0 ? 0 : raw > 127 ? 127 : raw;
#else
    raw += trans;
    raw = raw < 0 ? 0 : raw > 127 ? 127 : raw;
    return snap ? wt_scale_snap(s->p[P_SCALE], s->p[P_ROOT], raw) : raw;
#endif
}

static void fire_step(wt_synth_t *s)
{
    wt_seq_t *q = &s->seq;
    const wt_pat_t *p;
    const wt_step_t *st;
    int len, lo, nn, hi, wrapped = 0, i, played = 0, nnotes = 0, trans, hold_on;
    int32_t step_samples, gate_samples, dur_samples;
    const wt_patx_t *x;
    locks_restore(s);                                               /* the last step's locks end as the next step starts */
    /* 1. the next step */
    p = &q->pat[q->cur % WT_NPAT];
    len = p->len < 1 ? 1 : p->len > WT_NSTEP ? WT_NSTEP : p->len;
    loop_range(p, len, &lo, &nn);
    hi = lo + nn;
    if (q->pos < 0) {
        q->pos = (int16_t)(p->dir == SD_REV ? hi - 1 : lo);
        q->pp = p->dir == SD_REV ? -1 : 1;
    } else {
        int pos = q->pos;
        switch (p->dir) {
        case SD_REV: pos--; if (pos < lo || pos >= hi) { pos = hi - 1; wrapped = 1; } break;
        case SD_PING:
            pos += q->pp;
            /* one pass = there and back (1 2 3 4 3 2): a new pass starts when the step comes back to the first one */
            if (pos >= hi) { pos = nn > 1 ? hi - 2 : lo; q->pp = -1; wrapped = nn > 1 ? 2 : 1; }   /* 2: the far end, no new pass */
            else if (pos < lo) { pos = nn > 1 ? lo + 1 : lo; q->pp = 1; wrapped = nn > 1 ? 0 : 1; }
            if (nn > 1 && q->pp == -1 && pos == lo) { q->pp = 1; wrapped = 1; pos = lo; }
            break;
        case SD_RAND: pos = lo + (int)(seq_rand(q) % (uint32_t)nn); wrapped = (q->n % (uint32_t)nn) == 0; break;
        default: pos++; if (pos >= hi || pos < lo) { pos = lo; wrapped = 1; }
        }
        q->pos = (int16_t)pos;
    }
    if (wrapped && q->next != 255) {
        q->cur = q->next; q->next = 255; p = &q->pat[q->cur % WT_NPAT];
        len = p->len < 1 ? 1 : p->len > WT_NSTEP ? WT_NSTEP : p->len;
        loop_range(p, len, &lo, &nn); hi = lo + nn;
        q->pos = (int16_t)(p->dir == SD_REV ? hi - 1 : lo);                    /* the queued pattern starts at the start of its loop */
        q->loops = 0;
    } else if (wrapped == 1) q->loops = (uint16_t)(q->loops + 1);   /* a new pass */
    x = q->ext[q->cur % WT_NPAT];
    st = &p->step[q->pos % WT_NSTEP];
    q->len_q8 = step_len_q8(s, p, q->n);                           /* how long until the next step fires: this step's length */
    step_samples = (int32_t)(q->len_q8 >> 8);
    gate_samples = step_samples * (st->gate < 5 ? 5 : st->gate > 100 ? 100 : st->gate) / 100;
    {   int L = ((st->flags >> 4) & 15) + 1, k;
        if (x && x->len[q->pos % WT_NSTEP]) L = x->len[q->pos % WT_NSTEP] > WT_NSTEP ? WT_NSTEP : x->len[q->pos % WT_NSTEP];   /* v2: 1..64 steps */                        /* a note's length in steps (flags bits 4..7): the steps in between, then the gate of the last one */
        int64_t sum = 0;
        dur_samples = gate_samples;
        if (L > 1) {
            for (k = 0; k < L - 1; k++) sum += step_len_q8(s, p, q->n + (uint32_t)k) >> 8;
            dur_samples = (int32_t)(sum + (int64_t)(step_len_q8(s, p, q->n + (uint32_t)(L - 1)) >> 8) * (st->gate < 5 ? 5 : st->gate > 100 ? 100 : st->gate) / 100);
        }
    }
    trans = (int)p->trans - 24;
    hold_on = (st->flags & SF_SLIDE) || next_is_tie(p, q->pos, lo, hi);          /* held until the next step starts */
    /* 2. what this step does */
    for (i = 0; i < 4; i++) nnotes += st->note[i] != 0;
    if ((st->flags & SF_ON) && st->prob > 100) { if (!tc_pass(q, st->prob)) nnotes = 0; }   /* v2: a trig condition */
    else if ((st->flags & SF_ON) && st->prob < 100) {                 /* the dice (a condition for PRE, as on Elektron) */
        q->pre = (uint8_t)((int)(seq_rand(q) % 100u) < (int)st->prob);
        if (!q->pre) nnotes = 0;
    }
    if (x && x->nlock) locks_apply(s, x, q->pos % WT_NSTEP, (st->flags & SF_ON) && nnotes);   /* v2: the step's locks, before its notes start */
    if ((st->flags & SF_ON) && (st->flags & SF_TIE) && held_count(q)) {
        for (i = 0; i < 8; i++)                                   /* a tie: the notes go on, to the end of this step's gate */
            if (q->held[i].used) q->held[i].off_in = hold_on ? -1 : gate_samples;
        q->slide_from = (st->flags & SF_SLIDE) ? q->slide_from : -1;
        q->n++;
        return;
    }
    if ((st->flags & SF_ON) && nnotes) {
        /* a slide: one note slides from the held one, also while other (poly, long) notes ring on */
        int slide = q->slide_from >= 0 && nnotes == 1 && held_has(q, q->slide_from);
        int sf = q->slide_from, note0 = st->note[0] + trans;
        int snap = s->p[P_SCALE] && s->p[P_SCALE_SEQ] && !(x && (x->micro[q->pos % WT_NSTEP] & WT_MICRO_INCID));   /* v2: an incidental keeps its note */
        if (!slide) seq_off_open(s);                              /* a slid / tied note before this one ends here (timed ones run on) */
        else seq_off_open_but(s, sf);
        for (i = 0; i < 4; i++) {
            int note = st->note[i] ? st->note[i] + trans : 0;
            if (!st->note[i]) continue;
            note = seq_pitch(s, st->note[i], trans, snap);
            if (slide) {
                wt_synth_slide(s, sf, note, st->vel, (st->flags & SF_ACCENT) != 0);
                if (wt_seq_log) wt_seq_log(2, note, st->vel, (st->flags & SF_ACCENT) != 0, q->t);
                {   int k;                                          /* the held entry of the note that slid follows the glide (not the other notes ringing) */
                    for (k = 0; k < 8; k++) if (q->held[k].used && q->held[k].note == sf) { q->held[k].note = (uint8_t)note; q->held[k].off_in = hold_on ? -1 : dur_samples; break; }
                }
            } else {
                wt_synth_note_on_ex(s, note, st->vel, (st->flags & SF_ACCENT) != 0);
                if (wt_seq_log) wt_seq_log(1, note, st->vel, (st->flags & SF_ACCENT) != 0, q->t);
                held_add(s, note, hold_on ? -1 : dur_samples);
            }
            played = 1;
        }
        (void)note0;
        q->slide_from = -1;
        if (played && (st->flags & SF_SLIDE) && nnotes == 1) {
            int n0 = st->note[0] + trans;
            n0 = seq_pitch(s, st->note[0], trans, snap);
            q->slide_from = (int16_t)n0;
        }
    } else {                                                        /* a rest: a note held "until the next step" ends now, timed ones run on */
        seq_off_open(s);
        q->slide_from = -1;
    }
    q->n++;
}

/* Metronome shares the sequencer's planned clock increments, independent of step
 * rate, swing and pattern length. No allocation, floating point or voice stealing. */
void wt_metro_set(wt_synth_t *s, int field, int value)
{
    if (field == 0) { s->metro.on = value != 0; if (!value && !s->metro.counting) s->metro.left = 0; }
    if (field == 1) s->metro.volume = (uint8_t)(value < 0 ? 0 : value > 100 ? 100 : value);
    if (field == 2) s->metro.countin = value != 0;
}
static void metro_click(wt_synth_t *s, int accent)
{
    s->metro.left = 1323;                 /* 30 ms, linear decay */
    s->metro.phase = 0;
    s->metro.period = (uint16_t)(accent ? 28 : 40);
    s->metro.amp = accent ? 7000 : 4500;
}
int32_t wt_metro_sample(wt_synth_t *s)
{
    int32_t tri, out;
    if (!s->metro.left) return 0;
    tri = (int32_t)s->metro.phase * 4 * 1024 / s->metro.period;
    tri = tri < 2048 ? tri - 1024 : 3072 - tri;
    out = tri * s->metro.amp / 1024;
    out = out * s->metro.left / 1323;
    out = out * s->metro.volume / 100;     /* bounded 32-bit products, no per-sample 64-bit division */
    if (++s->metro.phase >= s->metro.period) s->metro.phase = 0;
    s->metro.left--;
    return out;
}
void wt_seq_count_in(wt_synth_t *s)
{
    wt_seq_play(s, 0);
    s->metro.counting = 1; s->metro.first = 1; s->metro.beat = 0; s->metro.acc_q8 = 0;
}
static int metro_block(wt_synth_t *s)
{
    uint32_t beat, tempo;
    if (!s->seq.run && !s->metro.counting) return 0;
    tempo = wt_bpm_x16(s);
    if (tempo != s->metro.tempo) {
        s->metro.tempo = tempo;
        s->metro.beat_q8 = (uint32_t)(((uint64_t)2646000u << 12) / tempo);
    }
    beat = s->metro.beat_q8;
    if (s->p[P_CLK_SRC] && !s->blk_inc[s->cur_blk & 15]) return s->metro.counting;
    if (s->metro.first) {
        s->metro.first = 0;
        if (s->metro.on || s->metro.counting) metro_click(s, 1);
    } else s->metro.acc_q8 += s->blk_inc[s->cur_blk & 15];
    if (s->metro.acc_q8 >= beat) {
        s->metro.acc_q8 -= beat;
        s->metro.beat++;
        if (s->metro.counting && s->metro.beat == 4) {
            /* Keep this boundary as the first playback downbeat, no extra block. */
            uint32_t rem = s->metro.acc_q8;
            s->metro.counting = 0;
            wt_seq_play(s, 1);
            s->metro.first = 0; s->metro.acc_q8 = rem;
        }
        s->metro.beat &= 3;
        if (s->metro.on || s->metro.counting) metro_click(s, s->metro.beat == 0);
    }
    return s->metro.counting;
}

void wt_seq_play(wt_synth_t *s, int on)
{
    wt_seq_t *q = &s->seq;
    if (on) {
        if (q->run) return;
        seq_note_off_all(s);
        q->pos = -1; q->n = 0; q->t = 0; q->slide_from = -1; q->loops = 0; q->pre = 0;
        if (s->p[P_LFO1_SYNC]) s->lfo_ph[0] = 0;                    /* a synced LFO starts its cycle with the pattern */
        if (s->p[P_LFO2_SYNC]) s->lfo_ph[1] = 0;
        q->len_q8 = step_len_q8(s, &q->pat[q->cur % WT_NPAT], 0);
        q->acc_q8 = q->len_q8;                                      /* the first step fires in the first block */
        q->run = 1;
        s->metro.counting = 0; s->metro.first = 1; s->metro.beat = 0; s->metro.acc_q8 = 0;
    } else {
        q->run = 0; s->metro.counting = 0; s->metro.left = 0;
        seq_note_off_all(s);
        locks_restore(s);
        q->pos = -1; q->slide_from = -1;
    }
}

void wt_seq_queue(wt_synth_t *s, int pat)
{
    wt_seq_t *q = &s->seq;
    pat = pat < 0 ? 0 : pat >= WT_NPAT ? WT_NPAT - 1 : pat;
    if (!q->run) { q->cur = (uint8_t)pat; q->next = 255; } else q->next = (uint8_t)pat;
}

void wt_seq_block(wt_synth_t *s)
{
    wt_seq_t *q = &s->seq;
    int i;
    if (metro_block(s) || !q->run) return;
    q->t += WT_CTL;
    for (i = 0; i < 8; i++)
        if (q->held[i].used && q->held[i].off_in >= 0) {
            q->held[i].off_in -= WT_CTL;
            if (q->held[i].off_in <= 0) {
                wt_synth_note_off(s, q->held[i].note);
                if (wt_seq_log) wt_seq_log(0, q->held[i].note, 0, 0, q->t);
                q->held[i].used = 0;
            }
        }
    q->acc_q8 += s->blk_inc[s->cur_blk & 15];
    {   int guard = 4;                                              /* a very fast step could fire twice in a block */
        while (q->acc_q8 >= q->len_q8 && q->len_q8 && guard--) {
            q->acc_q8 -= q->len_q8;
            fire_step(s);
        }
    }
    /* rc18 (card #1415): a step shorter than 1.5 s (65793 samples << 8) keeps acc x 255 inside 32 bits: a 32-bit divide per control block
     * while the sequencer plays, not a 64-bit one. A longer step takes the old line. */
    q->phase8 = (uint8_t)(!q->len_q8 ? 0 : q->acc_q8 < 16843009u ? q->acc_q8 * 255u / q->len_q8 : ((uint64_t)q->acc_q8 * 255u) / q->len_q8);
}

/* ============================================================ the arpeggiator */
static const uint8_t ARP_PER_BEAT[6] = {1, 2, 3, 4, 6, 8};      /* 1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32 */

static void arp_release(wt_synth_t *s)
{
    wt_arp_t *a = &s->arp;
    int i;
    for (i = 0; i < a->nsnd; i++) wt_synth_note_off(s, a->snd[i]);
    a->nsnd = 0; a->off_in = -1;
}

void wt_arp_stop(wt_synth_t *s)
{
    wt_arp_t *a = &s->arp;
    arp_release(s);
    a->nheld = 0; a->run = 0; a->pos = 0; a->pp = 1;
}

static uint32_t arp_rand(wt_arp_t *a)
{
    uint32_t x = a->rng ? a->rng : 0x1234567u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return a->rng = x;
}

static uint32_t arp_len_q8(const wt_synth_t *s, uint32_t n)
{
    uint32_t base = (uint32_t)(((uint64_t)2646000u << 12) / wt_bpm_x16(s)) / ARP_PER_BEAT[s->p[P_ARP_RATE] % 6];
    uint32_t sw = (uint32_t)(s->p[P_ARP_SWING] < 50 ? 50 : s->p[P_ARP_SWING] > 75 ? 75 : s->p[P_ARP_SWING]);
    return (n & 1u) ? (uint32_t)(((uint64_t)base * 2u * (100u - sw)) / 100u) : (uint32_t)(((uint64_t)base * 2u * sw) / 100u);
}

/* ============================================================ chord mode */
static const uint8_t CH_IV[CH_NMODE][5] = {
    {0, 0, 0, 0, 0},                           /* OFF */
    {0, 0, 0, 0, 0},                           /* DIATONIC: built from the scale */
    {0, 4, 7, 0, 0},                           /* MAJ */
    {0, 3, 7, 0, 0},                           /* MIN */
    {0, 4, 7, 11, 0},                          /* MAJ7 */
    {0, 3, 7, 10, 0},                          /* MIN7 */
    {0, 4, 7, 10, 0},                          /* DOM7 */
    {0, 2, 7, 0, 0},                           /* SUS2 */
    {0, 5, 7, 0, 0},                           /* SUS4 */
    {0, 3, 6, 0, 0},                           /* DIM */
    {0, 4, 8, 0, 0},                           /* AUG */
    {0, 4, 7, 14, 0},                          /* ADD9 */
    {0, 3, 7, 10, 14},                         /* MIN9 */
    {0, 4, 7, 11, 14}                          /* MAJ9 */
};
static const uint8_t CH_NIV[CH_NMODE] = {0, 0, 3, 3, 4, 4, 4, 3, 3, 3, 3, 4, 5, 5};
static const char *const CH_PC[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char *const CH_QN[CH_NMODE] = {"", "", "maj", "m", "maj7", "m7", "7", "sus2", "sus4", "dim", "aug", "add9", "m9", "maj9"};
static const char *const CH_VN[CV_NVOICE] = {"ROOT", "1ST INV", "2ND INV", "DROP 2", "SPREAD", "BASS+"};
static const char *const CH_XN[CX_NEXT] = {"", "+7", "+MAJ7", "+9", "+6", "+OCT"};

static int ch_clip(int n) { return n < 0 ? 0 : n > 127 ? 127 : n; }

static int ch_has(const uint8_t *n, int nn, int note)
{
    int i;
    for (i = 0; i < nn; i++) if (n[i] == note) return 1;
    return 0;
}

static void ch_sort(uint8_t *n, int nn)
{
    int i, j;
    for (i = 1; i < nn; i++) {
        uint8_t k = n[i];
        for (j = i - 1; j >= 0 && n[j] > k; j--) n[j + 1] = n[j];
        n[j + 1] = k;
    }
}

static int ch_add(uint8_t *n, int nn, int max, int note)
{
    note = ch_clip(note);
    if (nn >= max || ch_has(n, nn, note)) return nn;
    n[nn++] = (uint8_t)note;
    return nn;
}

static int ch_scale_up(int scale, int root, int note, int steps)
{
    while (steps-- > 0) note = wt_scale_step(scale, root, note, 1);
    return note;
}

static int ch_diatonic_suffix(const uint8_t *n, int nn, int root)
{
    int third = nn > 1 ? ((n[1] - root) % 12 + 12) % 12 : 0, fifth = nn > 2 ? ((n[2] - root) % 12 + 12) % 12 : 0;
    if (third == 3 && fifth == 6) return CH_DIM;
    if (third == 4 && fifth == 8) return CH_AUG;
    if (third == 3) return CH_MIN;
    if (third == 4) return CH_MAJ;
    if (third == 5) return CH_SUS4;
    if (third == 2) return CH_SUS2;
    return CH_MAJ;
}

int wt_chord_build(const wt_synth_t *s, int root, uint8_t *out, int max)
{
    const wt_chord_t *c = &s->chord;
    uint8_t tmp[WT_CHORD_MAXN];
    int nn = 0, i, nt = 0, mode = c->mode, inv = c->inv, ext = c->ext, scale, sroot;
    if (max > WT_CHORD_MAXN) max = WT_CHORD_MAXN;
    if (mode <= CH_OFF || mode >= CH_NMODE || max < 1) return 0;
    root = ch_clip(root);
    scale = s->p[P_SCALE] ? s->p[P_SCALE] : 1;
    sroot = s->p[P_ROOT];
    if (mode == CH_DIATONIC) {
        tmp[nt++] = (uint8_t)root;
        tmp[nt++] = (uint8_t)ch_scale_up(scale, sroot, root, 2);
        tmp[nt++] = (uint8_t)ch_scale_up(scale, sroot, root, 4);
    } else {
        for (i = 0; i < CH_NIV[mode] && nt < WT_CHORD_MAXN; i++)
            nt = ch_add(tmp, nt, WT_CHORD_MAXN, root + CH_IV[mode][i]);
    }
    if (ext == CX_7) nt = ch_add(tmp, nt, WT_CHORD_MAXN, mode == CH_DIATONIC ? ch_scale_up(scale, sroot, root, 6) : root + 10);
    else if (ext == CX_MAJ7) nt = ch_add(tmp, nt, WT_CHORD_MAXN, root + 11);
    else if (ext == CX_9) nt = ch_add(tmp, nt, WT_CHORD_MAXN, mode == CH_DIATONIC ? ch_scale_up(scale, sroot, root, 8) : root + 14);
    else if (ext == CX_6) nt = ch_add(tmp, nt, WT_CHORD_MAXN, mode == CH_DIATONIC ? ch_scale_up(scale, sroot, root, 5) : root + 9);
    else if (ext == CX_OCT) nt = ch_add(tmp, nt, WT_CHORD_MAXN, root + 12);
    ch_sort(tmp, nt);
    if (inv == CV_INV1 || inv == CV_INV2) {
        int r, times = inv == CV_INV2 ? 2 : 1;
        for (r = 0; r < times && nt; r++) { tmp[0] = (uint8_t)ch_clip(tmp[0] + 12); ch_sort(tmp, nt); }
    } else if (inv == CV_DROP2 && nt >= 2) {
        tmp[nt - 2] = (uint8_t)ch_clip(tmp[nt - 2] - 12); ch_sort(tmp, nt);
    } else if (inv == CV_SPREAD && nt >= 3) {
        tmp[1] = (uint8_t)ch_clip(tmp[1] + 12);
        if (nt >= 4) tmp[2] = (uint8_t)ch_clip(tmp[2] + 12);
        ch_sort(tmp, nt);
    }
    if (inv == CV_BASS) nn = ch_add(out, nn, max, root - 12);
    for (i = 0; i < nt; i++) nn = ch_add(out, nn, max, tmp[i]);
    return nn;
}

static void ch_copy_label(char *b, int max, const char *s)
{
    int i = 0;
    while (s[i] && i + 1 < max) { b[i] = s[i]; i++; }
    b[i] = 0;
}

static int ch_append(char *b, int max, int n, const char *s)
{
    while (*s && n + 1 < max) b[n++] = *s++;
    b[n] = 0;
    return n;
}

void wt_chord_label(const wt_synth_t *s, char *b, int max)
{
    const wt_chord_t *c = &s->chord;
    uint8_t notes[WT_CHORD_MAXN];
    int n, q, root;
    if (max < 2) return;
    if (!c->mode) { ch_copy_label(b, max, "OFF"); return; }
    root = c->last ? c->last : 60;
    if (c->mode == CH_DIATONIC) {
        int scale = s->p[P_SCALE] ? s->p[P_SCALE] : 1, sroot = s->p[P_ROOT];
        notes[0] = (uint8_t)root;
        notes[1] = (uint8_t)ch_scale_up(scale, sroot, root, 2);
        notes[2] = (uint8_t)ch_scale_up(scale, sroot, root, 4);
        q = ch_diatonic_suffix(notes, 3, root);
    } else q = c->mode;
    n = 0;
    n = ch_append(b, max, n, CH_PC[root % 12]);
    n = ch_append(b, max, n, CH_QN[q < CH_NMODE ? q : CH_MAJ]);
    if (c->ext) n = ch_append(b, max, n, CH_XN[c->ext < CX_NEXT ? c->ext : 0]);
    n = ch_append(b, max, n, "  ");
    n = ch_append(b, max, n, CH_VN[c->inv < CV_NVOICE ? c->inv : 0]);
    n = ch_append(b, max, n, "  ");
    if (!c->strum) ch_append(b, max, n, "0MS");
    else {
        char num[4];
        int v = c->strum, k = 0;
        if (v >= 100) num[k++] = '1', v -= 100;
        if (v >= 10 || k) num[k++] = (char)('0' + v / 10), v %= 10;
        num[k++] = (char)('0' + v); num[k] = 0;
        n = ch_append(b, max, n, num);
        ch_append(b, max, n, "MS");
    }
}

static int ch_slot(wt_chord_t *c, int root)
{
    int i;
    for (i = 0; i < WT_CHORD_HELD; i++) if (c->h[i].root == root && c->h[i].n) return i;
    return -1;
}

static int ch_note_elsewhere(const wt_chord_t *c, int note, int skip)
{
    int i, k;
    for (i = 0; i < WT_CHORD_HELD; i++) {
        if (i == skip || !c->h[i].n) continue;
        for (k = 0; k < c->h[i].played && k < c->h[i].n; k++) if (c->h[i].notes[k] == note) return 1;
    }
    return 0;
}

static void arp_hold_note(wt_synth_t *s, int note, int vel);
static void arp_drop_note(wt_synth_t *s, int note);

static void ch_release_slot(wt_synth_t *s, int slot)
{
    wt_chord_t *c = &s->chord;
    int k, note;
    if (slot < 0 || slot >= WT_CHORD_HELD || !c->h[slot].n) return;
    for (k = 0; k < c->h[slot].played && k < c->h[slot].n; k++) {
        note = c->h[slot].notes[k];
        if (ch_note_elsewhere(c, note, slot)) continue;
        if (s->p[P_ARP_ON]) arp_drop_note(s, note);
        else wt_synth_note_off(s, note);
    }
    c->h[slot].n = 0; c->h[slot].played = 0; c->h[slot].wait = 0; c->h[slot].root = 0; c->h[slot].down = 0;
    if (c->nheld) c->nheld--;
}

void wt_chord_stop(wt_synth_t *s)
{
    int i;
    for (i = 0; i < WT_CHORD_HELD; i++) ch_release_slot(s, i);
    s->chord.nheld = 0;
}

void wt_chord_set(wt_synth_t *s, int field, int value)
{
    wt_chord_t *c = &s->chord;
    if (field == 0) {
        value = value < 0 ? 0 : value >= CH_NMODE ? CH_NMODE - 1 : value;
        if (c->mode != (uint8_t)value) wt_chord_stop(s);
        c->mode = (uint8_t)value;
    } else if (field == 1) c->inv = (uint8_t)(value < 0 ? 0 : value >= CV_NVOICE ? CV_NVOICE - 1 : value);
    else if (field == 2) c->strum = (uint8_t)(value < 0 ? 0 : value > 100 ? 100 : value);
    else if (field == 3) c->ext = (uint8_t)(value < 0 ? 0 : value >= CX_NEXT ? CX_NEXT - 1 : value);
}

static void ch_play_next(wt_synth_t *s, int slot)
{
    wt_chord_t *c = &s->chord;
    int note;
    if (c->h[slot].played >= c->h[slot].n) return;
    note = c->h[slot].notes[c->h[slot].played++];
    if (s->p[P_ARP_ON]) arp_hold_note(s, note, c->h[slot].vel);
    else wt_synth_note_on(s, note, c->h[slot].vel);
}

static void ch_key_on(wt_synth_t *s, int root, int vel)
{
    wt_chord_t *c = &s->chord;
    uint8_t notes[WT_CHORD_MAXN];
    int nn, slot, i, oldest = 0;
    nn = wt_chord_build(s, root, notes, WT_CHORD_MAXN);
    if (nn < 1) { wt_synth_note_on(s, root, vel); return; }
    if (s->p[P_ARP_ON] && s->p[P_ARP_LATCH]) {
        int any = 0;
        for (i = 0; i < WT_CHORD_HELD; i++) any |= c->h[i].down;
        if (!any) wt_chord_stop(s);                          /* latch: a new chord replaces the held one */
    }
    slot = ch_slot(c, root);
    if (slot >= 0) ch_release_slot(s, slot);                 /* retrigger the same root */
    else if (c->nheld >= WT_CHORD_HELD) {
        for (i = 1; i < WT_CHORD_HELD; i++) if (c->h[i].seq < c->h[oldest].seq) oldest = i;
        ch_release_slot(s, oldest);
        slot = oldest;
    } else {
        for (slot = 0; slot < WT_CHORD_HELD; slot++) if (!c->h[slot].n) break;
    }
    c->h[slot].root = (uint8_t)root;
    c->h[slot].vel = (uint8_t)(vel < 1 ? 1 : vel > 127 ? 127 : vel);
    c->h[slot].n = (uint8_t)nn;
    c->h[slot].played = 0;
    c->h[slot].seq = ++c->seq;
    c->h[slot].down = 1;
    for (i = 0; i < nn; i++) c->h[slot].notes[i] = notes[i];
    c->nheld++;
    c->last = (uint8_t)root;
    ch_play_next(s, slot);
    if (c->strum && c->h[slot].played < c->h[slot].n)
        c->h[slot].wait = (uint16_t)((c->strum * WT_FS) / 1000);
    else {
        while (c->h[slot].played < c->h[slot].n) ch_play_next(s, slot);
        c->h[slot].wait = 0;
    }
}

static int ch_key_off(wt_synth_t *s, int root)
{
    int slot = ch_slot(&s->chord, root);
    if (slot < 0) return 0;
    if (s->p[P_ARP_ON] && s->p[P_ARP_LATCH]) { s->chord.h[slot].down = 0; return 1; }       /* latch keeps the chord until the next one */
    ch_release_slot(s, slot);
    return 1;
}

void wt_chord_block(wt_synth_t *s)
{
    wt_chord_t *c = &s->chord;
    int i;
    if (!c->mode && !c->nheld) return;
    if (s->p[P_ARP_ON] && !s->p[P_ARP_LATCH]) {
        for (i = 0; i < WT_CHORD_HELD; i++) if (c->h[i].n && !c->h[i].down) ch_release_slot(s, i);
    }
    for (i = 0; i < WT_CHORD_HELD; i++) {
        if (!c->h[i].n || c->h[i].played >= c->h[i].n) continue;
        if (c->h[i].wait > WT_CTL) { c->h[i].wait = (uint16_t)(c->h[i].wait - WT_CTL); continue; }
        ch_play_next(s, i);
        if (c->h[i].played < c->h[i].n) c->h[i].wait = (uint16_t)((c->strum * WT_FS) / 1000);
        else c->h[i].wait = 0;
    }
}

static void arp_hold_note(wt_synth_t *s, int note, int vel)
{
    wt_arp_t *a = &s->arp;
    int i, any_down = 0;
    note = ch_clip(note);
    for (i = 0; i < a->nheld; i++) any_down |= a->h[i].down;
    if (s->p[P_ARP_LATCH] && !any_down) a->nheld = 0;
    for (i = 0; i < a->nheld; i++)
        if (a->h[i].note == note) { a->h[i].down = 1; a->h[i].vel = (uint8_t)vel; return; }
    if (a->nheld < 16) { a->h[a->nheld].note = (uint8_t)note; a->h[a->nheld].vel = (uint8_t)vel; a->h[a->nheld].down = 1; a->nheld++; }
    if (!a->run) {
        a->run = 1; a->pos = 0; a->pp = 1; a->n = 0;
        a->len_q8 = arp_len_q8(s, 0); a->acc_q8 = a->len_q8;
    }
}

static void arp_drop_note(wt_synth_t *s, int note)
{
    wt_arp_t *a = &s->arp;
    int i, j;
    for (i = 0; i < a->nheld; i++)
        if (a->h[i].note == note) {
            if (s->p[P_ARP_LATCH]) { a->h[i].down = 0; return; }
            for (j = i; j + 1 < a->nheld; j++) a->h[j] = a->h[j + 1];
            a->nheld--;
            return;
        }
    wt_synth_note_off(s, note);
}

void wt_synth_key_on(wt_synth_t *s, int note, int vel)
{
    note = note < 0 ? 0 : note > 127 ? 127 : note;
    {   int out = s->p[P_SCALE] ? wt_scale_snap(s->p[P_SCALE], s->p[P_ROOT], note) : note;        /* scale mode: the key plays the nearest note of the scale */
        s->keymap[note] = (uint8_t)out; note = out; }
    if (s->chord.mode) { ch_key_on(s, note, vel); return; }
    if (!s->p[P_ARP_ON]) { wt_synth_note_on(s, note, vel); return; }
    arp_hold_note(s, note, vel);
}

void wt_synth_key_off(wt_synth_t *s, int note)
{
    wt_arp_t *a = &s->arp;
    note = note < 0 ? 0 : note > 127 ? 127 : note;
    note = s->keymap[note] ? s->keymap[note] : note;               /* the note this key was played as */
    if (ch_key_off(s, note)) return;
    if (!s->p[P_ARP_ON] && !a->nheld) { wt_synth_note_off(s, note); return; }
    if (!s->p[P_ARP_ON]) { wt_synth_note_off(s, note); return; }
    arp_drop_note(s, note);
}

static void arp_step(wt_synth_t *s)
{
    wt_arp_t *a = &s->arp;
    uint8_t list[16 * 4], vl[16 * 4];
    int n = 0, i, o, oct = s->p[P_ARP_OCT], mode = s->p[P_ARP_MODE], idx, len;
    int32_t step_samples, gate;
    uint8_t srt[16], sv[16];
    for (i = 0; i < a->nheld; i++) { srt[i] = a->h[i].note; sv[i] = a->h[i].vel; }
    if (mode != AM_PLAYED) {                                          /* by pitch (insertion sort) */
        int j;
        for (i = 1; i < a->nheld; i++) {
            uint8_t k = srt[i], v = sv[i];
            for (j = i - 1; j >= 0 && srt[j] > k; j--) { srt[j + 1] = srt[j]; sv[j + 1] = sv[j]; }
            srt[j + 1] = k; sv[j + 1] = v;
        }
    }
    for (o = 0; o < oct; o++)
        for (i = 0; i < a->nheld; i++) {
            int nt = srt[i] + 12 * o;
            list[n] = (uint8_t)(nt > 127 ? 127 : nt); vl[n] = sv[i]; n++;
        }
    arp_release(s);
    a->len_q8 = arp_len_q8(s, a->n);
    step_samples = (int32_t)(a->len_q8 >> 8);
    gate = step_samples * (s->p[P_ARP_GATE] < 5 ? 5 : s->p[P_ARP_GATE]) / 100;
    if (!n) return;
    switch (mode) {
    case AM_DOWN: idx = n - 1 - (a->pos % n); a->pos = (int16_t)((a->pos + 1) % n); break;
    case AM_UPDOWN: case AM_DOWNUP: {
        int cyc = n > 1 ? 2 * n - 2 : 1, p = a->pos % cyc;
        idx = p < n ? p : cyc - p;
        if (mode == AM_DOWNUP) idx = n - 1 - idx;
        a->pos = (int16_t)((a->pos + 1) % cyc);
        break; }
    case AM_RANDOM: idx = (int)(arp_rand(a) % (uint32_t)n); break;
    case AM_CHORD: idx = -1; break;
    default: idx = a->pos % n; a->pos = (int16_t)((a->pos + 1) % n); break;
    }
    len = 0;
    if (idx < 0) {                                                    /* the whole chord (one octave of it), lowest voices first */
        for (i = 0; i < a->nheld && len < 16; i++) { wt_synth_note_on(s, list[i], vl[i]); a->snd[len++] = list[i]; }
    } else { wt_synth_note_on(s, list[idx], vl[idx]); a->snd[len++] = list[idx]; }
    a->nsnd = (uint8_t)len;
    a->off_in = gate < WT_CTL ? WT_CTL : gate;
    a->step++;
}

void wt_arp_block(wt_synth_t *s)
{
    wt_arp_t *a = &s->arp;
    if (!s->p[P_ARP_ON]) { if (a->run || a->nsnd || a->nheld) wt_arp_stop(s); return; }
    if (!s->p[P_ARP_LATCH]) {                                         /* latch switched off: what was only held by it goes */
        int i, j;
        for (i = 0; i < a->nheld; i++)
            if (!a->h[i].down) { for (j = i; j + 1 < a->nheld; j++) a->h[j] = a->h[j + 1]; a->nheld--; i--; }
    }
    if (!a->run) return;
    if (a->nsnd && a->off_in >= 0) {
        a->off_in -= WT_CTL;
        if (a->off_in <= 0) arp_release(s);
    }
    if (!a->nheld) { arp_release(s); a->run = 0; return; }           /* everything let go: it stops */
    a->acc_q8 += s->blk_inc[s->cur_blk & 15];
    {   int guard = 4;
        while (a->acc_q8 >= a->len_q8 && a->len_q8 && guard--) { a->acc_q8 -= a->len_q8; arp_step(s); a->n++; }
    }
}

/* the panic: everything stops and every voice is cut at once (no release tail) */
void wt_synth_panic(wt_synth_t *s)
{
    int i, e;
    wt_seq_play(s, 0);
    wt_arp_stop(s);
    wt_chord_stop(s);
#if !WT_NODRUMS
    wt_drums_panic(s);
#endif
    if (wt_midi_out && s->p[P_MIDI_OUTCH]) wt_midi_out(0xBu | ((uint32_t)(0xB0 | (s->p[P_MIDI_OUTCH] - 1)) << 8) | (123u << 16));      /* all notes off, out */
    s->nstack = 0;
    for (i = 0; i < WT_NVOICES; i++) {
        wt_voice_t *v = &s->v[i];
        v->active = 0; v->gate = 0;
        for (e = 0; e < 3; e++) { v->env[e].st = 0; v->env[e].lvl = 0; }
    }
}

/* ============================================================ scales and the random generators */
const char *const wt_scale_names[WT_NSCALES] = {"OFF", "MAJOR", "MINOR", "DORIAN", "PHRYGIAN", "LYDIAN", "MIXOLYDIAN", "LOCRIAN", "HARM MINOR", "MEL MINOR",
                                                 "MAJ PENT", "MIN PENT", "BLUES", "WHOLE TONE", "PHRYG DOM", "IN (JAPAN)"};
static const uint16_t SCALE_MASK[WT_NSCALES] = {
    0xFFF,
    (1 << 0) | (1 << 2) | (1 << 4) | (1 << 5) | (1 << 7) | (1 << 9) | (1 << 11),            /* major */
    (1 << 0) | (1 << 2) | (1 << 3) | (1 << 5) | (1 << 7) | (1 << 8) | (1 << 10),            /* natural minor */
    (1 << 0) | (1 << 2) | (1 << 3) | (1 << 5) | (1 << 7) | (1 << 9) | (1 << 10),            /* dorian */
    (1 << 0) | (1 << 1) | (1 << 3) | (1 << 5) | (1 << 7) | (1 << 8) | (1 << 10),            /* phrygian */
    (1 << 0) | (1 << 2) | (1 << 4) | (1 << 6) | (1 << 7) | (1 << 9) | (1 << 11),            /* lydian */
    (1 << 0) | (1 << 2) | (1 << 4) | (1 << 5) | (1 << 7) | (1 << 9) | (1 << 10),            /* mixolydian */
    (1 << 0) | (1 << 1) | (1 << 3) | (1 << 5) | (1 << 6) | (1 << 8) | (1 << 10),            /* locrian */
    (1 << 0) | (1 << 2) | (1 << 3) | (1 << 5) | (1 << 7) | (1 << 8) | (1 << 11),            /* harmonic minor */
    (1 << 0) | (1 << 2) | (1 << 3) | (1 << 5) | (1 << 7) | (1 << 9) | (1 << 11),            /* melodic minor */
    (1 << 0) | (1 << 2) | (1 << 4) | (1 << 7) | (1 << 9),                                   /* major pentatonic */
    (1 << 0) | (1 << 3) | (1 << 5) | (1 << 7) | (1 << 10),                                  /* minor pentatonic */
    (1 << 0) | (1 << 3) | (1 << 5) | (1 << 6) | (1 << 7) | (1 << 10),                       /* blues */
    (1 << 0) | (1 << 2) | (1 << 4) | (1 << 6) | (1 << 8) | (1 << 10),                       /* whole tone */
    (1 << 0) | (1 << 1) | (1 << 4) | (1 << 5) | (1 << 7) | (1 << 8) | (1 << 10),            /* phrygian dominant */
    (1 << 0) | (1 << 1) | (1 << 5) | (1 << 7) | (1 << 8)};                                  /* in (japanese) */

static int in_scale(int scale, int root, int note)
{
    int pc = ((note - root) % 12 + 12) % 12;
    return (SCALE_MASK[scale < 0 || scale >= WT_NSCALES ? 0 : scale] >> pc) & 1;
}

int wt_scale_snap(int scale, int root, int note)
{
    int d;
    note = note < 0 ? 0 : note > 127 ? 127 : note;
    if (scale <= 0 || scale >= WT_NSCALES || in_scale(scale, root, note)) return note;
    for (d = 1; d <= 6; d++) {
        if (note - d >= 0 && in_scale(scale, root, note - d)) return note - d;
        if (note + d <= 127 && in_scale(scale, root, note + d)) return note + d;
    }
    return note;
}

int wt_scale_step(int scale, int root, int note, int dir)
{
    int n = note, guard = 13;
    if (scale <= 0 || scale >= WT_NSCALES) return note + (dir > 0 ? 1 : -1);
    while (guard--) {
        n += dir > 0 ? 1 : -1;
        if (n < 0 || n > 127) return note;
        if (in_scale(scale, root, n)) return n;
    }
    return note;
}

void wt_seq_generate(wt_synth_t *s, int pat, int density, int range, int spice)
{
    wt_seq_t *q = &s->seq;
    wt_pat_t *p;
    uint8_t pool[40];
    int np = 0, n, i, idx, lo, scale = s->p[P_SCALE] ? s->p[P_SCALE] : 11, root = s->p[P_ROOT];
    if (pat < 0 || pat >= WT_NPAT) return;
    p = &q->pat[pat];
    range = range < 1 ? 1 : range > 3 ? 3 : range;
    density = density < 0 ? 0 : density > 100 ? 100 : density;
    spice = spice < 0 ? 0 : spice > 100 ? 100 : spice;
    lo = 36 + root;                                                   /* the root of the scale around C2, up `range` octaves */
    for (n = lo; n <= lo + 12 * range && np < 40; n++) if (in_scale(scale, root, n)) pool[np++] = (uint8_t)n;
    for (i = 0; i < WT_NSTEP; i++) { int k; for (k = 0; k < 4; k++) p->step[i].note[k] = 0; p->step[i].flags = 0; p->step[i].vel = 100; p->step[i].gate = 60; p->step[i].prob = 100; }
    idx = 0;
    for (i = 0; i < p->len && i < WT_NSTEP; i++) {
        wt_step_t *st = &p->step[i];
        int r = (int)(seq_rand(q) % 100u);
        if (i != 0 && r >= density) continue;                         /* a rest */
        {   int jump = (int)(seq_rand(q) % 100u), d;
            if (jump < 62) d = (int)(seq_rand(q) % 3u) - 1;           /* mostly stays or steps */
            else if (jump < 90) d = (int)(seq_rand(q) % 5u) - 2;
            else d = (int)(seq_rand(q) % 9u) - 4;                     /* now and then a leap */
            idx += d;
            if (idx < 0) idx = (int)(seq_rand(q) % 3u); if (idx >= np) idx = np - 1 - (int)(seq_rand(q) % 3u);
            if (idx < 0) idx = 0;
        }
        st->note[0] = pool[idx];
        st->flags = SF_ON;
        st->vel = (uint8_t)(78 + seq_rand(q) % 40u);
        st->gate = (uint8_t)(45 + seq_rand(q) % 46u);
        if ((int)(seq_rand(q) % 100u) < 6 + spice / 5) { st->flags |= SF_ACCENT; st->vel = (uint8_t)(112 + seq_rand(q) % 16u); }
        if ((int)(seq_rand(q) % 100u) < spice / 7 && i + 1 < p->len) st->flags |= SF_SLIDE;
        if ((int)(seq_rand(q) % 100u) < spice / 3) { int L = 2 + (int)(seq_rand(q) % 3u); st->flags = (uint8_t)((st->flags & 15) | ((L - 1) << 4)); }     /* now and then a long note */
        if (spice > 50 && (int)(seq_rand(q) % 100u) < (spice - 50) / 3) st->prob = (uint8_t)(50 + seq_rand(q) % 40u);
    }
}

/* ============================================================ USB MIDI in */
#if !WT_NODRUMS
/* General MIDI drum notes onto the tracks of the kit: 909 BD SD LT MT HT RS CP CH OH CR RD, 808 BD SD LT MT HT RS CP CB CY OH CH */
static int gm_track(int kit, int note)
{
    switch (note) {
    case 35: case 36: return 0;
    case 38: case 40: return 1;
    case 41: case 43: return 2;
    case 45: case 47: return 3;
    case 48: case 50: return 4;
    case 37: return 5;
    case 39: return 6;
    case 42: case 44: return kit ? 10 : 7;
    case 46: return kit ? 9 : 8;
    case 49: case 52: case 55: case 57: return kit ? 8 : 9;
    case 51: case 53: case 59: return kit ? 8 : 10;
    case 56: return kit ? 7 : -1;
    default: return -1;
    }
}
#endif

static void clk_msg(wt_synth_t *s, uint32_t st);

void wt_midi_in(wt_synth_t *s, uint32_t pkt)
{
    uint32_t st = (pkt >> 8) & 0xF0u, ch = ((pkt >> 8) & 0x0Fu) + 1u, d1 = (pkt >> 16) & 0x7Fu, d2 = (pkt >> 24) & 0x7Fu;
    if ((pkt & 0xFu) == 0xFu) {                                       /* a real-time byte (cable 1: the TRS jack, cable 0: USB) */
        uint32_t rt = (pkt >> 8) & 0xFFu;
        int src = ((pkt >> 4) & 0xFu) ? 1 : 2;
        if (rt >= 0xF8u && s->p[P_CLK_SRC] == src) clk_msg(s, rt);
        return;
    }
#if WT_NODRUMS
    /* no drum channel: every channel the synth listens on plays the synth (channel 10 included) */
    int sch = s->p[P_MIDI_CH];
    int to_synth = sch == 0 || (int)ch == sch;
#else
    int drch = s->p[P_MIDI_DRCH], sch = s->p[P_MIDI_CH];
    int to_drums = drch != 0 && (int)ch == drch, to_synth = !to_drums && (sch == 0 || (int)ch == sch);
    if (to_drums) {
        if (st == 0x90u && d2) { int t = gm_track(s->p[P_DR_KIT] ? 1 : 0, (int)d1); if (t >= 0) wt_drums_hit(s, t, (int)d2); }
        return;
    }
#endif
    if (!to_synth) return;
    s->no_midi_out = 1;                                              /* what comes in is not sent back out */
    if (st == 0x90u && d2) wt_synth_key_on(s, (int)d1, (int)d2);
    else if (st == 0x80u || st == 0x90u) wt_synth_key_off(s, (int)d1);
    else if (st == 0xE0u) wt_synth_bend(s, (int)(((d2 << 7) | d1)) - 8192);
    else if (st == 0xB0u && d1 == 1u) wt_synth_modwheel(s, (int)d2);
    else if (st == 0xB0u && d1 == 123u) wt_synth_all_off(s);
    s->no_midi_out = 0;
}

/* ============================================================ external MIDI clock */
uint32_t wt_bpm_x16(const wt_synth_t *s)
{
    if (s->p[P_CLK_SRC] && s->clk.seen && s->clk.bpm >= 20.0f) {
        float b = s->clk.bpm > 300.0f ? 300.0f : s->clk.bpm;
        return (uint32_t)(b * 16.0f + 0.5f);
    }
    return (uint32_t)(s->p[P_BPM] < 20 ? 20 : s->p[P_BPM]) * 16u;
}

void wt_clk_plan(wt_synth_t *s, int nblk)
{
    wt_clk_t *c = &s->clk;
    int b;
    if (nblk > 16) nblk = 16;
    if (!s->p[P_CLK_SRC]) {                                         /* internal: 16 samples a block, as always */
        for (b = 0; b < nblk; b++) s->blk_inc[b] = (uint32_t)WT_CTL << 8;
        c->seen = 0; c->pending = 0; c->smp += (uint32_t)nblk * WT_CTL;
        return;
    }
    {
        uint32_t n = c->pending;
        float corr = 0.0f, rint = (float)s->p[P_BPM] * (24.0f / (60.0f * 44100.0f));        /* the internal tempo as ticks per sample, until the clock tells better */
        c->pending = 0;
        if (c->r <= 0.0f) c->r = rint;
        if (n) {
            uint32_t dt;
            c->ticks += n; c->last_rx = c->smp; c->seen = 1;
            if ((int32_t)(c->ticks - c->mark_ticks) < 0 || (c->smp - c->mark_smp) > 44100u * 3u) {     /* the count was reset (Start, Continue) or the clock paused: start a new window */
                c->mark_ticks = c->ticks; c->mark_smp = c->smp;
            } else if (c->ticks - c->mark_ticks >= 24u) {              /* a beat of ticks: the tempo */
                dt = c->smp - c->mark_smp;
                if (dt > 0u) {
                    float rn = (float)(c->ticks - c->mark_ticks) / (float)dt;
                    float lo = 30.0f * (24.0f / (60.0f * 44100.0f)), hi = 300.0f * (24.0f / (60.0f * 44100.0f));       /* only 30..300 BPM is a tempo */
                    if (rn >= lo && rn <= hi) c->r = c->bpm_ok ? 0.7f * c->r + 0.3f * rn : rn;
                    if (rn >= lo && rn <= hi) c->bpm_ok = 1;
                }
                c->mark_ticks = c->ticks; c->mark_smp = c->smp;
            }
            if (c->started) {                                        /* phase: where the ticks say we are, against where we are (the ticks were queued about half a chunk ago) */
                float where = (float)(c->ticks - 1u) + 0.5f * (float)(c->smp - c->last_plan) * c->r;
                corr = 0.12f * (where - c->pos);
            }
        }
        c->last_plan = c->smp;
        if (c->r < 30.0f * (24.0f / (60.0f * 44100.0f)) || c->r > 300.0f * (24.0f / (60.0f * 44100.0f))) c->r = rint;     /* never an absurd tempo */
        c->period = c->r > 0.0f ? 1.0f / c->r : 1.0f;
        c->bpm = c->r * (60.0f * 44100.0f / 24.0f);
        {   int alive = c->seen && (c->smp - c->last_rx) < 44100u;       /* no tick for a second: the clock has stopped, hold */
            for (b = 0; b < nblk; b++) {
                float dp = alive ? c->r * (float)WT_CTL + corr / (float)nblk : 0.0f;
                if (dp < 0.0f) dp = 0.0f;
                c->pos += dp;
                s->blk_inc[b] = (uint32_t)(dp * c->period * 256.0f);
            }
        }
        c->smp += (uint32_t)nblk * WT_CTL;
    }
}

void wt_seq_resume(wt_synth_t *s) { if (!s->seq.run) s->seq.run = 1; }

/* a real-time byte from the clock source: Clock, Start, Continue, Stop */
static void clk_msg(wt_synth_t *s, uint32_t st)
{
    wt_clk_t *c = &s->clk;
    if (st == 0xF8u) { c->pending++; return; }
    if (!s->p[P_CLK_SS]) return;                                    /* not following start / stop: the transport stays the player's */
    if (st == 0xFAu) {                                              /* Start: from the first step, the first tick after this is the downbeat */
        c->ticks = 0; c->pos = 0.0f; c->pending = 0; c->mark_ticks = 0; c->mark_smp = c->smp; c->started = 1; c->corr = 0.0f;
        if (c->r <= 0.0f) c->r = (float)s->p[P_BPM] * (24.0f / (60.0f * 44100.0f));
        wt_seq_play(s, 0); wt_seq_play(s, 1);
#if !WT_NODRUMS
        if (s->dr) { wt_drums_play(s, 0); wt_drums_play(s, 1); }
#endif
    } else if (st == 0xFBu) {                                       /* Continue */
        c->ticks = (uint32_t)(c->pos + 0.5f) + 1u; c->pending = 0; c->started = 1; c->mark_ticks = c->ticks; c->mark_smp = c->smp;
        wt_seq_resume(s);
#if !WT_NODRUMS
        if (s->dr) wt_drums_resume(s);
#endif
    } else if (st == 0xFCu) {                                       /* Stop */
        c->started = 0;
        wt_seq_play(s, 0);
#if !WT_NODRUMS
        if (s->dr) wt_drums_play(s, 0);
#endif
    }
}

/* ============================================================ pattern editing: double, halve, remove bars, loop a bar (a bar is 16 steps) */
int wt_pat_double(wt_pat_t *p)                 /* the length doubled (up to 64 steps), the notes copied into the new half; the new length, or 0 when it is already at the most */
{
    int len = p->len < 1 ? 1 : p->len > WT_NSTEP ? WT_NSTEP : p->len, nl, i;
    if (len >= WT_NSTEP) return 0;
    nl = len * 2 > WT_NSTEP ? WT_NSTEP : len * 2;
    for (i = len; i < nl; i++) p->step[i] = p->step[i - len];
    p->len = (uint8_t)nl;
    p->rsv[0] = p->rsv[1] = 0;                                    /* a loop of the old length would no longer fit */
    return nl;
}

int wt_pat_halve(wt_pat_t *p, int keep_second) /* half the length (at least 1 step): the first half stays, or the second half moves to the start; the new length */
{
    int len = p->len < 1 ? 1 : p->len > WT_NSTEP ? WT_NSTEP : p->len, h = len / 2, i;
    if (h < 1) h = 1;
    if (keep_second) for (i = 0; i < h; i++) p->step[i] = p->step[len - h + i];
    for (i = h; i < WT_NSTEP; i++) { wt_step_t *st = &p->step[i]; int k; for (k = 0; k < 4; k++) st->note[k] = 0; st->vel = 100; st->gate = 60; st->flags = 0; st->prob = 100; }
    p->len = (uint8_t)h;
    p->rsv[0] = p->rsv[1] = 0;
    return h;
}

int wt_pat_remove(wt_pat_t *p, int from_bar, int nbars)   /* take nbars bars out starting at from_bar (1 = the first); what follows moves up; the new length, or 0 if it would leave nothing */
{
    int len = p->len < 1 ? 1 : p->len > WT_NSTEP ? WT_NSTEP : p->len, s = (from_bar - 1) * 16, c = nbars * 16, i;
    if (from_bar < 1 || nbars < 1 || s >= len) return 0;
    if (c > len - s) c = len - s;
    if (len - c < 1) return 0;
    for (i = s; i + c < len; i++) p->step[i] = p->step[i + c];
    for (i = len - c; i < len; i++) { wt_step_t *st = &p->step[i]; int k; for (k = 0; k < 4; k++) st->note[k] = 0; st->vel = 100; st->gate = 60; st->flags = 0; st->prob = 100; }
    p->len = (uint8_t)(len - c);
    p->rsv[0] = p->rsv[1] = 0;
    return len - c;
}

int wt_pat_loop(wt_pat_t *p, int bar)          /* loop just this bar (1..4) of the pattern, or all of it (0); 1 if the bar exists */
{
    int len = p->len < 1 ? 1 : p->len > WT_NSTEP ? WT_NSTEP : p->len, s;
    if (bar <= 0) { p->rsv[0] = p->rsv[1] = 0; return 1; }
    s = (bar - 1) * 16;
    if (s >= len) return 0;
    p->rsv[0] = (uint8_t)s; p->rsv[1] = (uint8_t)(len - s < 16 ? len - s : 16);
    return 1;
}
int wt_pat_loop_bar(const wt_pat_t *p)         /* the bar being looped (1..4), 0 = all */
{
    return p->rsv[1] ? p->rsv[0] / 16 + 1 : 0;
}
