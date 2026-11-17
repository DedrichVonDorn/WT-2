/* SPDX-License-Identifier: GPL-3.0-only
 * WT-2 from rc25 (card #1462, with #1461): your own wavetables over USB. The editor (or tools/wavetables/wt_send.py) packs a table
 * on the computer (the DFT is done there) and sends the packed bytes (a few hundred bytes to 4.2 KB) to the keyboard in small
 * acknowledged pieces; the keyboard keeps them in the user-table area of its flash (core/wt_utab.c has the layout and the
 * order of writes) and plays them as table numbers 32 to 63 like any other.
 *
 * Included by wt_app.c on the keyboard and by the Mac test hosts, after wt_tabs.c. Whoever includes it provides, before the #include:
 *   usx_port_area(&size)   the area as a readable block (on the keyboard the flash through XIP), or NULL when there is no flash
 *   usx_port_io()          the wt_utab_io_t that erases and programs it
 *   usx_port_alloff()      silence the voices (a flash write stops the audio code for a moment)
 *   usx_port_event(ev, id) the table list changed (USX_EV_*): the keyboard rereads the area, forgets the loaded copy, shows it
 *
 * Messages: F0 7D 'W' 'T' cmd args F7, 7-bit bytes, one request and one answer each. They are new numbers; 01 to 07 (patches) are
 * untouched. A number (3 septets) is little-endian, 7 bits each. "data" is bytes packed 7 to 8 septets: one septet of the
 * bytes' top bits (bit i for byte i), then their low 7 bits.
 *   10 TLIST                         -> 10 st room(3) count bitmap(5 septets: id 0..31, 7 ids each, lowest first) slots (bit k: FM-1 sample slot k is in the area)
 *   11 TINFO id                      -> 11 st id len(3) sum(3) name(11, 0 = pad)
 *   12 TBEGIN id len(3) sum(3)       -> 12 st chunk          (silences the voices, makes room, writes the entry's header; sum = the table's
 *                                                              bytes added up, 16 bits; chunk = the most data bytes a TDATA may carry)
 *   13 TDATA seq data                -> 13 st seq            (seq 0..127 counts from 0; the same seq again is acknowledged, not written twice)
 *   14 TEND                          -> 14 st id             (checks what the flash holds, then the table becomes valid and replaces the old one)
 *   15 TABORT                        -> 15 st                (the half-sent table stays in the flash as a passed-over entry)
 *   16 TGET id off(3) cnt            -> 16 st off(3) cnt data (read a table back, up to the chunk size)
 *   17 TDEL id                       -> 17 st
 *   18 TWIPE 'U' 'T' 'A' 'B'         -> 18 st                (erases the whole area: the only way to get the space of old tables back)
 * st: 0 ok, 1 no such table, 2 not a good table (checks failed), 3 out of order, 4 bad argument, 6 flash failed, 7 no room (TWIPE,
 * then send the tables again), 8 no flash, 9 the area is damaged, or it holds the FM-1's sample slots ("FSMP"): TWIPE erases it for good. */
#include "wt_int.h"

#if WT_NODRUMS
enum { USX_EV_BEGIN = 1, USX_EV_SAVED, USX_EV_DELETED, USX_EV_WIPED, USX_EV_FAILED, USX_EV_PIECE };
#define USX_CHUNK 112u

static wt_utab_w_t usx_w;
static uint8_t usx_exp, usx_have;

static uint32_t usx_pack7(const uint8_t *s, uint32_t n, uint8_t *o)
{
    uint32_t m = 0, k, i;
    while (n) {
        uint8_t hi = 0;
        k = n > 7u ? 7u : n;
        for (i = 0; i < k; i++) hi = (uint8_t)(hi | ((s[i] >> 7) << i));
        o[m++] = hi;
        for (i = 0; i < k; i++) o[m++] = s[i] & 127u;
        s += k; n -= k;
    }
    return m;
}

static int usx_unpack7(const uint8_t *q, uint32_t n, uint8_t *o)        /* the number of bytes, or -1 */
{
    int m = 0;
    while (n) {
        uint32_t k, i;
        if (n < 2u || q[0] > 127u) return -1;
        k = n - 1u > 7u ? 7u : n - 1u;
        for (i = 0; i < k; i++) { if (q[1 + i] > 127u) return -1; o[m++] = (uint8_t)(q[1 + i] | (((q[0] >> i) & 1u) << 7)); }
        q += 1u + k; n -= 1u + k;
    }
    return m;
}

static uint32_t usx_rd3(const uint8_t *q) { return (uint32_t)q[0] | ((uint32_t)q[1] << 7) | ((uint32_t)q[2] << 14); }
static uint32_t usx_wr3(uint8_t *o, uint32_t v) { o[0] = (uint8_t)(v & 127u); o[1] = (uint8_t)((v >> 7) & 127u); o[2] = (uint8_t)((v >> 14) & 127u); return 3; }

static int usx_st(int rc) { return rc; }

/* q: after the 7D 'W' 'T' (q[0] = the command, n bytes); o: the answer so far (F0 7D 'W' 'T', m bytes). Returns the new m (no F7). */
static uint32_t usx_reply(const uint8_t *q, uint32_t n, uint8_t *o, uint32_t m)
{
    uint32_t size = 0;
    const uint8_t *area = usx_port_area(&size);
    int st = 0, id = n > 1 ? q[1] : 255;
    uint8_t cmd = q[0];
    wt_utab_t u;
    o[m++] = cmd;
    if (!area) { o[m++] = 8; return m; }
    switch (cmd) {
    case 0x10: {
        int i;
        uint32_t bm[5] = {0, 0, 0, 0, 0}, room;
        wt_utab_scan(area, size, &u);
        room = u.present ? wt_utab_room(&u, size) : (size - WTU_ENT - 8u) & ~3u;
        for (i = 0; i < WTU_IDS; i++) if (u.blob[i]) bm[i / 7] |= 1u << (i % 7);
        o[m++] = 0; m += usx_wr3(o + m, room); o[m++] = (uint8_t)u.count;
        for (i = 0; i < 5; i++) o[m++] = (uint8_t)bm[i];
        o[m++] = (uint8_t)wt_utab_slots(area, size);               /* bit k: sample slot k is in the area (the first upload will refuse until a wipe) */
        break; }
    case 0x11: {
        char nm[12];
        int i;
        wt_utab_scan(area, size, &u);
        if (n != 2u || id >= WTU_IDS) st = WTU_E_ARG; else if (!u.blob[id]) st = WTU_E_NONE;
        o[m++] = (uint8_t)st;
        if (!st) {
            wt_pack_name(u.blob[id], nm);
            o[m++] = (uint8_t)id; m += usx_wr3(o + m, u.len[id]); m += usx_wr3(o + m, wt_utab_sum(u.blob[id], u.len[id]));
            for (i = 0; i < 11; i++) o[m++] = (uint8_t)(nm[i] & 127);
        }
        break; }
    case 0x12:
        usx_w.active = 0;                                       /* a new BEGIN drops a half-sent table (an editor that lost its place) */
        if (n != 8u) st = WTU_E_ARG;
        else {
            usx_port_alloff();
            st = usx_st(wt_utab_begin(&usx_w, usx_port_io(), area, size, id, usx_rd3(q + 2), usx_rd3(q + 5)));
            if (!st) { usx_exp = 0; usx_have = 0; usx_port_event(USX_EV_BEGIN, id); }
            else if (st != WTU_E_ARG) usx_port_event(USX_EV_FAILED, id);
        }
        o[m++] = (uint8_t)st;
        if (!st) o[m++] = USX_CHUNK;
        break;
    case 0x13: {
        uint8_t buf[USX_CHUNK + 8];
        int got;
        uint8_t seq = n > 1 ? q[1] : 255;
        if (n < 3u || seq > 127u || n - 2u > 128u) { st = WTU_E_ARG; }
        else if (!usx_w.active) st = WTU_E_ORDER;
        else if (usx_have && seq == (uint8_t)((usx_exp + 127u) & 127u)) st = 0;     /* the last one again: its answer was lost */
        else if (seq != usx_exp) st = WTU_E_ORDER;
        else if ((got = usx_unpack7(q + 2, n - 2u, buf)) < 0 || (uint32_t)got > USX_CHUNK) st = WTU_E_ARG;
        else {
            st = usx_st(wt_utab_put(&usx_w, buf, (uint32_t)got));
            if (!st) { usx_exp = (uint8_t)((usx_exp + 1u) & 127u); usx_have = 1; usx_port_event(USX_EV_PIECE, usx_w.id); }
            else if (st == WTU_E_FLASH) usx_port_event(USX_EV_FAILED, usx_w.id);
        }
        o[m++] = (uint8_t)st; o[m++] = (uint8_t)(seq & 127u);       /* QA of rc25: seq is the request's byte, not yet checked */
        break; }
    case 0x14: {
        int tid = usx_w.id;
        st = usx_st(wt_utab_end(&usx_w));
        if (!st) usx_port_event(USX_EV_SAVED, tid); else if (st != WTU_E_ORDER) usx_port_event(USX_EV_FAILED, tid);
        o[m++] = (uint8_t)st; o[m++] = (uint8_t)tid;
        break; }
    case 0x15:
        usx_w.active = 0;
        o[m++] = 0;
        break;
    case 0x16: {
        uint32_t off = n == 6u ? usx_rd3(q + 2) : 0, cnt = n == 6u ? q[5] : 0;
        wt_utab_scan(area, size, &u);
        if (n != 6u || id >= WTU_IDS || cnt > USX_CHUNK) st = WTU_E_ARG; else if (!u.blob[id]) st = WTU_E_NONE;
        else if (off + cnt > u.len[id]) st = WTU_E_ARG;
        o[m++] = (uint8_t)st;
        if (!st) { m += usx_wr3(o + m, off); o[m++] = (uint8_t)cnt; m += usx_pack7(u.blob[id] + off, cnt, o + m); }
        break; }
    case 0x17:
        if (n != 2u || id >= WTU_IDS) st = WTU_E_ARG;
        else {
            usx_w.active = 0;
            usx_port_alloff();
            st = usx_st(wt_utab_delete(usx_port_io(), area, size, id));
            if (!st) usx_port_event(USX_EV_DELETED, id); else if (st == WTU_E_FLASH) usx_port_event(USX_EV_FAILED, id);
        }
        o[m++] = (uint8_t)st;
        break;
    case 0x18:
        if (n != 5u || q[1] != 'U' || q[2] != 'T' || q[3] != 'A' || q[4] != 'B') st = WTU_E_ARG;
        else {
            usx_w.active = 0;
            usx_port_alloff();
            st = usx_st(wt_utab_wipe(usx_port_io(), area, size));
            usx_port_event(st ? USX_EV_FAILED : USX_EV_WIPED, -1);
        }
        o[m++] = (uint8_t)st;
        break;
    default:
        o[m++] = 0x7F;
        break;
    }
    return m;
}
#endif /* WT_NODRUMS */
