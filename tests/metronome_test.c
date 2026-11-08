/* SPDX-License-Identifier: GPL-3.0-only */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wt_core.h"
static wt_synth_t s;
static int fail, checks;
#define CHECK(c, msg) do { checks++; if (!(c)) { puts("FAIL: " msg); fail++; } } while (0)
static int16_t buf[32];
static void block(void) { wt_synth_render(&s, buf, WT_CTL); }
static void init(void) {
    wt_synth_init(&s);
    for (int i=0;i<WT_NPAT;i++) wt_seq_clear(&s.seq.pat[i]);
    wt_synth_set_param(&s, P_BPM, 120);
    wt_metro_set(&s, 1, 100);
}
int main(void) {
    int start[8], n=0, prev=0, peak[8]={0}; long long energy=0;
    wt_global_init(); init(); wt_metro_set(&s,0,1); wt_seq_play(&s,1);
    for (int t=0;t<44100*3;t+=WT_CTL) {
        block(); int on=0, pk=0;
        for(int j=0;j<WT_CTL;j++) {int a=abs(buf[j*2]); if(a) on=1; if(a>pk)pk=a; CHECK(buf[2*j]==buf[2*j+1], "click not centred");}
        if(on && !prev && n<8) start[n++]=t;
        if(on && n) {if(pk>peak[n-1]) peak[n-1]=pk;energy+=pk;}
        prev=on;
    }
    CHECK(n==6, "not six beats in three seconds at 120 BPM");
    for(int i=1;i<n;i++) CHECK(abs(start[i]-i*22050)<=WT_CTL, "beat drift > one control block");
    CHECK(peak[0]>peak[1] && peak[4]>peak[3], "missing downbeat accent");
    CHECK(energy>0, "silent click");
    wt_metro_set(&s,0,0); for(int t=0;t<2048;t+=WT_CTL){block();for(int j=0;j<32;j++)CHECK(buf[j]==0,"off is not silent");}
    init(); wt_metro_set(&s,0,1); wt_metro_set(&s,1,0); wt_seq_play(&s,1); block();
    for(int j=0;j<32;j++) CHECK(buf[j]==0,"zero volume audible");
    init(); wt_seq_count_in(&s); /* count-in audible even with playback click disabled */
    for(int t=0;t<88200;t+=WT_CTL) {block(); CHECK(!s.seq.run && s.seq.pos==-1, "pattern fired during count-in");}
    block(); CHECK(s.seq.run && !s.metro.counting && s.seq.pos==0, "not starting on fifth beat");
    wt_seq_play(&s,0); CHECK(!s.metro.counting && !s.metro.left,"stop leaves a click");
    /* Extreme rates and swing must not change beat timing. */
    init(); s.seq.pat[0].rate=SR_32; s.seq.pat[0].swing=75; wt_metro_set(&s,0,1); wt_seq_play(&s,1);
    n=0;prev=0;
    for(int t=0;t<44100;t+=WT_CTL) {block();int on=0;for(int j=0;j<32;j++)on|=buf[j]!=0;if(on&&!prev)n++;prev=on;}
    CHECK(n==2,"step rate/swing changed beat count");
    /* External source without ticks holds both clocks; Start resets their downbeat. */
    init(); wt_synth_set_param(&s,P_CLK_SRC,2); wt_metro_set(&s,0,1); wt_seq_play(&s,1);
    for(int t=0;t<100;t++)block(); CHECK(s.metro.first && !s.metro.left,"click ignores external clock hold");
    s.clk.pending=1; block(); CHECK(!s.metro.first && s.metro.left,"external tick did not start click");
    printf("metronome: %d checks, %d failed\n",checks,fail); return fail!=0;
}
