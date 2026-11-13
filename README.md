# WT-1 (working name): Milestone 1, the Mac DSP core

A portable, integer-only wavetable synth core plus a Mac harness that renders scripts to WAV. See `../SPEC.md`.

```
./build-host.sh                          # build/wtrender
./build/wtrender demos/02_pad.wts out/02_pad.wav
./tests/run_tests.sh                # 191 checks; add --update to re-record tests/golden.txt
WT_MATRIX=1 ./tests/run_tests.sh    # also print the aliasing comparison of the candidate configurations
```

| Path | What |
|---|---|
| `core/wt_core.h` | public API, parameter list (`P_*`), mod sources/destinations |
| `core/wt_tables.c` | lookup tables, mip-level builder, generated tables (BASIC SHAPES, FOLD-SINE, ODD-EVEN, SUB) |
| `core/wt_synth.c` | voices, unison, warp (bend, sync, mirror), FM and PD between the oscillators, table morph, sub, noise + sample layer, SVF filter, 3 envelopes, 2 LFOs, 8-slot matrix |
| `host/wtrender.c`, `host/wtpatch.c` | script to WAV renderer and built-in patches (init pad bass pluck lead sweep fmbell tmorph subnoise) |
| `tests/wt_test.c` | tables, voices, filter, unison/warp/matrix, aliasing, golden hash, benchmark |
| `demos/*.wts`, `out/*.wav` | listening scripts and their renders |

## How it maps to Serum 2 (checked against the Serum 2 User Guide)

| Serum 2 | WT-1 |
|---|---|
| Wavetable frames: in-between frames made by crossfade or by spectral morph (frequency + phase blend), type saved with the table, computed at load | `wt_table_build_ex(..., morph)`: per-table flag; spectral morph adds in-between frames at load (phases are taken relative to the fundamental; in-between frames are level-matched to their neighbours). Up to 32 internal frames per table (`wt_cfg.morph_cap`) |
| Sweeping between wavetables | `A_TABLE2` + `A_MORPH`: crossfade to a second table at the same WT POS; modulate `A_WTPOS` and `A_MORPH` from one source to glide from one table into the other |
| Warp: FM (B) (linear, thru-zero) and PD (B); the other oscillator can be turned down and still modulates | `A_FM`/`B_FM` (true frequency modulation, thru-zero, up to 4x) and `A_PD`/`B_PD` (phase), both directions at once, independent of the warp mode; work with the other oscillator at LEVEL 0 |
| SUB: OCT, CRS, waveform (sine, triangle, square, pulse ...), PHASE (+ contiguous), PAN, LEVEL | `SUB_OCT`, `SUB_CRS` (cents), `SUB_WAVE` 0 sine / 1 triangle / 2 square / 3 pulse, `SUB_PW`, `SUB_PHASE`, `SUB_CONT`, `SUB_PAN`, `SUB_LEVEL`. Square and pulse are the difference of two band-limited saws (aliasing -55 to -80 dB); saw and rounded rect are not included |
| NOISE: colours (white, pink, brown, geiger), STEREO, FILTER; sample loop/one-shot, START, RAND, PITCH, FINE, key track, PAN, LEVEL | `NOI_TYPE` 0..3 (4 = sample only), `NOI_STEREO`, `NOI_FILTER` (negative low-pass, positive high-pass), `NOI_LEVEL`, `NOI_PAN`; sample layer `NOI_SMP` (3 generated loops: CRACKLE, AIR, RUMBLE; room for 4), `NOI_SMP_LEVEL`, `_PITCH`, `_FINE`, `_KEY`, `_START`, `_RAND`, `_LOOP`. Mono 44.1 kHz samples, at most 65535 samples (stereo and sample loading by the editor come later) |
| Filter routing switches per source (S, A, B, C, N) | `A_FLT`, `B_FLT`, `SUB_FLT`, `NOI_FLT`: 1 = through the filter, 0 = direct (one filter for now, not two) |

## Milestone 2: the browser build and editor

```
brew install emscripten                  # once
./web/build.sh                           # build/web/wt1.wasm and build/web/wt1.html (one self-contained page)
node web/test_wasm.mjs                   # the wasm render against the native render
open out/wt1-editor.html                 # or any copy of build/web/wt1.html; Chrome or Edge, click "Start audio"
./web/build-wt2.sh                       # the separate WT-2 editor (drawn LFO shapes, chorus, vowel filter, no drums): build/web/wt2.html
node web/test_wasm2.mjs                  # its checks
```

WT-2 (the drumless FM-1 build) has its own manual, `docs/WT-2-FM1-manual.md`, and its own editor, `out/wt2-editor.html` (`open-editor-wt2.command`).

The page runs the same core as the firmware (WebAssembly in an AudioWorklet at 44.1 kHz). The wasm render is **bit-identical** to the Mac
build (0 LSB difference over a 1 s, 3-voice pad), so what you hear in the editor is what the device will play. It has:
parameter panels for everything in the engine, a 3-slot wavetable view (3D stack with the oscillators' positions), a
modulation matrix, scope and spectrum, patch save and load (optionally with the imported sounds embedded), an on-screen
keyboard, computer keys and WebMIDI input. Wavetables: import WAV (Serum-style 2048-sample multi-frame files, with or
without the `clm` size tag, any frame size, or a whole file as one cycle; resampled to 512 and band-limited), build from a list
of shapes (20 shapes), the factory tables, export WAV, a per-table SPECTRAL / CROSSFADE morph switch. Noise samples: load any WAV
(mono-mixed, resampled to 44.1 kHz, up to 1.49 s, optional normalise and seamless-loop crossfade) into 4 sample slots.
A storage meter counts your sounds against the FM-1's estimated 240 KiB of runtime-writable flash.

Not yet: sending sounds to the device (needs the firmware's SysEx protocol, Milestone 4), a harmonic/draw editor for frames,
stereo samples, undo.

## Milestone 3: the FM-1 firmware (first build, NOT yet run on a device)

```
./build-fw.sh                  # build/wt1.fwsc: the installable package (needs OrbStack/Docker, ~/.jieli toolchain, the JieLi SDK at ~/Documents/_My_Apps_and_Agents/M-Vave/fw-AC79_AIoT_SDK or $AC79_SDK)
```

`firmware/` is X0X's platform layer (hardware, USB MIDI and audio, update loader, recovery, fonts), copied; the instrument and screens
are new (`firmware/src/app/wt_app.c`, `main_wt.c`). The synth is the same `core/` as the Mac and browser builds, compiled with
`-DWT_DEVICE=1`: no libc tables (the lookup tables, factory wavetables and noise loops are const data made by
`tools/gen_wt_data.c`), an integer-only table builder, no 64-bit divides in the per-sample code. `tests/device_core_test.c` proves on the
Mac that this device path renders **exactly** like the normal build (0 of 88,192 samples differ). Build checks all pass: image 303 KB,
RAM 45 KB of 96, pool 283 KB of 336 (three 71 KB wavetables), no soft-double, hardware access only in `hal/`.

First-build controls: keys play (F3 to G5, OCT- / OCT+ shift), K1 to K4 the four values on the page, SELECT the page (OSC A, TABLES,
OSC B, SUB, NOISE, FILTER, AMP ENV, MOD, VOICE), ALGORITHM the patch (9 built-in), PRESETS the table OSC A reads, MASTER the volume.
USB MIDI in plays it (notes, bend, mod wheel). USB audio out records it. Not in it yet: user wavetable/sample loading from the editor,
saving patches, effects, the arpeggiator, the second core.

## Effects and button pages (added after the first device build)

Ported from X0X (GPL-3.0; originally 9W9's reverb, delay and master stage): a distortion with 7 characters (DIODE, CLIP, SAT, BFZ, PDIST, FOLD, CRUSH) and drive,
a one-knob glue compressor, a tempo-synced delay (DIGITAL or TAPE with wow, flutter and saturation, ping-pong, high-pass, tone) and a reverb (four combs, two
allpasses, damping, high-pass), in the order delay + reverb returns, distortion, compressor. `RV_SEND` and `DL_SEND` set how much of the synth feeds them, `BPM` times
the delay. All off by default: with the sends at 0 and no distortion or compressor the stage is skipped and a dry sound is bit-identical to before. Float maths without libm
(`core/fastmath.h`), so Mac, browser and device render the same samples (tests check native = browser = device path with the `space` patch). Costs about 5 % extra
on the Mac with everything on. Patches `space` (pad + reverb + tape ping-pong) and `crunch` (lead + clip + compressor) use them; demos 12 and 13.

**Screens (firmware/src/app/wt_ui.c).** Four big dials per page (K1 to K4): an amber arc is the value; a blue ring outside it shows how far modulation can move it and a bright
blue marker follows the modulated value live. **Modulation by hand:** hold SEL, choose the source with ALGORITHM (LFO 1 .. MOD wheel), and turn the knob of the parameter you want
modulated, on any page; the dial shows that source's amount on it. SEL tapped opens the list pages MOD 1 to 8. `tests/ui_host.c` draws every page and runs button / knob scripts on the
Mac under the address and undefined-behaviour checkers; pictures go to `build/ui/`.

On the FM-1 the buttons open pages (press again for the next page): HOME = PERFORM (four macros), EDIT = OSC A, A TABLES, OSC B, SUB, NOISE, FILTER; ENV = AMP, ENV 2, ENV 3;
LFO = LFO 1, LFO 2; SEL = MOD 1 to 8 (source, destination, amount); FX = DISTORT, DELAY, DELAY 2, TAPE, REVERB, REVERB 2; GLO = VOICE, LEVELS. SELECT steps through all pages.
The button of the page you are on is lit. ARP, SEQ, SAVE, PLAY and REC are reserved for the sequencer and patch saving.

Not in M1: the arpeggiator, the sequencer, the arpeggiator, presets on disk, SysEx, any UI, the device build.
Init-time table generation uses `<math.h>`; before the device build these tables become generated headers.

## Measured (Mac, M1 harness)

Aliased energy relative to total output, worst case over saw / square / 25 % pulse, single voice, C3 to C8
(4-term Blackman-Harris analysis; lower is better). Reproduce with `WT_MATRIX=1 ./tests/run_tests.sh`.

| Interpolation | Samples per top harmonic (bwdiv) | Top-harmonic taper | Aliasing |
|---|---|---|---|
| linear | 2 | none | -31 dB |
| linear | 4 | none | -40 dB |
| cubic | 4 | 60 % | -56 dB |
| cubic (default, taper 50 %) | 4 | 50 % | -54 dB |
| cubic | 8 | 60 % | -65 dB |

Default: cubic, bwdiv 4, taper 50 %, frame size 512. Memory of a built table: 2.25 KiB per frame
(7 mip levels), so 72 KiB for 32 frames and 36 KiB for the 16-frame BASIC SHAPES; three 32-frame tables are 216 KiB of the
360 KiB pool. Frame size 256 halves that but caps level 0 at 63 harmonics.
Host speed: about 45 ns per voice-sample for a heavy voice (2 osc x 3 unison, LP24, sub, warp); the device figure is unmeasured.
