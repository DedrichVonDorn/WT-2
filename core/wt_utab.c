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

/* ---- the writer (card #1462) ----
 * The order of every write is what makes a power cut harmless (bits only go 1 to 0, so each step only clears bits):
 *   1 sectors ahead that are not blank are erased (never the one the entry starts in: it holds earlier entries)
 *   2 the entry's first byte (0xE5), alone: a cut before it leaves the place blank; a cut inside it leaves a byte that is not 0xFF
 *   3 the other 7 header bytes with the state still 0xFF: a cut anywhere here is passed over (8 bytes) by wt_utab_scan
 *   4 the state byte to 0xFE: from here the table is passed over by its length
 *   5 the table, a chunk at a time
 *   6 after the length and sum are checked against what the flash now holds: the state byte to 0x7E (valid)
 *   7 every older valid entry of the id: state byte to 0x00
 * A cut before 6 leaves the old table (if any) in charge; between 6 and 7 both are valid and the later one wins (a delete marks
 * both: wt_utab_entries). Space is not reclaimed: wt_utab_wipe erases the whole area and the host sends its tables again. */
static int utab_blank(const uint8_t *p, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++) if (p[i] != 0xFF) return 0;
    return 1;
}

static int utab_mark(const wt_utab_io_t *io, uint32_t off, uint8_t v)
{
    return io->prog(off + 2, &v, 1) ? WTU_E_FLASH : WTU_OK;
}

int wt_utab_slots(const uint8_t *area, uint32_t size)
{
    int m = 0, k;
    for (k = 0; k < 3; k++) {
        uint32_t o = (uint32_t)k * WTU_SLOT;
        if (area && o + 4u <= size && area[o] == 'F' && area[o + 1] == 'S' && area[o + 2] == 'M' && area[o + 3] == 'P') m |= 1 << k;
    }
    return m;
}

int wt_utab_begin(wt_utab_w_t *w, const wt_utab_io_t *io, const uint8_t *area, uint32_t size, int id, uint32_t len, uint32_t sum)
{
    wt_utab_t u;
    uint8_t hdr[WTU_ENT];
    uint32_t at, span, lim, s0;
    w->active = 0;
    if (!area || id < 0 || id >= WTU_IDS || len < WTP_HDR || len > WTU_MAXLEN || sum > 0xFFFFu) return WTU_E_ARG;
    wt_utab_scan(area, size, &u);
    if (!u.present) {                                           /* nothing here yet: start the area (one sector, the rest as it is used) */
        /* QA of rc25: these 240 KiB are also where the FM-1's three user sample slots live (80 KiB each, "FSMP" header). WT-2 does not play
         * them, but they may hold someone's samples: never erase them on a first upload; the host has to wipe (TWIPE, asked for in words) */
        if (wt_utab_slots(area, size)) return WTU_E_DAMAGED;
        uint8_t M[4] = {'W', 'T', 'U', '1'};            /* a local, not a constant: the flash driver reads its source from RAM */
        if (io->erase(0) || io->prog(0, M, 4)) return WTU_E_FLASH;
        wt_utab_scan(area, size, &u);
        if (!u.present) return WTU_E_FLASH;
    }
    if (u.damaged) return WTU_E_DAMAGED;
    if (wt_utab_room(&u, size) < len) return WTU_E_FULL;
    at = u.end; span = WTU_ENT + ((len + 3u) & ~3u);
    lim = at + span + 4u; if (lim > size) lim = size;           /* the next entry's first word has to read as erased too */
    for (s0 = at & ~(WTU_SECTOR - 1u); s0 < lim; s0 += WTU_SECTOR) {
        uint32_t lo = s0 > at ? s0 : at, hi = s0 + WTU_SECTOR < lim ? s0 + WTU_SECTOR : lim;
        if (utab_blank(area + lo, hi - lo)) continue;
        if (s0 < at) return WTU_E_DAMAGED;                      /* junk after the last entry in its own sector: only a wipe clears it */
        if (s0 % WTU_SLOT == 0 && wt_utab_slots(area, size) & (1 << (s0 / WTU_SLOT))) return WTU_E_DAMAGED;     /* QA of rc25b: growing into a sample slot that was written later: not without a wipe */
        if (io->erase(s0)) return WTU_E_FLASH;
        if (io->idle) io->idle();
    }
    hdr[0] = WTU_MARK; hdr[1] = (uint8_t)id; hdr[2] = WTU_ST_HEADER; hdr[3] = 0xFF;
    hdr[4] = (uint8_t)(len & 255); hdr[5] = (uint8_t)(len >> 8); hdr[6] = (uint8_t)(sum & 255); hdr[7] = (uint8_t)(sum >> 8);
    if (io->prog(at, hdr, 1) || io->prog(at + 1, hdr + 1, 7)) return WTU_E_FLASH;
    if (utab_mark(io, at, WTU_ST_BODY)) return WTU_E_FLASH;
    w->io = io; w->area = area; w->size = size; w->at = at; w->len = len; w->sum = sum; w->got = 0; w->id = id; w->active = 1;
    return WTU_OK;
}

int wt_utab_put(wt_utab_w_t *w, const uint8_t *p, uint32_t n)
{
    if (!w->active || n > w->len - w->got) return WTU_E_ORDER;
    if (n && w->io->prog(w->at + WTU_ENT + w->got, p, n)) { w->active = 0; return WTU_E_FLASH; }
    w->got += n;
    return WTU_OK;
}

int wt_utab_end(wt_utab_w_t *w)
{
    uint32_t old[32], i;
    int n, pass;
    const uint8_t *b;
    if (!w->active || w->got != w->len) return WTU_E_ORDER;
    w->active = 0;
    b = w->area + w->at + WTU_ENT;                              /* what the flash holds now, not what was sent */
    if (wt_pack_check(b, (int)w->len) != (int)w->len || wt_utab_sum(b, (int)w->len) != w->sum) return WTU_E_BAD;
    if (utab_mark(w->io, w->at, WTU_ST_VALID)) return WTU_E_FLASH;
    for (pass = 0; pass < 4; pass++) {                          /* the table is in charge; the ones it replaces go (oldest first) */
        n = wt_utab_entries(w->area, w->size, w->id, old, 32);
        for (i = 0; (int)i < n; i++) {
            if (old[i] == w->at) continue;
            if (utab_mark(w->io, old[i], WTU_ST_GONE)) return WTU_E_FLASH;
        }
        if (n <= 1) break;
    }
    return WTU_OK;
}

int wt_utab_delete(const wt_utab_io_t *io, const uint8_t *area, uint32_t size, int id)
{
    uint32_t at[32];
    int n, i, pass, any = 0;
    if (id < 0 || id >= WTU_IDS) return WTU_E_ARG;
    for (pass = 0; pass < 4; pass++) {
        n = wt_utab_entries(area, size, id, at, 32);
        if (!n) break;
        any = 1;
        for (i = 0; i < n; i++) if (utab_mark(io, at[i], WTU_ST_GONE)) return WTU_E_FLASH;
    }
    return any ? WTU_OK : WTU_E_NONE;
}

int wt_utab_wipe(const wt_utab_io_t *io, const uint8_t *area, uint32_t size)
{
    uint8_t M[4] = {'W', 'T', 'U', '1'};                        /* RAM, see wt_utab_begin */
    uint32_t s;
    (void)area;
    for (s = 0; s < size; s += WTU_SECTOR) {                    /* sector 0 first: a cut leaves "no tables" rather than half of them */
        if (io->erase(s)) return WTU_E_FLASH;
        if (io->idle) io->idle();
    }
    return io->prog(0, M, 4) ? WTU_E_FLASH : WTU_OK;
}
#endif /* WT_NODRUMS */
