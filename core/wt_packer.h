/* SPDX-License-Identifier: GPL-3.0-only
 * The wavetable PACKER (rc29, card #1530): frames in, the keyboard's packed table out. Host only (it needs libm): the Mac tool
 * tools/wavetables/wt_pack_tool.c and the editor's wasm (web/wt_web.c) both compile this one file, so they pack to the same bytes.
 * The format and the unpacker (integer only, the keyboard has it too) are core/wt_pack.c. */
#ifndef WT_PACKER_H
#define WT_PACKER_H
#include "wt_core.h"
#include "wt_int.h"

/* one frame (WT_N int16 samples) into fp (4 + up to 254 bytes): harmonics 1..127 by DFT, strength codes of mbits (0..8), the fewest
 * phase bits (up to pbits_max) that put every audible harmonic within 0.2 degrees. Returns the bytes written. */
int wt_packer_frame(const int16_t *x, uint8_t *fp, int mbits, int pbits_max);
/* up to 11 characters of nm, a to z in upper case, the rest as it is, into name[12] (the form wt_pack_tool --one has always given it) */
void wt_packer_name(const char *nm, char name[12]);
/* nf frames (1..WTP_MAXFRAMES) into blob (room for WTP_MAXFRAMES * 258 + 48 bytes), name as wt_packer_name made it. Returns the blob's length;
 * it does NOT refuse a long table: the caller compares with WTU_MAXLEN (what the keyboard accepts) and runs wt_pack_check. */
int wt_packer_table(const int16_t *fr, int nf, const char name[12], uint8_t *blob, int mbits, int pbits_max);
/* how many frames of the packed table have no harmonic at all (a table where this is all of them has no sound) */
int wt_packer_silent_frames(const uint8_t *blob);
/* the largest difference in any frame between two built tables at level L, against the loudest frame (rms over rms, dB) */
double wt_packer_err_db(const wt_table_t *a, const wt_table_t *b, int L);
#endif
