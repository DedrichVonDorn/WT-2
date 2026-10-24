# WT-1 (working name): a wavetable synth "lite" for the M-Vave FM-1

Status: DRAFT 0.1, 2026-10-23. Nothing is built yet. Items marked **[verify]** are estimates or
assumptions that must be checked on the emulator or the device.

## 1. Goal

A Serum-inspired wavetable synthesizer firmware for the M-Vave FM-1 (SMK-37 Pro and MKE-P37 later, from the same
code). It is a "lite" version: the core of Serum's sound (morphing wavetable oscillators, unison, warp, filter,
envelopes, LFOs, a small mod matrix, effects) within the FM-1's limits. It does not copy Serum's code, presets,
wavetables, skin or name. Our own wavetables and presets are original. Firmware is GPL-3.0 (forked from X0X /
Felucca, same as every mod in `MODS/`).

Non-goals for v1: sample, granular and spectral oscillators, the clip and arp banks, the wavetable *drawing* editor on the
device, Serum file compatibility (Serum `.wav` tables will still happen to load, see 5.3), MPE, the SMK-37 and MKE-P37 builds.

## 2. Platform facts (from the mods' docs; not measured by us yet)

| Item | Value | Source |
|---|---|---|
| Chip | JieLi AC791N, pi32v2 core + a second core (X0X runs drums on core 1) | felucca-smk `HARDWARE_COMPARISON.md`, SLOOP `DUALCORE.md` |
| Clock | 360 MHz requested at boot **[verify actual]** | same |
| FPU | **single-precision hardware FPU** (X0X builds with `-mcpu=r3 -mfprev1`; its build fails if a soft-double routine is linked, so `float` is fine and `double` is not) | measured: X0X build output, 2026-10-23 |
| RAM | 72 KiB RAM + 360 KiB pool, plus about 29 KiB SRAM below the RAM region | `app.ld`, SLOOP `RAM.md` |
| Flash | 1 MiB; FM-1 user data area has 3 sample slots of 80 KiB at 0xA0000, read in place (XIP) | X0X `slots.c` |
| Audio | I2S codec, 24-bit stereo, DMA; USB audio 44.1 kHz stereo | `fm1_audio.h`, X0X manual |
| Display | colour LCD, X0X's drawable area is 240 x 144 | X0X `gfx.c` |
| Controls (FM-1) | 27 keys without velocity, 4 knobs, SELECT, ALGORITHM, PRESETS, MASTER, OCT-/+, 12 function buttons (FX, SEL, ENV, LFO, EDIT, GLO, HOME, SAVE, ARP, SEQ, PLAY, REC) | X0X manual section 3 |
| MIDI | USB MIDI in/out (velocity arrives this way) plus TRS MIDI in on the FM-1 | X0X manual section 16 |
| Build | JieLi clang 4.0.1 in a linux/amd64 Docker container; Docker is **not installed** on this Mac | X0X `BUILDING.md` |

Sample rate: 44.1 kHz (what the FM-1's USB audio and X0X use).

## 3. Sound engine

CPU budget: 360 MHz / 44.1 kHz is about 8,100 cycles per output sample for everything, including effects and the
screen **[verify]**. Targets below are chosen to leave headroom; the second core takes oscillator work if needed.

### 3.1 Voices
- 8 voices, polyphonic, plus mono and legato modes with portamento. Voice stealing: oldest released, then oldest.
- Per voice: OSC A, OSC B, SUB, NOISE, FILTER, AMP ENV, ENV 2, ENV 3, plus 2 global LFOs and 1 per-voice LFO option.
- Fixed-point maths (Q15 / Q31). No floats in the audio path.

### 3.2 Wavetable oscillators (A and B)
- Each oscillator picks any of the loaded tables (see 5) and a **WT POS** (0 to 100 %) that crossfades between adjacent frames.
- Frame size 512 samples (M1 result: 256 limits level 0 to 63 harmonics; see `WT-1/README.md`). Tables hold 2 to 64 frames.
- Anti-aliasing: each frame has band-limited mip levels (one per octave, 7 levels, never below 64 samples), built on load
  (on the device, or by the Chrome editor before upload). Each level keeps harmonics up to a quarter of its length, the top half
  of them tapered, and is read with cubic interpolation. **M1 measured about -54 dB aliasing for this (linear, no taper: -31 dB).**
  Memory: 2.25 KiB per frame with mips, so a 32-frame table is 72 KiB of pool RAM and three of them are 216 KiB. This is the main
  RAM risk; options are 16-frame tables, frame size 256, or building mips only for the two tables in use.
- Controls per oscillator: LEVEL, PAN, OCTAVE (-3..+3), SEMI, FINE, PHASE, RANDOM PHASE, WT POS, WARP, UNISON.
- **Warp (v1: 4 modes, Serum-style):** BEND (+/-), SYNC (hard sync to an internal master), MIRROR, FM FROM B (FM from the
  other oscillator). Each has one AMOUNT. Later: ASYM, PWM, FLIP, QUANTIZE, REMAP.
- **Unison:** 1 to 5 voices per oscillator (1 to 3 when all 8 voices are in use, **[verify]**), DETUNE, BLEND (centre vs.
  sides), stereo SPREAD. Detune curve like Serum's: slightly non-linear.

### 3.3 SUB and NOISE
- SUB: sine, triangle, square, saw; octave -2..0; level, pan.
- NOISE: white and pink; level, pan. One-shot noise samples are out of scope.

### 3.4 Filter (one per voice, v1)
- State-variable filter, zero-delay-feedback topology (the published Simper design), with types: LP12, LP24 (two stages),
  HP12, BP12, NOTCH, and a bypass. CUTOFF, RESO, DRIVE, KEY TRACK, and MIX (dry/wet).
- Cutoff modulation is exponential. Cutoff and reso are smoothed per block to avoid zipper noise.
- Later: second filter with serial/parallel routing, comb, formant.

### 3.5 Modulation
- ENV: AMP, ENV 2, ENV 3: DAHDSR (delay, attack, hold, decay, sustain, release) with curve per stage.
- LFO: 2 global LFOs: SINE, TRI, SAW, SQUARE, S&H, SMOOTH-RANDOM; rate in Hz or tempo-synced; mode FREE or TRIGGER; RISE (fade-in).
- Other sources: VELOCITY (from USB MIDI; fixed 100 from the FM-1's own keys), NOTE, MOD WHEEL (MIDI), PITCH BEND (MIDI),
  4 MACROS (the four knobs), RANDOM-per-note.
- **Matrix:** 8 slots: SOURCE, DEST, AMOUNT (bipolar), optional CURVE. Destinations: any oscillator WT POS, WARP, UNISON DETUNE,
  LEVEL, PAN, PITCH, filter CUTOFF, RESO, DRIVE, LFO RATE, FX sends. Default patches use the first few slots only.

### 3.6 Effects (global, reusing X0X's `fxbus.c` / `master.c` where they fit)
Order: DRIVE (distortion), CHORUS, DELAY (tape/stereo), REVERB, then master COMPRESSOR / limiter. Each has on/off plus 2 to 4
parameters. Serum's full 14-module rack is out of scope. **[verify]** X0X's reverb and delay cost on this firmware's load.

### 3.7 Arpeggiator (v1.1, not in the first emulator milestone)
UP, DOWN, UP-DOWN, RANDOM, rate, gate, octave range, hold.

## 4. Built-in wavetable: BASIC SHAPES (original)

Generated mathematically in firmware, so it exists even with no user table loaded and costs no flash.
We do **not** use Xfer's `Basic Shapes.wav` (we inspected it: 7 frames; it is a copyrighted file, though plain shapes
are not). Ours has 16 frames, in this morph order (each frame from a harmonic series, so mips are exact):

1. Sine  2. Sine + 2nd harmonic (soft)  3. Triangle  4. Triangle-to-saw blend  5. Saw  6. Saw (bright, 1/n^0.7)
7. Half-saw  8. Square (50 %)  9. Pulse 37.5 %  10. Pulse 25 %  11. Pulse 12.5 %  12. Pulse 6.25 %  13. Half-sine (rectified)
14. Double-pulse  15. Stepped triangle (4 steps)  16. Stepped saw (4 steps)

Also generated: FOLD-SINE (sine through a wave-folder, 16 frames) and ODD/EVEN additive sweep as optional extra factory
tables, if the 3 user slots are not in use.

## 5. Wavetable storage and replacement (the part you asked about)

### 5.1 Slots
- 3 slots of 80 KiB each, in the FM-1's existing user-data area (0xA0000..). That fits 159 frames of 256 x int16 per
  slot, minus the header; cap at **64 frames per table**.
- Slot 1..3 are the "loaded" tables, selectable by OSC A and OSC B at any time. An empty slot falls back to generated
  BASIC SHAPES (slot 1), FOLD-SINE (slot 2) and an ODD/EVEN sweep (slot 3).
- Wavetables live in flash **separately from the firmware**: replacing one never needs a firmware install. On boot (and after an
  upload) the firmware builds the mip levels into pool RAM.
- Header (extends X0X's `FSMP` slot header, a new magic `FWTB`): version, name (8 ASCII), frame count, frame size, data length,
  CRC-32, flags (interpolation hint, whether mips are stored). Slot is valid only if the CRC matches.

### 5.2 Chrome editor (WebMIDI + SysEx, same approach as X0X's `web/` pages)
Single static page, Chrome or Edge, FM-1 on USB; no driver. It talks the Felucca-family SysEx frame
`F0 7D 46 4C <cmd> ... F7` (non-commercial ID), adding commands for: slot info, begin/write/end/erase/read (same pattern as X0X
`SMP_*`), parameter get/set/dump, preset get/put, and a watch push so the page mirrors the device. Features:
1. **Slot manager:** three slots, names, frame counts, upload, download, erase.
2. **Import:** drop in any single-cycle `.wav` (power-of-two length) or a multi-frame wavetable; set frames per file (e.g. 256, 512, 2048),
   it resamples to 256 and normalises.
3. **Generate:** harmonic builder (draw 64 harmonic amplitudes / phases per frame), basic-shape generators, and morph
   between two frames to fill in the table. These are the "all the basic shapes" tools.
4. **Frame view:** 2D waveform and a 3D stack of frames like Serum's display, with the WT POS marker.
5. **Sound editor:** every parameter, the mod matrix, and a preset library with import/export as JSON.
6. **Audition in the browser** using the same engine compiled to WebAssembly (section 7), so the table sounds the same before upload.

### 5.3 Compatibility note
Serum tables are 2048-sample frames with a `clm ` chunk. The importer will accept them (resampling 2048 to 256) if you
drop one in; that is only a by-product, not a goal. Do not redistribute Xfer's tables.

## 6. Device user interface (FM-1, 240 x 144 screen)

| Button | Page |
|---|---|
| HOME | PLAY: patch name, the active wavetable with its WT POS cursor, level meter |
| EDIT (press again for next page) | OSC A, OSC B, SUB / NOISE, UNISON / WARP |
| (separate button) FILTER via SEL page list | FILTER page |
| ENV | AMP / ENV 2 / ENV 3 (press again for next) |
| LFO | LFO 1, LFO 2 |
| SEQ | MOD MATRIX (8 slots) |
| FX | DRIVE / CHORUS / DELAY / REVERB |
| PRESETS | next patch; SELECT = previous / next; ALGORITHM = bank |
| GLO | global settings (tune, MIDI channel, pitch-bend range, voice mode, glide) |
| SAVE | save patch; hold: copy |
| OCT-/OCT+ | octave shift |
| KNOB 1..4 | the four values on the current page; with HOME held: the four MACROS |
| MASTER | volume |

Keys: 27 keys play notes (C to D#, plus OCT-/+). No velocity from the keys (the hardware doesn't send it). Patches: 4 factory banks
planned (about 64 factory patches in the first release is a stretch; start with 16), 32 user patches stored in flash.

## 7. Software architecture and the Mac emulator (first milestone)

```
MVave/WT-1/
  core/        portable C99 DSP: osc, mip builder, unison, warp, filter, env, lfo, matrix, fx, voice allocator
  app/         parameters, patches, UI pages, wavetable slots, SysEx editor protocol
  hal/         copied from X0X: audio, USB, flash, LCD, buttons (only for the device build)
  host/        Mac harness: renders WAVs from scripts, golden-render tests, optional live audio
  web/         the Chrome editor + the in-browser emulator (core compiled to WebAssembly)
  tools/       build.py, wavetable generators, packaging (fm1pkg_make.py), installer
```

- `core/` has no hardware or OS dependency, uses fixed-point only, and builds with `-ffp-contract=off` so host and device agree
  bit for bit (as X0X does). Golden-render tests (script in, WAV hash out) guard the sound.
- Milestone M1 (Mac only): `core/` plus a host program that renders notes and patches to WAV, a spectrum/alias test (the
  saw at C7 must not fold), a CPU cost counter per voice, and BASIC SHAPES. No UI.
- M2: WebAssembly build + Chrome page with sound, the wavetable generators / importer, and the parameter UI. Needs
  **Emscripten** (`brew install emscripten`; not installed).
- M3: device UI pages and X0X-derived HAL on the FM-1; needs **Docker Desktop**, the JieLi toolchain and the AC79 SDK
  (`tools/get_toolchain.sh`).
- M4: SysEx wavetable upload to flash, presets, installer package.
- M5: SMK-37 / MKE-P37 build (`BOARD_SMK37`; its user data area has only 2 sample slots, 2 x 80 KiB, so 2 user tables there
  unless storage is reclaimed).

## 8. Risks

1. **CPU:** unison x warp x 8 voices may exceed the budget; the second core and a voice cap are the mitigations. Measure early (M1 cycle counter, then on the device).
2. **RAM:** mips for three 32-frame tables are about 96 KiB of the 360 KiB pool; X0X-style effects add buffers. Fallback: mips for 2 tables only, or 12-bit frames.
3. **Aliasing vs. size:** 256-sample frames limit bandwidth for bright tables; 512 is the fallback.
4. **Flash wear / safety:** only the user-data windows may be written (the flash map refuses calibration, Bluetooth and key areas); write the slot only after the CRC of the upload matches, as X0X does.
5. **Unverified chip facts:** no FPU and the actual clock come from other people's docs.
6. **Licensing:** fork of GPL-3.0 projects, so GPL-3.0; do not ship Xfer wavetables, presets, samples or skin; avoid the Serum name and logo.

## 9. Open decisions

1. Name (working: WT-1).
2. Frame size 512 (default after M1) vs. 256; and whether -54 dB aliasing is good enough after listening to `WT-1/out/06_*.wav`.
3. Frames per table cap (64) and whether to let the editor store 12-bit frames to fit more.
4. v1 filter: one per voice (proposed) or two.
5. Do you want the editor to be a page on a hosted site (like the other mods, via GitHub Pages) or just a local file?

## 10. Added after M1 (decisions and findings)

**Serum mapping.** The oscillator, sub and noise sections now follow the Serum 2 User Guide: per-table spectral or crossfade frame
morph, two-table morph, FM and PD between A and B (working with the other oscillator at level 0), a sub with sine / triangle /
square / pulse (plus OCT, CRS, PHASE, contiguous), a noise oscillator with white / pink / brown / geiger colours, STEREO, FILTER and a
looping sample layer (START, RAND, PITCH, FINE, key track, one-shot), and per-source filter routing. Table in `WT-1/README.md`.

**Storage on the FM-1 (from X0X's flash map, not measured).** 1 MiB flash in all. Runtime-writable: 0x97000..0xDFFFF (about 292 KiB)
plus 0xFC000..0xFEFFF (12 KiB of globals). X0X uses it as roughly 52 KiB of store (settings, patterns) and three 80 KiB sample slots.
The app image lives in its own region below 0x93000. Wavetable source frames at 512 samples x int16 are 1 KiB each, so a 64 KiB
slot holds 64 frames; mips are built into RAM at load. Noise samples at 44.1 kHz int16 are 88 KiB per second; X0X's IMA ADPCM
format stores 4x that. Budget to settle: tables vs. samples vs. patches inside the 292 KiB.

**Noise colours cost no storage:** white, pink, brown and geiger are generated live. Samples are for textures.

**USB thumb drive without a computer.** Not in v1. The port is a USB *device* port, used for MIDI and audio. Speak37 (SMK-37 Pro)
contains a working USB *host* stack (enumeration, hubs, audio class) that proves the chip's controller can host, but: the SMK-37
port supplies no VBUS (a powered hub or Y cable is needed), whether the FM-1 can supply it is unknown, there is no mass-storage
or FAT code in any mod, and host mode would take the port away from USB MIDI and audio while the drive is in use. A later
milestone could add read-only FAT32 mass storage on top of Speak37's host code, behind a powered hub. The Chrome editor
(WebMIDI over the same cable) is the v1 way to load wavetables and samples.

## 11. Device toolchain (set up 2026-10-23, Mac Studio)

OrbStack (Docker, x86-64 containers through Rosetta), the JieLi compiler in `~/.jieli/toolchain` and the three checked AC79 SDK files in
`~/fw-AC79_AIoT_SDK` are installed. The unmodified X0X firmware builds for the FM-1 (`build/x0x.fwsc`, 609,680 bytes, identity
`FM-1_900`). Facts from that build: the app image is 581 KB, X0X leaves 1 KB of its 96 KiB RAM and 9.7 KB of its 336 KiB pool free (we start
from an empty firmware, so these are our budgets), and the chip has a single-precision FPU, so the device build may use `float` (not `double`).
Colima's VM could not be reached over SSH on this Mac, hence OrbStack.

## 12. First device build (2026-10-23)

`WT-1/build/wt1.fwsc` builds (identity `FM-1_900`, app 303 KB of the 588 KB slot, RAM 45 KB, pool 283 KB). It has **not been run on hardware**.
Unknowns to measure on the device: boot time (three 31-frame tables are built from const frames at start-up with a 64-bit integer
analysis, the biggest guess: it may take seconds), the audio load of 8 voices with unison and a heavy patch (the half-buffer is 11.6 ms; the
CPU % is on the screen), key and knob feel. Safety nets inherited from X0X: the update loader and M-UPGRADE entry, OCT- + OCT+ held 5 s for
update mode, safe mode after two failed boots, a boot-loop guard, and a watchdog (fed while the tables build). To go back: install
`OFFICIAL/FM-1.fwsc` with the same installer.

## 13. Next phase: button pages, sequencer, effects, drums (design, 2026-10-23, not built)

Everything here reuses X0X's code where it exists (GPL-3.0, already running on this chip): `seq/sequencer.c`, `seq/pattern.h`,
`seq/tb3po.c`, `seq/motion.c`, `dsp/fxbus.c` (effects), `dsp/drum909.c`, `dsp/drum808.c`, and X0X's UI conventions (docs/MANUAL.md).

### 13.1 Button pages (a button pressed again flips to its next page; held with a key it is a modifier, as in X0X)

| Button | Pages (press again for the next) | Held with a key |
|---|---|---|
| HOME | PLAY (patch, waveform, meters), then the PATTERN screen (16 patterns as boxes on the white keys) | with a white key: pick a pattern from any screen |
| EDIT | OSC A, A WARP/UNISON, OSC B, TABLES (table, table 2, morph, FM, PD), SUB, NOISE, FILTER | hold a step, turn a knob: a p-lock |
| ENV | AMP, ENV 2, ENV 3 | **accent** on the step key |
| LFO | LFO 1, LFO 2, MACROS, MIXER (levels of synth, drums) | **slide** on the step key |
| SEL | MOD MATRIX 1-4, 5-8; then the full parameter list of the page | |
| FX | DISTORTION, COMPRESSOR, DELAY, REVERB | |
| SEQ | STEPS (the grid), PATTERN (length, rate, swing, direction, transpose), GENERATE (TB-3PO-style), SONG/CHAIN | hold a step, turn: note, velocity, gate, chance |
| ARP | MODE, RATE, GATE, OCTAVES, HOLD | |
| GLO | VOICE (mode, glide, bend, tune), MIDI, DISPLAY, CLEAR, CALIBRATION | |
| SAVE | PATCH save / load (user slots in flash), COPY | hold + pattern key: copy/paste |
| PLAY / REC | start/stop; record live or step by step | |
| OCT- / OCT+ | octave (or the 16-step page on SEQ: 1-16 .. 49-64) | rest / tie while holding ENV / LFO |
Knobs K1-K4 always edit the four values shown; SELECT turns pages too; ALGORITHM = patch; PRESETS = pattern; MASTER = volume.

### 13.2 Step sequencer
Per step: up to 4 notes (a chord), **velocity 1-127**, gate length, **accent** (a velocity and filter boost, also a mod-matrix source `ACCENT`), slide (legato glide into the next
step), tie, rest, and a chance 5-100 % or a cycle (1:2 .. 8:8), as X0X. Per pattern: length 1-64, rate (16th, 16th triplet, 32nd, 8th triplet),
swing, direction (forward, reverse, ping-pong, random), transpose; 16-32 patterns, chains, a song. Entry as X0X: white keys are steps, hold ENV or LFO for
accent or slide, REC makes the 27 keys a keyboard written step by step (stopped) or live (playing). Knob motion (recorded knob moves) and p-locks
(a step's own value for any parameter) from X0X's `motion.c`. A TB-3PO-style generator writes acid lines. Runs sample-accurate in the audio code
(X0X's design: `seq_until_event` / `seq_advance`); MIDI clock in and out as X0X.

### 13.3 Effects (from X0X's fxbus: 9W9's reverb and delay, plus X0X's additions)
Distortion with 7 characters (Diode, Clip, Sat, BFZ, PDIST, Fold, Crush) and drive; a one-knob glue **compressor**; a **delay** (tempo-synced, DIGI or
TAPE with wow, flutter and saturation, ping-pong, HPF, tone); a **reverb** (four combs, two allpasses, damping, HPF). Serum's rack order is user-chosen;
ours is fixed: DIST -> DELAY -> REVERB -> COMP, with per-source sends for synth and drums. Serum 2 has no delay module; ours adds one from X0X.
Cost: reverb about 20 KB of RAM, delay line 2 s mono = 176 KB in X0X: we get 0.5-1 s (the pool is the limit; see below).

### 13.4 Drums (909 and 808 from X0X)
A DRUMS part with a kit switch: 909 (modelled kick, snare, toms, rim, clap; sampled hats and cymbals from ER-99) or 808 (11 tracks), 11 tracks on the black keys,
accent row, own pattern and mixer level, sends to the effects. X0X runs both kits on the second core.

### 13.5 Budgets (estimates, to be measured)
- Flash image: now 303 KB of a 588 KB slot. Drums add 221 KB of samples and about 60 KB of code, effects and sequencer about 40 KB: **over by about 30 KB**. To fit: store only the 16 stored frames of each factory table and build the spectral frames on the
  device (saves 48 KB; needs float cos/atan2: the FPU has them, doubles are not allowed), shorten the three noise loops (saves 48 KB), and use X0X's compact sample format.
- Pool (336 KB): three 31-frame tables use 214 KB, the canvas 69 KB. Making the canvas 240 x 60 saves 34 KB. Delay line and reverb need about 100 KB: tables for two of the three slots
  stay resident, or 16-frame tables are used, or the delay is 0.5 s.
- CPU: unmeasured. The second core (X0X renders its drums there; on some units it does not start and everything falls back to one core) is the way to fit synth + drums + effects.

### 13.6 Order of work
1. Measure the current build on the FM-1 (boot time, CPU % with a chord) before adding load.  2. Effects (port fxbus, add to the editor and the Mac render, then the FX pages).
3. The button-page framework, patch save and load (flash).  4. Sequencer and arpeggiator.  5. Drums.  6. Extras: knob motion, p-locks, TB-3PO generator, an orbit-style modulation source from Vector37.

Other firmwares: Vector37's orbit (a point moving on a path as a modulation source), Felucca's arpeggiator and engines, MAKU's generative ambience, FoMni's strum plate and Ketch's tracker are candidates; only the X0X pieces are costed above.

### 13.7 Progress (2026-10-23)
Done: the effects (section 13.3) in the core, the editor (Distortion, Compressor, Delay, Reverb panels) and on the device (FX button pages), with the button-page framework
(EDIT, ENV, LFO, SEL, FX, GLO, HOME). The device build: image 318 KB, RAM 64 KB of 96, pool 308 KB of 336: the screen is drawn in four 240 x 60 bands (the canvas shrank from
240 x 144) and the delay line is 32768 samples (0.74 s) in the pool. Not yet run on the FM-1. Still to do, in this order: patch save and load (flash), sequencer and arpeggiator, drums.

### 13.8 Screen redesign and a bug (2026-10-23)
Bigger fonts, dials with a blue modulation ring, hold-SEL modulation assignment, 38 pages (WT-1/firmware/src/app/wt_ui.c). Found by running the screen code on the Mac under AddressSanitizer: the code that
appended a '%' re-measured the string after overwriting its end mark and could write past a 16-byte buffer on the device (present in the first builds' CPU readout: a likely cause of the boot crashes); the filter
drive's clipper could overflow 32 bits at very high levels. Both fixed. `tests/run_tests.sh` now runs the screen test.

### 13.9 Sequencer + oscillator pages on the FM-1 (2026-10-23)
- SEQ button pages: STEPS (16 white keys = steps; tap toggles, hold + K1 note / K2 velocity / K3 gate / K4 chance; ENV accent, LFO slide, ARP tie, SAVE clear; OCT -/+ page the 64-step grid or shift a held step an octave; black keys pick patterns), PATTERN, PATTERN 2, PLAY SETUP. PLAY / REC on the transport buttons.
- Oscillator pages: no separate WAVEFORM page; OSC A / A WARP / A TABLE / A TUNE and OSC B / B WARP / B TABLE / B TUNE each show that oscillator's own waveform (it follows modulation live) with four small dials below. WARP pages carry warp mode + amount and FM / PD from the other oscillator.
