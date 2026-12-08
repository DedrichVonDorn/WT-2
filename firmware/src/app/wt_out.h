/* SPDX-License-Identifier: GPL-3.0-only */
/* rc37 (card #2390): the two outputs, split. Included by wt_app.c on the keyboard and by wt_ui.c (so tests/ui_host.c gets it too).
 *
 * Before: the synth rendered into int16, the hardware MASTER pot scaled that into the codec buffer, and the USB audio
 * input copied the codec buffer, so turning the pot down also turned Ableton's recording down.
 * Now one rendered block feeds two copies:
 *   1. USB: the block scaled by USB OUT (a device setting, GLOBAL > MIDI K4), handed to uac_tap, BEFORE the pot;
 *   2. speaker / line out: the same block scaled by the MASTER pot, AFTER the USB tap (the pot touches nothing else).
 * The LEVELS page's MASTER parameter is applied inside the synth (core/wt_synth.c), before both: it still moves both.
 *
 * USB OUT: 0..100 %, default 50. Gain (Q12, the same scale as the pot's master_q12) = level^2 * 8192 / 10000:
 *   0 % = silence, 50 % = 2048 = exactly the old USB level with the pot at its power-on place (master_q12 2048),
 *   100 % = 8192 = the synth's int16 output passed to USB unchanged (+12 dB over the old default). The squared curve is
 *   the pot's own (k10^2 >> 8). It cannot clip past the synth: 8192 maps an int16 sample s to s << 8, which is within
 *   the codec's 24 bits, and uac_tap's >> 8 gives back s itself (its cubic resampler still saturates with uac_s16). */
#ifndef WT_OUT_H
#define WT_OUT_H
#include <stdint.h>

#define WT_USBOUT_DEF 50                /* % */
#define WT_USBOUT_MAX 100
#define WT_USBOUT_Q12_MAX 8192

static inline int32_t wt_usbout_q12(int lvl)
{
    if (lvl < 0) lvl = 0;
    if (lvl > WT_USBOUT_MAX) lvl = WT_USBOUT_MAX;
    return (int32_t)((lvl * lvl * WT_USBOUT_Q12_MAX + 5000) / 10000);
}

static volatile int32_t wt_usb_q12 = 2048;      /* the UI writes it (one aligned word), the audio interrupt reads it */

/* o[i] = r[i] * g / 32: int16 in, the codec's 24-bit samples in int32 out (X0X's level: g 4096 is 6 dB under full scale) */
static inline void wt_out_scale(int32_t *o, const int16_t *r, uint32_t n, int32_t g)
{
    uint32_t i;
    for (i = 0; i < 2u * n; i++) o[i] = ((int32_t)r[i] * g) >> 5;
}

typedef void (*wt_tap_fn)(const int32_t *, uint32_t);

/* one block of n stereo frames: USB first (USB OUT, before the pot), then the speaker buffer (the pot only).
 * o ends up holding the speaker's samples; tap sees the USB ones. tap 0 or usb_on 0: no USB copy. */
static inline void wt_out_block(int32_t *o, const int16_t *r, uint32_t n, int usb_on, int32_t pot, wt_tap_fn tap)
{
    if (usb_on && tap) {
        wt_out_scale(o, r, n, wt_usb_q12);
        tap(o, n);
    }
    wt_out_scale(o, r, n, pot);
}
#endif
