/* SPDX-License-Identifier: GPL-3.0-only
 * WT-2 packed wavetables (rc23, card #1456): the host packer, and the measurement of what packing costs.
 *   cc -O2 -std=gnu99 -ffp-contract=off -DWT_NODRUMS=1 -Icore -o wt_pack_tool tools/wavetables/wt_pack_tool.c core/wt_packer.c core/wt_pack.c core/wt_tables.c core/wt_build.c -lm
 *   wt_pack_tool FRAMES.bin TABLES.txt OUT.wtp [mbits pbits]
 *   wt_pack_tool --one FRAMES.bin NAME OUT.wtb        (rc25, card #1462: ONE table of 1 to 16 frames, for tools/wavetables/wt_send.py)
 *   wt_pack_tool --one FRAMES.bin NAME OUT.wtb --smooth N   (rc38, card #2463: Smooth first: N frames, 2 to 16, spread evenly from the
 *                                                      first frame to the last, the in-between ones spectral blends: wt_smooth_frames)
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
#include "wt_packer.h"

static int16_t fr[16 * WT_N];
static uint8_t out[1 << 20], blob[65536];
static int16_t mem[16 * 1152];

/* the packer itself (pack_frame, the table's layout, the error figure) is core/wt_packer.c, shared with the editor's wasm (card #1530) */

/* --one: pack the frames in IN (1 to 16) into one table named name; 0 ok */
static int pack_one(const char *in, const char *nm, const char *outp, int smooth)
{
    FILE *f = fopen(in, "rb"), *fo;
    size_t got;
    int nf, n, len;
    char name[12];
    if (!f) { perror(in); return 1; }
    memset(fr, 0, sizeof fr);
    got = fread(fr, 1, sizeof fr + 2, f); fclose(f);
    if (got % (2 * WT_N) || got < 2 * WT_N || got > sizeof fr) { fprintf(stderr, "%s: needs 1 to 16 frames of %d int16 samples (got %zu bytes)\n", in, WT_N, got); return 1; }
    nf = (int)(got / (2 * WT_N));
    if (smooth) {                                       /* rc38: Smooth */
        static int16_t sm[16 * WT_N];
        if (smooth < 2 || smooth > 16 || wt_smooth_frames(fr, nf, smooth, sm)) { fprintf(stderr, "--smooth needs 2 to 16 frames\n"); return 1; }
        memcpy(fr, sm, sizeof sm); nf = smooth;
    }
    wt_packer_name(nm, name);
    n = wt_packer_table(fr, nf, name, blob, 8, 8);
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
    if (argc == 5 && !strcmp(argv[1], "--one")) { wt_global_init(); return pack_one(argv[2], argv[3], argv[4], 0); }
    if (argc == 7 && !strcmp(argv[1], "--one") && !strcmp(argv[5], "--smooth")) { wt_global_init(); return pack_one(argv[2], argv[3], argv[4], atoi(argv[6])); }
    if (argc < 4) { fprintf(stderr, "usage: wt_pack_tool FRAMES.bin TABLES.txt OUT.wtp [mbits pbits]\n       wt_pack_tool --one FRAMES.bin NAME OUT.wtb [--smooth N]\n"); return 2; }
    fb = fopen(argv[1], "rb"); ft = fopen(argv[2], "r");
    if (!fb || !ft) { perror("open"); return 1; }
    wt_global_init();
    for (t = 0; t < 64 && fread(fr, 1, sizeof fr, fb) == sizeof fr; t++) {
        wt_table_t ref, got;
        int n, len;
        if (!fgets(line, sizeof line, ft)) { fprintf(stderr, "no name for table %d\n", t); return 1; }
        memset(name, 0, sizeof name);
        for (i = 0; i < 11; i++) name[i] = line[4 + i];
        for (i = 10; i >= 0 && (name[i] == ' ' || name[i] == 0); i--) name[i] = 0;
        n = wt_packer_table(fr, 16, name, blob, mbits, pbits);
        len = wt_pack_check(blob, n);
        if (len != n) { fprintf(stderr, "%s: the packed table does not pass wt_pack_check\n", name); return 1; }
        if (wt_table_build_ex(&ref, name, fr, 16, 0) || wt_table_build_packed(&got, blob, mem, 16 * 1152)) { fprintf(stderr, "build failed\n"); return 1; }
        { double e0 = wt_packer_err_db(&ref, &got, 0), e4 = wt_packer_err_db(&ref, &got, 4);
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
