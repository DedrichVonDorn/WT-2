/* SPDX-License-Identifier: GPL-3.0-only
 * WT-2 (WT_NODRUMS) from rc23, card #1461: user wavetables kept in the flash. This file is the directory: how the tables lie
 * in their area, how to find them, and what a writer has to write. It reads and it computes; it never writes flash itself
 * (the keyboard's flash code, or whatever sends tables to it, does that with the bytes this file gives: card #1462).
 * Integer only, no libc, no allocation. Everything read is checked against the area's size first: the area may hold
 * anything (another firmware's data, a write cut off by power loss) and is never trusted.
 *
 * The area (FM-1: the 240 KiB at flash 0xA0000 that the map keeps for user data), little-endian:
 *   [0..3]  "WTU1"        anything else: no user tables here (nothing is read further)
 *   [4..7]  0xFF
 *   then entries, one after another, each a multiple of 4 bytes; the first erased byte (0xFF) where an entry would start
 *   ends them
 *   an entry:
 *     [0]     0xE5
 *     [1]     the table's id, 0..31 (a patch names it as table number 32 + id: the id, not the place, so deleting one
 *             table does not change what other patches play)
 *     [2]     state. Flash bits only go from 1 to 0, so the states are steps a writer takes in this order:
 *               0xFF  the header is being written      (cut off here: the 8 header bytes are passed over)
 *               0xFE  the header is whole, the table is being written   (cut off here: passed over by its length)
 *               0x7E  the table is whole: valid
 *               0x00  deleted
 *     [3]     0xFF
 *     [4..5]  the table's length in bytes (a packed table, core/wt_pack.c)
 *     [6..7]  the sum of the table's bytes, 16 bits
 *     [8..]   the table, then 0xFF up to a multiple of 4
 * The same id twice: the later entry is the table (to replace one, write the new entry, then mark the old one deleted). A power cut
 * between those two steps leaves both valid, so a DELETE must mark every valid entry of the id (wt_utab_entries lists them), not
 * only the latest: otherwise the older table reappears (QA of rc23b). There is no way to reclaim the space of deleted or replaced
 * entries short of erasing the whole area and writing the tables again; the area is bigger than the keyboard's RAM, so a writer
 * that must do that has to take the tables back from the host (card #1461, open).
 * A valid entry whose table does not pass wt_pack_check or the sum is passed over like a deleted one. */
#include "wt_int.h"

#if WT_NODRUMS
static uint32_t u16at(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }

uint32_t wt_utab_sum(const uint8_t *blob, int len)
{
    uint32_t s = 0;
    int i;
    for (i = 0; i < len; i++) s += blob[i];
    return s & 0xFFFFu;
}

/* Reads the area. Returns the number of user tables found (u->blob[id] is NULL for an id with none). u->end is where the
 * next entry would go; u->damaged is set when the entries stop at something that cannot be passed over (nothing more can
 * be appended until the area is erased). */
int wt_utab_scan(const uint8_t *area, uint32_t size, wt_utab_t *u)
{
    uint32_t at = WTU_HDR;
    int i;
    for (i = 0; i < WTU_IDS; i++) { u->blob[i] = 0; u->len[i] = 0; u->at[i] = 0; }
    u->end = 0; u->count = 0; u->damaged = 0; u->present = 0;
    if (!area || size < WTU_HDR || area[0] != 'W' || area[1] != 'T' || area[2] != 'U' || area[3] != '1') return 0;
    u->present = 1;
    while (at + WTU_ENT <= size) {
        const uint8_t *e = area + at;
        uint32_t len, span;
        if (e[0] == 0xFF) break;                                    /* erased: the end */
        if (e[0] != WTU_MARK || e[2] == WTU_ST_HEADER) { at += WTU_ENT; continue; }     /* a header cut off: pass its 8 bytes */
        len = u16at(e + 4); span = WTU_ENT + ((len + 3u) & ~3u);
        if (span > size - at) { u->damaged = 1; break; }           /* runs past the area: stop here */
        if (e[2] == WTU_ST_VALID && e[1] < WTU_IDS && len >= WTP_HDR
            && wt_pack_check(e + WTU_ENT, (int)len) == (int)len && wt_utab_sum(e + WTU_ENT, (int)len) == u16at(e + 6)) {
            u->blob[e[1]] = e + WTU_ENT; u->len[e[1]] = (uint16_t)len; u->at[e[1]] = at;
        }
        at += span;
    }
    u->end = at;
    for (i = 0; i < WTU_IDS; i++) u->count += u->blob[i] != 0;
    return u->count;
}

/* Every valid entry of table id, oldest first (offsets into the area; up to max); returns how many. A delete marks all of them. */
int wt_utab_entries(const uint8_t *area, uint32_t size, int id, uint32_t *at, int max)
{
    uint32_t p = WTU_HDR;
    int n = 0;
    if (!area || size < WTU_HDR || area[0] != 'W' || area[1] != 'T' || area[2] != 'U' || area[3] != '1') return 0;
    while (p + WTU_ENT <= size) {
        const uint8_t *e = area + p;
        uint32_t len, span;
        if (e[0] == 0xFF) break;
        if (e[0] != WTU_MARK || e[2] == WTU_ST_HEADER) { p += WTU_ENT; continue; }
        len = u16at(e + 4); span = WTU_ENT + ((len + 3u) & ~3u);
        if (span > size - p) break;
        if (e[2] == WTU_ST_VALID && e[1] == id && len >= WTP_HDR && wt_pack_check(e + WTU_ENT, (int)len) == (int)len && wt_utab_sum(e + WTU_ENT, (int)len) == u16at(e + 6) && n < max) at[n++] = p;
        p += span;
    }
    return n;
}

/* the longest table that can still be appended (0: none; the area has to be erased and written again) */
uint32_t wt_utab_room(const wt_utab_t *u, uint32_t size)
{
    if (!u->present || u->damaged || u->end + WTU_ENT + 4u > size) return 0;
    return (size - u->end - WTU_ENT) & ~3u;
}

/* The 8 header bytes for table `blob` under `id`, in the state a writer starts from (WTU_ST_HEADER). The writer: writes these
 * 8 bytes at u->end; sets the state byte (offset 2) to WTU_ST_BODY; writes the table at u->end + 8; sets the state byte to
 * WTU_ST_VALID; and, if the id had a table before, sets that entry's state byte (u->at[id] + 2) to WTU_ST_GONE. Returns 0, or
 * -1 if the table is not a packed table or the id is out of range. */
int wt_utab_header(uint8_t hdr[WTU_ENT], int id, const uint8_t *blob, int len)
{
    uint32_t s;
    if (id < 0 || id >= WTU_IDS || len < WTP_HDR || len > 0xFFFF || wt_pack_check(blob, len) != len) return -1;
    s = wt_utab_sum(blob, len);
    hdr[0] = WTU_MARK; hdr[1] = (uint8_t)id; hdr[2] = WTU_ST_HEADER; hdr[3] = 0xFF;
    hdr[4] = (uint8_t)(len & 255); hdr[5] = (uint8_t)(len >> 8); hdr[6] = (uint8_t)(s & 255); hdr[7] = (uint8_t)(s >> 8);
    return 0;
}
#endif /* WT_NODRUMS */
