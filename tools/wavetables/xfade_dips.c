/* SPDX-License-Identifier: GPL-3.0-only
 * rc39 (card #2463 b, report A2): how much the 29 packed factory tables lose between their stored frames with the plain crossfade the
 * keyboard plays them with, and what re-packing them from spectral key frames (wt_smooth_frames: 6 or 4 key frames spread to 16) would
 * change. Prints per table: the worst crossfade dip (dB below the straight line between the two frames' loudness, at 1/4, 1/2, 3/4),
 * and for each re-pack the dip and how far its frames move from the formula frames (worst frame, dB of error against the frame).
 *   cc -O2 -std=gnu99 -ffp-contract=off -DWT_NODRUMS=1 -Icore -o xfade_dips tools/wavetables/xfade_dips.c core/wt_tables.c core/wt_build.c core/wt_pack.c -lm
 *   gen_factory2 DIR && xfade_dips DIR/frames.bin
 * Result on 2026-12-08: every table's worst dip is under 2 dB (most under 0.3 dB): the frames are close formula steps, unlike the
 * 18.7 dB holes rc22 measured on FOLD-SINE. A re-pack removes at most about 1 dB of dip and replaces 10 of each table's 16 frames with
 * different sounds (error -0.0 to -42 dB), so rc39 keeps the factory tables as they are. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wt_core.h"
#define N WT_N
static double rms(const int16_t *x){double e=0;for(int i=0;i<N;i++)e+=(double)x[i]*x[i];return sqrt(e/N);}
static double worst_dip(const int16_t *fr,int nf,int *at){double w=0;for(int f=0;f+1<nf;f++){const int16_t*a=fr+f*N,*b=fr+(f+1)*N;double ra=rms(a),rb=rms(b);for(int k=1;k<4;k++){double t=k/4.0,e=0;for(int i=0;i<N;i++){double m=a[i]+t*(b[i]-a[i]);e+=m*m;}double r=sqrt(e/N),want=ra+t*(rb-ra);double d=20*log10(want/(r+1e-9));if(d>w){w=d;*at=f;}}}return w;}
static double dev(const int16_t *a,const int16_t *b,int nf){double w=0;for(int f=0;f<nf;f++){double e=0,s=0;for(int i=0;i<N;i++){double d=a[f*N+i]-b[f*N+i];e+=d*d;s+=(double)a[f*N+i]*a[f*N+i];}double r=10*log10((e+1e-9)/(s+1e-9));if(r>w||f==0)w=f?fmax(w,r):r;}return w;}
int main(int c, char **v){FILE*f=fopen(v[1],"rb");static int16_t fr[29*16*N],key[16*N],sm[16*N];fread(fr,2,29*16*N,f);fclose(f);
 for(int t=0;t<29;t++){int16_t*x=fr+t*16*N;int at=0,a6=0,a4=0;double d0=worst_dip(x,16,&at);
  for(int k=0;k<6;k++)memcpy(key+k*N,x+3*k*N,2*N);wt_smooth_frames(key,6,16,sm);double d6=worst_dip(sm,16,&a6),e6=dev(x,sm,16);
  for(int k=0;k<4;k++)memcpy(key+k*N,x+5*k*N,2*N);static int16_t s4[16*N];wt_smooth_frames(key,4,16,s4);double d4=worst_dip(s4,16,&a4),e4=dev(x,s4,16);
  printf("%2d dip %5.2f dB @%2d | keys6 dip %5.2f dev %6.1f dB | keys4 dip %5.2f dev %6.1f dB\n",t+4,d0,at,d6,e6,d4,e4);}
}
