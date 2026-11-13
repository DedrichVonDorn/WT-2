/* SPDX-License-Identifier: GPL-3.0-only */
#include <stdio.h>
#include <string.h>
#include "wt_core.h"
static wt_synth_t s;
static int notes[8], n, fail;
static void log_note(int kind,int note,int vel,int accent,uint32_t t) { (void)vel;(void)accent;(void)t;if(kind==1 && n<8)notes[n++]=note; }
int main(void) {
    int16_t out[32]; wt_pat_t original;
    wt_global_init(); wt_synth_init(&s); wt_seq_clear(&s.seq.pat[0]);
    wt_step_t *st=&s.seq.pat[0].step[0]; st->flags=SF_ON; st->note[0]=60;st->note[1]=64;st->note[2]=67;
    original=s.seq.pat[0]; wt_seq_log=log_note;
    wt_synth_set_param(&s,P_SCALE,1);wt_synth_set_param(&s,P_ROOT,0);wt_synth_set_param(&s,P_SCALE_SEQ,1);
    s.seq.pat[0].trans=27; wt_seq_play(&s,1);wt_synth_render(&s,out,16);
    if(n!=3 || notes[0]!=63 || notes[1]!=67 || notes[2]!=70) {puts("FAIL transpose quantisation/chord");fail++;}
    if(memcmp(original.step,s.seq.pat[0].step,sizeof original.step)) {puts("FAIL destructive transpose");fail++;}
    wt_seq_play(&s,0);s.seq.pat[0].trans=24;n=0;wt_seq_play(&s,1);wt_synth_render(&s,out,16);
    if(n!=3 || notes[0]!=60 || notes[1]!=64 || notes[2]!=67) {puts("FAIL reset transpose");fail++;}
    wt_seq_play(&s,0);s.seq.pat[0].trans=0;st->note[0]=1;st->note[1]=0;st->note[2]=0;n=0;
    wt_seq_play(&s,1);wt_synth_render(&s,out,16);
    if(n!=1 || notes[0]!=0){puts("FAIL MIDI low boundary / rest sentinel");fail++;}
    printf("transpose: 4 checks, %d failed\n",fail);return fail!=0;
}
