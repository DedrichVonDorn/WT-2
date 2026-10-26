# WT-1 for the MKE-P37 (EROK): design

Status: proposal, agreed so far (2026-10-26): same repo with its own UI layer; pads are the step grid by default;
faders are dynamic by default and can be pinned to fixed controls, saved in the patch. Nothing below the
"Agreed" line is built yet, and nothing here has been tried on a P37.

## What the hardware gives (from `firmware/hal/smk_input.h`, tested upstream on an SMK-37 Pro)

| Control | Count | Notes |
|---|---|---|
| Keybed | 37 keys | velocity (two contacts) |
| Pads | 16 (2 rows of 8) | velocity and pressure; the HAL already maps them to notes |
| Buttons | 18 | each with an LED: KNOB BANK, FADER BANK, <, >, OCT-, OCT+, ARP, NOTE REPEAT, SCALE, CHORD, GLOBE, BT, PATCH, PARA, FX, SEQ, SEQ PLAY, SEQ REC |
| Encoders | 8 | K1 is a master-volume pot in the HAL, so 7 are free (K2..K8) unless K1 is repurposed |
| Faders | 4 | 0..127 |
| Wheels | 2 | pitch bend, mod |
| Pedal | 1 | |
| Screen | 240 x 240 | same as the FM-1 |

The FM-1 has 14 buttons, 4 knobs, 3 encoders, 27 keys (no pads, faders, wheels).

## Agreed

1. **Structure.** The synth, sequencer, drums, effects and patch store are shared (`core/`). The P37 gets its own
   control layer and screens (`wt_ui_p37.c`) built as its own firmware (`BOARD=smk37`), plus its own editor page.
   The FM-1 build is untouched (golden hashes must not move).
2. **Pads = the step grid.** On SEQ, the 16 pads are 16 steps of the current pattern; on DRUMS, the 16 steps of the
   selected drum track. A pad press toggles the step, its pressure sets the velocity. `<` and `>` (or the keys)
   choose which 16 steps of a 64-step pattern. A held pad plus a knob edits that step (pitch, velocity, gate, length).
3. **Faders: dynamic, pinnable.** By default a fader controls a parameter of the page that is open, but never one a
   knob already shows. A fader can be pinned to a fixed control (hold FADER BANK and move the fader, then pick the
   control); pins are saved in the patch and restored with it.

## Proposed (to confirm before building)

- **Knobs:** eight knobs show the eight parameters of a page, so the FM-1's two-page groups (OSC, FILTER, ENV, ...)
  collapse to one page each. KNOB BANK flips to the second set of eight on pages that have more.
- **Buttons, one press to a page** (FM-1 labels on the left):
  PARA = oscillators (press again: A, B, SUB, NOISE), FX = effects, PATCH = patch list / SAVE (hold),
  GLOBE = global (voice, MIDI, clock, setup), BT = mixer, SCALE = scale, SEQ = note steps, ARP = arpeggiator,
  CHORD = envelopes and LFOs (press again to cycle), NOTE REPEAT = drum steps and drum sound,
  SEQ PLAY / SEQ REC = transport, OCT- / OCT+ = octave, < and > = previous / next page.
  LEDs show the page and the transport state.
- **Wheels and pedal:** pitch bend, mod wheel (to the LFOs), sustain pedal.
- **Faders default (when nothing is pinned):** the unclaimed parameters of the open page; on the pads' pattern pages,
  swing / gate / probability.
- **Pad play mode:** a button chord turns the pads into drum pads (11 drum tracks) or note pads, with pressure.
- **Editor:** a P37 page of the web editor with the same layout (8 knobs, 4 faders with pins, 16-pad step grid, the
  18 button pages), so patches and the pin assignments can be edited and sent over USB like today.

## Open questions

- Is K1 the master volume (as the HAL has it), or should it be a normal knob?
- Do you want the two button rows relabelled with stickers, or should I keep the printed names and live with the
  mismatch (PARA = oscillators)?
- Install identity: your EROK took `SMK-37 Pro_016`, so the P37 build uses the "SMK-37 Pro" identity by default.

## Steps

1. **Hardware check** (now): install `out/wt1-p37-test.fwsc` (the current FM-1 UI on the P37 hardware). Report what
   works: screen, buttons, encoders, pads, faders, wheels, LEDs, USB.
2. Control layer: pads, faders, wheels, 8 knobs and button LEDs wired into a P37 UI that reuses the screen pages.
3. P37 pages and button map; fader pins in the patch store.
4. P37 editor page.
5. Manual and screenshots for the P37.
