/* SPDX-License-Identifier: GPL-3.0-only
 * WT-2 user tables (rc25, card #1462): the keyboard's message handler (firmware/src/app/wt_usx.c) as a program, so that the Mac
 * sender (tools/wavetables/wt_send.py --sim) and the tests can talk to the very code that runs on the keyboard.
 *   wt_usx_link FLASH.img        one SysEx message per line on stdin as hex bytes (F0 7D 57 54 .. F7), one answer per line on stdout.
 * FLASH.img is the 240 KiB user-table area (made, erased, when it does not exist); it is saved after every message. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wt_core.h"
#include "wt_int.h"

#define SIZE 0x3C000u
static uint8_t area[SIZE];
static int io_erase(uint32_t off) { if ((off & 4095u) || off + 4096u > SIZE) return -1; memset(area + off, 0xFF, 4096); return 0; }
static int io_prog(uint32_t off, const uint8_t *s, uint32_t n) { uint32_t i; if (off + n > SIZE) return -1; for (i = 0; i < n; i++) area[off + i] &= s[i]; return 0; }
static const wt_utab_io_t IO = {io_erase, io_prog, NULL};
static const uint8_t *usx_port_area(uint32_t *size) { *size = SIZE; return area; }
static const wt_utab_io_t *usx_port_io(void) { return &IO; }
static void usx_port_alloff(void) { }
static void usx_port_event(int ev, int id) { (void)ev; (void)id; }
#include "../firmware/src/app/wt_usx.c"

int main(int argc, char **argv)
{
    char line[4096];
    FILE *f;
    if (argc < 2) { fprintf(stderr, "usage: wt_usx_link FLASH.img\n"); return 2; }
    memset(area, 0xFF, sizeof area);
    if ((f = fopen(argv[1], "rb")) != NULL) { size_t n = fread(area, 1, SIZE, f); (void)n; fclose(f); }
    while (fgets(line, sizeof line, stdin)) {
        uint8_t in[2048], out[2048];
        int v;
        uint32_t m;
        char *p = line;
        {   int cnt = 0, used;
            p = line;
            while (sscanf(p, " %x%n", &v, &used) == 1) { if (cnt >= (int)sizeof in || v > 255) return 3; in[cnt++] = (uint8_t)v; p += used; }
            if (cnt < 6 || in[0] != 0xF0 || in[1] != 0x7D || in[2] != 'W' || in[3] != 'T' || in[cnt - 1] != 0xF7) { printf("BAD\n"); fflush(stdout); continue; }
            out[0] = 0xF0; out[1] = 0x7D; out[2] = 'W'; out[3] = 'T';
            m = usx_reply(in + 4, (uint32_t)(cnt - 5), out, 4);
            out[m++] = 0xF7;
            { uint32_t i; for (i = 0; i < m; i++) printf("%02X%c", out[i], i + 1 < m ? ' ' : '\n'); }
            fflush(stdout);
            if ((f = fopen(argv[1], "wb")) != NULL) { fwrite(area, 1, SIZE, f); fclose(f); }
        }
    }
    return 0;
}
