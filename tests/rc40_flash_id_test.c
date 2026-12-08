/* WT-2 rc40 (Dec 8, 2026): the flash chips the app's storage accepts (FL_JEDEC_OK, firmware/hal/fm1_flash_map.h).
 * Newer FM-1 units sold since autumn 2026 carry a UC25HQ80, JEDEC id 0xB36014, instead of the Puya P25Q80 0x856014
 * (TheFirmwareHub heads-up). Both 1 MiB, the same plain SPI NOR commands. Checks both boards: FM-1 (856014, B36014)
 * and SMK-37 Pro (EB6014, 856014, B36014), and that 0, FFFFFF and other ids are refused. Built twice by run_tests.sh. */
#include <stdint.h>
#include <stdio.h>
#include "fm1_flash_map.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void)
{
    const char *board = BOARD_SMK37 ? "SMK-37 Pro" : "FM-1";
    CHECK(FL_JEDEC_OK(0x856014u), "%s: Puya P25Q80 856014 accepted", board);
    CHECK(FL_JEDEC_OK(0xB36014u), "%s: UC25HQ80 B36014 accepted", board);
#if BOARD_SMK37
    CHECK(FL_JEDEC_OK(0xEB6014u), "%s: EB6014 accepted", board);
#else
    CHECK(!FL_JEDEC_OK(0xEB6014u), "%s: EB6014 (the SMK-37 Pro part) refused", board);
#endif
    CHECK(!FL_JEDEC_OK(0x000000u), "%s: 0 refused", board);
    CHECK(!FL_JEDEC_OK(0xFFFFFFu), "%s: FFFFFF (no chip answering) refused", board);
    /* other makers / sizes, one byte off each accepted id, and ids with junk in the top byte */
    static const uint32_t other[] = { 0xEF4014u, 0xC84014u, 0x1C7014u, 0x204014u, 0x856015u, 0x856013u,
                                      0x856114u, 0xB36015u, 0xB36013u, 0xB36114u, 0xB46014u, 0x00856014u | 0x01000000u,
                                      0xB36014u | 0xFF000000u, 0x85601400u };
    for (unsigned i = 0; i < sizeof other / sizeof other[0]; i++)
        CHECK(!FL_JEDEC_OK(other[i]), "%s: %08X refused", board, other[i]);
    printf("rc40_flash_id_test (%s): %d checks, %d failed\n", board, checks, fails);
    return fails != 0;
}
