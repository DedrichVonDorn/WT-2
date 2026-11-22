/* SPDX-License-Identifier: GPL-3.0-only */
/* rc12: the audio side's view of a parameter lock while its step sounds (wt_app.c, and tests/ui_host.c's stand-in).
 * The sequencer puts a step's locks on as the step starts and puts the values they replaced back as the next one fires
 * (core/wt_seq.c locks_apply / locks_restore). A knob turned, or a patch loaded, in between would be undone by that
 * restore, so a parameter a lock holds keeps the lock until the step ends and the new value becomes what it returns to.
 * Patterns without locks never have a lock on, so this is exactly wt_synth_set_param for them. */
#ifndef WT_SEQ_LIVE_H
#define WT_SEQ_LIVE_H
static void wt_set_param_live(wt_synth_t *s, int id, int v)
{
    wt_seq_t *q = &s->seq;
    int k;
    for (k = 0; k < q->nlk; k++)
        if (q->lk_par[k] == id) {
#if WT_NODRUMS
            if (wt_xmix_which(id) >= 0) v = wt_xm_pack(v, wt_xm_dry(q->lk_base[k]));      /* rc32: v is a knob; the mix the lock will put back stays */
#endif
            q->lk_base[k] = (int16_t)v; return;
        }
#if WT_NODRUMS
    wt_synth_set_param_knob(s, id, v);                 /* rc32: the three words (SYN_DRIVE, FX_DRIVE, FX_COMP) keep their mix when a knob is turned */
#else
    wt_synth_set_param(s, id, v);
#endif
}
#if WT_NODRUMS
/* rc32: the Mix of one of the three words (which: WT_XMIX_*, dry: 0..100 % of the dry sound), as above with a lock on the word: the lock puts the new mix back with the rest */
static void wt_set_xmix_live(wt_synth_t *s, int which, int dry)
{
    wt_seq_t *q = &s->seq;
    int k, id = wt_xmix_pid(which);
    if (id < 0) return;
    for (k = 0; k < q->nlk; k++)
        if (q->lk_par[k] == id) { q->lk_base[k] = (int16_t)wt_xm_pack(wt_xm_knob(q->lk_base[k]), dry); wt_synth_set_param(s, id, wt_xm_pack(wt_xm_knob(s->p[id]), dry)); return; }
    wt_synth_set_param(s, id, wt_xm_pack(wt_xm_knob(s->p[id]), dry));
}
#endif
static void wt_locks_rebase(wt_synth_t *s)      /* after a patch change: the locked parameters return to the new patch's values */
{
    wt_seq_t *q = &s->seq;
    int k;
    for (k = 0; k < q->nlk; k++) q->lk_base[k] = s->p[q->lk_par[k]];
}
#endif
