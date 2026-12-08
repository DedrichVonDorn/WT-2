/* SPDX-License-Identifier: GPL-3.0-only
 * rc8: real integer WT_DEVICE core, not editor DSP. Golden hashes captured before F2 existed.
 * --bench prints Mac host CPU time of this device code path, NOT FM-1 hardware utilisation. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "wt_core.h"
#include "wt_patch.h"
#include "wt_data.h"
static wt_synth_t s;
static wt_table_t tables[3];
static int16_t memory[3][31*1152];
static int checks, fails;
#define CHECK(x, ...) do { checks++; if (!(x)) { fails++; printf("FAIL: " __VA_ARGS__); puts(""); } } while (0)
static unsigned hash_audio(int frames, long long *energy) {
    int16_t out[512]; unsigned hash=2166136261u; *energy=0;
    for(int t=0;t<frames;t+=256) {
        wt_synth_render(&s,out,256);
        for(int i=0;i<512;i++) { hash=(hash^(unsigned short)out[i])*16777619u; *energy+=(long long)out[i]*out[i]; }
    }
    return hash;
}
static void base(void) {
    int16_t v[P_COUNT]; wt_synth_init(&s); wt_patch_values("init",v);
    for(int i=0;i<P_COUNT;i++) wt_synth_set_param(&s,i,v[i]);
    for(int i=0;i<3;i++) wt_synth_set_table(&s,i,&tables[i]);
    wt_synth_set_param(&s,P_FX_RVSEND,0);wt_synth_set_param(&s,P_FX_DLSEND,0);
    wt_synth_set_param(&s,P_CH_MIX,0);wt_synth_set_param(&s,P_SYN_DIST,0);
    wt_synth_set_param(&s,P_CPUMODE,0);
}
static int source_id(int source) { return source==0?P_OSC(0,O_FLT):source==1?P_OSC(1,O_FLT):source==2?P_SUB_FLT:P_NOI_FLT; }
static void isolate(int source,int route,int mode,int dest) {
    base();
    wt_synth_set_param(&s,P_OSC(0,O_ON),source==0);wt_synth_set_param(&s,P_OSC(1,O_ON),source==1);
    wt_synth_set_param(&s,P_SUB_ON,source==2);wt_synth_set_param(&s,P_NOI_ON,source>=3);
    wt_synth_set_param(&s,P_NOI_SMP,source==4?1:0); wt_synth_set_param(&s,P_NOI_LEVEL,source==4?0:400);
    wt_sample_t sample={"TEST",wt_fac_frames_0,WT_N,0};wt_synth_set_sample(&s,0,&sample);
    wt_synth_set_param(&s,P_NOI_SMP_LEVEL,400);wt_synth_set_param(&s,P_NOI_SMP_LOOP,1);
    wt_synth_set_param(&s,source_id(source),route);
    wt_synth_set_param(&s,P_F_TYPE,2);wt_synth_set_param(&s,P_F_CUTOFF,500);wt_synth_set_param(&s,P_F_RESO,200);
    wt_f2_edit(s.p,F2_TYPE,mode);wt_f2_edit(s.p,F2_F1OUT,dest);
    wt_f2_edit(s.p,F2_CUTOFF,650);wt_f2_edit(s.p,F2_RESO,300);
}
static unsigned scene(int source,int route,int mode,int dest,long long *energy) {
    isolate(source,route,mode,dest);wt_synth_note_on(&s,60,100); return hash_audio(8192,energy);
}
static unsigned equivalent(int mode,int which,int key,int env,int drive,int mix) {
    base();
    wt_synth_set_param(&s,P_OSC(0,O_UNI),1);wt_synth_set_param(&s,P_OSC(1,O_ON),0);
    wt_synth_set_param(&s,P_SUB_ON,0);wt_synth_set_param(&s,P_NOI_ON,0);
    wt_synth_set_param(&s,P_OSC(0,O_FLT),which?2:1);
    wt_synth_set_param(&s,P_ENV(1,E_ATK),0);wt_synth_set_param(&s,P_ENV(1,E_SUS),1000);
    wt_synth_set_param(&s,P_F_TYPE,which?0:mode);wt_synth_set_param(&s,P_F_CUTOFF,650);
    wt_synth_set_param(&s,P_F_RESO,300);wt_synth_set_param(&s,P_F_DRIVE,drive);
    wt_synth_set_param(&s,P_F_KEYTRK,key);wt_synth_set_param(&s,P_F_MIX,mix);
    wt_synth_set_param(&s,P_MX(0,0),S_ENV2);wt_synth_set_param(&s,P_MX(0,1),D_CUTOFF);wt_synth_set_param(&s,P_MX(0,2),which?0:env);
    wt_f2_edit(s.p,F2_TYPE,which?mode:0);wt_f2_edit(s.p,F2_CUTOFF,650);wt_f2_edit(s.p,F2_RESO,300);
    wt_f2_edit(s.p,F2_DRIVE,drive);wt_f2_edit(s.p,F2_KEYTRK,key);wt_f2_edit(s.p,F2_MIX,mix);wt_f2_edit(s.p,F2_ENV,which?env:0);
    long long energy; wt_synth_note_on(&s,72,110);return hash_audio(8192,&energy);
}
static void golden(void) {
    FILE *f=fopen("tests/f2_golden.txt","r"); CHECK(f!=0,"open pre-F2 goldens");if(!f)return;
    for(int p=0;p<WT_NPATCHES;p++) {
        int16_t v[P_COUNT],out[512];unsigned hash=2166136261u,expected=0;char name[64];
        wt_synth_init(&s);wt_patch_values(wt_patch_names[p],v);
        for(int i=0;i<P_COUNT;i++)wt_synth_set_param(&s,i,v[i]);
        for(int i=0;i<3;i++)wt_synth_set_table(&s,i,&tables[i]);
        wt_synth_note_on(&s,48,95);wt_synth_note_on(&s,55,100);wt_synth_note_on(&s,60,105);wt_synth_note_on(&s,64,110);
        for(int t=0;t<88200;t+=256){if(t==44032)wt_synth_all_off(&s);wt_synth_render(&s,out,256);for(int i=0;i<512;i++)hash=(hash^(unsigned short)out[i])*16777619u;}
        CHECK(fscanf(f,"%63s %u",name,&expected)==2 && !strcmp(name,wt_patch_names[p]) && expected==hash,"legacy %s bit identity: %u != %u",wt_patch_names[p],hash,expected);
    }
    fclose(f);
}
static int run_other(void (*job)(uint32_t),uint32_t arg) { job(arg);return 1; }
static int wait_other(void) { return 0; }
static unsigned poly_scene(int mode,int parallel) {
    isolate(0,3,mode,2); wt_f2_edit(s.p,F2_DRIVE,500);wt_f2_edit(s.p,F2_ENV,400);
    for(int n=0;n<8;n++)wt_synth_note_on(&s,48+n*3,110);
    wt_par_run=parallel?run_other:0;wt_par_wait=parallel?wait_other:0;
    long long energy;unsigned h=hash_audio(8192,&energy);wt_par_run=0;wt_par_wait=0;return h;
}
static void bench(void) {
    for(int mode=0;mode<=6;mode+=2) {
        double total=0;unsigned hash=0;
        for(int rep=0;rep<4;rep++) {
            isolate(0,1,mode,mode?1:0);
            wt_synth_set_param(&s,P_OSC(0,O_UNI),1);
            for(int i=0;i<8;i++)wt_synth_note_on(&s,48+i*3,100);
            long long energy;clock_t t=clock();hash=hash*16777619u^hash_audio(88200,&energy);total+=(double)(clock()-t)/CLOCKS_PER_SEC;
        }
        printf("F2 mode %d, F1 LP24, 8 voices, one oscillator: HOST device-path %.3f%% realtime (%08x)\n",mode,total/8.01*100,hash);
    }
    printf("device-path sizeof synth %zu voice %zu F2 state %zu; target RAM comes from linker, not this host ABI\n",sizeof s,sizeof(wt_voice_t),sizeof(wt_filter2_t));
}
int main(int argc,char **argv) {
    const int16_t *fr[3]={wt_fac_frames_0,wt_fac_frames_1,wt_fac_frames_2};
    for(int i=0;i<3;i++)wt_table_build_levels(&tables[i],"GOLDEN",fr[i],wt_fac_nint[i],wt_fac_nsrc[i],wt_fac_expand[i],1,memory[i],31*1152);
    if(argc>1 && !strcmp(argv[1],"--bench")){bench();return 0;}
    golden();
    int16_t p[P_COUNT],original[P_COUNT];wt_patch_values("init",p);memcpy(original,p,sizeof p);
    CHECK(P_COUNT==(WT_NODRUMS ? 208 : 206) && P_F2_CFG==196 && P_F2_CFG+6==202 && P_FDR7==203,"unchanged patch layout / spare slots");
    CHECK(wt_f2_get(p,F2_TYPE)==0 && wt_f2_get(p,F2_F1OUT)==0,"untagged default bypass/out");
    p[P_F2_CFG+1]=32767;CHECK(wt_f2_get(p,F2_CUTOFF)==1000,"old fader assignment data ignored");
    wt_f2_edit(p,F2_RESO,9999);CHECK(wt_f2_get(p,F2_RESO)==1000 && wt_f2_get(p,F2_CUTOFF)==1000,"tagged init and clamp");
    wt_f2_edit(p,F2_ENV,-9999);CHECK(wt_f2_get(p,F2_ENV)==-1000,"signed ENV2 clamp");
    wt_f2_edit(p,F2_TYPE,99);wt_f2_edit(p,F2_F1OUT,99);CHECK(wt_f2_get(p,F2_TYPE)==6 && wt_f2_get(p,F2_F1OUT)==3,"packed modes/routes clamp independently");
    CHECK(p[P_FDR7]==original[P_FDR7],"reverb low cut spare not stolen");
    p[P_F2_CFG]=(int16_t)(WT_F2_TAG|7);CHECK(wt_f2_get(p,F2_TYPE)==0,"invalid tagged type safely bypassed");
    for(int src=0;src<5;src++) {
        long long e,muted;unsigned direct=scene(src,0,0,0,&e),dry2=scene(src,2,0,0,&e);
        CHECK(direct==dry2,"source %d F2 bypass is dry",src);
        CHECK(scene(src,0,2,3,&e)==direct,"source %d direct unaffected by either filter/mute",src);
        unsigned f1=scene(src,1,0,0,&e);
        CHECK(scene(src,1,2,0,&e)==f1,"source %d F1-only unchanged with F2 enabled",src);
        CHECK(scene(src,1,0,1,&e)==f1,"source %d serial bypass equals F1",src);
        CHECK(scene(src,1,2,1,&e)!=f1,"source %d serial F2 audible",src);
        scene(src,1,2,3,&muted);CHECK(muted==0,"source %d F1 neither mutes its output",src);
        unsigned f2=scene(src,2,2,0,&e);CHECK(e>0 && f2!=direct,"source %d F2-only audible and filtered",src);
        CHECK(scene(src,3,2,3,&e)==f2,"source %d BOTH still feeds F2 when F1 output muted",src);
        CHECK(scene(src,3,2,0,&e)!=f2,"source %d BOTH includes F1 output",src);
        CHECK(scene(src,1,2,2,&e)!=f1,"source %d F1 out + F2 parallel output",src);
    }
    for(int mode=0;mode<=6;mode++)for(int variant=0;variant<5;variant++) {
        int key=variant==1?700:0,env=variant==2?450:variant==3?-450:0,drive=variant==4?350:0,mix=variant==4?400:1000;
        CHECK(equivalent(mode,0,key,env,drive,mix)==equivalent(mode,1,key,env,drive,mix),"F2 mode %d variant %d matches existing F1 DSP including ENV2 Q30 conversion",mode,variant);
    }
    for(int mode=0;mode<=6;mode++)CHECK(poly_scene(mode,0)==poly_scene(mode,1),"F2 mode %d one/two-core scheduling bit identity",mode);
    isolate(0,2,2,0);wt_f2_edit(s.p,F2_MIX,0);wt_synth_note_on(&s,60,100);long long energy;unsigned dry=hash_audio(8192,&energy);
    CHECK(dry==scene(0,2,0,0,&energy),"mix zero bypass, same source");
    isolate(0,3,2,2);for(int n=0;n<8;n++)wt_synth_note_on(&s,48+3*n,120);
    for(int m=0;m<=6;m++){wt_f2_edit(s.p,F2_TYPE,m);wt_f2_edit(s.p,F2_RESO,1000);wt_f2_edit(s.p,F2_DRIVE,1000);hash_audio(4096,&energy);}
    wt_synth_all_off(&s);hash_audio(65536,&energy);
    CHECK(!s.nact,"all F2 voices release normally under extreme resonance/drive");
    printf("filter2 device-core: %d checks, %d failed\n",checks,fails);return fails?1:0;
}
