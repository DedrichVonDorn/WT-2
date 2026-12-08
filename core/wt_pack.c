/* SPDX-License-Identifier: GPL-3.0-only
 * WT-2 (WT_NODRUMS) from rc23, card #1456: packed wavetables. A table is kept as each stored frame's harmonics (how strong,
 * and at what phase), not as samples: about a fifth of the bytes. Integer only, no libc, no allocation: the keyboard, the Mac
 * and the browser unpack to the same numbers. The packer is a host tool (tools/wavetables/wt_pack_tool.c).
 *
 * One table ("blob"), all numbers little-endian:
 *   [0]      0xA7
 *   [1]      frames, 1..WTP_MAXFRAMES
 *   [2..3]   the blob's length in bytes
 *   [4]      flags (0 for now)
 *   [5..15]  name, 11 bytes, padded with zeros
 *   [16..]   one u16 for each frame: where the frame starts, from the blob's start
 *   a frame:
 *     [0]      nh: harmonics kept, 0..WTP_MAXH (harmonic 1 first; the rest are silent)
 *     [1]      (mbits << 4) | pbits: bits of each strength code (0..8) and of each phase code (0..8)
 *     [2..3]   M: the amplitude a strength code of 0 stands for, in sample units
 *     then nh strength codes, then nh phase codes, packed most significant bit first
 *   strength code c (mbits wide): M * 2^(-(c << (8 - mbits)) / 16), a sixteenth of an octave (0.38 dB) a step at 8 bits;
 *     the all-ones code is silence
 *   phase code c (pbits wide): harmonic k is sin(k x + c / 2^pbits of a turn); 0 bits: all at 0 */
#include "wt_int.h"

#if WT_NODRUMS
static const uint16_t WTP_POW[16] = {65535, 62757, 60097, 57549, 55109, 52773, 50535, 48393, 46341, 44376, 42495, 40693, 38968, 37316, 35734, 34219};

static uint32_t rd16(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }

static uint32_t take(const uint8_t *p, uint32_t *pos, int n)      /* n bits (0..8) from bit position *pos, MSB first */
{
    uint32_t v = 0;
    int i;
    for (i = 0; i < n; i++, (*pos)++) v = (v << 1) | ((p[*pos >> 3] >> (7 - (*pos & 7))) & 1u);
    return v;
}

/* the bytes of frame f's data after its 4 header bytes, or -1 if the header is not valid */
static int frame_bytes(const uint8_t *fp)
{
    int nh = fp[0], mb = fp[1] >> 4, pb = fp[1] & 15;
    if (nh > WTP_MAXH || mb > 8 || pb > 8) return -1;
    return (nh * (mb + pb) + 7) >> 3;
}

/* Is blob (of at most maxlen bytes) a table this code can unpack? Returns its length, or 0. Everything wt_pack_frame reads
 * is checked here, so a damaged table (user tables live in flash) is refused and never read past its end. */
int wt_pack_check(const uint8_t *blob, int maxlen)
{
    int n, len, f, prev;
    if (!blob || maxlen < WTP_HDR || blob[0] != WTP_MAGIC) return 0;
    n = blob[1]; len = (int)rd16(blob + 2);
    if (n < 1 || n > WTP_MAXFRAMES || len > maxlen || len < WTP_HDR + 2 * n) return 0;
    prev = WTP_HDR + 2 * n;
    for (f = 0; f < n; f++) {
        int off = (int)rd16(blob + WTP_HDR + 2 * f), fb;
        if (off != prev || off + 4 > len) return 0;         /* frames follow one another, no gaps, no overlap */
        fb = frame_bytes(blob + off);
        if (fb < 0 || off + 4 + fb > len) return 0;
        prev = off + 4 + fb;
    }
    return prev == len ? len : 0;
}

int wt_pack_frames(const uint8_t *blob) { return blob[1]; }

void wt_pack_name(const uint8_t *blob, char name[12])
{
    int i;
    for (i = 0; i < 11; i++) name[i] = (char)blob[5 + i];
    name[11] = 0;
}

/* Harmonics 1..kmax of frame f (a: cosine, b: sine, as wt_analyse gives them). blob must have passed wt_pack_check. */
void wt_pack_frame(const uint8_t *blob, int f, int32_t *a, int32_t *b, int kmax)
{
    const uint8_t *fp = blob + rd16(blob + WTP_HDR + 2 * f);
    int nh = fp[0], mb = fp[1] >> 4, pb = fp[1] & 15, k;
    uint32_t M = rd16(fp + 2), mpos = 0, ppos = (uint32_t)(nh * mb);
    for (k = 1; k <= kmax; k++) {
        uint32_t amp = 0, c, th;
        a[k] = b[k] = 0;
        if (k > nh) continue;
        c = take(fp + 4, &mpos, mb);
        th = take(fp + 4, &ppos, pb) << (10 - pb);
        if (mb && c == (1u << mb) - 1) continue;            /* silence */
        c <<= 8 - mb;
        amp = (uint32_t)(((uint64_t)M * WTP_POW[c & 15] + 32768u) >> 16) >> (c >> 4);
        a[k] = (int32_t)(((int64_t)amp * wt_sin1024[th & 1023] + 16384) >> 15);
        b[k] = (int32_t)(((int64_t)amp * wt_sin1024[(th + 256) & 1023] + 16384) >> 15);
    }
}

extern void (*wt_idle)(void);          /* wt_build.c */

/* the whole table at once (hosts and tests; the keyboard builds a frame at a time, firmware/src/app/wt_tabs.c) */
int wt_table_build_packed(wt_table_t *t, const uint8_t *blob, int16_t *mem, int cap)
{
    int32_t a[WT_N / 2 + 1], b[WT_N / 2 + 1];
    char name[12];
    int f, n = wt_pack_frames(blob);
    wt_pack_name(blob, name);
    if (wt_table_begin(t, name, n, n, 1, 0, mem, cap)) return -1;
    for (f = 0; f < n; f++) {
        if (wt_idle) wt_idle();
        wt_pack_frame(blob, f, a, b, t->H[0]);
        wt_table_frame_harm(t, f, a, b);
    }
    return 0;
}
#endif /* WT_NODRUMS */
