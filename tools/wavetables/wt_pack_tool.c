/* SPDX-License-Identifier: GPL-3.0-only
 * WT-2 packed wavetables (rc23, card #1456): the host packer, and the measurement of what packing costs.
 *   cc -O2 -std=gnu99 -ffp-contract=off -DWT_NODRUMS=1 -Icore -o wt_pack_tool tools/wavetables/wt_pack_tool.c core/wt_pack.c core/wt_tables.c core/wt_build.c -lm
 *   wt_pack_tool FRAMES.bin TABLES.txt OUT.wtp [mbits pbits]
 *   wt_pack_tool --one FRAMES.bin NAME OUT.wtb        (rc25, card #1462: ONE table of 1 to 16 frames, for tools/wavetables/wt_send.py)
 * FRAMES.bin for --one: 1 to 16 frames of 512 int16 (little-endian), NAME up to 11 characters. OUT.wtb is the packed table alone, the
 * bytes the keyboard keeps (core/wt_pack.c has the format).
 * FRAMES.bin: tables of 16 frames of 512 int16 (tools/wavetables/gen_factory2); TABLES.txt: its list (the names).
 * OUT.wtp: "WTP1", u16 count, count x u32 offsets from the file's start, then the blobs (core/wt_pack.c has the format).
 * Each frame keeps harmonics 1..127 (all the builder uses), down to the last one the strength code can hold. A frame whose
 * harmonics all sit at the same phase or its opposite within 0.2 degrees (most generated tables) spends 0 or 1 bit a phase.
 * Printed for each table: bytes, and how far the table built from the packed data is from the table built from the frames
 * themselves (wt_table_build_ex, plain crossfade): rms of the largest difference in any frame against the rms of the table's loudest frame, at levels 0 and 4. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wt_core.h"
#include "wt_int.h"

static int16_t fr[16 * WT_N];
static uint8_t out[1 << 20], blob[65536];
static int16_t mem[16 * 1152];

static void put(uint8_t *p, uint32_t *pos, uint32_t v, int n)
{
    int i;
    for (i = n - 1; i >= 0; i--, (*pos)++) if ((v >> i) & 1) p[*pos >> 3] |= (uint8_t)(0x80 >> (*pos & 7));
}

static double wrapd(double x) { while (x > 180) x -= 360; while (x <= -180) x += 360; return x; }

static int pack_frame(const int16_t *x, uint8_t *fp, int mbits, int pbits_max)
{
    double amp[128], ph[128], big = 0;
    int k, n, nh = 0, pb, c[128], pc[128];
    uint32_t M, pos = 0;
    for (k = 1; k <= 127; k++) {
        double sc = 0, ss = 0;
        for (n = 0; n < WT_N; n++) { double w = 2 * M_PI * k * n / WT_N; sc += x[n] * cos(w); ss += x[n] * sin(w); }
        sc /= WT_N / 2; ss /= WT_N / 2;                     /* x = sum sc cos + ss sin = sum amp sin(k x + ph) */
        amp[k] = hypot(sc, ss); ph[k] = atan2(sc, ss) * 180 / M_PI;
        if (amp[k] > big) big = amp[k];
    }
    M = (uint32_t)lround(big); if (M > 65535) M = 65535; if (M < 1) M = 1;
    for (k = 1; k <= 127; k++) {
        double steps = amp[k] > 0 ? -log2(amp[k] / M) * 16 : 1e9;      /* sixteenths of an octave under M */
        int q = (int)lround(steps / (1 << (8 - mbits)));
        if (q < 0) q = 0;
        if (q >= (1 << mbits) - 1) q = (1 << mbits) - 1; else nh = k;
        c[k] = q;
    }
    for (pb = 0; pb < pbits_max; pb++) {        /* the fewest phase bits that put every audible harmonic within 0.2 degrees */
        double worst = 0, step = 360.0 / (1 << pb);
        for (k = 1; k <= nh; k++) if (c[k] < (1 << mbits) - 1 && amp[k] > big * 0.001) {
            double e = fabs(wrapd(ph[k] - step * lround(ph[k] / step)));
            if (e > worst) worst = e;
        }
        if (worst < 0.2) break;
    }
    for (k = 1; k <= nh; k++) pc[k] = (int)lround(wrapd(ph[k]) < 0 ? (wrapd(ph[k]) + 360) / (360.0 / (1 << pb)) : wrapd(ph[k]) / (360.0 / (1 << pb))) & ((1 << pb) - 1);
    fp[0] = (uint8_t)nh; fp[1] = (uint8_t)((mbits << 4) | pb); fp[2] = (uint8_t)(M & 255); fp[3] = (uint8_t)(M >> 8);
    memset(fp + 4, 0, (size_t)((nh * (mbits + pb) + 7) >> 3));
    for (k = 1; k <= nh; k++) put(fp + 4, &pos, (uint32_t)c[k], mbits);
    for (k = 1; k <= nh; k++) put(fp + 4, &pos, (uint32_t)pc[k], pb);
    return 4 + ((nh * (mbits + pb) + 7) >> 3);
}

/* the largest difference in any frame, against the table's loudest frame at that level (rms over rms, dB) */
static double err_db(const wt_table_t *a, const wt_table_t *b, int L)
{
    int f, i, n = 1 << a->lg[L];
    double worst = 0, loud = 1e-9;
    for (f = 0; f < a->nframes; f++) {
        double sd = 0, sr = 0;
        for (i = 0; i < n; i++) { double x = a->lev[L][f * n + i], y = b->lev[L][f * n + i]; sd += (x - y) * (x - y); sr += x * x; }
        if (sd > worst) worst = sd;
        if (sr > loud) loud = sr;
    }
    return 10 * log10((worst + 1e-9) / loud);
}

/* --one: pack the frames in IN (1 to 16) into one table named name; 0 ok */
static int pack_one(const char *in, const char *nm, const char *outp)
{
    FILE *f = fopen(in, "rb"), *fo;
    size_t got;
    int nf, k, n, len, i;
    char name[12];
    if (!f) { perror(in); return 1; }
    memset(fr, 0, sizeof fr);
    got = fread(fr, 1, sizeof fr + 2, f); fclose(f);
    if (got % (2 * WT_N) || got < 2 * WT_N || got > sizeof fr) { fprintf(stderr, "%s: needs 1 to 16 frames of %d int16 samples (got %zu bytes)\n", in, WT_N, got); return 1; }
    nf = (int)(got / (2 * WT_N));
    memset(name, 0, sizeof name);
    for (i = 0; i < 11 && nm[i]; i++) name[i] = nm[i] >= 'a' && nm[i] <= 'z' ? (char)(nm[i] - 32) : nm[i];
    memset(blob, 0, sizeof blob);
    blob[0] = WTP_MAGIC; blob[1] = (uint8_t)nf; memcpy(blob + 5, name, 11);
    n = WTP_HDR + 2 * nf;
    for (k = 0; k < nf; k++) {
        blob[WTP_HDR + 2 * k] = (uint8_t)(n & 255); blob[WTP_HDR + 2 * k + 1] = (uint8_t)(n >> 8);
        n += pack_frame(fr + k * WT_N, blob + n, 8, 8);
    }
    blob[2] = (uint8_t)(n & 255); blob[3] = (uint8_t)(n >> 8);
    len = wt_pack_check(blob, n);
    if (len != n) { fprintf(stderr, "the packed table does not pass wt_pack_check\n"); return 1; }
    fo = fopen(outp, "wb");
    if (!fo) { perror(outp); return 1; }
    fwrite(blob, 1, (size_t)n, fo); fclose(fo);
    printf("%s: %d frames, %d bytes\n", name, nf, n);
    return 0;
}

int main(int argc, char **argv)
{
    FILE *fb, *ft, *fo;
    char line[256], name[12];
    int t, f, i, count = 0, mbits = argc > 4 ? atoi(argv[4]) : 8, pbits = argc > 5 ? atoi(argv[5]) : 8, total = 0;
    uint32_t off[64];
    double worst0 = -200, worst4 = -200;
    if (argc == 5 && !strcmp(argv[1], "--one")) { wt_global_init(); return pack_one(argv[2], argv[3], argv[4]); }
    if (argc < 4) { fprintf(stderr, "usage: wt_pack_tool FRAMES.bin TABLES.txt OUT.wtp [mbits pbits]\n       wt_pack_tool --one FRAMES.bin NAME OUT.wtb\n"); return 2; }
    fb = fopen(argv[1], "rb"); ft = fopen(argv[2], "r");
    if (!fb || !ft) { perror("open"); return 1; }
    wt_global_init();
    for (t = 0; t < 64 && fread(fr, 1, sizeof fr, fb) == sizeof fr; t++) {
        wt_table_t ref, got;
        int n = WTP_HDR + 2 * 16, len;
        if (!fgets(line, sizeof line, ft)) { fprintf(stderr, "no name for table %d\n", t); return 1; }
        memset(name, 0, sizeof name);
        for (i = 0; i < 11; i++) name[i] = line[4 + i];
        for (i = 10; i >= 0 && (name[i] == ' ' || name[i] == 0); i--) name[i] = 0;
        memset(blob, 0, sizeof blob);
        blob[0] = WTP_MAGIC; blob[1] = 16; memcpy(blob + 5, name, 11);
        for (f = 0; f < 16; f++) {
            blob[WTP_HDR + 2 * f] = (uint8_t)(n & 255); blob[WTP_HDR + 2 * f + 1] = (uint8_t)(n >> 8);
            n += pack_frame(fr + f * WT_N, blob + n, mbits, pbits);
        }
        blob[2] = (uint8_t)(n & 255); blob[3] = (uint8_t)(n >> 8);
        len = wt_pack_check(blob, n);
        if (len != n) { fprintf(stderr, "%s: the packed table does not pass wt_pack_check\n", name); return 1; }
        if (wt_table_build_ex(&ref, name, fr, 16, 0) || wt_table_build_packed(&got, blob, mem, 16 * 1152)) { fprintf(stderr, "build failed\n"); return 1; }
        { double e0 = err_db(&ref, &got, 0), e4 = err_db(&ref, &got, 4);
          int pb = 0; for (f = 0; f < 16; f++) { int v = blob[(blob[WTP_HDR + 2 * f] | (blob[WTP_HDR + 2 * f + 1] << 8)) + 1] & 15; if (v > pb) pb = v; }
          printf("%2d %-11s %5d bytes, phase bits up to %d, difference from the unpacked build: %6.1f dB (level 0), %6.1f dB (level 4)\n", t + 4, name, n, pb, e0, e4);
          if (e0 > worst0) worst0 = e0;
          if (e4 > worst4) worst4 = e4; }
        wt_table_free(&ref);
        off[count++] = (uint32_t)total; memcpy(out + 6 + 4 * 64 + total, blob, (size_t)n); total += n;
    }
    fo = fopen(argv[3], "wb");
    if (!fo) { perror("out"); return 1; }
    { uint8_t h[6] = {'W', 'T', 'P', '1', (uint8_t)count, 0}; fwrite(h, 1, 6, fo); }
    for (i = 0; i < count; i++) { uint32_t o = off[i] + 6 + 4 * (uint32_t)count; uint8_t b4[4] = {(uint8_t)o, (uint8_t)(o >> 8), (uint8_t)(o >> 16), (uint8_t)(o >> 24)}; fwrite(b4, 1, 4, fo); }
    fwrite(out + 6 + 4 * 64, 1, (size_t)total, fo); fclose(fo);
    printf("%d tables, %d bytes packed (%d with the directory); strength %d bits, phase up to %d bits; worst difference %.1f dB (level 0), %.1f dB (level 4)\n",
           count, total, total + 6 + 4 * count, mbits, pbits, worst0, worst4);
    return 0;
}
