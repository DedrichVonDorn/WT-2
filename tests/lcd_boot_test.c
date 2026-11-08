/* SPDX-License-Identifier: GPL-3.0-only
 * Run the real LCD driver with a traced SPI/backlight HAL, without a device. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#ifndef WT_NODRUMS
#define WT_NODRUMS 0
#endif
#define WT_P37 0
#define BOARD_SMK37 0
static int checks, fails, backlight, display_on, pending;
static uint8_t command;
static uint32_t pixels, white, black;
#define CHECK(c, msg) do { checks++; if (!(c)) { puts("FAIL: " msg); fails++; } } while (0)
static void fm1_lcd_backlight(uint32_t on)
{
#if WT_NODRUMS
    if (on) {
        CHECK(display_on, "backlight enabled before DISPON");
        CHECK(!pending, "backlight enabled before DMA finished");
        CHECK(pixels == 2u * 240u * 240u, "backlight enabled before all landing bands");
    }
#endif
    backlight = on != 0;
}
static void fm1_lcd_hw_init(void) { backlight = !WT_NODRUMS; }
static void fm1_lcd_wait(void) { pending = 0; }
static void fm1_lcd_deselect(void) { CHECK(!pending, "CS released during DMA"); }
static void fm1_lcd_baud(uint32_t b) { (void)b; }
static void fm1_lcd_send_cmd(uint8_t c)
{
    CHECK(!pending, "command interrupted pixel DMA");
    command = c;
    if (c == 0x29) {
#if WT_NODRUMS
        CHECK(!backlight, "DISPON while backlight already enabled");
        CHECK(pixels == 2u * 240u * 240u, "DISPON before all landing bands");
#endif
        display_on = 1;
    }
    pending = 1;
}
static void fm1_lcd_send_data(const void *p, uint32_t n)
{
    const uint8_t *b = p;
    CHECK(!pending, "data interrupted DMA");
    if (command == 0x2C) {
        CHECK(!(n & 1u), "odd pixel transfer");
        for (uint32_t i = 0; i < n; i += 2) {
            uint16_t c = (uint16_t)((uint16_t)b[i] << 8 | b[i + 1]);
            pixels++; white += c == 0xFFFFu; black += c == 0;
        }
    }
    pending = 1;
}
#include "lcd.c"
int main(void)
{
    lcd_init();
    CHECK(pixels == 240u * 240u, "initial GRAM fill missing");
#if WT_NODRUMS
    static uint16_t band[240 * 60];
    CHECK(!display_on && !backlight && !pending, "LCD initialization exposed incomplete frame");
    CHECK(white == pixels && black == 0, "WT-2 initial GRAM clear was not white");
    for (uint32_t i = 0; i < 240u * 60u; i++) band[i] = 0xFFFFu;
    band[120] = 0;                        /* emulate a black landing glyph in a white band */
    for (int i = 0; i < 4; i++) {
        lcd_blit(0, (uint32_t)i * 60u, 240, 60, band);
        CHECK(!display_on && !backlight, "partial landing frame visible");
    }
    CHECK(pending, "last band was not exercising asynchronous DMA");
    lcd_boot_present();
    CHECK(display_on && backlight && !pending, "completed landing frame not presented");
    CHECK(black == 4 && white == pixels - 4, "landing frame pixels corrupted");
#else
    CHECK(display_on && backlight && !pending, "legacy display behavior changed");
    CHECK(black == pixels && white == 0, "legacy initial clear behavior changed");
#endif
    printf("lcd boot (%s): %d checks, %d failed\n", WT_NODRUMS ? "WT-2" : "WT-1", checks, fails);
    return fails != 0;
}
