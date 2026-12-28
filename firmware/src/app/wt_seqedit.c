/* SPDX-License-Identifier: GPL-3.0-only
 * WT-2 FM-1 sequencer Generate / Sculpt / Undo. Firmware RAM only: the .wt2seq layout, the 208-parameter patch,
 * SysEx and the wasm core stay as they are. Every edit writes the existing pattern fields (notes, vel, gate, flags, length bits)
 * and keeps parameter locks, including trigless locks. */
#if WT_W2

enum { SE_RHY_BASS, SE_RHY_ACID, SE_RHY_OFF, SE_RHY_ARP, SE_RHY_EUC, SE_RHY_N };
enum { SE_MODE_ALL, SE_MODE_RHY, SE_MODE_PIT, SE_MODE_N };
enum { SE_SCOPE_ALL, SE_SCOPE_BAR, SE_SCOPE_RANGE, SE_SCOPE_N };
enum { SE_HIST = 2, SE_REDO = 1 };              /* compact undo/redo rings: JieLi RAM is 96 KiB */

typedef struct {
    wt_pat_t pat;
    uint8_t nlock;
    wt_lock_t lk[LK_PAT];
} se_snap_t;

static se_snap_t se_hist[SE_HIST], se_redo[SE_REDO], se_session;
static wt_step_t se_base_step[WT_NSTEP];        /* sculpt restore cache: steps only, locks stay live */
static uint8_t se_nhist, se_nredo, se_have_session, se_have_base, se_in_tools;
static uint8_t se_root, se_scale, se_rhy, se_oct, se_span, se_dens, se_mode;
static uint8_t se_scope, se_srhy, se_r0, se_r1, se_range_arm;
static uint8_t se_pin[8];                       /* 64 pin bits: temporary, not saved */
static uint8_t se_rm[64], se_nrm;               /* notes thinned, in removal order, for exact restore */
static uint8_t se_sl[64], se_nsl;               /* slides removed */
static uint8_t se_ac[64], se_nac;               /* accents removed */
static uint8_t se_notes_n, se_slide_n, se_sust_n, se_acc_n;     /* counts shown on the dials */
static uint32_t se_gest_t;
static int8_t se_gest;                          /* last sculpt/generate knob, -1 none */
static char se_msg[16];
static uint32_t se_msg_t;
static uint8_t se_chg[8];                       /* steps changed in the last edit, outlined for 1 s */
static uint32_t se_chg_t;
static int8_t se_prev_page = -1;

static const char *const SE_RHY_NAME[SE_RHY_N] = {"BASS", "ACID", "OFFBEAT", "ARP", "EUCLID"};
static const char *const SE_MODE_NAME[SE_MODE_N] = {"ALL", "RHYTHM", "PITCHES"};
static const char *const SE_SCOPE_NAME[SE_SCOPE_N] = {"ALL", "BAR", "RANGE"};
static const char *const SE_ROOT_NAME[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

static uint32_t se_rand(void)
{
    uint32_t x = synth.seq.rng ? synth.seq.rng : 0x2545F491u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    synth.seq.rng = x;
    return x;
}
static int se_len(void) { int L = cur_pat()->len; return L < 1 ? 1 : L > WT_NSTEP ? WT_NSTEP : L; }
static int se_pinned(int i) { return (se_pin[i >> 3] >> (i & 7)) & 1; }
static void se_pin_tog(int i) { if (i >= 0 && i < WT_NSTEP) se_pin[i >> 3] ^= (uint8_t)(1u << (i & 7)); }
static int se_in_scale(int n) { return se_scale <= 0 || wt_scale_snap(se_scale, se_root, n) == n; }
static int se_is_note(const wt_step_t *st) { return (st->flags & SF_ON) && st->note[0] && !(st->flags & SF_TIE); }
static int se_is_tie(const wt_step_t *st) { return (st->flags & (SF_ON | SF_TIE)) == (SF_ON | SF_TIE); }
static int se_is_rest(int i) { return (ui_px[synth.seq.cur % WT_NPAT].micro[i] & 1) != 0; }
static int se_nnotes_step(const wt_step_t *st) { int k, n = 0; for (k = 0; k < 4; k++) n += st->note[k] != 0; return n; }
static int se_step_len(const wt_step_t *st) { return ((st->flags >> 4) & 15) + 1; }
static void se_set_len(wt_step_t *st, int L) { L = L < 1 ? 1 : L > 16 ? 16 : L; st->flags = (uint8_t)((st->flags & 15) | ((L - 1) << 4)); }
static int se_trigless(int i)
{
    int p = synth.seq.cur % WT_NPAT, k;
    for (k = 0; k < ui_px[p].nlock; k++) if ((ui_lk[p][k].step & 63) == i && (ui_lk[p][k].step & WT_LOCK_TRIGLESS)) return 1;
    return 0;
}
static void se_mark_trigless(int i)
{
    int p = synth.seq.cur % WT_NPAT, k;
    for (k = 0; k < ui_px[p].nlock; k++) if ((ui_lk[p][k].step & 63) == i)
        lk_write(p, k, (ui_lk[p][k].step & 63) | WT_LOCK_TRIGLESS, ui_lk[p][k].param, ui_lk[p][k].value);
}
static void se_say(const char *s)
{
    int i = 0;
    while (s[i] && i < 15) { se_msg[i] = s[i]; i++; }
    se_msg[i] = 0; se_msg_t = fm1_ms ? fm1_ms : 1;
}
static void se_mark(int i) { if (i >= 0 && i < 64) se_chg[i >> 3] |= (uint8_t)(1u << (i & 7)); }
static int se_changed(int i) { return se_chg_t && fm1_ms - se_chg_t < 1000u && ((se_chg[i >> 3] >> (i & 7)) & 1); }

static void se_copy_snap(se_snap_t *d)
{
    int p = synth.seq.cur % WT_NPAT, i;
    d->pat = *cur_pat();
    d->nlock = (uint8_t)ui_px[p].nlock;
    for (i = 0; i < LK_PAT; i++) d->lk[i] = ui_lk[p][i];
}
static void se_copy_base_steps(void)
{
    int i;
    for (i = 0; i < WT_NSTEP; i++) se_base_step[i] = cur_pat()->step[i];
}
static void se_apply_snap(const se_snap_t *s)
{
    int p = synth.seq.cur % WT_NPAT, i, n = s->nlock > LK_PAT ? LK_PAT : s->nlock;
    *cur_pat() = s->pat;
    lk_count_put(p, 0);
    for (i = 0; i < n; i++) lk_write(p, i, s->lk[i].step, s->lk[i].param, s->lk[i].value);
    lk_count_put(p, n);
    wq_put(WC_ALLOFF, 0, 0);
    wui.dirty = 1;
}
static void se_push(void)
{
    if (se_nhist == SE_HIST) {
        int i;
        for (i = 1; i < SE_HIST; i++) se_hist[i - 1] = se_hist[i];
        se_nhist = SE_HIST - 1;
    }
    se_copy_snap(&se_hist[se_nhist++]);
    se_nredo = 0;
}
static void se_begin(int gest)
{
    uint32_t now = fm1_ms ? fm1_ms : 1;
    if (gest >= 0 && se_gest == gest && se_gest_t && now - se_gest_t < 600u) { se_gest_t = now; return; }
    se_push();
    se_gest = (int8_t)gest; se_gest_t = now;
    if (gest < 0) { se_have_base = 0; se_nrm = se_nsl = se_nac = 0; }     /* a generate or a manual edit ends the sculpt cache */
    { int i; for (i = 0; i < 8; i++) se_chg[i] = 0; }
}
static void se_end_edit(void)
{
    se_chg_t = fm1_ms ? fm1_ms : 1;
    wui.dirty = 1;
}
static void se_drop_unused(void) { if (se_nhist) se_nhist--; }

static void se_scope_range(int *lo, int *n)
{
    int L = se_len(), bar = wt_pat_loop_bar(cur_pat());
    if (se_scope == SE_SCOPE_BAR) {
        *lo = (wui.sp * 16);
        if (*lo >= L) *lo = (L - 1) / 16 * 16;
        *n = L - *lo; if (*n > 16) *n = 16;
        return;
    }
    if (se_scope == SE_SCOPE_RANGE) {
        int a = se_r0, b = se_r1;
        if (a > b) { int t = a; a = b; b = t; }
        if (a < 0) a = 0;
        if (b >= L) b = L - 1;
        *lo = a; *n = b - a + 1;
        return;
    }
    if (bar) { *lo = cur_pat()->rsv[0]; *n = cur_pat()->rsv[1]; if (*lo + *n > L) *n = L - *lo; return; }
    *lo = 0; *n = L;
}
static int se_in_scope(int i, int lo, int n) { return i >= lo && i < lo + n; }

static int se_count_notes(void)
{
    int i, n = 0, L = se_len();
    for (i = 0; i < L; i++) if (se_is_note(&cur_pat()->step[i])) n++;
    return n;
}
static int se_count_slides(void)
{
    int i, n = 0, L = se_len();
    for (i = 0; i < L; i++) if (se_is_note(&cur_pat()->step[i]) && (cur_pat()->step[i].flags & SF_SLIDE)) n++;
    return n;
}
static int se_count_acc(void)
{
    int i, n = 0, L = se_len();
    for (i = 0; i < L; i++) if (se_is_note(&cur_pat()->step[i]) && (cur_pat()->step[i].flags & SF_ACCENT)) n++;
    return n;
}
static int se_count_sust(void)
{
    int i, n = 0, L = se_len();
    for (i = 0; i < L; i++) if (se_is_note(&cur_pat()->step[i]) && se_step_len(&cur_pat()->step[i]) > 1) n += se_step_len(&cur_pat()->step[i]) - 1;
    for (i = 0; i < L; i++) if (se_is_tie(&cur_pat()->step[i])) n++;
    return n;
}
static void se_refresh_counts(void)
{
    se_notes_n = (uint8_t)se_count_notes();
    se_slide_n = (uint8_t)se_count_slides();
    se_sust_n = (uint8_t)se_count_sust();
    se_acc_n = (uint8_t)se_count_acc();
}

static void se_defaults(void)
{
    se_root = (uint8_t)(ui_p[P_ROOT] < 0 ? 0 : ui_p[P_ROOT] > 11 ? 11 : ui_p[P_ROOT]);
    se_scale = (uint8_t)(ui_p[P_SCALE] > 0 ? ui_p[P_SCALE] : 2);     /* C MINOR when the global scale is off; global is not changed */
    se_rhy = SE_RHY_BASS; se_oct = 2; se_span = 2; se_dens = 8; se_mode = SE_MODE_ALL;
    se_scope = SE_SCOPE_ALL; se_srhy = SE_RHY_BASS; se_r0 = 0; se_r1 = 15; se_range_arm = 0;
}

static void se_capture_session(void)
{
    se_copy_snap(&se_session);
    se_have_session = 1;
    se_copy_base_steps();
    se_have_base = 1;
    se_nrm = se_nsl = se_nac = 0;
    se_refresh_counts();
}

static int se_on_tools(int pg)
{
    const char *t;
    if (pg < 0 || pg >= NPAGE) return 0;
    t = PAGES[pg].title;
    return (t[0] == 'S' && t[1] == 'C' && t[2] == 'U') || (t[0] == 'G' && t[1] == 'E' && t[2] == 'N' && t[3] == 'E');
}
static void se_page_watch(void)
{
    int now = wui.page, tools = se_on_tools(now), was = se_on_tools(se_prev_page);
    if (tools && !was) se_capture_session();
    se_in_tools = (uint8_t)tools;
    se_prev_page = (int8_t)now;
    if (se_gest >= 0 && fm1_ms - se_gest_t >= 600u) se_gest = -1;
    if (se_msg_t && fm1_ms - se_msg_t > 1200u) se_msg_t = 0;
    if (se_chg_t && fm1_ms - se_chg_t > 1000u) { se_chg_t = 0; wui.dirty = 1; }
}

static int se_undo(void)
{
    if (!se_nhist) { se_say("NOTHING TO UNDO"); return 0; }
    if (se_nredo < SE_REDO) se_copy_snap(&se_redo[se_nredo++]);
    else se_copy_snap(&se_redo[SE_REDO - 1]);
    se_apply_snap(&se_hist[--se_nhist]);
    se_have_base = 0; se_nrm = se_nsl = se_nac = 0; se_gest = -1;
    se_refresh_counts(); se_say("UNDO");
    return 1;
}
static int se_redo_one(void)
{
    uint8_t n;
    if (!se_nredo) { se_say("NOTHING TO REDO"); return 0; }
    n = se_nredo;
    if (se_nhist == SE_HIST) {
        int i;
        for (i = 1; i < SE_HIST; i++) se_hist[i - 1] = se_hist[i];
        se_nhist = SE_HIST - 1;
    }
    se_copy_snap(&se_hist[se_nhist++]);          /* keep redo: this is not a new edit */
    se_nredo = (uint8_t)(n - 1);
    se_apply_snap(&se_redo[se_nredo]);
    se_have_base = 0; se_refresh_counts(); se_say("REDO");
    return 1;
}
static int se_revert(void)
{
    if (!se_have_session) { se_say("NO SNAPSHOT"); return 0; }
    se_begin(-1);
    se_apply_snap(&se_session);
    se_copy_base_steps(); se_have_base = 1;
    se_nrm = se_nsl = se_nac = 0;
    se_refresh_counts(); se_say("REVERT");
    return 1;
}
static void se_capture(void)
{
    se_capture_session();
    se_say("CAPTURE");
}

/* ---- generation ---- */
static int se_euclid(int i, int hits, int L)
{
    if (hits <= 0) return 0;
    if (hits >= L) return 1;
    return ((i * hits) % L) < hits;
}
static int se_rhy_weight(int rhy, int step, int lo, int n, int hits)
{
    int p = (step - lo) & 15, i = step - lo;
    if (rhy == SE_RHY_EUC) return se_euclid(i, hits, n) ? 100 : 0;
    if (rhy == SE_RHY_OFF) return (p == 2 || p == 6 || p == 10 || p == 14) ? 100 : (p == 0 ? 25 : 12);
    if (rhy == SE_RHY_ACID) {
        if (p == 0) return 100;
        if (p == 3 || p == 6 || p == 7 || p == 10 || p == 11 || p == 14) return 78;
        if (p == 2 || p == 4 || p == 8) return 40;
        return 18;
    }
    if (rhy == SE_RHY_ARP) return (p & 1) ? 48 : 86;
    /* BASS: quarters, then offbeat eighths, then sixteenths */
    if (p == 0 || p == 4 || p == 8 || p == 12) return 100;
    if (p == 2 || p == 6 || p == 10 || p == 14) return 55;
    return 16;
}
static int se_strong(int step) { int p = step & 15; return p == 0 || p == 4 || p == 8 || p == 12; }

static int se_pool(uint8_t *pool, int max)
{
    int lo = 12 * (se_oct + 1) + se_root, hi = lo + 12 * se_span, n, np = 0;
    if (lo < 1) lo = 1;
    if (hi > 127) hi = 127;
    for (n = lo; n <= hi && np < max; n++) if (se_in_scale(n)) pool[np++] = (uint8_t)n;
    if (!np) { pool[0] = (uint8_t)(lo < 1 ? 1 : lo > 127 ? 127 : lo); np = 1; }
    return np;
}
static int se_near_deg(const uint8_t *pool, int np, int note, int deg)
{
    int i, best = 0, bd = 999, want;
    int at = 0;
    for (i = 0; i < np; i++) if (pool[i] == note) { at = i; break; }
    want = at + deg;
    if (want < 0) want = 0;
    if (want >= np) want = np - 1;
    (void)best; (void)bd;
    return pool[want];
}
static int se_root_note(const uint8_t *pool, int np)
{
    int i, want = 12 * (se_oct + 1) + se_root;
    for (i = 0; i < np; i++) if ((pool[i] % 12) == se_root) return pool[i];
    for (i = 0; i < np; i++) if (pool[i] >= want) return pool[i];
    return pool[0];
}

static void se_clear_step_keep_locks(int i)
{
    wt_step_t *st = &cur_pat()->step[i];
    int k, had = lk_on_step(synth.seq.cur % WT_NPAT, i);
    for (k = 0; k < 4; k++) st->note[k] = 0;
    st->flags = 0; st->vel = 100; st->gate = 60; st->prob = 100;
    if (had) se_mark_trigless(i);
    se_mark(i);
}

static int se_pick_steps(int *out, int want, int lo, int n, int rhy)
{
    int i, got = 0, hits = want, guard;
    uint8_t used[64];
    for (i = 0; i < 64; i++) used[i] = 0;
    if (want > n) want = n;
    if (rhy == SE_RHY_EUC) {
        int rot = n ? (int)(se_rand() % (uint32_t)n) : 0;
        for (i = 0; i < n && got < want; i++) {
            int s = lo + ((i + rot) % n);
            if (se_euclid(i, hits, n) && !se_pinned(s) && !se_is_rest(s) && !se_trigless(s)) { out[got++] = s; used[s] = 1; }
        }
    }
    for (guard = 0; got < want && guard < 256; guard++) {
        int best = -1, bw = -1;
        for (i = 0; i < n; i++) {
            int s = lo + i, w;
            if (used[s] || se_pinned(s) || se_is_rest(s) || se_trigless(s)) continue;
            w = se_rhy_weight(rhy, s, lo, n, hits) + (int)(se_rand() % 7u);
            if (w > bw) { bw = w; best = s; }
        }
        if (best < 0) break;
        used[best] = 1; out[got++] = best;
    }
    /* sort */
    for (i = 1; i < got; i++) {
        int v = out[i], j = i;
        while (j && out[j - 1] > v) { out[j] = out[j - 1]; j--; }
        out[j] = v;
    }
    return got;
}

static void se_write_note(int i, int note, int strong)
{
    wt_step_t *st = &cur_pat()->step[i];
    int k;
    for (k = 1; k < 4; k++) st->note[k] = 0;
    st->note[0] = (uint8_t)(note < 1 ? 1 : note > 127 ? 127 : note);
    st->flags = SF_ON;
    st->vel = (uint8_t)(strong ? 100 + (int)(se_rand() % 11u) : 78 + (int)(se_rand() % 15u));
    st->gate = (uint8_t)(50 + (int)(se_rand() % 21u));
    st->prob = 100;
    if (strong && (i & 15) == 0) { st->flags |= SF_ACCENT; if (st->vel < 110) st->vel = 110; }
    se_mark(i);
}

static void se_generate(void)
{
    wt_pat_t *p = cur_pat();
    uint8_t pool[40], oldp[64], oldn = 0;
    int lo, n, want, pick[64], npick, i, pooln, prev, empty = 1, mode = se_mode;
    se_begin(-1);
    se_scope_range(&lo, &n);
    for (i = 0; i < se_len(); i++) if (se_is_note(&p->step[i])) empty = 0;
    if (empty) mode = SE_MODE_ALL;
    pooln = se_pool(pool, 40);
    want = (se_dens * n + 8) / 16;
    if (want < 1 && se_dens) want = 1;
    if (want > n) want = n;

    if (mode == SE_MODE_PIT) {
        prev = se_root_note(pool, pooln);
        for (i = lo; i < lo + n; i++) {
            if (!se_in_scope(i, lo, n) || se_pinned(i) || !se_is_note(&p->step[i])) continue;
            {   int jump = (int)(se_rand() % 100u), d = 0, nn;
                if (jump < 35) d = 0;
                else if (jump < 80) d = (se_rand() & 1u) ? 1 : -1;
                else if (jump < 95) d = (se_rand() & 1u) ? 2 : -2;
                else d = (int)(se_rand() % 5u) - 2;
                nn = se_near_deg(pool, pooln, prev, d);
                if (se_strong(i) && (se_rand() % 100u) < 40u) nn = se_root_note(pool, pooln);
                p->step[i].note[0] = (uint8_t)nn; prev = nn; se_mark(i);
            }
        }
        se_end_edit(); se_refresh_counts(); se_say("PITCHES");
        return;
    }

    if (mode == SE_MODE_RHY) {
        for (i = lo; i < lo + n; i++) if (se_is_note(&p->step[i]) && oldn < 64) oldp[oldn++] = p->step[i].note[0];
    }
    npick = se_pick_steps(pick, want, lo, n, se_rhy);
    for (i = lo; i < lo + n; i++) {
        if (se_pinned(i) || se_is_rest(i)) continue;
        if (se_is_note(&p->step[i]) || se_is_tie(&p->step[i]) || p->step[i].flags) se_clear_step_keep_locks(i);
    }
    prev = se_root_note(pool, pooln);
    for (i = 0; i < npick; i++) {
        int s = pick[i], nn, strong = se_strong(s);
        if (mode == SE_MODE_RHY && oldn) nn = oldp[i % oldn];
        else if (i == 0) nn = prev;
        else {
            int jump = (int)(se_rand() % 100u), d = 0;
            if (jump < 40) d = 0;
            else if (jump < 82) d = (se_rand() & 1u) ? 1 : -1;
            else if (jump < 94) d = (se_rand() & 1u) ? 2 : -2;
            else d = (int)(se_rand() % 7u) - 3;
            nn = se_near_deg(pool, pooln, prev, d);
            if (strong && (se_rand() % 100u) < 35u) {
                int fifth = se_near_deg(pool, pooln, se_root_note(pool, pooln), 4);
                nn = (se_rand() & 1u) ? se_root_note(pool, pooln) : fifth;
            }
        }
        se_write_note(s, nn, strong);
        prev = nn;
        if (se_rhy == SE_RHY_ACID && i + 1 < npick && pick[i + 1] == s + 1 && (se_rand() % 100u) < 28u)
            p->step[s].flags |= SF_SLIDE;
        /* sometimes reuse a short motif: copy pitch from two notes earlier */
        if (mode != SE_MODE_RHY && i >= 4 && (s - lo) >= n / 2 && (se_rand() % 100u) < 18u)
            p->step[s].note[0] = p->step[pick[i - 4]].note[0];
    }
    se_end_edit(); se_refresh_counts(); se_say("ROLL");
}

/* ---- sculpt: notes ---- */
static int se_weak_score(int i)
{
    const wt_step_t *st = &cur_pat()->step[i];
    int p = i & 15, s = 0;
    if (p == 0) s += 80;
    else if (p == 4 || p == 8 || p == 12) s += 60;
    else if (p == 2 || p == 6 || p == 10 || p == 14) s += 30;
    if (st->flags & SF_ACCENT) s += 50;
    if (i == 0) s += 40;
    return s;
}
static int se_thin_one(int lo, int n)
{
    int i, best = -1, bs = 999, L = se_len();
    wt_pat_t *p = cur_pat();
    for (i = lo; i < lo + n; i++) {
        int sc;
        if (!se_is_note(&p->step[i]) || se_pinned(i)) continue;
        sc = se_weak_score(i);
        if (sc < bs || (sc == bs && i > best)) { bs = sc; best = i; }
    }
    if (best < 0) return 0;
    if (se_nrm < 64) se_rm[se_nrm++] = (uint8_t)best;
    if (best > 0 && (p->step[best - 1].flags & SF_SLIDE)) p->step[best - 1].flags = (uint8_t)(p->step[best - 1].flags & ~SF_SLIDE);
    se_clear_step_keep_locks(best);
    for (i = best + 1; i < L && se_is_tie(&p->step[i]); i++) se_clear_step_keep_locks(i);
    return 1;
}
static int se_restore_one(void)
{
    int i;
    if (!se_nrm) return 0;
    i = se_rm[--se_nrm];
    cur_pat()->step[i] = se_base_step[i];
    se_mark(i);
    return 1;
}
static int se_add_one(int lo, int n)
{
    uint8_t pool[40];
    int i, best = -1, bw = -1, pooln, note, prev = 0;
    wt_pat_t *p = cur_pat();
    if (se_restore_one()) return 1;
    pooln = se_pool(pool, 40);
    for (i = lo; i < lo + n; i++) {
        int w;
        if (se_pinned(i) || se_is_rest(i) || se_trigless(i) || se_is_note(&p->step[i]) || se_is_tie(&p->step[i])) continue;
        if (step_covered(i)) continue;
        w = se_rhy_weight(se_srhy, i, lo, n, se_dens);
        if (w > bw) { bw = w; best = i; }
    }
    if (best < 0) return 0;
    for (i = best - 1; i >= lo; i--) if (se_is_note(&p->step[i])) { prev = p->step[i].note[0]; break; }
    note = prev ? se_near_deg(pool, pooln, prev, (se_rand() & 1u) ? 1 : 0) : se_root_note(pool, pooln);
    se_write_note(best, note, se_strong(best));
    return 1;
}
static void se_notes(int dir, int cnt)
{
    int lo, n, k, ok = 0;
    se_begin(0);
    if (!se_have_base) { se_copy_base_steps(); se_have_base = 1; se_nrm = 0; }
    se_scope_range(&lo, &n);
    if (cnt > 2) cnt = 2;
    for (k = 0; k < cnt; k++) ok |= dir < 0 ? se_thin_one(lo, n) : se_add_one(lo, n);
    if (!ok) se_say("NO MORE STEPS");
    se_end_edit(); se_refresh_counts();
}

/* ---- sculpt: slides ---- */
static int se_slide_ok(int i, int lo, int n)
{
    wt_pat_t *p = cur_pat();
    int j = i + 1;
    if (j >= lo + n || j >= se_len()) return 0;
    if (!se_is_note(&p->step[i]) || !se_is_note(&p->step[j])) return 0;
    if (se_nnotes_step(&p->step[i]) != 1 || se_nnotes_step(&p->step[j]) != 1) return 0;
    if (se_step_len(&p->step[i]) != 1) return 0;
    if (p->step[i].note[0] == p->step[j].note[0]) return 0;
    if (se_pinned(i) || se_pinned(j)) return 0;
    return 1;
}
static void se_slides(int dir, int cnt)
{
    int lo, n, k, i, added = 0;
    wt_pat_t *p = cur_pat();
    se_begin(1);
    se_scope_range(&lo, &n);
    if (cnt > 2) cnt = 2;
    for (k = 0; k < cnt; k++) {
        if (dir > 0) {
            int best = -1, bd = 99;
            for (i = lo; i < lo + n; i++) {
                int d, a, b;
                if (!se_slide_ok(i, lo, n) || (p->step[i].flags & SF_SLIDE)) continue;
                a = p->step[i].note[0]; b = p->step[i + 1].note[0];
                d = a > b ? a - b : b - a;
                if (d >= 1 && d <= 7 && d < bd) { bd = d; best = i; }
            }
            if (best < 0) { se_say("NO MORE STEPS"); break; }
            p->step[best].flags |= SF_SLIDE; se_mark(best); added = 1;
        } else {
            int best = -1;
            if (se_nsl) { best = se_sl[--se_nsl]; p->step[best].flags |= SF_SLIDE; se_mark(best); added = 1; continue; }
            for (i = lo + n - 1; i >= lo; i--) if (se_is_note(&p->step[i]) && (p->step[i].flags & SF_SLIDE) && !se_pinned(i)) { best = i; break; }
            if (best < 0) { se_say("NO MORE STEPS"); break; }
            if (se_nsl < 64) se_sl[se_nsl++] = (uint8_t)best;
            p->step[best].flags = (uint8_t)(p->step[best].flags & ~SF_SLIDE); se_mark(best); added = 1;
        }
    }
    (void)added;
    se_end_edit(); se_refresh_counts();
}

/* ---- sculpt: sustain ---- */
static int se_can_extend(int i, int lo, int n)
{
    wt_pat_t *p = cur_pat();
    int L, nxt;
    if (!se_is_note(&p->step[i]) || se_pinned(i)) return 0;
    L = se_step_len(&p->step[i]);
    if (L >= 16 || L >= 4) return 0;            /* automatic edits prefer no more than 4 steps */
    nxt = i + L;
    if (nxt >= lo + n || nxt >= se_len()) return 0;
    if (se_pinned(nxt) || se_is_rest(nxt) || se_trigless(nxt)) return 0;
    if (se_is_note(&p->step[nxt]) || se_is_tie(&p->step[nxt])) return 0;
    return 1;
}
static void se_sustain(int dir, int cnt)
{
    int lo, n, k, i;
    wt_pat_t *p = cur_pat();
    se_begin(2);
    se_scope_range(&lo, &n);
    if (cnt > 2) cnt = 2;
    for (k = 0; k < cnt; k++) {
        if (dir > 0) {
            int best = -1, bl = 99;
            for (i = lo; i < lo + n; i++) if (se_can_extend(i, lo, n) && se_step_len(&p->step[i]) < bl) { bl = se_step_len(&p->step[i]); best = i; }
            if (best < 0) { se_say("NO MORE STEPS"); break; }
            se_set_len(&p->step[best], se_step_len(&p->step[best]) + 1); se_mark(best);
        } else {
            int best = -1, bl = 1;
            for (i = lo; i < lo + n; i++) {
                if (se_pinned(i)) continue;
                if (se_is_note(&p->step[i]) && se_step_len(&p->step[i]) > bl) { bl = se_step_len(&p->step[i]); best = i; }
            }
            if (best >= 0) { se_set_len(&p->step[best], bl - 1); se_mark(best); continue; }
            best = -1;
            for (i = lo + n - 1; i > lo; i--) if (se_is_tie(&p->step[i]) && !se_pinned(i)) { best = i; break; }
            if (best < 0) { se_say("NO MORE STEPS"); break; }
            se_clear_step_keep_locks(best);
        }
    }
    se_end_edit(); se_refresh_counts();
}

/* ---- sculpt: accents ---- */
static void se_accents(int dir, int cnt)
{
    int lo, n, k, i;
    wt_pat_t *p = cur_pat();
    se_begin(3);
    se_scope_range(&lo, &n);
    if (cnt > 2) cnt = 2;
    for (k = 0; k < cnt; k++) {
        if (dir > 0) {
            int best = -1, bs = -1;
            if (se_nac) {
                best = se_ac[--se_nac];
                p->step[best].flags |= SF_ACCENT; se_mark(best); continue;
            }
            for (i = lo; i < lo + n; i++) {
                int sc;
                if (!se_is_note(&p->step[i]) || (p->step[i].flags & SF_ACCENT) || se_pinned(i)) continue;
                sc = se_weak_score(i);
                if (sc > bs) { bs = sc; best = i; }
            }
            if (best < 0) { se_say("NO MORE STEPS"); break; }
            p->step[best].flags |= SF_ACCENT;
            if (p->step[best].vel < 110) p->step[best].vel = 110;
            se_mark(best);
        } else {
            int best = -1, bs = 999;
            for (i = lo; i < lo + n; i++) {
                int sc;
                if (!se_is_note(&p->step[i]) || !(p->step[i].flags & SF_ACCENT) || se_pinned(i)) continue;
                sc = se_weak_score(i);
                if (sc < bs) { bs = sc; best = i; }
            }
            if (best < 0) { se_say("NO MORE STEPS"); break; }
            if (se_nac < 64) se_ac[se_nac++] = (uint8_t)best;
            p->step[best].flags = (uint8_t)(p->step[best].flags & ~SF_ACCENT); se_mark(best);
        }
    }
    se_end_edit(); se_refresh_counts();
}

static void se_nudge(uint8_t *v, int d, int lo, int hi)
{
    int n = (int)*v + (d > 0 ? 1 : -1) * (int)(d > 0 ? d : -d);
    if (n < lo) n = lo;
    if (n > hi) n = hi;
    *v = (uint8_t)n;
    wui.dirty = 1;
}

static void se_gen_knob(int k, int32_t d)
{
    int sel = wui.sel_down || wui.seq_arm;
    if (sel) wui.seq_used = 1;
    if (!d) return;
    if (!sel) {
        if (k == 0) se_nudge(&se_root, (int)d, 0, 11);
        else if (k == 1) se_nudge(&se_scale, (int)d, 0, WT_NSCALES - 1);
        else if (k == 2) se_nudge(&se_rhy, (int)d, 0, SE_RHY_N - 1);
        else if (k == 3 && d > 0) se_generate();
    } else {
        if (k == 0) se_nudge(&se_oct, (int)d, 0, 5);
        else if (k == 1) se_nudge(&se_span, (int)d, 1, 3);
        else if (k == 2) se_nudge(&se_dens, (int)d, 1, 16);
        else if (k == 3) se_nudge(&se_mode, (int)d, 0, SE_MODE_N - 1);
    }
}
static void se_sculpt_knob(int k, int32_t d)
{
    int sel = wui.sel_down || wui.seq_arm, cnt = (int)(d > 0 ? d : -d), dir = d > 0 ? 1 : -1;
    if (sel) wui.seq_used = 1;
    if (!d) return;
    if (!sel) {
        if (k == 0) se_notes(dir, cnt);
        else if (k == 1) se_slides(dir, cnt);
        else if (k == 2) se_sustain(dir, cnt);
        else se_accents(dir, cnt);
    } else {
        if (k == 0) se_nudge(&se_scope, (int)d, 0, SE_SCOPE_N - 1);
        else if (k == 1) se_nudge(&se_srhy, (int)d, 0, SE_RHY_N - 1);
        else if (k == 2) {
            int sw = cur_pat()->swing + (d > 0 ? 1 : -1);
            if (sw < 50) sw = 50;
            if (sw > 75) sw = 75;
            cur_pat()->swing = (uint8_t)sw; wui.dirty = 1;
        } else {
            se_begin(4);
            seq_shift(dir);
            se_end_edit();
        }
    }
}

static void se_black(int slot)
{
    if (slot == 0) se_undo();
    else if (slot == 1) se_redo_one();
    else if (slot == 2) se_revert();
    else if (slot == 3) se_capture();
}
static void se_white(int slot, int sel)
{
    int i = wui.sp * 16 + slot;
    if (i >= se_len()) return;
    if (sel) {
        if (!se_range_arm) { se_r0 = (uint8_t)i; se_r1 = (uint8_t)i; se_range_arm = 1; se_scope = SE_SCOPE_RANGE; }
        else { se_r1 = (uint8_t)i; se_range_arm = 0; }
        wui.dirty = 1;
        return;
    }
    se_pin_tog(i);
    wui.dirty = 1;
}

static void se_init(void)
{
    se_nhist = se_nredo = 0; se_have_session = se_have_base = 0; se_gest = -1; se_prev_page = -1;
    se_defaults();
    { int i; for (i = 0; i < 8; i++) se_pin[i] = se_chg[i] = 0; }
}

#endif /* WT_W2 */
