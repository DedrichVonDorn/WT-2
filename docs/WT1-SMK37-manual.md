# WT1-SMK37: User Manual

WT1-SMK37 is the WT-1 firmware built for the **EROK MKE-P37 / M-Vave SMK-37** keyboard (37 keys, 16 RGB pads, 18 buttons, 8 knobs, 4 faders, pitch and mod wheels, a pedal input and a 240 x 240 screen). It turns the keyboard into a Serum-2-inspired wavetable synthesizer with a TR-909 / TR-808 drum machine, a step sequencer, an arpeggiator and an effects section.

This manual was written from the firmware source (`firmware/src/app/wt_ui.c`, `panel.c`, `plat.h`, `plat_fm1.c`, `core/`, `tests/ui_host.c`, `web/app.js`), so every control, page and range below is what the code does. Anything the code did not settle is collected under "Notes to verify" at the end. **Nothing in this manual has been verified on the keyboard itself**: the whole P37 build has been exercised only in the Mac simulation (see "Status and changelog").

The synth engine, drums, sequencer, effects and patches are the same code as the FM-1 build. For the detail of the shared sound-design chapters (oscillators, filter, envelopes, LFOs, modulation, effects) the [FM-1 manual](WT-1-FM1-manual.md) goes deeper; this manual repeats the parameters you need so that it stands alone. Where the two manuals disagree about the P37 controls, this one is right (the FM-1 has no pads, faders or wheels, and a different drum-pad scheme).

## Contents

1. Overview
2. Installing and recovering
3. Front-panel map
4. The screen and page navigation
5. Every page, by group
6. Playing
7. The pads (play mode, step entry, accents)
8. The faders (four banks)
9. Sound design (short)
10. The synth step sequencer
11. The drum machine
12. The drum accents
13. The mixer
14. Effects
15. Saving and loading
16. Setup, MIDI and clock
17. The browser editor
18. Troubleshooting
19. Appendix A: parameter reference
20. Appendix B: factory patches, drum kits and other tables
21. Notes to verify
22. Status and changelog

---

## 1. Overview

### 1.1 What it is

- **Two wavetable oscillators (A and B)**, each with up to 5 unison voices, wavetable position, table-to-table morph, warp (bend, sync, mirror), and FM and phase distortion between the two.
- **A sub oscillator** and **a noise oscillator** (white, pink, brown, geiger, plus a looping sample layer).
- **A multimode filter** (LP12, LP24, HP12, BP12, notch, vowel), **three envelopes**, **two LFOs** (tempo sync, restart, polarity), **four macros** and an **8-slot modulation matrix**.
- **Effects**: per-source distortion and sends, master distortion and compressor, tempo-synced delay (digital or tape), reverb, 3-band EQ and a bass-drum sidechain duck.
- **8 voices**, poly or mono / legato with glide. Velocity-sensitive keys, pitch bend and mod wheel.
- **A synth step sequencer** (16 patterns of up to 64 steps, accent, slide, long notes, chance, swing, direction, transpose) and an **arpeggiator**.
- **A drum machine** with the TR-909 and TR-808 engines (11 sounds each), 8 patterns of up to 64 steps, per-step velocity, loud and soft accents and per-step probability, a mixer with mute and solo.
- **Four fader banks** that you can reassign to any parameter; the assignments are saved in the patch.
- **16 RGB pads** that play the 11 drum sounds, and turn into a drum step-entry grid with a double tap of the `>` button.
- **Patch storage** in the keyboard (user slots), plus the synth patterns, the drum patterns and kit sounds, and the MIDI / clock / scale setup.
- **A browser editor** (`out/wt1-editor.html`) with a MKE-P37 / SMK-37 device mode that shows the fader banks and can send, read, play, erase, back up and restore patches over USB.

### 1.2 What is different from stock and from the FM-1 build

- WT-1 replaces the keyboard's stock firmware completely. The stock instrument and its buttons no longer exist; every control belongs to WT-1 as described here. The stock firmware can be put back (section 2.5).
- Versus the WT-1 FM-1 build: 8 knobs instead of 4 + 3, **faders**, **wheels**, **pads**, real **key velocity**, 18 buttons instead of 14. There is no analog volume pot: the output level is the MASTER parameter (KNOB BANK + K1, or a fader).
- **KNOB BANK is only a shift button.** The FM-1 build's "hold SEL and turn a knob to assign modulation by hand" is **not available** on the P37; use the LFO / ENV "GOES TO" pages and the MOD 1 to 8 pages instead (section 9.4).
- The keybed always plays the synth (on drum pages too). The pads play drums.

### 1.3 Limits worth knowing

- Three factory wavetables (BASIC SHP, FOLD-SINE, ODD-EVEN) and three noise loops (CRACKLE, AIR, RUMBLE). The editor can import your own for auditioning in the browser, but only patch settings (not wavetables or samples) go to the keyboard.
- The CPU is finite: many unison voices on both oscillators plus drums and effects can run it out. A governor sheds unison voices when needed (section 16.7).
- There are 18 user patch slots (U1 to U18).

---

## 2. Installing and recovering

### 2.1 Files

| File | What it is |
|---|---|
| `out/wt1-p37.fwsc` | The installable firmware package for the P37 (package identity `SMK-37 Pro_905` as it stands in the repo). |
| `out/wt1-editor.html` | The browser editor (one self-contained file; pick the MKE-P37 / SMK-37 device in its header). |
| `open-editor.command` | Double-click on a Mac: serves `out/` on `http://127.0.0.1:8787/` and opens the editor. |
| `out/SMK-37 Pro_016.fwsc` | The stock SMK-37 Pro firmware package (identity `SMK-37 Pro_016`), kept for going back. |
| `tools/rename_pkg.py` | Gives a `.fwsc` package another identity (model name and version). |
| `tools/fm1_install.py` | Command-line installer over USB MIDI (needs Python with `mido` and `python-rtmidi`). |

Install the **P37** package (`wt1-p37.fwsc`) only. The FM-1 package (`out/wt1.fwsc`, identity `FM-1_...`) is for a different machine: the installer refuses to cross an FM-1 and an SMK-37-family keyboard. The SMK-37 Pro, SMK-37 Elite, MKE-P37 and Starrykey 37 Play are treated as one hardware family.

The editor and the firmware must come from the same build: the editor refuses to connect if its parameter count (206 at this writing) differs from the firmware's.

### 2.2 Installing with M-UPGRADE

1. Connect the keyboard with a USB-C data cable and switch it on.
2. Open M-VAVE's **M-UPGRADE** and choose `out/wt1-p37.fwsc` as the firmware file, then start the update.
3. Do not unplug or switch off while it writes. The keyboard restarts, shows "BUILDING WAVETABLES..." for a moment and then the first page (PERFORM).

**The package identity must differ from the installed version.** M-UPGRADE compares the package's identity (`SMK-37 Pro_9xx` for WT-1 builds) with what is installed and will not reinstall the same one. If you reinstall a build with the same number (or M-UPGRADE says it is up to date), give the package a new number first:

```
python3 tools/rename_pkg.py out/wt1-p37.fwsc /tmp/wt1-p37-906.fwsc "SMK-37 Pro_906"
```

The tool changes only the identity marker bytes (outside every checksum) and checks the package afterwards. Keep the `SMK-37 Pro_` model part: that is what keeps M-UPGRADE and the installer treating the package as an SMK-37 package.

**If M-UPGRADE gets stuck** (it never starts writing, or stays on a progress screen with the keyboard waiting): quit M-UPGRADE completely, restart it and try again; the keyboard can stay connected. If the keyboard has been left in update mode by a cut-off install, installing again finishes the write.

### 2.3 Installing from the command line

```
python3 tools/fm1_install.py out/wt1-p37.fwsc
python3 tools/fm1_install.py --info          # shows what is connected
```

Options: `--port NAME` (part of the MIDI port name), `--yes` (do not ask), `--force` (install a package without the update-loader marker). It asks `Install? [y/N]`, writes the package in two steps (the running firmware starts the update loader; the loader reads and writes the package), restarts the keyboard and checks the installed identity. Exit codes: 0 done, 1 cancelled, 2 bad arguments or package, 3 device not found, 4 connection lost, 5 timeout, 6 wrong model or identity mismatch afterwards.

### 2.4 Power-on and update-mode shortcuts

| Action | What happens |
|---|---|
| Hold **OCTAVE-** and **OCTAVE+** while switching on | HARDWARE CALIBRATION. The screen asks you to press each of the 18 buttons in turn (FX, KNOB BANK, CHORD, NOTE REPEAT, PARA, GLOBE, PATCH, BT, ARP, SEQ, SEQ PLAY, SEQ REC, OCTAVE-, OCTAVE+, SCALE, FADER BANK, <, >) and then to turn each of 7 knobs to the right: PAGES (K1), SOUNDS (K2), KNOB 1 to KNOB 4 (K5 to K8), CUTOFF (K3), RESONANCE (K4), in that order. The result is stored in flash. Idle for 30 s and it gives up and keeps the old table. You normally never need this. |
| Hold **OCTAVE-** and **OCTAVE+** for 2 s while running | A countdown "UPDATE MODE IN n" appears; keep holding for 5 s in total to enter the chip's update mode (the screen is then for the update tool). |
| Two failed boots in a row | Safe mode. |
| Four failed boots in a row | The chip's own update mode. Install a firmware from the computer. |
| After a crash | The first screen shows "RESTARTED AFTER A CRASH" and the address for a moment. |

### 2.5 Going back to stock, and recovery

- To go back, install the stock package (`out/SMK-37 Pro_016.fwsc`, or M-VAVE's own download) with M-UPGRADE the same way.
- If a bad install leaves the keyboard unresponsive: hold OCTAVE- and OCTAVE+ for 5 s (or let it fail four boots) to reach update mode, then install a good package with M-UPGRADE or `fm1_install.py`. If M-UPGRADE sticks, restart it.
- **Do not use `tools/fm1_rescue.py` / `fm1_rescue.sh` on this keyboard.** They are written for the FM-1 only (they accept only the exact FM-1 V15 stock file and write FM-1 flash regions).
- Back up your user patches before updating firmware: editor, Device panel, **Back up all slots** (section 17.5). Updating can leave stored data unreadable; the bottom of the SAVE page shows what the flash held at power-on.

---

## 3. Front-panel map

The screen is 240 x 240 pixels. The 8 knobs are numbered K1 to K8 from left to right. The firmware gives the buttons the FM-1 build's roles; the P37 label printed on the panel and the role it plays are:

### 3.1 Knobs

| Knob | Name in calibration | What it does |
|---|---|---|
| **K1** | PAGES | Turns the pages: one page per click, clockwise = next, wrapping around all 73 pages. **KNOB BANK held + K1 = MASTER volume** (the patch's master level, 0 to 100%, 1% per click). |
| **K2** | SOUNDS | Loads the next / previous patch (the 11 factory patches, then your saved ones; empty slots are skipped). |
| **K3** | CUTOFF | The filter CUTOFF, from any page. A readout bar appears at the bottom of the screen for 1.2 s. |
| **K4** | RESONANCE | The filter RESONANCE, from any page, with the same readout. |
| **K5, K6, K7, K8** | KNOB 1 to 4 | The four dials on the screen (left to right, top to bottom). On special pages they do the jobs described there (a held step, the mixer, the drum sounds). With **FADER BANK held** they assign the four faders (section 8.3). |

In this manual the four screen dials are called **D1 to D4** (= K5 to K8). A slow turn moves a value by one step per click; a spin (more than one click at a time) moves twice as fast. A value with a wide range (a span of 200 or more) moves by 1% of its span per click; small ranges move one unit per click.

K3 and K4 edit the filter whatever the filter TYPE is. The default sound has TYPE OFF, so you will hear nothing until you choose LP12, LP24 and so on (FILTER page D1).

### 3.2 Buttons

| Panel label | Role | What it does |
|---|---|---|
| **FX** | FX | Pages MASTER FX, SYNTH FX, SIDECHAIN, DRUM FX, DELAY, DELAY 2, TAPE, REVERB, REVERB 2, EQ, EQ 2 (press again for the next). |
| **KNOB BANK** | SEL (shift) | A shift only: held, K1 is the master volume. It has no mode and no page. Its LED lights while it is held. |
| **CHORD** | ENV | Pages AMP ENV, AMP ENV 2, ENV 2, ENV 3, ENV 2 GOES TO, ENV 3 GOES TO. On the STEPS page with a step held: toggles accent. |
| **NOTE REPEAT** | LFO | Pages LFO 1, LFO 1 GOES TO, LFO 2, LFO 2 GOES TO, MOD 1 to MOD 8. On STEPS with a step held: toggles slide. |
| **PARA** | EDIT | Pages OSC A, A WARP, A TABLE, A TUNE, FILTER, FILTER 2, OSC B, B WARP, B TABLE, B TUNE, SUB, SUB 2, NOISE, NOISE 2. |
| **GLOBE** | GLO | Pages VOICE, SCALE, MIDI, SYNC, PERFORMANCE, LEVELS. |
| **PATCH** | HOME | Pages PERFORM, MIXER, DRUMS, DRUM KIT, DRUM ACCENT, DRUM LENGTH, DRUM REMOVE BARS, DRUM PATTERN, DRUM GENERATE, SOUND 1 to SOUND 4. |
| **BT** | SAVE | The SAVE page (section 15). On STEPS with a step held: clears that step. |
| **ARP** | ARP | Pages ARP and ARP 2. Lit while the arpeggiator is on. On STEPS with a step held, ARP held + D3 sets the step's chance. |
| **SEQ** | SEQ | Pages STEPS, PATTERN, GENERATE, PATTERN LENGTH, REMOVE BARS, PATTERN 2, PLAY SETUP. |
| **SEQ PLAY** | PLAY | Starts and stops the synth sequencer and the drums together. Double-tap (two presses within about 0.45 s) = panic: everything stops and every voice is cut ("PANIC / ALL STOPPED"). Lit while anything runs. |
| **SEQ REC** | REC | Turns recording on / off (section 10.5). Lit while on. |
| **OCTAVE-, OCTAVE+** | OCT- / OCT+ | Transpose the keybed down / up an octave (3 each way). On the synth STEPS page and the DRUMS page they page the 16-step bars instead (and with a synth step held they shift that step's note an octave). |
| **SCALE** | (P37 extra) | Opens the SCALE page (section 6.6). Lit while that page is showing. |
| **FADER BANK** | (P37 extra) | Tap: next fader bank (1 to 4, wrapping). Hold and turn K5 to K8: reassign the bank's faders. Lit while a bank other than 1 is selected. |
| **<** | (P37 extra) | Jumps to the OSC A page. |
| **>** | (P37 extra) | Jumps to the DRUMS page. Double-tap (`>>`) turns the pads' step entry on / off; triple-tap (`>>>`) opens the DRUM ACCENT page (section 7). Held, a pad chooses the drum sound the pads work on. |

**Page buttons.** Press a page button for its first page; press it again for the next page of the group, and so on around. The LED of the button of the page you are on is lit. (The DRUMS, MIXER, DRUM ... and SOUND ... pages belong to PATCH; the SCALE page belongs to GLOBE, and SCALE is lit as well; the P37 CONTROLS page has no button.)

**On the synth STEPS page the buttons CHORD, NOTE REPEAT, ARP and BT never open pages** (they are the step modifiers there). Leave the STEPS page first (press SEQ again, or turn K1).

### 3.3 Faders, wheels, pedal

| Control | Behaviour |
|---|---|
| **Faders 1 to 4** | Each controls one parameter, chosen by the fader bank (section 8). They use "pickup": a fader does nothing until it meets the parameter's current value. |
| **Pitch wheel** | Pitch bend, range = the BEND parameter (VOICE page D3, default 2 semitones). |
| **Mod wheel** | The modulation source `MOD` (0 to 127) in the matrix. Either direction from rest counts. |
| **Pedal** | Read and shown on the P37 CONTROLS page only. It has **no effect on the sound** in this firmware. |
| **Pads (16)** | Drum pads and drum step entry (section 7). Velocity-sensitive; on the synth STEPS page they are step keys. |
| **Keybed (37 keys)** | Play the synth with velocity: C3 to C6 at octave 0. |

The wheels are calibrated automatically at power-up: **keep your hands off both wheels for about a second** after switching on (the first 30 frames, roughly half a second, set the rest position). The travel is then learnt as you use them: the first time you push a wheel through its full travel it settles on its real range, and a small offset around rest (about 8 counts of 1023) is ignored.

---

## 4. The screen and page navigation

### 4.1 What is on the screen

Top line: the page title (large), the loaded patch's name (small, grey, right), the page number out of 73 (small, dim), the root and scale if scale mode is on (amber), `CPU` with the percentage, and in amber `LIMIT` (the governor has reduced unison) or `SAVE` (CPU MODE is SAVE).

Dial pages show four big dials in a 2 x 2 grid (D1 top left, D2 top right, D3 bottom left, D4 bottom right). A dial shows an **amber arc** (the value; a value that can go negative starts the arc at 12 o'clock), the value as text in the middle, the label underneath, and, if a modulation source is assigned to it, a **blue ring** outside showing how far modulation can move it, with a bright blue dot following the modulated value live.

Oscillator pages (OSC A, A WARP, A TABLE, A TUNE and the B equivalents) draw that oscillator's waveform at its current wavetable position (it moves with modulation), the table name, and, for BASIC SHP, the name of the shape at the position (TRIANGLE, SAW, SQUARE, SINE, PULSE 37, 25, 17, 10, 5). OSC B shows a red `OFF` when it is off. Special pages (STEPS, DRUMS, MIXER, SOUND 1 to 4, SAVE, SYNC, PERFORMANCE, P37 CONTROLS) are described in their sections.

Overlays that appear for a moment:

- **Fader readout** (bottom bar, 1.2 s): the name and value of the parameter a fader or K1-with-KNOB-BANK / K3 / K4 just moved.
- **Fader bank card** (1.2 s after a bank change): the four assignments of the new bank.
- **Fader assignment card** (while FADER BANK is held for more than 0.45 s): "FADER BANK n, TURN K5-K8" and the four assignments F1 to F4.
- **Shortcut list** (page button held): the pages of that button (section 4.3).
- **Toasts**: the result of double / halve / remove bars, "PANIC / ALL STOPPED".

### 4.2 Moving between pages

- Press a page button (first page; again for the next; wrapping around).
- Turn **K1** to step through all 73 pages (the P37 CONTROLS page is last, so one turn left of PERFORM).
- Press **SCALE** (SCALE page), **<** (OSC A) or **>** (DRUMS, DRUM ACCENT).
- Hold a page button and press a pad or a white key (below).

### 4.3 Hold a page button and press a pad (or a white key)

Hold a page button and, after a moment (0.2 s), a list of its shortcut pages appears. Press **pad N** (counting from the top-left pad, left to right, top row first) or the Nth white key of the keybed (F3 is 1, G3 is 2, ...) to jump to the Nth listed page. Let go of the button and the pads and keys play again. (Pressing the button first changes the page as usual; the shortcut then jumps from there.)

| Hold | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 |
|---|---|---|---|---|---|---|---|---|---|
| **PARA** (EDIT) | OSC A | OSC B | FILTER | SUB | NOISE | | | | |
| **FX** | MASTER FX | SYNTH FX | DRUM FX | SIDECHAIN | DELAY | REVERB | EQ | | |
| **CHORD** (ENV) | AMP ENV | ENV 2 | ENV 3 | ENV 2 GOES TO | | | | | |
| **NOTE REPEAT** (LFO) | LFO 1 | LFO 1 GOES TO | LFO 2 | LFO 2 GOES TO | MOD 1 | | | | |
| **PATCH** (HOME) | PERFORM | MIXER | DRUMS | DRUM KIT | SOUND 1 | DRUM GENERATE | DRUM ACCENT | DRUM LENGTH | DRUM REMOVE BARS |
| **SEQ** | STEPS | PATTERN | PATTERN LENGTH | REMOVE BARS | GENERATE | PLAY SETUP | | | |
| **GLOBE** (GLO) | VOICE | LEVELS | SCALE | MIDI | SYNC | PERFORMANCE | | | |

ARP, BT (SAVE), SCALE, FADER BANK, < and > have no shortcut list. On the synth STEPS page the pads act as white keys, so there the **bottom** row is 1 to 8 (see 10.2).

### 4.4 Complete page list (73 pages)

| # | Page | Button | | # | Page | Button |
|---|---|---|---|---|---|---|
| 1 | PERFORM | PATCH | | 38 | MOD 1 | NOTE REPEAT |
| 2 | MIXER | PATCH | | 39 | MOD 2 | NOTE REPEAT |
| 3 | DRUMS | PATCH | | 40 | MOD 3 | NOTE REPEAT |
| 4 | DRUM KIT | PATCH | | 41 | MOD 4 | NOTE REPEAT |
| 5 | DRUM ACCENT | PATCH | | 42 | MOD 5 | NOTE REPEAT |
| 6 | DRUM LENGTH | PATCH | | 43 | MOD 6 | NOTE REPEAT |
| 7 | DRUM REMOVE BARS | PATCH | | 44 | MOD 7 | NOTE REPEAT |
| 8 | DRUM PATTERN | PATCH | | 45 | MOD 8 | NOTE REPEAT |
| 9 | DRUM GENERATE | PATCH | | 46 | STEPS | SEQ |
| 10 | SOUND 1 | PATCH | | 47 | PATTERN | SEQ |
| 11 | SOUND 2 | PATCH | | 48 | GENERATE | SEQ |
| 12 | SOUND 3 | PATCH | | 49 | PATTERN LENGTH | SEQ |
| 13 | SOUND 4 | PATCH | | 50 | REMOVE BARS | SEQ |
| 14 | OSC A | PARA | | 51 | PATTERN 2 | SEQ |
| 15 | A WARP | PARA | | 52 | PLAY SETUP | SEQ |
| 16 | A TABLE | PARA | | 53 | SAVE | BT |
| 17 | A TUNE | PARA | | 54 | MASTER FX | FX |
| 18 | FILTER | PARA | | 55 | SYNTH FX | FX |
| 19 | FILTER 2 | PARA | | 56 | SIDECHAIN | FX |
| 20 | OSC B | PARA | | 57 | DRUM FX | FX |
| 21 | B WARP | PARA | | 58 | DELAY | FX |
| 22 | B TABLE | PARA | | 59 | DELAY 2 | FX |
| 23 | B TUNE | PARA | | 60 | TAPE | FX |
| 24 | SUB | PARA | | 61 | REVERB | FX |
| 25 | SUB 2 | PARA | | 62 | REVERB 2 | FX |
| 26 | NOISE | PARA | | 63 | EQ | FX |
| 27 | NOISE 2 | PARA | | 64 | EQ 2 | FX |
| 28 | AMP ENV | CHORD | | 65 | ARP | ARP |
| 29 | AMP ENV 2 | CHORD | | 66 | ARP 2 | ARP |
| 30 | ENV 2 | CHORD | | 67 | VOICE | GLOBE |
| 31 | ENV 3 | CHORD | | 68 | SCALE | GLOBE (and SCALE) |
| 32 | ENV 2 GOES TO | CHORD | | 69 | MIDI | GLOBE |
| 33 | ENV 3 GOES TO | CHORD | | 70 | SYNC | GLOBE |
| 34 | LFO 1 | NOTE REPEAT | | 71 | PERFORMANCE | GLOBE |
| 35 | LFO 1 GOES TO | NOTE REPEAT | | 72 | LEVELS | GLOBE |
| 36 | LFO 2 | NOTE REPEAT | | 73 | P37 CONTROLS | none (K1 only) |
| 37 | LFO 2 GOES TO | NOTE REPEAT | | | | |

At power-on the keyboard starts on the `init` patch, page 1.

---

## 5. Every page, by group

Values are written as the screen shows them. Stored ranges are in brackets where they differ. D1 to D4 are the four screen dials (K5 to K8).

### 5.1 PATCH button (HOME): performance and drums

| # | Page | D1 | D2 | D3 | D4 |
|---|---|---|---|---|---|
| 1 | PERFORM | MACRO 1 (0-100%) | MACRO 2 | MACRO 3 | MACRO 4 |
| 4 | DRUM KIT | KIT (909 / 808) | LEVEL (0-100%) | WITH PLAY (OFF / ON) | PATTERN (1-8) |
| 5 | DRUM ACCENT | LOUD ACCENT (-127..+127, FIX 0..127) | SOFT ACCENT (same) | | |
| 6 | DRUM LENGTH | DOUBLE | HALVE | LOOP BAR (OFF, BAR 1-4) | |
| 7 | DRUM REMOVE BARS | FROM BAR (1-4) | HOW MANY (1-3) | REMOVE | |
| 8 | DRUM PATTERN | LENGTH (1-64) | RATE (1/16, 1/16T, 1/32, 1/8T) | SWING (50-75%) | CLEAR |
| 9 | DRUM GENERATE | STYLE (FOUR FLOOR, BREAK, RANDOM) | EXTRAS (0-100%, default 40) | ROLL | |
| 10-13 | SOUND 1 to 4 | TRACK | pot a | pot b | pot c |

Special pages: **MIXER** (2, section 13), **DRUMS** (3, section 11), **SOUND 1 to 4** (D1 chooses the drum track; D2 to D4 are three of its pots per page, SOUND 1 pots 1 to 3, SOUND 2 pots 4 to 6, SOUND 3 pots 7 to 9, SOUND 4 pots 10 to 12; the pots are listed in section 11.5).

Notes: WITH PLAY ON means SEQ PLAY also starts the drum sequencer. DRUM PATTERN CLEAR, DRUM GENERATE ROLL, DRUM LENGTH DOUBLE / HALVE and DRUM REMOVE BARS REMOVE act when you turn the dial clockwise (HALVE: clockwise keeps the first half, anticlockwise the second); each acts on the current drum pattern and there is no undo. A pattern is at most 4 bars of 16 steps (64 steps).

### 5.2 PARA button (EDIT): oscillators, filter, sub, noise

| # | Page | D1 | D2 | D3 | D4 |
|---|---|---|---|---|---|
| 14 | OSC A | WT POS (0-100%) | DETUNE (0-100%) | UNISON (1-5) | LEVEL (0-100%) |
| 15 | A WARP | WARP (OFF, BEND, SYNC, MIRROR) | AMOUNT (-100..+100%) | FM FROM B (0-100%) | PD FROM B (0-100%) |
| 16 | A TABLE | TABLE (BASIC SHP, FOLD-SINE, ODD-EVEN) | MORPH TO (same) | MORPH (0-100%) | PHASE (0-360 deg) |
| 17 | A TUNE | OCTAVE (-3..+3) | SEMITONE (-12..+12) | FINE (-100..+100 cents) | PAN (-100..+100%) |
| 18 | FILTER | TYPE (OFF, LP12, LP24, HP12, BP12, NOTCH, VOWEL) | CUTOFF (0-135%) | RESONANCE (0-100%) | DRIVE (0-100%) |
| 19 | FILTER 2 | KEY TRACK (0-100%) | MIX (0-100%) | | |
| 20 | OSC B | OSC B (OFF / ON) | WT POS | UNISON | LEVEL |
| 21 | B WARP | WARP | AMOUNT | FM FROM A | PD FROM A |
| 22 | B TABLE | TABLE | MORPH TO | MORPH | DETUNE |
| 23 | B TUNE | OCTAVE | SEMITONE | FINE | PAN |
| 24 | SUB | ON | WAVE (SINE, TRIANGLE, SQUARE, PULSE) | PULSE W (0-100%) | LEVEL |
| 25 | SUB 2 | OCTAVE (-3..+3, default -1) | COARSE (-1200..+1200 cents) | PAN | |
| 26 | NOISE | ON | COLOUR (WHITE, PINK, BROWN, GEIGER, OFF) | LEVEL (default 20%) | STEREO |
| 27 | NOISE 2 | FILTER (-100% low-pass .. +100% high-pass) | PAN | SAMPLE (NONE, CRACKLE, AIR, RUMBLE, (EMPTY)) | SMP LEVEL |

WT POS snaps to each stored frame as the dial passes it (so a clean saw or square is easy to land on); spin faster to pass through. CUTOFF is stored 0 to 1350 (120 per octave) and shown as a percent of 10 units, 100% = 1000. K3 and K4 edit this CUTOFF and RESONANCE from any page.

### 5.3 CHORD button (ENV)

| # | Page | D1 | D2 | D3 | D4 |
|---|---|---|---|---|---|
| 28 | AMP ENV | ATTACK | DECAY | SUSTAIN | RELEASE |
| 29 | AMP ENV 2 | DELAY | HOLD | | |
| 30, 31 | ENV 2, ENV 3 | ATTACK | DECAY | SUSTAIN | RELEASE |
| 32, 33 | ENV 2 / 3 GOES TO | GOES TO (NONE or a destination) | AMOUNT (-100..+100%) | | |

Times show as 0 to 100% of the control, about 0.5 ms up to about 10 s on an exponential curve. Defaults: AMP decay 50%, sustain 100%, release 30%; ENV 2 and 3 decay 50%, sustain 0, release 30%. "GOES TO" uses the first matrix slot that has the envelope as its source (or the first free slot); choosing a destination while the amount is 0 sets the amount to +50%; if all 8 slots are in use the dial does nothing.

### 5.4 NOTE REPEAT button (LFO)

| # | Page | D1 | D2 | D3 | D4 |
|---|---|---|---|---|---|
| 34, 36 | LFO 1, LFO 2 | SHAPE (SINE, TRIANGLE, SAW UP, SQUARE, S&H, SMOOTH, SAW DOWN) | RATE (0-100%, about 0.05-40 Hz) | SYNC TO TEMPO (FREE, 4 BARS ... 1/32) | RESTART (FREE, EVERY NOTE, FIRST NOTE) |
| 35, 37 | LFO 1 / 2 GOES TO | GOES TO | AMOUNT (-100..+100%) | POLARITY (UP + DOWN, UP ONLY, DOWN ONLY) | |
| 38-45 | MOD 1 to MOD 8 | SOURCE | DEST | AMOUNT (-100..+100%) | |

The mod matrix has 8 slots; the LFO / ENV "GOES TO" pages use the same slots (first slot with that source, or a free one). Sources: LFO1, LFO2, ENV2, ENV3, VEL, NOTE, MAC1 to MAC4, RAND, MOD (the mod wheel), ACCENT. Destinations (20): A_WTPOS, B_WTPOS, A_WARP, B_WARP, A_DETUNE, B_DETUNE, A_LEVEL, B_LEVEL, A_PAN, B_PAN, A_PITCH, B_PITCH, A_FM, B_FM, A_MORPH, B_MORPH, CUTOFF, RESO, DRIVE, SUB_PW.

### 5.5 SEQ button

| # | Page | D1 | D2 | D3 | D4 |
|---|---|---|---|---|---|
| 46 | STEPS | (the step grid, section 10) | | | |
| 47 | PATTERN | LENGTH (1-64) | RATE (1/16, 1/16T, 1/32, 1/8T) | SWING (50-75%) | DIRECTION (FORWARD, REVERSE, PING-PONG, RANDOM) |
| 48 | GENERATE | DENSITY (0-100%, 60) | RANGE (1-3 octaves, 2) | SPICE (0-100%, 30) | ROLL |
| 49 | PATTERN LENGTH | DOUBLE | HALVE | LOOP BAR | |
| 50 | REMOVE BARS | FROM BAR | HOW MANY | REMOVE | |
| 51 | PATTERN 2 | PATTERN (1-16) | TRANSPOSE (-24..+24) | CLEAR | |
| 52 | PLAY SETUP | TEMPO (40-240 BPM, 120) | ACCENT (0-100%, 60) | SLIDE TIME (0-100%, 30) | |

### 5.6 BT button (SAVE)

The SAVE page: D1 SLOT (U1 to U18), D2 WHAT (PATCH, PATTERNS, DRUMS+SETUP, ALL, ERASE), D3 PLACE (1-11), D4 LETTER. See section 15.

### 5.7 FX button

| # | Page | D1 | D2 | D3 | D4 |
|---|---|---|---|---|---|
| 54 | MASTER FX | DISTORT (OFF, DIODE, CLIP, SAT, BFZ, PDIST, FOLD, CRUSH) | DRIVE | COMPRESS (0 = off) | OUTPUT |
| 55 | SYNTH FX | DISTORT | DRIVE | DELAY SEND | REVERB SEND |
| 56 | SIDECHAIN | DUCK (0 = off) | RECOVER | | |
| 57 | DRUM FX | DISTORT | DRIVE | DELAY SEND | REVERB SEND |
| 58 | DELAY | SYNTH SEND | TIME (1/32 ... 1/2.) | FEEDBACK | TEMPO |
| 59 | DELAY 2 | TONE | RETURN | HI-PASS | TYPE (DIGI / TAPE) |
| 60 | TAPE | WEAR | PING-PONG (OFF / ON) | | |
| 61 | REVERB | SYNTH SEND | DECAY | TONE | RETURN |
| 62 | REVERB 2 | HI-PASS | | | |
| 63 | EQ | LOW (-12..+12 dB) | MID | HIGH | EQ (OFF / ON, default ON) |
| 64 | EQ 2 | LOW FREQ (40-400 Hz) | MID FREQ (200 Hz-8 kHz) | MID Q (0.3-4.0) | HIGH FREQ (2-12 kHz) |

See section 14.

### 5.8 ARP button

| # | Page | D1 | D2 | D3 | D4 |
|---|---|---|---|---|---|
| 65 | ARP | ARP (OFF / ON) | MODE (UP, DOWN, UP-DOWN, DOWN-UP, RANDOM, PLAYED, CHORD) | RATE (1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32) | OCTAVES (1-4) |
| 66 | ARP 2 | GATE (5-100%) | SWING (50-75%) | LATCH (OFF / ON) | |

### 5.9 GLOBE button (GLOBAL)

| # | Page | D1 | D2 | D3 | D4 |
|---|---|---|---|---|---|
| 67 | VOICE | MODE (POLY, MONO, LEGATO, POLY 2 to POLY 7) | GLIDE | BEND RANGE (0-24 semitones, 2) | TUNE (-100..+100 cents) |
| 68 | SCALE | SCALE (16 scales, OFF) | ROOT (C ... B) | HOLD SEQ TO IT (OFF / ON) | |
| 69 | MIDI | IN CHANNEL (ALL, 1-16) | DRUM CHANNEL (OFF, 1-16; default 10) | OUT CHANNEL (OFF, 1-16) | USB AUDIO (OFF / ON) |
| 70 | SYNC | CLOCK FROM (INTERNAL, MIDI IN, USB) | START / STOP (OFF / ON) | | |
| 71 | PERFORMANCE | (read-only: where the audio time goes) | | | |
| 72 | LEVELS | VELOCITY (0-100%, 50) | MASTER (0-100%, 80) | CPU MODE (FULL, AUTO, SAVE) | 2ND CORE (OFF / ON) |

### 5.10 P37 CONTROLS (page 73, K1 only)

A diagnostic page, reached by turning K1 one click left of PERFORM. Rows: FADERS (the four raw readings, 0-127), WHEEL RAW (pitch, mod; 0-1023), BEND MOD (the values actually sent: bend -8192..8191, mod 0-127), PEDAL (raw 0-1023), PAD PRESS (the highest pad pressure now, 0-127), LAST KEY V (the velocity of the last keybed press), LAST BUTTON (the number of the last button pressed, which is its role number + 1: FX 1, KNOB BANK 2, CHORD 3, NOTE REPEAT 4, PARA 5, GLOBE 6, PATCH 7, BT 8, ARP 9, SEQ 10, SEQ PLAY 11, SEQ REC 12, OCTAVE- 13, OCTAVE+ 14, SCALE 15, FADER BANK 16, < 17, > 18) and FADER BANK (1-4). Use it to check that a wheel, fader or pad works.

---

## 6. Playing

### 6.1 The keybed

The 37 keys (C3 to C6 at octave 0, MIDI 48 to 84) all play the synth, **with velocity** (the key's real velocity, 1 to 127; how much it matters is LEVELS D1 VELOCITY, default 50%). They play on every page, **including the drum pages**; the pads are the drums. The exception is the synth STEPS page, where the 27 middle keys (F3 to G5) become the step keys (section 10.2); the five lowest and five highest keys (C3 to E3 and G#5 to C6) always play notes.

**OCTAVE- / OCTAVE+** shift the whole keybed by octaves, up to three each way. (On the STEPS page and on the DRUMS page the same buttons page the bars instead; change the octave from another page.) Notes always release when you let go, on whatever page you are on.

### 6.2 Voice modes

- **POLY**: 8 voices; a new note takes a free voice, else steals the oldest released, then the oldest.
- **MONO**: one voice, last note wins, releasing returns to the held note before; each note retriggers the envelopes.
- **POLY 2 to POLY 7**: polyphonic like POLY, but at most as many notes sound at once as the number says (POLY 2 allows 2 notes, POLY 7 allows 7): the oldest note is cut when you play one more. Use them to keep the CPU in time on heavy sounds (many unison voices, both oscillators).
- **LEGATO**: like MONO but a note played over a held one does not retrigger; the pitch moves (glides if GLIDE is up).

GLIDE (VOICE D2) is the portamento time. Notes glide only in MONO and LEGATO. A sequencer slide step uses SLIDE TIME (PLAY SETUP D3).

### 6.3 Pitch wheel, mod wheel, pedal

- **Pitch wheel**: pitch bend by BEND RANGE (VOICE D3), 2 semitones by default. It is sent as a smooth bend and returns to exactly zero at rest.
- **Mod wheel**: the `MOD` source in the modulation matrix. Assign it as the source of a MOD slot (MOD 1 to MOD 8: SOURCE = MOD, DEST, AMOUNT). The factory patch `lead` uses it on warp.
- **Pedal**: not used by the sound.
- Both wheels learn their travel; see 3.3 for the power-up calibration.

### 6.4 Arpeggiator

Press **ARP**, turn D1 to ON and hold a chord: the notes play one at a time in time with the tempo (PLAY SETUP D1). The keys (and USB MIDI notes) feed the arpeggiator; the step sequencer is unaffected. LATCH (ARP 2 D3) keeps it going after you let go, and the next chord replaces it. Up to 16 notes can be held; switching ARP off stops it. The ARP button is lit while it is on.

### 6.5 K3 and K4 as a performance filter

K3 and K4 move the filter cutoff and resonance from any page, with a readout bar at the bottom. Combine with the MIX bank faders and the wheels for live control. They need a filter TYPE other than OFF to be audible.

### 6.6 Scale mode (SCALE button)

Press **SCALE** to open the SCALE page: D1 SCALE (OFF, MAJOR, MINOR, DORIAN, PHRYGIAN, LYDIAN, MIXOLYDIAN, LOCRIAN, HARM MINOR, MEL MINOR, MAJ PENT, MIN PENT, BLUES, WHOLE TONE, PHRYG DOM, IN (JAPAN)), D2 ROOT, D3 HOLD SEQ TO IT. While a scale is on (root and scale show in the header, amber): the keys and USB MIDI play the nearest note of the scale (the one below when equidistant); a held step's pitch dial steps through the scale's notes and a key pressed to set a step's note snaps to it; the random generator uses the scale. With HOLD SEQ TO IT on, the sequencer's playback is also snapped, so TRANSPOSE stays in key. Scale, root and the hold switch survive patch changes and are stored by SAVE (DRUMS+SETUP).

### 6.7 Panic

Double-tap **SEQ PLAY** (two presses within about 0.45 s): sequencers, drums and arpeggiator stop and every voice is cut, with all-notes-off sent on the MIDI out channel.

---

## 7. The pads

All 16 pad lights are **off by default**. The pads are velocity-sensitive and have two modes, **play mode** (the default) and **step entry**. The mode is not saved with anything and starts in play mode at power-on. (On the synth STEPS page the pads are step keys instead; see 10.2.)

### 7.1 The drum layout

The 11 drum sounds are laid out in the drum sequencer's order, top to bottom of the DRUMS grid, left to right along the **top row first** (pads 1 to 8), then wrapping to the second row (sounds 9 to 11 on the first three pads of the second row). Pads 12 to 16 (the rest of the second row) do nothing in play mode.

| Pad | Track | 909 kit | 808 kit |
|---|---|---|---|
| Top row, 1 | 1 | BD (bass drum) | BD |
| 2 | 2 | SD (snare) | SD |
| 3 | 3 | LT (low tom) | LT |
| 4 | 4 | MT (mid tom) | MT |
| 5 | 5 | HT (high tom) | HT |
| 6 | 6 | RS (rim shot) | RS |
| 7 | 7 | CP (clap) | CP |
| 8 | 8 | CH (closed hat) | CB (cowbell) |
| Second row, 1 (pad 9) | 9 | OH (open hat) | CY (cymbal) |
| 2 (pad 10) | 10 | CR (crash) | OH (open hat) |
| 3 (pad 11) | 11 | RD (ride) | CH (closed hat) |

Switch the kit on DRUM KIT (D1). The pad numbers above count from the top-left pad, left to right, top row first.

### 7.2 Play mode

Tap a pad: its drum sound plays at the velocity you hit with, the pad lights (teal; the brightness follows the velocity) and it becomes the selected sound (the DRUMS page, the SOUND pages and the MIXER all follow it). The light stays on while the pad is held and for at least 0.14 s after the strike, then goes out. Pads work on every page except the synth STEPS page.

If the drums are playing and **REC** is on, each pad hit is also written onto the nearest step of the current drum pattern at the velocity you hit with (replacing that step, and clearing its accent and probability).

Holding `>` while tapping a pad selects that sound without entering step entry (see below); in play mode it also plays it.

### 7.3 Step entry

**Enter:** double-tap `>` (`>>`: two taps within 0.4 s of each other, then leave it for 0.4 s). All pad lights flash **red** twice. (The first tap of `>` already jumps to the DRUMS page.) The mode applies on every page except the synth STEPS page, but you see the steps on the DRUMS page, so work there.

**Leave:** `>>` again. All pad lights flash **green** twice and go out.

In step entry:

1. **Choose the sound.** Hold `>` and tap a pad: that pad's drum sound is the one the steps are for (it also sounds). While `>` is held the pads light **amber**: the 11 sounds, the chosen one bright, the others dim. You can also choose with D1 on the DRUMS page.
2. **Each pad is one of the 16 steps** of the bar shown. Press **OCTAVE-** / **OCTAVE+** (on the DRUMS page) to page through the 16-step bars of a longer pattern. Pad 1 (top left) is step 1 of the bar, pad 8 the end of the top row, pad 9 (second row, first) step 9, pad 16 step 16. Pads for steps beyond the pattern's length do nothing (lengthen the pattern with DRUM PATTERN LENGTH or DRUM LENGTH DOUBLE).
3. **Single tap** on an empty step: the step goes **on** at velocity 100 (the pad lights **blue**; the brightness follows the level the step plays at) and the sound plays. A new step starts as a normal step with no accent and no probability.
4. **Single tap on a lit step:** the step goes **off** (the light goes out and its accent and probability are cleared). The step is taken off when you let the pad go, unless you edited it while holding.
5. **Double-tap a pad** (two taps within about 0.35 s) to cycle the step's accent:

   | Starting from | Double-tap gives |
   |---|---|
   | off | on with a **loud accent** (**magenta**) |
   | normal step | loud accent (magenta) |
   | loud accent | **soft accent** (**violet**) |
   | soft accent | back to a normal step (blue) |

   The step's velocity and probability are kept through these changes.
6. **Hold a pad and move a fader** to edit that step (the step must be on): **FADER 1** sets its velocity 1 to 127 (it follows the fader while you move it; no pickup), **FADER 2** sets its **probability** from 0 to 100%. While a pad is held faders 1 and 2 belong to the pad; faders 3 and 4 keep their bank jobs. The DRUMS page shows "FADER 1 VELOCITY  FADER 2 PROBABILITY" and the numbers. When you let go, those two faders must meet their parameter values again before they do their bank jobs.

**Probability** is stored in 16 coarse steps (about 7% each: 100, 93, 87, 80, 73, 67, 60, 53, 47, 40, 33, 27, 20, 13, 7, 0%). The sequencer decides each time the step comes up with a deterministic dice (a fixed pseudo-random sequence, advanced only for steps that have a probability), so a pattern with probabilities repeats the same way every time from the same start. A step at 0% never plays; a step at 100% always does. The pad lights do not show probability; it is visible only while you hold the pad (and the numbers on the DRUMS page).

**Pad brightness.** A lit step's light follows the **level it will sound at**: dimmer for a lower velocity, and for an accent it follows the accent's level (with the default settings a loud-accent step is at full level, a soft-accent step is its velocity plus 25).

### 7.4 Colour key

| Colour | Meaning |
|---|---|
| (off) | Nothing; the default |
| Teal | A pad being struck in play mode |
| Red, two flashes (all pads) | Step entry turned **on** |
| Green, two flashes (all pads) | Step entry turned **off** |
| Amber (`>` held) | The drum sounds; the chosen one bright |
| Blue | A step that is on (normal) |
| Magenta | A step with a loud accent |
| Violet | A step with a soft accent |

On the DRUMS page grid on the screen: amber = a step that is on, light = loud accent, violet = soft accent, a white line = velocity, a blue marker = the playhead.

### 7.5 Triple tap: the accent page

Tap `>` three times (`>>>`) to open the **DRUM ACCENT** page (the first two taps do not toggle step entry; the mode stays as it was). It is also reachable by K1 (page 5) and by PATCH held + pad 7. Section 12 explains the dials.

### 7.6 Pad notes

- A page button held + a pad is a shortcut to the button's page list (4.3).
- Keybed keys never trigger drums.
- Step entry changes only the **current drum pattern** (select it on DRUM KIT D4). The pattern is edited live, also while it plays.

---

## 8. The faders

### 8.1 Four banks

The four faders have four **banks** of assignments. **Tap FADER BANK** to step through banks 1 to 4 (wrapping); a card shows the new bank's four assignments for a moment. The FADER BANK LED is lit while the bank is 2, 3 or 4.

| Bank | Name | Fader 1 | Fader 2 | Fader 3 | Fader 4 |
|---|---|---|---|---|---|
| 1 | MIX | MASTER | SYN_LEVEL (synth level) | DR_LEVEL (drum level) | RV_SEND (reverb send) |
| 2 | AMP ENV | AMP_ATK | AMP_DEC | AMP_SUS | AMP_REL |
| 3 | MOD | LFO1_RATE | LFO2_RATE | MACRO1 | MACRO2 |
| 4 | OSC | A_WTPOS | B_WTPOS | A_WARP | B_WARP |

These are the defaults. The bank number is not saved (power-up is bank 1), but the assignments are (8.3).

### 8.2 Pickup

A fader does **nothing until it meets its parameter's value**: after power-up, after a bank change and after you release FADER BANK, move the fader to the parameter's current position (within about 3 of 127) and it takes over. From then on it moves the parameter smoothly across its whole range, and a readout bar at the bottom shows the name and the value for 1.2 s. While FADER BANK is held, the faders do nothing.

### 8.3 Reassigning a fader

**Hold FADER BANK** (more than about 0.45 s) and the assignment card appears. Turn **K5, K6, K7, K8** to change what fader 1, 2, 3, 4 of the **current bank** controls: each click steps to the next (clockwise) or previous parameter in the parameter list (Appendix A order: MASTER, TUNE, VOICEMODE, ... through the oscillators, sub, noise, filter, envelopes, LFOs, macros, matrix slots, effects, sequencer and drum settings). Parameters without a range, the fader assignments themselves, and the two drum accent parameters (DR_ACCENT, DR_SOFT) are skipped. Release FADER BANK. A quick tap (under 0.45 s) with no knob turned just changes the bank; tapping after turning a knob does not.

The assignments are stored in the **patch** (the parameters FDR0 to FDR7, two assignments in each) and come back with it, including through the editor. Factory patches carry the default banks. The editor's device mode shows the same 4 x 4 table (section 17.3).

Note that loading a patch does not re-arm the pickup (see Notes to verify): move a fader and it takes the position you move it to.

### 8.4 Faders and step entry

While you hold a pad in step entry, faders 1 and 2 edit that step (7.3). Faders 3 and 4 stay on their bank.

---

## 9. Sound design (short)

For the full detail of oscillators, filter, envelopes, LFOs, modulation and effects see the FM-1 manual's sound-design chapters ([WT-1-FM1-manual.md](WT-1-FM1-manual.md)); the sound engine is identical. The essentials:

### 9.1 Signal flow

Per voice (8 voices): OSC A + OSC B + SUB + NOISE (+ noise sample layer) go through the filter (each source can be routed through it or around it in the editor), then the amp envelope and velocity. The voices are summed, mixed with the drums, then the effects: synth and drum sends feed the delay and reverb, then distortion, the compressor and EQ, then the output. Modulation (LFO 1, LFO 2, ENV 2, ENV 3, velocity, note, macros, random, mod wheel, accent) goes through the 8-slot matrix.

### 9.2 Oscillators and wavetables

Each oscillator reads a wavetable at WT POS. **BASIC SHP**: triangle, saw, square, sine, then narrowing pulses (37, 25, 17, 10, 5%), nine stored frames (WT POS passes frame n at n/8). **FOLD-SINE**: a sine through a wavefolder, increasingly folded. **ODD-EVEN**: an additive sweep from odd to even harmonics. Between frames the table is smoothed (spectral morph); everything is band-limited. A TABLE / B TABLE pages choose the table, a second table to morph to and the morph amount (modulate WT POS and MORPH from one source to glide from one table into the other).

### 9.3 Warp, FM and PD, unison, sub and noise

- **WARP** (OFF, BEND, SYNC, MIRROR) with AMOUNT. SYNC amount 0 = ratio 1, 100% = 8.
- **FM FROM B** (on A) / **FM FROM A** (on B): linear through-zero FM; **PD FROM B / A**: phase distortion. The modulating oscillator may have LEVEL 0 and still modulate (OSC B must be ON). Patch `fmbell` uses this.
- **UNISON** 1 to 5 per oscillator; DETUNE spreads them. Costs CPU.
- **SUB**: sine, triangle, square, pulse, by default an octave down. **NOISE**: white, pink, brown, geiger, plus an optional looping sample layer.

### 9.4 Modulation on the P37

Assign modulation with:

1. **LFO 1 / LFO 2 / ENV 2 / ENV 3 "GOES TO" pages**: D1 destination, D2 amount (plus or minus). Easiest.
2. **MOD 1 to MOD 8 pages**: D1 source, D2 destination, D3 amount, for each slot.

The FM-1 build's "hold SEL and turn a knob" assignment does not exist here (KNOB BANK is only a shift). A blue ring and dot on a dial still show what modulates it.

### 9.5 Filter and envelopes

The filter is a zero-delay-feedback state-variable filter with types LP12, LP24, HP12, BP12, NOTCH, VOWEL, KEY TRACK, MIX and DRIVE. **VOWEL** is a formant filter: two band-pass filters tuned to the first two formants of a vowel, so the sound "speaks". With TYPE on VOWEL the cutoff no longer sets a frequency, it moves through the vowels A, E, I, O, U (the screen shows `A>E 40%`: 40% of the way from A to E; 0 to 135 spans A to U), RESONANCE makes the vowel sharper, DRIVE and MIX work as usual, and KEY TRACK does nothing. Modulating the cutoff (an LFO or envelope) makes the vowel move. A modulation of 100% on CUTOFF moves it by 600 units (five octaves). Three envelopes (AMP, ENV 2, ENV 3) each have delay, attack, hold, decay, sustain, release; the screens show attack, decay, sustain, release for all three and delay and hold for AMP (AMP ENV 2); the rest is in the editor.

### 9.6 Macros

MACRO 1 to 4 (PERFORM page, or the MOD bank faders) do nothing alone; use them as sources MAC1 to MAC4 so one control moves several destinations. They are saved with the patch.

---

## 10. The synth step sequencer

### 10.1 Overview

16 patterns (1 to 16), each up to 64 steps (4 bars of 16). A step holds: a note, velocity, gate (how much of its last step it sounds), accent, slide, a length in steps (1 to 16) and a chance (5 to 100%). Pattern settings: length, rate, swing, direction, transpose. Pattern 1 starts as a short bass line. The sequencer runs inside the audio code, so it stays in time.

### 10.2 The STEPS page (SEQ button)

Press **SEQ** (the first page is STEPS). The **16 white keys of the middle of the keybed (F3 to G5) are the 16 steps** of the bar shown, and the **16 pads are the same 16 steps** (the pads behave as the white keys on this page): the **bottom row of pads is steps 1 to 8** and the top row steps 9 to 16 (low notes at the bottom). The **11 black keys pick patterns 1 to 11** (patterns 12 to 16 are picked on PATTERN 2). The outer keys (C3 to E3 and G#5 to C6) still play notes. The pad lights stay off on this page; the grid is on the screen.

Each step card shows: the note name (including the pattern's transpose), a velocity bar, an amber accent bar on top, a slide line, a yellow bar along the bottom for a long note (and a mint bar under the steps it lasts over), and a blue dot when the chance is below 100%. Steps beyond the length are blank; steps outside a looped bar are grey. A white outline is the held step; a yellow-outlined card is the playhead. Below the grid: pattern number, length, tempo (or the REC state, or the held step's values).

### 10.3 Editing steps

- **Tap an empty step**: it switches on with the last note you played (default C3, velocity 100, gate 60%, chance 100%).
- **Tap a step that has a note**: it switches on / off (it keeps its note).
- **Hold a step (key or pad) and press any other key or pad**: that key's pitch becomes the step's note (it sounds).
- **Hold a step and turn the dials**:

| Dial | Does | Range |
|---|---|---|
| D1 (K5) | Pitch (a blip sounds; in scale mode each click is the next scale note) | 1 to 127 |
| D2 (K6) | Velocity (3 per click) | 1 to 127 |
| D3 (K7) | Gate: how much of the note's last step it sounds (5% per click) | 5 to 100% |
| D3 with **ARP** held | Chance the step plays (5% per click) | 5 to 100% |
| D4 (K8) | Length: how many steps the note lasts | 1 to 16 |

- **Hold a step and press a button**: **CHORD** toggles accent, **NOTE REPEAT** toggles slide, **BT** clears the step (note, flags, velocity, gate and chance back to defaults), **OCTAVE-/+** shift the step's note an octave. You can also hold CHORD or NOTE REPEAT first and then touch the step.
- **OCTAVE- / OCTAVE+** with no step held page through steps 17 to 64 of a longer pattern.

### 10.4 Accent, slide, long notes and chance

- **Accent** lifts the step's velocity towards 127 by ACCENT (PLAY SETUP D2) and turns on the ACCENT modulation source for that note.
- **Slide**: the note is held until the next step; if the next step has a single note, the pitch glides into it over SLIDE TIME (PLAY SETUP D3) without a new attack.
- **Long notes (LEN)**: a note with length n rings for n steps, then the gate of the last step. Steps under it can have their own notes and play on top (POLY).
- **Chance** below 100%: the step plays only that percent of the time.
- **Tie**: the engine has tie steps, but no P37 control sets them.

### 10.5 Recording (SEQ REC)

- **REC while stopped** (step by step): each key you play writes the next step from step 1; how long you hold it sets the note's length (measured in steps at the current tempo, 1 to 16). The screen shows "KEYS WRITE STEP BY STEP" and "NEXT STEP n".
- **REC while playing** (live): notes go to the nearest step as you play; the steps that pass while you hold the key become its length.
- While REC is on the white keys play notes (they are not step keys). Written notes use velocity 100, gate 70%, and snap to the scale if scale mode is on.
- REC with the drums playing also records pad hits (7.2).

### 10.6 Patterns and playback

- **Choosing a pattern**: black keys on STEPS (1 to 11) or PATTERN 2 D1 (1 to 16). Stopped, it changes at once; playing, when the playing pattern wraps.
- **SEQ PLAY** starts the sequencer from step 1 (and the drums if WITH PLAY is on) and stops it. A synced LFO restarts with the start.
- Direction FORWARD, REVERSE, PING-PONG, RANDOM; rate 1/16, 1/16T, 1/32, 1/8T; swing 50 to 75%; transpose -24 to +24 (stored with the pattern); CLEAR on PATTERN 2.
- **GENERATE**: DENSITY, RANGE, SPICE, ROLL (D4 clockwise) writes a random pattern in the current scale (minor pentatonic when scale mode is off).

### 10.7 Pattern length, remove bars, loop a bar

A bar is 16 steps; a pattern is at most 4 bars. On **PATTERN LENGTH** (synth) or **DRUM LENGTH** (drums): **DOUBLE** (clockwise doubles and copies the steps so the pattern repeats; at 64 steps "ALREADY AT THE MOST"), **HALVE** (clockwise keeps the first half, anticlockwise the second), **LOOP BAR** (OFF or BAR 1 to 4: play just that bar; nothing is deleted, the other bars grey out). On **REMOVE BARS** / **DRUM REMOVE BARS**: choose FROM BAR and HOW MANY, then turn REMOVE clockwise; what follows moves up. Doubling, halving or removing bars ends the loop. There is no undo: SAVE first if you want the old version.

---

## 11. The drum machine

### 11.1 Overview

X0X's TR-909 and TR-808 engines with a drum step sequencer that shares the synth's tempo: 8 drum patterns (1 to 8), each up to 64 steps, 11 tracks per kit, per-step velocity, loud and soft accents and probability, per-kit sound pots for every track, level and pan per track, mute and solo. Pattern 1 starts as a four-on-the-floor beat. The drums render on the keyboard's second processor core when available.

### 11.2 The DRUMS page

Press PATCH until DRUMS (page 3) or hold PATCH and press pad 3, or press `>`. The grid is 11 tracks by 16 steps with the track names at the left (a label flashes white when the track sounds; a solo track's label is green; a muted track's is dim). Step colours: amber = a hit, light = loud accent, violet = soft accent, a white line shows velocity, beats are shaded every 4 steps, steps beyond the length or outside a looped bar are dark, the playhead is a blue marker. At the bottom: the kit (909 / 808), the selected track, PAT (pattern), LEN, PG (the page of 16, when longer than 16) and a hint line: "PADS PLAY THE SOUNDS   >> STEP ENTRY" in play mode, "STEP ENTRY: TAP PADS  > + PAD: SOUND  >> EXIT" in step entry, or the fader hint while a pad is held.

**D1 selects the drum track** (the same as `>` + pad). **OCTAVE- / OCTAVE+** page through the 16-step bars. The keybed does not edit steps on this page; it plays the synth.

### 11.3 Making a beat on the pads

1. Press `>` (DRUMS page). Choose the kit on DRUM KIT if you like.
2. Double-tap `>`: red flashes, the pads are the steps.
3. Hold `>` and tap the pad of the sound you want, e.g. pad 1 for the bass drum (the pads light amber while `>` is held).
4. Tap pads to put steps on (blue), tap again to remove them; double-tap for accents; hold a pad and use fader 1 / 2 for velocity and probability.
5. Press SEQ PLAY (with WITH PLAY ON) to hear it. You can keep editing while it plays.
6. Hold `>`, choose the next sound, repeat. Double-tap `>` again to go back to playing the pads (green flashes).

### 11.4 Other drum pages

DRUM KIT (kit, level, with play, pattern 1-8), DRUM PATTERN (length, rate, swing, clear), DRUM GENERATE (style FOUR FLOOR / BREAK / RANDOM, extras, ROLL replaces the current pattern; FOUR FLOOR: bass drum on every beat with an accent on step 1, snare on 2 and 4 with an accent on 4, closed hat every other step, open hat on steps 7 and 15; BREAK: a breakbeat bass drum and snare with closed hats; RANDOM: scattered; extras add ghost kicks and snares, toms, rim or clap). DRUM LENGTH / DRUM REMOVE BARS as in 10.7. DRUM ACCENT: section 12.

### 11.5 Sound pages (SOUND 1 to 4)

D1 chooses the track; D2 to D4 are three pots per page. Values are 0 to 127 (shown as percent) or a choice; a turn moves 2 units on a 0 to 127 pot, 1 unit on a switch. They are stored with the kit (section 15), per kit, per track.

909 pots (in page order):

| Track | Pots |
|---|---|
| BD | Tune, Attack, Decay, Level, P.Dpth, Pitch, Drive, Dist, Rev, Dly, Pan |
| SD | Tune, Tone, Snappy, Decay, Level, Drive, Dist, Rev, Dly, Pan |
| LT, MT, HT | Tune, Decay, Level, Attack, Drive, Dist, Rev, Dly, Pan |
| RS | Level, Tune, Drive, Dist, Rev, Dly, Pan |
| CP | Level, Tune, Tail, Drive, Dist, Rev, Dly, Pan |
| CH, OH | Decay, Level, Tune, Drive, Dist, Rev, Dly, Pan |
| CR, RD | Tune, Level, Decay, Drive, Dist, Rev, Dly, Pan |

808 pots:

| Track | Pots |
|---|---|
| BD | Level, Tone, Decay, Tune, Attack, Drive, Dist, Rev, Dly, Pan |
| SD | Level, Tone, Snappy, Tune, Decay, Drive, Dist, Rev, Dly, Pan |
| LT, MT, HT | Level, Tune, Decay, Sound (TOM / CONGA), Drive, Dist, Rev, Dly, Pan |
| RS | Level, Tune, Decay, Sound (RIM / CLAVE), Drive, Dist, Rev, Dly, Pan |
| CP | Level, Tune, Decay, Attack, Sound (CLAP / MARAC), Drive, Dist, Rev, Dly, Pan |
| CB, CH | Level, Tune, Decay, Drive, Dist, Rev, Dly, Pan |
| CY, OH | Level, Decay, Tune, Drive, Dist, Rev, Dly, Pan |

Dist is a choice of the 7 distortions; Rev and Dly are the track's own sends (scaled by the DRUM FX sends); Level and Pan also appear on the MIXER.

### 11.6 Drum MIDI

On the drum MIDI channel (MIDI page D2, default 10) General MIDI drum notes play the tracks of the current kit (Appendix B.3).

---

## 12. The drum accents

Every drum step is one of three kinds: normal, **loud accent**, or **soft accent**. Normal steps play at their velocity, scaled so that velocity 127 is 75% of full level. An accent replaces that with a level set by the **DRUM ACCENT** page (page 5; `>>>`, K1, or hold PATCH + pad 7). The page has two dials:

| Dial | Applies to | Default |
|---|---|---|
| D1 LOUD ACCENT | loud-accent steps (magenta) | FIX 127 |
| D2 SOFT ACCENT | soft-accent steps (violet) | +25 |

Each dial is either **relative** or **fixed**:

- **Relative, -127 to +127** (shown `+50`, `-50`, `0`): the amount is **added to the step's velocity** (result limited to 1 to 127).
- **Fixed, `FIX 0` to `FIX 127`**: the step plays at that velocity whatever its own velocity is.

The dial runs from -127 up through 0 to +127 and then **continues into FIX 0 ... FIX 127**. The resulting level (1 to 127) is played on a curve that reaches **full level at 127**, so an accent can be louder than any normal step. Examples: loud = FIX 127 makes every loud step full level; soft = +25 makes a soft step 25 louder than its velocity; soft = -30 makes it quieter; loud = +20 gives "velocity + 20".

The two accent settings are patch parameters (DR_ACCENT, DR_SOFT), so they are saved with the patch; the editor's Drums panel has a slider for each. They cannot be assigned to faders.

The pad lights show the same level: a step's brightness is its effective velocity, so a loud step at FIX 127 is the brightest and a soft step at +25 over a low velocity is dim. Soft accent flags and probabilities are saved with the drum patterns (section 15).

---

## 13. The mixer

The MIXER page (PATCH, second page) has 13 channels in one screen: the synth (SY), the drums as a whole (DR) and the 11 drum tracks. The selected channel is outlined; the bar height is its level; a muted channel is dim; an `M` or `S` sits above a muted or soloed channel; a track flashes when it plays.

| Dial | Does |
|---|---|
| D1 | Select the channel. Hitting a drum pad also selects that track's channel. |
| D2 | Level. SY and DR are 0 to 100% (2% per click); a drum track's level is its Level pot (also on the SOUND pages, saved with the kit). |
| D3 | Pan, drum tracks only (L100 ... C ... R100). |
| D4 | One click clockwise: MUTE; two: SOLO; anticlockwise returns. |

Mute and solo work on the synth, on the drum machine as a whole and on each track. A solo silences everything that is not soloed. A muted bass drum still triggers the sidechain. Mute / solo is not changed by loading a patch.

The MIX fader bank (bank 1) has the synth level, the drum level and the master level without opening this page.

---

## 14. Effects

Everything is off by default: with sends at 0, no distortion and no compression the effects stage is skipped.

- **MASTER FX**: distortion (OFF, DIODE, CLIP, SAT, BFZ, PDIST, FOLD, CRUSH) with DRIVE on the whole mix, a one-knob glue compressor (COMPRESS), OUTPUT level.
- **SYNTH FX / DRUM FX**: each source has its own distortion type and drive and its own delay and reverb sends. The DRUM FX sends scale the per-sound REV and DLY pots of each drum track (default 100%).
- **SIDECHAIN**: DUCK pushes the synth down when the bass drum hits (the drum sequencer, the BD pad or a muted bass drum); the synth's sends duck too. RECOVER sets the return time.
- **DELAY / DELAY 2 / TAPE**: tempo-synced time (1/32 to 1/2 dotted), FEEDBACK, TONE, RETURN, HI-PASS, TYPE (DIGI or TAPE), tape WEAR, PING-PONG. TEMPO on the DELAY page is the same tempo as PLAY SETUP.
- **REVERB / REVERB 2**: send, DECAY, TONE, RETURN, HI-PASS.
- **EQ / EQ 2**: low shelf, mid peak, high shelf (-12 to +12 dB), with frequencies and Q; on by default and bypassed while all gains are 0.

Compress globally; send, distort or leave dry per source. For one global delay or reverb set both sources' sends alike. The factory patches `space` and `crunch` show the effects in use.

---

## 15. Saving and loading

### 15.1 Loading

Turn **K2**: next (clockwise) or previous patch: the 11 factory patches first (init, pad, bass, pluck, lead, sweep, fmbell, tmorph, subnoise, space, crunch), then your saved patches (empty slots are skipped), wrapping around. The name shows at the top right.

A loaded patch sets every synth parameter (including the fader assignments, tempo, kit choice and level) but does not touch the synth patterns, the drum patterns and kit sounds, or the setup that outlives a patch change (mute / solo, MIDI channels, USB audio, second core, scale, root and hold switch, clock source and start / stop).

### 15.2 The SAVE page

Press **BT** to open the SAVE page. Dials: **D1 SLOT** (U1 to U18), **D2 WHAT**, **D3 PLACE** (which of the 11 name characters you edit, underlined), **D4 LETTER** (space, A to Z, 0 to 9, `-`). The name starts from the loaded patch's name (upper-cased; other characters become spaces; a space shows as `_`); at most 11 characters; an empty name is stored as `PATCH`.

| WHAT | Stores |
|---|---|
| PATCH | The current sound, under the typed name, into the slot. This includes the fader assignments. |
| PATTERNS | All 16 synth sequencer patterns (not slot-dependent). |
| DRUMS+SETUP | The 8 drum patterns (each step's velocity, accent, **soft accent** and **probability**), both kits' sounds (every pot of every track) and the setup (MIDI channels, USB audio, scale, root, hold-sequence switch, clock source and start / stop). Not slot-dependent. |
| ALL | The patch (into the slot), the patterns, and the drums and setup. |
| ERASE | Empties the slot. |

To do it: on the SAVE page press **BT** once to **arm** (the screen says "PRESS SAVE AGAIN"; it disarms after 5 s or when you turn a dial), then press **BT** again to store. (From another page the first BT press only opens the page.) The result shows for 3 s: SAVED, ERASED or FAILED. A saved patch becomes the loaded patch and appears after the factory ones when you turn K2.

Everything stored is loaded again at power-on except patches, which load when you choose them: the synth patterns, the drum patterns, the kit sounds and the setup. Drum patterns are stored as their non-empty hits only (4 bytes a hit); if a very dense set of eight patterns does not fit the store, SAVE says FAILED. Drum data saved by an older WT-1 (without soft accents and probabilities) still loads, with those extras off.

The bottom of the SAVE page shows what the flash held at power-on (PATCH STORE, PATTERNS, DRUMS: OK, BAD or NONE), useful after a firmware update.

**Before updating the firmware, back up all slots from the editor** (17.5): an update can leave the stored data unreadable.

---

## 16. Setup, MIDI and clock

### 16.1 MIDI (page 69)

| Dial | Range | Meaning |
|---|---|---|
| D1 IN CHANNEL | ALL, 1-16 | The channel the synth listens on. |
| D2 DRUM CHANNEL | OFF, 1-16 (default 10) | The channel that plays the drums (GM drum notes). |
| D3 OUT CHANNEL | OFF, 1-16 (default OFF) | The notes you play and the sequencer / arpeggiator notes are sent out over USB MIDI on this channel. A panic sends all notes off here. |
| D4 USB AUDIO | OFF / ON (default ON) | Sends the stereo mix to the computer as USB audio. |

Received: note on / off, pitch bend, mod wheel (CC 1), all notes off (CC 123). The keybed's own pitch wheel and mod wheel go straight to the synth.

### 16.2 SYNC (page 70)

CLOCK FROM: INTERNAL (own tempo, PLAY SETUP), MIDI IN, USB. START / STOP: ON means Start, Continue and Stop from the clock start and stop the synth sequencer and drums. The page shows "OWN TEMPO", "WAITING FOR CLOCK ..." and then "LOCKED" with the measured BPM. With a clock chosen the sequencers move only when ticks arrive, so PLAY alone will not run them: set INTERNAL to play without a computer. **The P37 build has no hardware MIDI input** (see Notes to verify): use **USB** for an external clock. The setting is stored by SAVE (DRUMS+SETUP).

### 16.3 VOICE, SCALE

See 6.2 and 6.6.

### 16.4 PERFORMANCE (page 71)

Read-only: bars for VOICES, DRUMS (WAIT), EFFECTS + EQ and CONTROL as shares of the audio block's time, the CPU % and PEAK, the voices sounding, the LANES in use out of 80, whether the 2ND CORE is ON and the CPU MODE.

### 16.5 LEVELS (page 72)

| Dial | Range | Meaning |
|---|---|---|
| D1 VELOCITY | 0-100% (50%) | How much key velocity affects loudness. |
| D2 MASTER | 0-100% (80%) | The patch's output level. The same parameter as KNOB BANK + K1 and the MIX-bank fader 1. |
| D3 CPU MODE | FULL, AUTO, SAVE (AUTO) | FULL: no limiter. AUTO: sheds unison lanes when the CPU runs low (shows LIMIT). SAVE: always lean (cheaper table reads, at most 32 lanes; shows SAVE). |
| D4 2ND CORE | OFF / ON (ON) | The drums render on the second core. If it does not answer at power-on, everything runs on one core. |

### 16.6 The first-run checklist

1. Switch on with hands off the wheels (about 1 s).
2. Install check: K1 to page 73, the P37 CONTROLS page; move each fader, the wheels, tap pads, press each button and check the numbers change.
3. Pick a patch with K2, play, turn the MIX fader 1 (it will need to meet the master value first).

### 16.7 CPU

A governor in AUTO sheds a quarter of the unison lanes at once when the CPU nears its limit, never below 16, and wins them back slowly. Header `LIMIT` shows it is working.

---

## 17. The browser editor

### 17.1 Opening it

The editor is `out/wt1-editor.html`, one self-contained file. Use Chrome or Edge (Web MIDI with SysEx). Web MIDI needs `localhost` or `https`, not a plain file: on a Mac double-click `open-editor.command` (it serves `out/` at `http://127.0.0.1:8787/wt1-editor.html` and opens the browser; leave its window open). Click **Start audio** once. The synth runs in your browser (WebAssembly in an AudioWorklet at 44.1 kHz), the same code as the firmware, so what you hear is what the keyboard plays.

### 17.2 Choosing the device

In the header there is a keyboard menu: **M-Vave FM-1** or **MKE-P37 / SMK-37**. Pick **MKE-P37 / SMK-37**. The choice is remembered in the browser. It does two things: it shows the **MKE-P37 faders and controls** panel (17.3) and it chooses how the editor finds the MIDI port. For the P37 the editor looks for a MIDI port whose name contains felucca, smk, mke, m-vave or wt-1 (any case); if none matches it uses the first MIDI port. Changing the device disconnects.

### 17.3 The MKE-P37 faders panel

Four blocks, "Bank 1 (MIX)", "Bank 2 (AMP ENV)", "Bank 3 (MOD)", "Bank 4 (OSC)", each with four drop-downs (Fader 1 to 4) listing every parameter or "none". They edit the same FDR0 to FDR7 parameters as the keyboard's fader assignment, so they go into the patch and to the keyboard. The panel's help line describes the keyboard side (FADER BANK, pickup, K5 to K8).

### 17.4 Patch name and files

The name box sets the patch's name (the file name when you save, and the keyboard's slot name in capitals, A-Z, 0-9 and `-`, at most 11 characters). **Save folder...** picks where files go (Chrome, remembered); otherwise they download. **Save patch** writes `name.json` (all parameters, plus drum patterns and kit sounds); **Save with sounds** also embeds imported wavetables and samples; **Load patch file...** opens one.

### 17.5 Connecting and the Device (USB) panel

1. Connect the keyboard with USB-C and switch it on (WT-1 running).
2. Header: choose **MKE-P37 / SMK-37**.
3. **Device (USB)** panel: **Connect**. Chrome asks for MIDI access with SysEx: allow it. The status reads "Connected: <port>" and the slot list fills.

| Button | Does |
|---|---|
| Save to slot | Sends the whole sound to the chosen slot (U1-U18) under the patch name. |
| Save + play | Saves it and loads it on the keyboard now. |
| Play on device | Loads it without saving. |
| Read from slot | Brings a saved sound into the editor. |
| Read what is playing | Brings the sound playing now (as the knobs and faders have it, saved or not) into the editor. |
| Erase slot | Empties the slot (asks first). |
| **Back up all slots** | Writes every saved sound to `wt1-device-backup-YYYYMMDD.json` in your save folder. Do this before updating firmware. |
| **Restore backup...** | Writes a backup's sounds back (asks first; replaces those slots). A backup from a firmware with a different parameter count is refused. |

These transfers carry **sounds only** (all 206 parameters, including the fader assignments and the drum accent settings). They do not carry the synth patterns, drum patterns, kit sounds, setup, or imported wavetables and samples.

### 17.6 What else is in the editor

Panels for every parameter (including editor-only values: oscillator blend, spread, random phase, filter routing, sub phase, noise sample settings, ENV 2 / 3 delay and hold), the 3 wavetable slots and import / export, noise samples, a scope and spectrum, a step sequencer and a drum machine (grid, mixer, sounds) for auditioning in the browser, and an on-screen keyboard (computer keys `a w s e d f t g y h u j k o l p ; '`, z / x for the octave). The drum grid in the editor edits velocity and accent; soft accents and per-step probability are made on the keyboard.

### 17.7 SysEx protocol

Frames are `F0 7D 57 54 <cmd> ... F7` (7-bit data; a 16-bit value is three bytes).

| Cmd | Name | Meaning |
|---|---|---|
| 01 | HELLO | Answer: protocol version (2), parameter count (206), slot count (18). |
| 02 | LIST | Slot count, then 11 name characters per slot (0 = empty). |
| 03 | PUT | Stage a patch in chunks. |
| 05 | COMMIT | Slot, mode (0 save, 1 play now, 2 both), 11-character name. |
| 06 | GET | Read a slot (127 = the sound playing now) in chunks. |
| 07 | ERASE | Empty a slot. |

Status: 0 ok, 1 empty slot, 2 incomplete patch, 3 out of order, 4 bad slot, 5 busy, 6 flash write failed.

---

## 18. Troubleshooting

| Problem | What to try |
|---|---|
| No sound | Raise the MASTER (KNOB BANK + K1; or MIX bank fader 1 after it meets the value). Check LEVELS D2 and the MIXER: SY not muted, nothing else soloed. Check OSC A LEVEL and the amp envelope (sustain 0 with a short decay is silent while held). |
| K3 / K4 do nothing audible | The default patch has FILTER TYPE OFF. Choose LP12 or LP24 on the FILTER page. |
| A fader does nothing | Pickup: move it to the parameter's current position; the bottom bar shows the name and value once it takes over. After a bank change, after FADER BANK, and after releasing a held pad it has to meet the value again. |
| A fader jumps the value after a patch load | Loading a patch changes the parameters under the faders; the fader takes the position you move it to. |
| Pads do nothing / are dark | They are dark by default and light only when struck. They need a page other than the synth STEPS page. Pads 12 to 16 have no sound (only 11 drum sounds). |
| Tapping pads does not make steps | Step entry is off. Double-tap `>` (red flashes). |
| Pads play drums when I wanted to enter steps (or the other way) | Double-tap `>` to toggle; the DRUMS page hint line says which mode you are in. A single `>` tap does not change the mode. |
| The double tap on `>` does not register | Tap twice within 0.4 s and then wait 0.4 s; a third tap is the accent page. |
| Double-tap on a pad does not cycle the accent | Keep the two taps within about 0.35 s. |
| A pad tap beyond the end does nothing | The step is past the pattern length. Raise DRUM PATTERN LENGTH or use DRUM LENGTH DOUBLE. |
| Keys play steps instead of notes | You are on the synth STEPS page, where the middle 27 keys are steps and patterns (unless SEQ REC is on). Go to another page. The outer 10 keys always play. |
| CHORD / NOTE REPEAT / ARP / BT do not open pages | You are on the synth STEPS page. Press SEQ again or turn K1 first. |
| Pitch bend stuck or not full | Leave the wheels alone at power-on for a second; sweep each wheel through its full travel once. Check the BEND and BEND RANGE on the P37 CONTROLS page (BEND MOD row) and VOICE D3. |
| Mod wheel does nothing | Nothing is assigned to MOD. Add a MOD slot (MOD 1 to 8: SOURCE = MOD). |
| Pedal does nothing | By design: the pedal is not used by the sound. |
| Hold-and-turn modulation does not work | KNOB BANK is only a shift on the P37. Use the GOES TO pages and MOD 1 to 8. |
| PLAY starts nothing | CLOCK FROM (GLOBE, SYNC) is MIDI IN or USB and no clock is arriving: set INTERNAL. Or the pattern is empty. |
| Drums do not start with PLAY | DRUM KIT D3 WITH PLAY is OFF, the drums are muted or another track is soloed, or DR level is 0. |
| Drums silent over MIDI | The drum channel (MIDI D2) is OFF, or the notes are not GM drum notes. |
| A note plays at the wrong pitch | Scale mode is on and snapping. Set SCALE to OFF. |
| Crackling or LIMIT in the header | CPU is busy: lower UNISON, turn OSC B or unused effects off, CPU MODE AUTO or SAVE, keep 2ND CORE ON, check PERFORMANCE. |
| Saved patch missing | Check the SAVE result said SAVED. Use slots U1 to U18. Read the store status at the bottom of the SAVE page. |
| SAVE says FAILED | Flash write failed, or the drum data is too dense for the store (WHAT = DRUMS+SETUP / ALL). Try again; clear unused drum patterns. |
| Drum pattern or setup not remembered | Saved only with WHAT = DRUMS+SETUP or ALL. A patch alone does not store them. |
| The editor will not connect | Use Chrome or Edge, open the editor from localhost or https (open-editor.command), allow MIDI with SysEx, pick MKE-P37 / SMK-37 in the header, use a USB data cable, close other apps using the MIDI port (a DAW, M-UPGRADE). "The device did not answer": off, or WT-1 not running. |
| "Different versions" (parameter counts) | The editor and the firmware are from different builds. Install the `wt1-p37.fwsc` and use the `wt1-editor.html` from the same build. |
| "The device has an older firmware" | Install the latest package, connect again. |
| Install: M-UPGRADE says nothing to update | The package identity equals the installed one. Rename it to a higher number (2.2). |
| Install: M-UPGRADE stuck | Quit and restart M-UPGRADE; reconnect the keyboard. If it persists install with `tools/fm1_install.py`. |
| Wrong controls reported | Run HARDWARE CALIBRATION (hold OCTAVE- and OCTAVE+ while switching on). |
| "RESTARTED AFTER A CRASH" | The firmware reset. If it repeats it enters safe mode and then update mode (2.4). Reinstall (2.5). |

---

## 19. Appendix A: parameter reference

Parameter names are those of patches, the editor and SysEx (206 in all). Ranges are stored values. "Where" shows where the keyboard edits it ("editor" = no front-panel dial). Any parameter with a range can be put on a fader.

**Global and voice**

| Name | Range | Default | Where |
|---|---|---|---|
| MASTER | 0-1000 | 800 | KNOB BANK + K1, LEVELS D2, MIX fader 1 |
| TUNE | -100..100 cents | 0 | VOICE D4 |
| VOICEMODE | 0 POLY, 1 MONO, 2 LEGATO, 3 to 8 POLY 2 to POLY 7 | 0 | VOICE D1 |
| GLIDE | 0-1000 | 0 | VOICE D2 |
| BEND | 0-24 semitones | 2 | VOICE D3 |
| VELAMP | 0-1000 | 500 | LEVELS D1 |
| CPU_MODE | 0 FULL, 1 AUTO, 2 SAVE | 1 | LEVELS D3 |
| CORE2 | 0-1 | 1 | LEVELS D4 |

**Oscillators** (prefix A_ or B_)

| Name | Range | Default | Where |
|---|---|---|---|
| ON | 0-1 | A 1, B 0 | OSC B D1 |
| TABLE | 0-2 | 0 | TABLE D1 |
| WTPOS | 0-1000 | 0 | OSC D1 (A) / D2 (B), OSC fader bank |
| WARPMODE | 0 OFF, 1 BEND, 2 SYNC, 3 MIRROR | 0 | WARP D1 |
| WARP | -1000..1000 | 0 | WARP D2 |
| OCT, SEMI, FINE | -3..3, -12..12, -100..100 | 0 | TUNE D1-D3 |
| PHASE | 0-360 | 0 | A TABLE D4 (A only) |
| RAND | 0-100 | 0 | editor |
| UNI | 1-5 | 1 | OSC D3 |
| DETUNE | 0-1000 | 250 | OSC A D2, B TABLE D4 |
| BLEND, SPREAD | 0-1000 | 750, 500 | editor |
| LEVEL | 0-1000 | 700 | OSC D4 |
| PAN | -1000..1000 | 0 | TUNE D4 |
| FM, PD | 0-1000 | 0 | WARP D3, D4 |
| TABLE2 | 0-2 | 0 | TABLE D2 |
| MORPH | 0-1000 | 0 | TABLE D3 |
| FLT | 0-1 | 1 | editor |

**Sub and noise**

| Name | Range | Default | Where |
|---|---|---|---|
| SUB_ON | 0-1 | 0 | SUB D1 |
| SUB_WAVE | 0 SINE, 1 TRIANGLE, 2 SQUARE, 3 PULSE | 0 | SUB D2 |
| SUB_OCT | -3..3 | -1 | SUB 2 D1 |
| SUB_CRS | -1200..1200 cents | 0 | SUB 2 D2 |
| SUB_PW | 0-1000 | 500 | SUB D3 |
| SUB_PHASE, SUB_CONT, SUB_FLT | 0-360, 0-1, 0-1 | 0, 0, 1 | editor |
| SUB_LEVEL | 0-1000 | 500 | SUB D4 |
| SUB_PAN | -1000..1000 | 0 | SUB 2 D3 |
| NOI_ON | 0-1 | 0 | NOISE D1 |
| NOI_TYPE | 0 WHITE, 1 PINK, 2 BROWN, 3 GEIGER, 4 OFF | 0 | NOISE D2 |
| NOI_LEVEL | 0-1000 | 200 | NOISE D3 |
| NOI_STEREO | 0-1000 | 0 | NOISE D4 |
| NOI_FILTER | -1000..1000 | 0 | NOISE 2 D1 |
| NOI_PAN | -1000..1000 | 0 | NOISE 2 D2 |
| NOI_FLT | 0-1 | 1 | editor |
| NOI_SMP | 0-4 | 0 | NOISE 2 D3 |
| NOI_SMP_LEVEL | 0-1000 | 500 | NOISE 2 D4 |
| NOI_SMP_PITCH, _FINE, _KEY, _START, _RAND, _LOOP | -24..24, -100..100, 0-1, 0-1000, 0-1000, 0-1 | 0, 0, 0, 0, 0, 1 | editor |

**Filter and envelopes**

| Name | Range | Default | Where |
|---|---|---|---|
| F_TYPE | 0 OFF, 1 LP12, 2 LP24, 3 HP12, 4 BP12, 5 NOTCH, 6 VOWEL | 0 | FILTER D1 |
| F_CUTOFF | 0-1350 | 1000 | FILTER D2, K3 |
| F_RESO | 0-1000 | 200 | FILTER D3, K4 |
| F_DRIVE | 0-1000 | 0 | FILTER D4 |
| F_KEYTRK | 0-1000 | 0 | FILTER 2 D1 |
| F_MIX | 0-1000 | 1000 | FILTER 2 D2 |
| AMP_ / ENV2_ / ENV3_ DLY, ATK, HLD, DEC, SUS, REL | 0-1000 | DLY 0, ATK 0, HLD 0, DEC 500, SUS 1000 (amp) / 0, REL 300 | ENV pages (DLY, HLD: AMP ENV 2 only; ENV 2 / 3: editor) |

**LFOs, macros, matrix**

| Name | Range | Default | Where |
|---|---|---|---|
| LFO1_SHAPE, LFO2_SHAPE | 0-6 | 0 | LFO D1 |
| LFO1_RATE, LFO2_RATE | 0-1000 | 400 | LFO D2, MOD fader bank 1 and 2 |
| LFO1_SYNC, LFO2_SYNC | 0-15 | 0 | LFO D3 |
| LFO1_KEY, LFO2_KEY | 0 FREE, 1 EVERY NOTE, 2 FIRST NOTE | 0 | LFO D4 |
| LFO1_POL, LFO2_POL | 0 UP + DOWN, 1 UP ONLY, 2 DOWN ONLY | 0 | LFO GOES TO D3 |
| MACRO1 to MACRO4 | 0-1000 | 0 | PERFORM |
| MX1_SRC to MX8_SRC | 0-13 | 0 | MOD pages D1 |
| MX1_DST to MX8_DST | 0-20 | 0 | MOD pages D2 |
| MX1_AMT to MX8_AMT | -1000..1000 | 0 | MOD pages D3 |

**Effects** (delay / reverb values and sends are 0-127 internally, shown as percent)

| Name | Range | Default | Where |
|---|---|---|---|
| FX_VOL | 0-127 | 127 | MASTER FX D4 |
| FX_DIST, FX_DRIVE, FX_COMP | 0-7, 0-127, 0-127 | 0, 41, 0 | MASTER FX D1-D3 |
| RV_DECAY, RV_TONE, RV_HPF, RV_LEVEL | 0-127 | 73, 57, 62, 85 | REVERB D2, D3, REVERB 2 D1, REVERB D4 |
| DL_TIME | 0-12 | 7 | DELAY D2 |
| DL_FDBK, DL_TONE, DL_LEVEL, DL_HPF | 0-127 | 52, 51, 85, 62 | DELAY D3, DELAY 2 D1-D3 |
| DL_TYPE | 0 DIGI, 1 TAPE | 0 | DELAY 2 D4 |
| DL_WEAR, DL_PING | 0-127, 0-1 | 64, 0 | TAPE D1, D2 |
| RV_SEND, DL_SEND | 0-127 | 0 | SYNTH FX D4, D3 (REVERB D1, DELAY D1), MIX fader 4 (RV_SEND) |
| SYN_DIST, SYN_DRIVE | 0-7, 0-127 | 0, 40 | SYNTH FX D1, D2 |
| DR_DIST, DR_DRIVE | 0-7, 0-127 | 0, 40 | DRUM FX D1, D2 |
| DR_RVSEND, DR_DLSEND | 0-127 | 127 | DRUM FX D4, D3 |
| SC_AMT, SC_REL | 0-1000 | 0, 450 | SIDECHAIN D1, D2 |
| EQ_ON | 0-1 | 1 | EQ D4 |
| EQ_LOW, EQ_MID, EQ_HIGH | -120..120 (0.1 dB) | 0 | EQ D1-D3 |
| EQ_LOWF, EQ_MIDF, EQ_HIGHF | 40-400, 200-8000, 2000-12000 Hz | 120, 1000, 6000 | EQ 2 D1, D2, D4 |
| EQ_Q | 3-40 (tenths) | 10 | EQ 2 D3 |

**Sequencer, arpeggiator, drums, mixer, setup, faders**

| Name | Range | Default | Where |
|---|---|---|---|
| BPM | 40-240 | 120 | PLAY SETUP D1, DELAY D4 |
| ACCENT | 0-1000 | 600 | PLAY SETUP D2 |
| SLIDE | 0-1000 | 300 | PLAY SETUP D3 |
| ARP_ON, ARP_MODE, ARP_RATE, ARP_OCT | 0-1, 0-6, 0-5, 1-4 | 0, 0, 3, 1 | ARP D1-D4 |
| ARP_GATE, ARP_SWING, ARP_LATCH | 5-100, 50-75, 0-1 | 60, 50, 0 | ARP 2 D1-D3 |
| DR_KIT | 0 909, 1 808 | 0 | DRUM KIT D1 |
| DR_LEVEL | 0-1000 | 800 | DRUM KIT D2, MIXER, MIX fader 3 |
| DR_SEQ | 0-1 | 1 | DRUM KIT D3 |
| DR_ACCENT | -127..255 (-127..127 relative; 128..255 = FIX 0..127) | 255 (FIX 127) | DRUM ACCENT D1 |
| DR_SOFT | -127..255 (same) | 25 (+25) | DRUM ACCENT D2 |
| SYN_LEVEL | 0-1000 | 1000 | MIXER (SY), MIX fader 2 |
| SYN_MUTE, DR_MUTE | 0 normal, 1 mute, 2 solo | 0 | MIXER D4 |
| SCALE, ROOT, SCALE_SEQ | 0-15, 0-11, 0-1 | 0, 0, 0 | SCALE |
| MIDI_CH, MIDI_DRCH, MIDI_OUTCH | 0-16 | 0, 10, 0 | MIDI D1-D3 |
| USB_AUDIO | 0-1 | 1 | MIDI D4 |
| CLK_SRC, CLK_SS | 0-2, 0-1 | 0, 1 | SYNC |
| FDR0 to FDR7 | -32768..32767 | the default banks | FADER BANK + K5-K8, editor; each holds two assignments (low byte, high byte), value = parameter number + 1, 0 = none |

---

## 20. Appendix B: factory patches, drum kits and other tables

### B.1 Factory patches (K2 order)

| Name | What it is |
|---|---|
| init | Plain saw, one voice, filter off. |
| pad | Two detuned unison oscillators (saw and an octave-down square), low-pass, slow attack, LFO on wavetable position and cutoff. |
| bass | Mono, glide, saw + sine sub, LP24 with envelope on cutoff. |
| pluck | Pulse wave unison, LP24, envelopes on cutoff and wavetable position. |
| lead | Mono, glide, sync warp, vibrato from LFO 1, mod wheel on warp. |
| sweep | Wavetable sweep from a saw-down LFO on WT POS. |
| fmbell | FM bell: B is a silent modulator an octave and a fifth up. |
| tmorph | Table morph from BASIC SHP to FOLD-SINE with one slow LFO. |
| subnoise | Pulse sub with swept width, pink noise and a looping sample layer. |
| space | The pad with reverb and a tape ping-pong delay. |
| crunch | The lead with clip distortion and compression, plus delay and reverb. |

### B.2 Keybed notes

Middle keys F3 to G5: note 53 + 12 x octave + key number (F3 = 53). Outer keys: C3 to E3 (48 to 52) and G#5 to C6 (80 to 84) at octave 0, shifted by 12 x octave. All limited to 0 to 127.

### B.3 General MIDI drum notes (on the drum channel)

| Note | 909 | 808 |
|---|---|---|
| 35, 36 | BD | BD |
| 38, 40 | SD | SD |
| 41, 43 | LT | LT |
| 45, 47 | MT | MT |
| 48, 50 | HT | HT |
| 37 | RS | RS |
| 39 | CP | CP |
| 42, 44 | CH | CH |
| 46 | OH | OH |
| 49, 52, 55, 57 | CR | CY |
| 51, 53, 59 | RD | CY |
| 56 | (none) | CB |

### B.4 LFO sync values and delay times

LFO SYNC: FREE, 4 BARS, 2 BARS, 1 BAR, 1/2 dotted, 1/2, 1/4 dotted, 1/4, 1/4 triplet, 1/8 dotted, 1/8, 1/8 triplet, 1/16 dotted, 1/16, 1/16 triplet, 1/32.
DELAY TIME: 1/32, 1/16 triplet, 1/16, 1/8 triplet, 1/16 dotted, 1/8, 1/4 triplet, 1/8 dotted, 1/4, 1/2 triplet, 1/4 dotted, 1/2, 1/2 dotted.

### B.5 Probability levels (drum steps)

16 levels: 100, 93, 87, 80, 73, 67, 60, 53, 47, 40, 33, 27, 20, 13, 7, 0% (fader 2 maps the top of its travel to 100% and the bottom to 0%).

---

## 21. Notes to verify

These are things the source did not settle, or where I read the code to mean something different from the brief or from an older document. Nothing here has been checked on hardware.

1. **No hardware check at all.** Every P37 behaviour in this manual comes from the code and the Mac simulation (`tests/ui_host.c` `p37_tests()`); none of it has been confirmed on an MKE-P37 / SMK-37. Pad geometry, LED colours and brightness, wheel behaviour and fader ranges in particular need an eye on the real unit.
2. **Velocity of a step entered on a pad.** The brief says brightness follows velocity. In the code a new step always starts at velocity 100 (the strike velocity is not used for step entry); only fader 1 changes it. Pad strike velocity is used in play mode (and for REC). Check whether step entry should use the strike velocity.
3. **Step preview is quieter than playback for accents.** On a tap in step entry the step is sounded by sending its effective level (1 to 127) as a plain pad hit, which maps 127 to 75% of full level; the sequencer plays accents on the louder curve that reaches full level at 127. A loud step therefore previews quieter than it plays.
4. **Slots U19 and U20.** The SAVE page's SLOT dial runs 1 to 20 (VP_MAX), but with 206 parameters only 9 patches fit each of the two store objects, so 18 slots exist (SysEx HELLO says 18). U19 and U20 on the dial would index past the store. This manual says to use U1 to U18.
5. **Fader pickup after a patch load.** `fdr_pending_all()` is called at power-up and when FADER BANK is released, not on patch load, so after loading a patch the faders are not re-armed.
6. **Hold-SEL modulation is off on the P37.** The code compiles it out for the P37 (KNOB BANK is only a shift); sel_down never becomes true. This follows the brief.
7. **Calibration comment is stale.** `panel.c` says the calibration re-teaches everything but K1; the code (`E_NAME` and the loop) also asks for PAGES (K1). The comment on `<` and `>` stepping SELECT is stale as well; they jump to OSC A and DRUMS.
8. **`docs/P37-DESIGN.md` is partly superseded** (K1 as master volume, pads as the synth step grid, a button chord for pad modes, the "pins" idea). The implementation differs; this manual follows the code.
9. **Editor help text is stale.** The "MKE-P37 faders and controls" help line in `web/app.js` says the 16 pads are the 16 steps of a bar and that `<` and `>` page the bars. In the firmware the pads play the drums and `<` / `>` jump to pages; bars are paged with OCTAVE- / OCTAVE+.
10. **Editor drum data lacks the new extras.** The editor's drum pattern data is 11 x 64 velocities plus a header; it has no soft-accent or probability fields, and drum patterns do not travel over SysEx anyway. I did not find a path by which the editor shows or edits them.
11. **Persistence of soft accents and probability.** The code writes them (drum store format `WTD3`, 4 bytes a hit) and reads them back, and still reads the older formats. `tests/ui_host.c` checks the store round trip in general but I did not find a test that asserts the soft / probability fields survive it.
12. **Drum store capacity.** The store object is 3840 bytes; at 4 bytes a hit, a very dense set of eight patterns will make SAVE fail ("FAILED"). I did not compute the exact limit.
13. **Pedal.** Read and shown on the P37 CONTROLS page only; there is no sustain or other function in the code.
14. **Wheel learning.** The rest position is taken from the first 30 UI frames; the travel limits start at +/-100 counts and grow as the wheel goes further, so the first full sweep of a wheel can reach full bend / mod at less than full travel. Not checked on a unit.
15. **Pads on the synth STEPS page.** The pads behave as the white keys there, and the HAL puts the bottom row on the low white keys (`smk_input.h`): bottom row = steps 1-8, top row = steps 9-16. The brief says only that the pads "remain steps as before". Also on STEPS the middle 27 keybed keys are the step / pattern keys as on the FM-1; the brief says the keybed always plays the synth, which is true on all other pages and for the outer 10 keys.
16. **Shortcut pad numbering differs on STEPS.** Hold-a-page-button shortcuts count pads from the top row except on the synth STEPS page, where the pads act as white keys (bottom row first).
17. **ENV, LFO, ARP and SAVE buttons on the STEPS page.** The code stops them from opening pages whenever the STEPS page is showing, not only when a step is held (the FM-1 manual says "with a step held").
18. **No MIDI input jack, USB only.** The P37 build sets `X0X_TRS` to 0 (the jack is described as MIDI OUT) and `usb.c` is the only MIDI output path, so there is no DIN output either. The SYNC page still offers "MIDI IN" and its help text mentions a TRS jack. Use USB for clock.
19. **Step entry on non-DRUMS pages.** Step entry works on any page except the synth STEPS page, but only the DRUMS page shows the grid and hints, and OCTAVE- / OCTAVE+ page the bars only on DRUMS (elsewhere they transpose the keybed). The bar shown by `dsp` persists across pages.
20. **Pad hits while REC is on** overwrite the step (accent, soft accent and probability are cleared) at the strike velocity.
21. **Install identity.** `out/wt1-p37.fwsc` currently reads `SMK-37 Pro_905` (read with `tools/fm1_install.py`'s package reader). The advice to bump the number and to restart M-UPGRADE when it is stuck comes from the project brief, not from the code. `tools/fm1_rescue.*` is FM-1 only; I describe no P37 equivalent because the repo has none.
22. **FM-1 manual differences.** The FM-1 manual still describes the DRUM ACCENT page as a single AMOUNT dial (0-100%), `DR_ACCENT` as 0 to 1000, and the black keys as drum pads; on the P37 build (and in `wt_ui.c`'s page table) the page has LOUD ACCENT and SOFT ACCENT dials as described here.
23. **MASTER.** There is no analog volume pot on the P37 (`plat_master` stays at its initial value); the output level is the MASTER parameter. Whether the keyboard's hardware headphone / line level has its own control is not covered by the code.

---

## 22. Status and changelog

As of **2026-10-26**. **Everything on the P37 was built and tested on a Mac simulation only** (the firmware source compiled for the Mac with the UI test host `tests/ui_host.c`, run under the address and undefined-behaviour checkers, and the shared engine's test suites). **Nothing below is hardware-verified on the MKE-P37 / SMK-37.** "Sim test" means `p37_tests()` or another check in the repo exercises it; "code only" means it follows from reading the code with no specific test.

| Feature | State |
|---|---|
| Firmware package `out/wt1-p37.fwsc` (identity `SMK-37 Pro_905`), editor `out/wt1-editor.html` | Built; not installed or run on a unit |
| 18-button map, 8-knob map (K1 pages, K2 sounds, K3 cutoff, K4 resonance, K5-K8 dials) | Sim test (K1 / K3 / K4 / SCALE / KNOB BANK + K1 / < / >); the rest code only |
| KNOB BANK as a shift only (K1 = MASTER) | Sim test |
| Four fader banks, defaults, pickup, FADER BANK tap, hold + K5-K8 reassignment saved in the patch | Sim test |
| Fader readout overlays and the assignment card | Sim test (pictures), code only for timing |
| Wheels (auto rest calibration, pitch bend, mod wheel to the MOD source) | Sim test with simulated readings |
| Outer keybed keys with velocity; velocity on the middle keys and pads | Sim test (outer keys); code only for the rest |
| Pedal | Read on the P37 CONTROLS page only |
| P37 CONTROLS diagnostic page | Sim test (picture) |
| SCALE button and its LED | Sim test |
| `<` to OSC A, `>` to DRUMS | Sim test |
| Pad lights off by default; play mode (pad plays its sound and lights briefly) | Sim test |
| Drum sound layout on the pads (11 sounds, top row first, wrap to second row) | Sim test (pad 3 and pad 9) |
| `>>` step entry (red flashes), `>>` exit (green flashes) | Sim test |
| `>` held + pad chooses the sound; amber pad lights | Sim test (selection), code only for the amber lights |
| Step on / off by single tap; blue light | Sim test |
| Double-tap accent cycle (off to loud to soft to normal) | Sim test |
| Hold a pad + fader 1 velocity, fader 2 probability | Sim test |
| Probability heard through the drum sequencer's deterministic dice | Engine test (`tests/drum_test.c`); not heard on a unit |
| `>>>` opens the DRUM ACCENT page (loud / soft dials, relative and FIX) | Sim test (page opens); accent maths in the engine test |
| Defaults loud = FIX 127, soft = +25 | Code (parameter defaults) |
| Drum store `WTD3`: soft accents and probabilities saved with the drum patterns | Code only (see note 11) |
| Hold a page button + pad = shortcut to its page list | Code only |
| Browser editor device menu (FM-1 / MKE-P37), faders panel, USB send, read, play, erase, back up, restore | Editor code and SysEx path tested in the Mac host (`tests/ui_host.c` SysEx checks, `web/test_wasm.mjs`); not tried against a unit |
| Installation with M-UPGRADE / `fm1_install.py`, recovery | Tools exist; this P37 package not installed on a unit from this repo |

Changelog (from the sources, newest first; dates are 2026-10-26 unless the repo says otherwise):

- **2026-10-26** Manual written. State of the P37 UI as above: drum accents split into LOUD and SOFT with relative / FIX coding (parameters DR_ACCENT, DR_SOFT; 206 parameters in total); drum steps carry soft accent and probability; pads as drum pads and drum step entry; KNOB BANK reduced to a shift; four fader banks with patch-saved assignments; `<` to OSC A, `>` to the drum sequencer with `>>` and `>>>`; SCALE button; P37 CONTROLS page.
- The P37 build shares the engine, drum machine, sequencer, effects, patch store and editor with the FM-1 build; the FM-1 build's golden test hashes are meant to stay unchanged.
