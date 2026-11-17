/* SPDX-License-Identifier: GPL-3.0-only
 * WT-2 user tables over USB (rc25, card #1462): core/wt_utab.c (the writer) and firmware/src/app/wt_usx.c (the messages) on the Mac,
 * against a model of the flash (bits only go from 1 to 0; an erase sets a whole sector; the area is a block of exactly its size,
 * so the memory checker sees any access outside it).
 *   - a table sent in pieces comes back byte for byte (TGET), with the right name, length and sum; list, info, replace, delete
 *   - the protocol's refusals: out of order, the same piece twice, a short table, a wrong sum, a table that is not packed, too long
 *   - the power goes at every flash operation of a replace (and of a first table, a delete and a wipe), four ways each (nothing
 *     of the step done, part of it, rubbish in the part): afterwards every other table is untouched, the id holds the old table or
 *     the new one (never a mixture), and sending again works (after a wipe when the area says it is damaged)
 *   - filling the whole 240 KiB until there is no room, then the wipe and sending everything again
 *   - 4,000 areas of rubbish: never an access outside the area, never a table that fails wt_pack_check
 *   wt_usx_test [factory/wt2-tables.wtp] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wt_core.h"
#include "wt_int.h"

static int checks, failed;
static void ok(int cond, const char *what, double v) { checks++; if (!cond) { failed++; if (failed < 40) printf("FAIL %s (%g)\n", what, v); } }
static uint32_t rs = 0x1234567u;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }

static uint8_t file[1 << 20];
static const uint8_t *fac[29];
static int flen[29];

/* ---- the flash model ---- */
static uint8_t *area;
static uint32_t asize;
static int noflash;
static long ops_left = -1, nops;           /* operations until the power goes (< 0: never); operations done */
static uint32_t cut_n;                              /* the size of the program that was cut */
static int cut_r = -1;                              /* >= 0: a cut program leaves exactly this many bytes done */
static int cutmode, dead, cut_kind;                 /* cut_kind: what was being done when the power went (1 erase, 2 program) */
static int alloffs;
static int ev_last, ev_id, ev_n, ev_pieces;
static int m_erase(uint32_t off)
{
    uint32_t i, r;
    if (dead) return -1;
    if ((off & 4095u) || off + 4096u > asize) { ok(0, "erase outside the area", off); return -2; }
    if (ops_left == 0) {
        dead = 1; cut_kind = 1; r = rnd() % 4096u;
        if (cutmode == 1) { for (i = 0; i < r; i++) area[off + i] = 0xFF; area[off + r] |= (uint8_t)rnd(); }
        else if (cutmode >= 2) for (i = 0; i < 4096u; i++) area[off + i] |= (uint8_t)rnd();
        return -1;
    }
    if (ops_left > 0) ops_left--;
    nops++;
    memset(area + off, 0xFF, 4096);
    return 0;
}
static int m_prog(uint32_t off, const uint8_t *src, uint32_t n)
{
    uint32_t i, r;
    if (dead) return -1;
    if (off + n > asize || n == 0) { ok(0, "program outside the area", off); return -2; }
    if (ops_left == 0) {
        dead = 1; cut_kind = 2; cut_n = n; r = n > 1 ? rnd() % n : 0; if (cut_r >= 0) r = (uint32_t)cut_r < n ? (uint32_t)cut_r : n - 1;
        if (cutmode == 3) { for (i = 0; i < n; i++) { uint32_t d = rnd() % 3u; if (d == 0) area[off + i] &= src[i]; else if (d == 1) area[off + i] &= (uint8_t)(src[i] | rnd()); } }      /* any subset of the bytes, some half done */
        else if (cutmode >= 1) { for (i = 0; i < r; i++) area[off + i] &= src[i]; area[off + r] &= (uint8_t)(src[r] | (cutmode == 2 ? rnd() : 0)); }
        return -1;
    }
    if (ops_left > 0) ops_left--;
    nops++;
    for (i = 0; i < n; i++) area[off + i] &= src[i];
    return 0;
}
static const wt_utab_io_t IO = {m_erase, m_prog, NULL};
static const uint8_t *usx_port_area(uint32_t *size) { *size = asize; return noflash ? NULL : area; }
static const wt_utab_io_t *usx_port_io(void) { return &IO; }
static void usx_port_alloff(void) { alloffs++; }
static void usx_port_event(int ev, int id);
#include "../firmware/src/app/wt_usx.c"
static void usx_port_event(int ev, int id) { if (ev == USX_EV_PIECE) { ev_pieces++; return; } ev_last = ev; ev_id = id; ev_n++; }

static void fresh(uint32_t size)
{
    free(area); area = (uint8_t *)malloc(size); asize = size;
    memset(area, 0xFF, size); ops_left = -1; dead = 0; noflash = 0;
    usx_w.active = 0;
}

/* ---- the link ---- */
static uint8_t resp[600];
static uint32_t rlen;
static int rq(const uint8_t *q, uint32_t n)             /* the answer's status; the whole answer is in resp[0..rlen) */
{
    uint8_t o[600];
    uint32_t m = 0;
    o[m++] = 0xF0; o[m++] = 0x7D; o[m++] = 'W'; o[m++] = 'T';
    m = usx_reply(q, n, o, m);
    rlen = m - 4; memcpy(resp, o + 4, rlen);
    ok(resp[0] == q[0] || resp[0] == 0x7F, "an answer does not carry the request's number", q[0]);
    { uint32_t i; for (i = 0; i < rlen; i++) if (resp[i] > 127) { ok(0, "an answer byte above 127", resp[i]); break; } }
    return rlen > 1 ? resp[1] : -1;
}
static int c1(uint8_t c, int id) { uint8_t q[2] = {c, (uint8_t)id}; return rq(q, 2); }
static int begin(int id, uint32_t len, uint32_t sum)
{
    uint8_t q[8] = {0x12, (uint8_t)id};
    usx_wr3(q + 2, len); usx_wr3(q + 5, sum);
    return rq(q, 8);
}
static int data(int seq, const uint8_t *p, uint32_t n)
{
    uint8_t q[200];
    q[0] = 0x13; q[1] = (uint8_t)seq;
    return rq(q, 2u + usx_pack7(p, n, q + 2));
}
static int send_from(int id, const uint8_t *b, uint32_t len, uint32_t sum, uint32_t from_seq_skip)
{
    uint32_t off = 0;
    int st, seq = 0;
    (void)from_seq_skip;
    if ((st = begin(id, len, sum)) != 0) return st;
    while (off < len) {
        uint32_t k = len - off > USX_CHUNK ? USX_CHUNK : len - off;
        if ((st = data(seq, b + off, k)) != 0) return st;
        off += k; seq = (seq + 1) & 127;
    }
    return c1(0x14, 0) == 0 ? 0 : (int)resp[1];
}
static int upload(int id, const uint8_t *b, uint32_t len) { return send_from(id, b, len, wt_utab_sum(b, (int)len), 0); }
static int wipe(void) { uint8_t q[5] = {0x18, 'U', 'T', 'A', 'B'}; return rq(q, 5); }
static int tget(int id, uint8_t *out, uint32_t len)     /* reads the table back through TGET; 0 ok */
{
    uint32_t off = 0;
    while (off < len) {
        uint8_t q[6] = {0x16, (uint8_t)id}, tmp[160];
        uint32_t k = len - off > USX_CHUNK ? USX_CHUNK : len - off;
        int st, got;
        usx_wr3(q + 2, off); q[5] = (uint8_t)k;
        if ((st = rq(q, 6)) != 0) return st;
        if (usx_rd3(resp + 2) != off || resp[5] != k) return 90;
        got = usx_unpack7(resp + 6, rlen - 6, tmp);
        if (got != (int)k) return 91;
        memcpy(out + off, tmp, k); off += k;
    }
    return 0;
}
static int holds(int id, int t)
{
    wt_utab_t u;
    wt_utab_scan(area, asize, &u);
    return u.blob[id] && u.len[id] == flen[t] && !memcmp(u.blob[id], fac[t], (size_t)flen[t]);
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "factory/wt2-tables.wtp";
    FILE *fp = fopen(path, "rb");
    long n;
    int t, i, id;
    wt_utab_t u;
    if (!fp) { perror(path); return 1; }
    n = (long)fread(file, 1, sizeof file, fp); fclose(fp);
    if (n < 6 || memcmp(file, "WTP1", 4) || file[4] != 29) { puts("not the packed table file"); return 1; }
    for (t = 0; t < 29; t++) {
        uint32_t o = file[6 + 4 * t] | (file[7 + 4 * t] << 8) | (file[8 + 4 * t] << 16) | ((uint32_t)file[9 + 4 * t] << 24);
        uint32_t e = t + 1 < 29 ? (uint32_t)(file[10 + 4 * t] | (file[11 + 4 * t] << 8) | (file[12 + 4 * t] << 16) | ((uint32_t)file[13 + 4 * t] << 24)) : (uint32_t)n;
        fac[t] = file + o; flen[t] = (int)(e - o);
        ok(flen[t] <= (int)WTU_MAXLEN, "a factory table is longer than the longest accepted", flen[t]);
    }

    /* 7-bit packing */
    for (i = 0; i < 3000; i++) {
        uint8_t src[200], p[260], back[200];
        uint32_t len = rnd() % 129u, k;
        int got;
        for (k = 0; k < len; k++) src[k] = (uint8_t)rnd();
        k = usx_pack7(src, len, p);
        got = usx_unpack7(p, k, back);
        ok(got == (int)len && !memcmp(src, back, len), "7-bit packing does not round trip", len);
        ok(k == len + (len + 6) / 7, "7-bit packing has the wrong size", len);
    }
    { uint8_t b[8]; static const uint8_t bad1[1] = {0}, bad2[3] = {0, 200, 1}; ok(usx_unpack7(bad1, 1, b) < 0 && usx_unpack7(bad2, 3, b) < 0, "a damaged packed piece was accepted", 0); }

    /* the plain way: send, list, info, read back, replace, delete */
    fresh(0x3C000);
    { uint8_t q0[1] = {0x10}; ok(rq(q0, 1) == 0 && usx_rd3(resp + 2) > 200000 && resp[5] == 0, "a fresh area does not list empty with room", usx_rd3(resp + 2)); }
    for (i = 0; i < 6; i++) {
        ok(upload(32 - 32 + i * 5, fac[i], (uint32_t)flen[i]) == 0, "a table was refused", i);
        ok(ev_last == USX_EV_SAVED && ev_id == i * 5, "no 'saved' event for a finished table", ev_last);
    }
    for (i = 0; i < 6; i++) ok(holds(i * 5, i), "a sent table is not in the flash as sent", i);
    { uint8_t q0[1] = {0x10}; ok(rq(q0, 1) == 0 && resp[5] == 6 && (resp[6] & 1) && (resp[6 + 5 / 7] >> (5 % 7) & 1) && !(resp[6] & 2), "the list does not show the six ids", resp[5]); }
    for (i = 0; i < 6; i++) {
        static uint8_t back[4400];
        char nm[12];
        ok(c1(0x11, i * 5) == 0 && usx_rd3(resp + 3) == (uint32_t)flen[i] && usx_rd3(resp + 6) == wt_utab_sum(fac[i], flen[i]), "TINFO has the wrong length or sum", i);
        wt_pack_name(fac[i], nm);
        ok(!memcmp(resp + 9, nm, 11), "TINFO has the wrong name", i);
        ok(tget(i * 5, back, (uint32_t)flen[i]) == 0 && !memcmp(back, fac[i], (size_t)flen[i]), "TGET does not give the table back", i);
    }
    ok(c1(0x11, 1) == 1 && c1(0x11, 32) == 4 && c1(0x11, 127) == 4, "TINFO for an id with no table or out of range", 0);
    ok(upload(5, fac[20], (uint32_t)flen[20]) == 0 && holds(5, 20) && holds(0, 0) && holds(10, 2), "a replace is not the replacement, or touched another table", 0);
    { uint32_t room0, room1; uint8_t q0[1] = {0x10}; rq(q0, 1); room0 = usx_rd3(resp + 2);
      ok(c1(0x17, 10) == 0 && ev_last == USX_EV_DELETED && ev_id == 10, "the delete was not done or reported", ev_last);
      wt_utab_scan(area, asize, &u); ok(!u.blob[10] && holds(0, 0) && holds(5, 20) && u.count == 5, "the delete touched another table", u.count);
      rq(q0, 1); room1 = usx_rd3(resp + 2); ok(room1 == room0, "deleting changed the room (nothing is reclaimed)", room1);
      ok(c1(0x17, 10) == 1 && c1(0x17, 40) == 4, "deleting what is not there, or out of range", 0); }

    /* the protocol's refusals */
    {
        uint8_t big[5000];
        uint32_t sum = wt_utab_sum(fac[3], flen[3]);
        int st;
        ok(c1(0x15, 0) == 0, "abort with nothing open", 0);
        ok(begin(7, (uint32_t)flen[3], sum) == 0 && alloffs > 0, "begin was refused, or did not silence the voices", alloffs);
        ok(data(1, fac[3], 10) == 3, "a first piece with seq 1 was accepted", 0);
        ok(data(0, fac[3], 112) == 0 && data(0, fac[3], 112) == 0, "the same piece twice was not acknowledged", 0);
        ok(data(2, fac[3] + 112, 10) == 3, "a piece out of order was accepted", 0);
        ok(c1(0x14, 0) == 3, "end with half the table sent was accepted", 0);
        ok(c1(0x14, 0) == 3, "end after the failed end was accepted", 0);
        ok(c1(0x15, 0) == 0 && data(0, fac[3], 10) == 3, "a piece after abort was accepted", 0);
        wt_utab_scan(area, asize, &u); ok(!u.blob[7], "a half-sent table is in the list", 0);
        /* a wrong sum, then a table that is not packed, then one that is too long */
        st = send_from(7, fac[3], (uint32_t)flen[3], (sum + 1) & 0xFFFF, 0);
        ok(st == 2 && ev_last == USX_EV_FAILED, "a wrong sum was accepted", st);
        memcpy(big, fac[3], (size_t)flen[3]); big[0] = 0xA8;
        st = send_from(7, big, (uint32_t)flen[3], wt_utab_sum(big, flen[3]), 0);
        ok(st == 2, "a table with the wrong magic was accepted", st);
        memcpy(big, fac[3], (size_t)flen[3]); big[16] ^= 1;
        st = send_from(7, big, (uint32_t)flen[3], wt_utab_sum(big, flen[3]), 0);
        ok(st == 2, "a table with a wrong frame offset was accepted", st);
        wt_utab_scan(area, asize, &u); ok(!u.blob[7], "a refused table is in the list", 0);
        ok(begin(7, WTU_MAXLEN + 1, 0) == 4 && begin(7, 8, 0) == 4 && begin(32, 100, 0) == 4 && begin(7, 100, 0x10000) == 4, "begin with a bad length, id or sum was accepted", 0);
        ok(c1(0x12, 7) == 4, "begin with no length was accepted", 0);
        { uint8_t q[3] = {0x13, 0, 0}; ok(begin(7, (uint32_t)flen[3], sum) == 0 && rq(q, 2) == 4 && rq(q, 3) == 4, "a piece with no data was accepted", 0); }
        { uint8_t q[40] = {0x13, 0}; memset(q + 2, 0x7F, 38); ok(begin(7, (uint32_t)flen[3], sum) == 0 && rq(q, 11) == 4 && rq(q, 40) == 0, "a malformed packed piece was accepted, or a good one refused", 0); }
        ok(c1(0x15, 0) == 0, "abort", 0);
        { uint8_t q[5] = {0x18, 'U', 'T', 'A', 'X'}; ok(rq(q, 5) == 4 && c1(0x18, 0) == 4, "a wipe without its guard word was done", 0); }
        { uint8_t q[4] = {0x19, 0, 0, 0}; ok(rq(q, 4) == 0x7F, "an unknown number in the range is not refused", 0); }
        noflash = 1; ok(c1(0x10, 0) == 8 && c1(0x12, 0) == 8 && c1(0x17, 0) == 8, "no flash is not reported", 0); noflash = 0;
        ok(holds(0, 0) && holds(5, 20), "the refusals touched a table", 0);
        (void)big;
    }

    /* QA of rc25: targeted checks of the writer's edges */
    {
        wt_utab_t u2;
        uint32_t end0;
        int st, j;
        static uint8_t big[5000];
        /* a piece beyond the length that was announced is refused and writes nothing past the entry */
        fresh(0x8000); upload(0, fac[1], (uint32_t)flen[1]);
        wt_utab_scan(area, asize, &u2); end0 = u2.end;
        memset(big, 0x55, sizeof big);
        ok(begin(2, 100, 5) == 0 && data(0, big, 112) == 3, "a piece longer than the announced table was accepted", 0);
        { int blankafter = 1; for (j = 0; j < 40; j++) if (area[end0 + WTU_ENT + 100 + 4 + j] != 0xFF) blankafter = 0; ok(blankafter, "an over-long piece wrote past the entry", 0); }
        /* more than 128 septets, and a seq byte of 128 or more, are refused; a delete with a table open drops it; the voices are silenced at begin */
        { uint8_t q[400]; memset(q, 0, sizeof q); q[0] = 0x13; q[1] = 0; q[2] = 0;
          ok(c1(0x15, 0) == 0 && begin(3, (uint32_t)flen[3], wt_utab_sum(fac[3], flen[3])) == 0 && rq(q, 132) == 4 && rq(q, 300) == 4, "TDATA with more than 128 septets was accepted", 0);
          q[1] = 200; ok(rq(q, 12) == 4 && resp[3] < 128, "a seq byte of 128 or more was accepted, or echoed", resp[3]);
          alloffs = 0; ok(begin(3, (uint32_t)flen[3], wt_utab_sum(fac[3], flen[3])) == 0 && alloffs > 0, "begin did not silence the voices", alloffs);
          { uint8_t g[6] = {0x16, 0}; usx_wr3(g + 2, (uint32_t)flen[1] - 10); g[5] = 20; ok(rq(g, 6) == 4, "TGET beyond the table's end was answered", 0); }
          ok(c1(0x17, 0) == 0 && data(0, fac[3], 10) == 3, "a delete left the open table open", 0);
        }
        /* an entry that ends exactly at a sector boundary: the next sector is erased too */
        fresh(0x4000); memcpy(area, "WTU1", 4); memset(area + 4096, 0x00, 4096);
        ok(begin(1, 4080, 7) == 0, "begin for an entry ending at a sector boundary", 0);
        { int blank = 1; for (j = 0; j < 4; j++) if (area[4096 + j] != 0xFF) blank = 0; ok(blank, "the sector after an entry that ends at a boundary was not made blank", 0); }
        /* junk after the last entry in its own sector: refused, and the earlier tables are kept */
        { int small = 0; for (j = 1; j < 29; j++) if (flen[j] < flen[small]) small = j;
          fresh(0x8000); upload(0, fac[small], (uint32_t)flen[small]); wt_utab_scan(area, asize, &u2); area[u2.end + 4] = 0x00; }
        st = begin(2, (uint32_t)flen[2], wt_utab_sum(fac[2], flen[2]));
        ok(st == 9 && wt_utab_scan(area, asize, &u2) == 1, "junk after the last entry: not refused, or an earlier table was erased", st);
        /* an area that stops at an entry running past its end: nothing more is written until it is wiped */
        fresh(0x8000); memcpy(area, "WTU1", 4); area[8] = 0xE5; area[9] = 1; area[10] = 0x7E; area[12] = 0xFF; area[13] = 0xFF;
        wt_utab_scan(area, asize, &u2);
        ok(u2.damaged && begin(2, (uint32_t)flen[2], wt_utab_sum(fac[2], flen[2])) == 9, "a damaged area was written to", u2.damaged);
        /* the room the area reports is what can be written, to the byte (and 4 more is refused) */
        fresh(0x2000); memcpy(area, "WTU1", 4); wt_utab_scan(area, asize, &u2);
        for (j = 0; wt_utab_room(&u2, asize) > WTU_MAXLEN && j < 12; j++) { upload(j, fac[j + 3], (uint32_t)flen[j + 3]); wt_utab_scan(area, asize, &u2); }
        { uint32_t room = wt_utab_room(&u2, asize);
          ok(room > 100 && room <= WTU_MAXLEN, "the test area has no usable room figure", room);
          ok(begin(5, room, 0) == 0 && c1(0x15, 0) == 0, "a table of exactly the room was refused", room);
          ok(begin(5, room + 4, 0) == 7, "a table 4 bytes over the room was accepted", room); }
        /* several older entries of an id (cut-off replaces): one finished replace leaves a single valid entry */
        fresh(0x20000); upload(1, fac[14], (uint32_t)flen[14]);
        for (j = 0; j < 3; j++) {                                       /* three replaces, each cut off after the new entry became valid and before the old one was marked */
            long k; int tab = j == 0 ? 7 : j == 1 ? 8 : 9;
            for (k = 1; k < 100; k++) {
                static uint8_t sv[0x20000]; memcpy(sv, area, asize); nops = 0; ops_left = k; cutmode = 0; dead = 0;
                send_from(1, fac[tab], (uint32_t)flen[tab], wt_utab_sum(fac[tab], flen[tab]), 0);
                ops_left = -1; dead = 0; usx_w.active = 0;
                { uint32_t at2[8]; if (wt_utab_entries(area, asize, 1, at2, 8) >= 2) break; }
                memcpy(area, sv, asize);
            }
        }
        { uint32_t at2[8]; int multi = wt_utab_entries(area, asize, 1, at2, 8);
          ok(multi >= 2, "could not make an id with several valid entries", multi);
          ok(upload(1, fac[7], (uint32_t)flen[7]) == 0 && wt_utab_entries(area, asize, 1, at2, 8) == 1 && holds(1, 7), "a finished replace left more than one valid entry", multi); }
        /* QA of rc25b: a delete cut off after its first mark of a duplicated id leaves the NEWER table, never the older one */
        { int tries, got = 0;
          for (tries = 0; tries < 3 && !got; tries++) {
              long k;
              fresh(0x20000); upload(1, fac[14], (uint32_t)flen[14]);
              for (k = 1; k < 100; k++) {
                  static uint8_t sv[0x20000]; uint32_t at2[8];
                  memcpy(sv, area, asize); ops_left = k; cutmode = 0; dead = 0;
                  send_from(1, fac[7], (uint32_t)flen[7], wt_utab_sum(fac[7], flen[7]), 0);
                  ops_left = -1; dead = 0; usx_w.active = 0;
                  if (wt_utab_entries(area, asize, 1, at2, 8) >= 2) { got = 1; break; }
                  memcpy(area, sv, asize);
              }
          }
          ok(got, "could not make two valid entries of one id for the delete test", got);
          if (got) { ops_left = 1; cutmode = 0; dead = 0; c1(0x17, 1); ops_left = -1; dead = 0; usx_w.active = 0;
                     ok(holds(1, 7), "a delete cut off after its first mark brought the older table back", 0); } }
        /* sample slots: TLIST says so; growth into a later slot is refused; a slot header at the start of a blank area refuses */
        fresh(0x3C000); memcpy(area + 2 * WTU_SLOT, "FSMP", 4);
        { uint8_t q0[1] = {0x10}; ok(rq(q0, 1) == 0 && rlen == 12 && resp[11] == 4, "TLIST does not report the sample slot", rlen); }
        fresh(0x3C000); upload(0, fac[1], (uint32_t)flen[1]); memcpy(area + WTU_SLOT, "FSMP", 4); area[WTU_SLOT + 10] = 0x33;
        for (j = 1; j < 30; j++) { st = upload(j % 32, fac[1], (uint32_t)flen[1]); if (st) break; }
        ok(st == 9 && area[WTU_SLOT] == 'F' && area[WTU_SLOT + 10] == 0x33, "growth erased or went over a sample slot written after the tables", st);
        /* a sample slot is not erased by the first upload (the area is the FM-1's sample slots too) */
        fresh(0x3C000); memcpy(area, "FSMP", 4); area[100] = 0x12;
        ok(upload(2, fac[2], (uint32_t)flen[2]) == 9 && area[0] == 'F' && area[100] == 0x12, "a first upload erased a sample slot, or did not say so", 0);
        fresh(0x3C000); memcpy(area + WTU_SLOT, "FSMP", 4);
        ok(upload(2, fac[2], (uint32_t)flen[2]) == 9 && area[WTU_SLOT] == 'F', "a first upload went over the second sample slot", 0);
        ok(wipe() == 0 && upload(2, fac[2], (uint32_t)flen[2]) == 0 && holds(2, 2), "after a wipe a table cannot be sent over what were the sample slots", 0);
        /* the progress events: one for each piece */
        fresh(0x8000); ev_pieces = 0; upload(0, fac[3], (uint32_t)flen[3]);
        ok(ev_pieces == (flen[3] + (int)USX_CHUNK - 1) / (int)USX_CHUNK, "the number of progress events is not the number of pieces", ev_pieces);
    }

    /* power goes at every flash operation */
    {
        static uint8_t base[0x20000];
        int phase, k, mode;
        long total;
        for (phase = 0; phase < 4; phase++) {
            /* 0: replace id 1 (old table there); 1: first table of an empty area; 2: delete; 3: wipe */
            fresh(0x20000);
            if (phase != 1) { upload(0, fac[13], (uint32_t)flen[13]); upload(1, fac[14], (uint32_t)flen[14]); upload(2, fac[10], (uint32_t)flen[10]); upload(3, fac[1], (uint32_t)flen[1]); }   /* the last one is long: it spans sectors */
            memcpy(base, area, asize);
            nops = 0;
            if (phase == 0 || phase == 1) upload(1, fac[7], (uint32_t)flen[7]);
            else if (phase == 2) c1(0x17, 1);
            else wipe();
            total = nops;
            ok(total >= 1, "an operation made too few flash operations to test", (double)total);
            for (mode = 0; mode < 4; mode++)
                for (k = 0; k < total * (mode == 3 ? 12 : mode == 1 ? 9 : 1); k++) {
                    int st, a, b;
                    cut_r = mode == 1 ? (int)(k / total) : -1;       /* mode 1: every prefix length of a program, 0 to 8 bytes (QA: a cut with only the state byte done) */
                    memcpy(area, base, asize); dead = 0; usx_w.active = 0;
                    cutmode = mode; ops_left = k % total;
                    if (phase == 0 || phase == 1) st = upload(1, fac[7], (uint32_t)flen[7]);
                    else if (phase == 2) st = c1(0x17, 1);
                    else st = wipe();
                    ok(st != 0, "a cut-off operation reported success", (double)(phase * 1000 + mode * 100 + k));
                    ops_left = -1; dead = 0; usx_w.active = 0; cut_r = -1;       /* the power is back */
                    wt_utab_scan(area, asize, &u);
                    if (phase <= 1 && cut_kind == 2 && cut_n == 7) {        /* QA of rc25b: a cut inside the header's 7-byte program passes over 8 bytes, not a length that was never written */
                        wt_utab_t ub; wt_utab_scan(base, asize, &ub);
                        { uint32_t e0 = ub.present ? ub.end : WTU_HDR; ok(u.end <= e0 + WTU_ENT, "a cut inside the entry header lost more than the header's 8 bytes", (double)(u.end - e0)); }
                    }
                    for (i = 0; i < 32; i++) if (u.blob[i]) ok(wt_pack_check(u.blob[i], u.len[i]) == u.len[i], "a table that fails its check is listed", i);
                    if (phase == 3) {
                        a = u.count == 0 || (u.count == 4 && holds(0, 13) && holds(1, 14) && holds(2, 10) && holds(3, 1));
                        ok(a, "a cut-off wipe left some of the tables and not others", (double)(mode * 100 + k));
                    } else {
                        if (phase == 0) { ok(holds(0, 13) && holds(2, 10), "a cut-off write damaged another table", (double)(mode * 100 + k)); }
                        else if (phase == 1) ok(u.count == 0 || (u.count == 1 && holds(1, 7)), "a cut-off first table left something else", (double)(mode * 100 + k));
                        else ok(holds(0, 13) && holds(2, 10), "a cut-off delete damaged another table", (double)(mode * 100 + k));
                        a = holds(1, 14); b = holds(1, 7);
                        if (phase == 0) ok(a || b, "a cut-off replace left neither the old table nor the new", (double)(mode * 100 + k));
                        if (phase == 0) {                       /* QA of rc25: a delete after a cut-off replace removes the table, old and new (no older copy comes back) */
                            static uint8_t keep[0x20000];
                            memcpy(keep, area, asize);
                            ok(c1(0x17, 1) == 0 && ({ wt_utab_scan(area, asize, &u); !u.blob[1] && holds(0, 13) && holds(2, 10); }), "a delete after a cut-off replace left a table behind", (double)(mode * 100 + k));
                            memcpy(area, keep, asize); usx_w.active = 0;
                        }
                        if (phase == 2) ok(a || (u.blob[1] == NULL), "a cut-off delete left a table that is not the old one", (double)(mode * 100 + k));
                    }
                    /* sending again: either it works, or the area says it is damaged and a wipe makes it work */
                    st = upload(1, fac[7], (uint32_t)flen[7]);
                    if (phase <= 1 && cut_kind == 2) ok(st == 0, "a power cut inside a program step left the area needing a wipe", (double)(phase * 1000 + mode * 100 + k));
                    if (st != 0) { ok(st == 9 || st == 7, "sending again after a cut failed for another reason", st); ok(wipe() == 0 && upload(1, fac[7], (uint32_t)flen[7]) == 0, "a wipe does not clear a cut-off area", (double)(mode * 100 + k)); }
                    ok(holds(1, 7), "after a cut and a new send the table is not there", (double)(phase * 1000 + mode * 100 + k));
                    if (phase == 0 && st == 0) ok(holds(0, 13) && holds(2, 10), "sending again after a cut damaged another table", (double)k);
                }
        }
    }

    /* filling the whole area, the wipe, and sending it all again */
    {
        int added = 0, st = 0;
        fresh(0x3C000);
        for (i = 0; i < 400; i++) { id = i % 32; t = (i * 7) % 29; st = upload(id, fac[t], (uint32_t)flen[t]); if (st) break; added++; }
        ok(st == 7 && added > 50, "the area did not fill up to 'no room'", st);
        wt_utab_scan(area, asize, &u);
        ok(u.count == 32 && !u.damaged && wt_utab_room(&u, asize) < WTU_MAXLEN, "the full area is not whole", u.count);
        for (i = 0; i < 32; i++) ok(u.blob[i] && wt_pack_check(u.blob[i], u.len[i]) == u.len[i], "a table in the full area is not whole", i);
        ok(upload(0, fac[0], (uint32_t)flen[0]) == 7 || flen[0] <= (int)wt_utab_room(&u, asize), "a table was written where there is no room", 0);
        ok(wipe() == 0 && ev_last == USX_EV_WIPED, "the wipe", 0);
        wt_utab_scan(area, asize, &u); ok(u.present && u.count == 0 && u.end == WTU_HDR, "after the wipe the area is not empty", u.count);
        for (i = 0; i < 29; i++) ok(upload(i, fac[i], (uint32_t)flen[i]) == 0 || i >= 32, "sending after the wipe", i);
        for (i = 0; i < 29; i++) ok(holds(i, i), "a table sent after the wipe is not as sent", i);
        wt_utab_scan(area, asize, &u);
        ok(u.count == 29 && wt_utab_room(&u, asize) > 150000, "after the wipe and 29 tables the room is wrong", u.count);
    }

    /* rubbish */
    for (i = 0; i < 4000; i++) {
        uint32_t size = (i % 3 == 0 ? 8192u : i % 3 == 1 ? 4096u * (2 + rnd() % 8) : 4096u) , k, kind = rnd() % 4;
        static uint8_t tmp[4400];
        fresh(size);
        if (kind == 0) for (k = 0; k < size; k++) area[k] = (uint8_t)rnd();
        else if (kind == 1) { memcpy(area, "WTU1", 4); for (k = 4; k < size; k++) area[k] = (uint8_t)rnd(); }
        else if (kind == 2) { upload(3, fac[1], (uint32_t)flen[1]); for (k = 0; k < 4; k++) area[8 + rnd() % (size - 8)] ^= (uint8_t)(1u << (rnd() % 8)); }
        else { memcpy(area, "WTU1", 4); area[8] = 0xE5; area[9] = (uint8_t)(rnd() % 32); area[10] = 0x7E; area[12] = (uint8_t)rnd(); area[13] = (uint8_t)rnd(); }
        wt_utab_scan(area, size, &u);
        for (k = 0; k < 32; k++) if (u.blob[k]) ok(wt_pack_check(u.blob[k], u.len[k]) == u.len[k] && u.blob[k] >= area && u.blob[k] + u.len[k] <= area + size, "rubbish gave a bad table", (double)i);
        c1(0x10, 0); c1(0x11, (int)(rnd() % 32)); tget((int)(rnd() % 32), tmp, 8);
        { int st = upload((int)(rnd() % 32), fac[2], (uint32_t)flen[2]); ok(st == 0 || st == 7 || st == 9 || st == 6, "sending into rubbish gave an odd status", st); }
        c1(0x17, (int)(rnd() % 32));
    }

    printf("wt_usx_test: %d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
