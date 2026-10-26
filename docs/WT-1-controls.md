# WT-1 controls

A Serum-style wavetable synth for the M-Vave FM-1. This page is generated from the firmware's own page table (`tools/make_manual.py`) and the screens are the real ones, drawn by the same code that runs on the device.

![panel](panel.png)

## Quick jump: hold a button, press a white key

Hold a page button and the white keys light: each one is a shortcut to a page of that button, and the screen lists them. Let go of the button and the keys play again.

| Hold | Key 1 | 2 | 3 | 4 | 5 | 6 | 7 |
|---|---|---|---|---|---|---|---|
| **EDIT** | OSC A | OSC B | **FILTER** | SUB | NOISE | | |
| **FX** | MASTER FX | SYNTH FX | DRUM FX | SIDECHAIN | DELAY | REVERB | EQ |
| **ENV** | AMP ENV | ENV 2 | ENV 3 | ENV 2 GOES TO | | | |
| **LFO** | LFO 1 | LFO 2 | MOD 1 | | | | |
| **HOME** | PERFORM | MIXER | DRUMS | DRUM KIT | SOUND 1 | DRUM GENERATE | DRUM LENGTH |
| **SEQ** | STEPS | PATTERN | PATTERN LENGTH | REMOVE BARS | GENERATE | PLAY SETUP | |
| **GLOBAL** | VOICE | LEVELS | SCALE | MIDI | SYNC | PERFORMANCE | |

Pressing EDIT five times also gets to the FILTER (it comes right after OSC A's four pages).

## How the controls work

- **Four dials (K1-K4)** edit what the screen shows. An amber arc is the value; a **blue ring** outside it is how far modulation can move it, and a bright blue dot follows the modulated value live.
- **Buttons have pages:** press a button for its first page, press it again to flip to its next page. **SELECT** steps through every page in order.
- **ALGORITHM** loads the next / previous patch (the 11 factory patches, then your saved ones). **PRESETS** switches the wavetable of the oscillator shown (A, or B on the OSC B pages).
- **Keyboard** plays the synth. **OCT -/+** shift the octave (on the STEPS page they page the step grid).
- **ARP** turns the keys into an arpeggio (pages on the ARP button).
- **PLAY** starts / stops the sequencer; **REC** turns the keys into a step recorder.
- The header shows the page, its number, the loaded patch, and `CPU` (with LIMIT / SAVE when the CPU governor is working).

## Assigning modulation (LFOs, envelopes, velocity ... to a knob)

1. **Tap SEL** (it stays on, the SEL light stays lit), or hold it. The screen shows `MOD` and the current source.
2. Turn **ALGORITHM** to pick the source: LFO 1, LFO 2, ENV 2, ENV 3, velocity, key, macros, accent ...
3. **Turn the knob of the parameter** you want to modulate (on any page). Clockwise = positive, anticlockwise = negative. The dial turns blue and shows the amount.
4. Tap **SEL again** to end the mode (if you held it instead, just let go). The blue ring shows the range and the blue dot moves live.

![before](screens/mod_mode_before.png) ![after](screens/mod_mode_after.png) ![live](screens/osc_a_modulated.png)

Destinations: both oscillators' WT POS, WARP, DETUNE, LEVEL, PAN, pitch (SEMITONE), FM and MORPH; filter CUTOFF, RESONANCE and DRIVE; sub PULSE W. The pages MOD 1-8 (press the LFO button 3+ times) list the 8 matrix slots with source, destination and amount; their knobs edit the slots directly, also in the assign mode.

## Effects: global or per source

- **FX button pages:** MASTER FX (distortion on everything, **compressor**, output), SYNTH FX and DRUM FX (each source has its own distortion type and drive, and its own delay and reverb send), then DELAY, REVERB and EQ. Compress globally; send, distort or leave dry per source. For a global delay or reverb, set both sources' sends the same.
- On the DELAY and REVERB pages K1 is the synth's send; the drums' send is on DRUM FX (it scales the per-sound sends of the drum engines, so a track keeps its own REV / DLY pots).

## Modulating with LFOs and envelopes (the easy way)

Open **LFO 1** or **LFO 2** (LFO button): K3 **GOES TO** picks the destination (the first one after NONE is OSC A WT POS), K4 **AMOUNT** sets how much (plus or minus). The ENV button has **ENV 2 GOES TO** and **ENV 3 GOES TO** pages the same way. These use the first free matrix slot; the full list stays on MOD 1-8, and hold-SEL assigning still works. LFO shapes: SINE, TRIANGLE, SAW UP, SQUARE, S&H, SMOOTH, SAW DOWN. **Tempo sync:** on the LFO 1 / LFO 2 pages K3 **SYNC TO TEMPO** makes the LFO run in note values of the tempo instead of the RATE knob: 4 BARS, 2 BARS, 1 BAR, 1/2 (also dotted), 1/4 (dotted, triplet), 1/8 (dotted, triplet), 1/16 (dotted, triplet), 1/32. FREE uses RATE. A synced LFO follows PLAY SETUP tempo, or the external MIDI clock, and its cycle restarts with the sequencer Start. The goes-to and amount are on the **LFO 1 GOES TO** / **LFO 2 GOES TO** pages.

## Saving

Press **SAVE**: K1 picks the slot U1-U20, K2 what to do (PATCH / PATTERNS / BOTH / ERASE). Press **SAVE again** to confirm. Saved patches appear after the factory ones when you turn ALGORITHM. Patterns (all 16) are loaded again at power-on.

![armed](screens/save_armed.png) ![done](screens/save_done.png)

## Arpeggiator (ARP) and EQ (FX button)

Press **ARP**, turn K1 to ON, hold a chord: the notes play one at a time in time with the tempo (set on PLAY SETUP). Pages: ARP (on, mode, rate, octaves) and ARP 2 (gate, swing, latch). With ARP on, the keys feed the arpeggiator; the step sequencer is unaffected. The EQ pages follow the reverb pages on the FX button.

![arp](screens/page_arp_demo.png) ![eq](screens/page_eq_demo.png)

## Pattern length: double, halve, loop a bar, remove bars (up to 4 bars = 64 steps)

A bar is 16 steps and a pattern is at most 4 bars (64 steps), for the synth sequencer and for the drums. On **SEQ > PATTERN LENGTH** (synth) or **HOME > DRUM LENGTH** (drums):

- **K1 DOUBLE:** turn clockwise to double the length (1 bar to 2, 2 to 4) **and copy the notes** into the new half, so the pattern repeats across the longer length. At 64 steps it says it is already the most.
- **K2 HALVE:** turn clockwise to cut the pattern in half and **keep the first half**, anticlockwise to keep the **second half** (it moves to the start).
- **K3 LOOP BAR:** play just one bar of the pattern over and over (OFF, or BAR 1 to 4), for example to isolate bar 3 of a 4 bar loop. Nothing is deleted: the other bars wait, greyed out on the grid, and OFF plays everything again. The grid shows LOOPING BAR n. (Doubling, halving or removing bars switches the loop off.)

On **SEQ > REMOVE BARS** (or **HOME > DRUM REMOVE BARS**): **K1 FROM BAR** (1-4), **K2 HOW MANY** (1-3), then turn **K3 REMOVE** clockwise: those bars are taken out and what follows moves up, so "start at bar 1 and remove 2 bars" of a 4 bar pattern leaves bars 3 and 4 as a 2 bar pattern. It will not remove everything. There is no undo, so SAVE first if you want the old version.

![length](screens/page_PATTERN_LENGTH.png) ![remove](screens/remove_bars.png) ![loop](screens/steps_loop_bar3.png)

The web editor has the same: Double, Halve (keep 1st / keep 2nd), Loop (all, bar 1-4) and Remove (from bar, count) under the step grids of the Sequencer and the Drums panels.

## Sync: slaving the sequencers to a MIDI clock (GLOBAL, SYNC page)

**K1 CLOCK FROM**: **INTERNAL** (its own tempo, PLAY SETUP), **MIDI IN** (the 3.5 mm TRS jack) or **USB** (the USB-C port). Choose the port Ableton's clock arrives on; a clock on the other port is ignored. **K2 START / STOP**: ON means Start, Continue and Stop from the clock start and stop the synth sequencer and the drums (Start begins at step 1 on the first tick, Continue picks up where it stopped); OFF means only the clock's tempo is used and PLAY / STOP stay yours. The drum and synth sequencers and the arpeggiator all run on the clock, and the delay time follows its tempo. The SYNC page shows **WAITING FOR CLOCK** until ticks arrive, then **LOCKED** with the measured BPM. In Ableton, switch on Sync for the FM-1's MIDI port (Settings, Link / Tempo / MIDI, the port's Sync), and play. With a clock chosen the sequencers move only when ticks arrive, so PLAY alone will not run them; set INTERNAL to play without Ableton. The setting is stored with SAVE, WHAT = DRUMS+SETUP.

## Mute and solo

On the **MIXER** page turn **K4** clockwise once: MUTE (an M above the fader, the fader dims); again: SOLO (an S). Anticlockwise returns to normal. This works on the synth (SY), on the drum machine as a whole (DR) and on each drum track, and the drum grid shows a muted track dim and a soloed one green. A solo silences everything that is not soloed: solo the synth and the drums stop; solo a drum track and you hear only that track; solo DR and every drum track plays without the synth. A muted drum track does not sound but the bass-drum sidechain still ducks for a muted kick. The mute / solo state is not changed by loading a patch.

## MIDI and USB audio (GLOBAL, MIDI page)

**K1 IN CHANNEL**: the channel the synth listens to over USB MIDI (ALL, or 1-16). **K2 DRUM CHANNEL**: the channel that plays the drums (OFF, or 1-16; default 10): General MIDI drum notes hit the tracks of the current kit (36 kick, 38 and 40 snare, 41 / 43 low tom, 45 / 47 mid tom, 48 / 50 high tom, 37 rim, 39 clap, 42 and 44 closed hat, 46 open hat, 49 / 52 / 55 / 57 crash (909) or cymbal (808), 51 / 53 / 59 ride (909) or cymbal (808), 56 cowbell (808)). A drum channel that is also the synth's channel goes to the drums. **K3 OUT CHANNEL**: notes you play, and the sequencer and arpeggiator notes, are sent out over USB MIDI on this channel (OFF, or 1-16); notes that came in are not echoed. **K4 USB AUDIO**: ON sends the stereo mix to the computer as USB audio; OFF stops it. The settings stay when you change patches; SAVE with WHAT = DRUMS+SETUP (or ALL) keeps them across power-off.

## Sidechain

FX button, **SIDECHAIN** page: **K1 DUCK** is how far the bass drum pushes the synth down (the synth's reverb and delay sends duck with it), **K2 RECOVER** how long it takes to come back. Any bass drum hit triggers it: the drum sequencer, the pad, or the muted kick (mute the kick to hear only the pump). Off at 0.

## Scale mode (GLOBAL, SCALE page)

Pick a **SCALE** (MAJOR, MINOR, DORIAN, PHRYGIAN, LYDIAN, MIXOLYDIAN, LOCRIAN, HARM MINOR, MEL MINOR, MAJ PENT, MIN PENT, BLUES, WHOLE TONE, PHRYG DOM, IN) and a **ROOT**. While it is on: the keys and USB MIDI play the nearest note of the scale; a held step's pitch (K1 steps through the scale's notes, a pressed key snaps to it); the random generator uses it. **K3 HOLD SEQ TO IT** also holds the sequencer's playback to the scale, so the pattern TRANSPOSE stays in key. The scale and root show in the header.

## Random patterns

**SEQ → GENERATE**: K1 DENSITY (how many steps have notes), K2 RANGE (octaves), K3 SPICE (accents, slides, long notes, chance); turn **K4 ROLL** for a new random pattern in the current scale (minor pentatonic when the scale is off) on the current pattern. **HOME → DRUM GENERATE**: K1 STYLE (FOUR FLOOR, BREAK, RANDOM), K2 EXTRAS (ghost notes, toms, rim / clap), turn K3 ROLL. Roll again until you like it; undo is not available, so SAVE first if you want to keep what you had.

## Mixer (HOME button, second page)

One screen with a fader for the synth, the drums as a whole and each drum track: K1 channel, K2 level, K3 pan (drum tracks), K4 mute / solo. The faders' lengths show the levels; a muted track is dim and a track flashes when it plays.

![mixer](screens/page_MIXER.png)

## Drums (HOME button: 909 and 808)

The drums are X0X's TR-909 and TR-808 engines. Press **HOME** until you reach DRUMS. Eleven tracks (909: BD SD LT MT HT RS CP CH OH CR RD; 808: BD SD LT MT HT RS CP CB CY OH CH).

- **Black keys are the pads:** each hits its track and selects it. **White keys are steps** of the selected track (16 per page; OCT -/+ page to steps 17-32). Tap a step to switch it on or off; hold a step and turn **K2** for velocity, press **ENV** for accent, **SAVE** to clear it.
- **PLAY** starts the drums with the synth sequencer (the DRUM KIT page can make them independent). **REC** on the DRUMS page: hit the pads while it plays to write them into the pattern.
- **DRUM KIT** page: kit, level, whether the drums follow PLAY, which of the 8 drum patterns plays. **DRUM PATTERN**: length (up to 32), rate, swing, clear. **SOUND 1-4**: every pot of the selected track (K1 chooses the track).
- On the LEVELS page (GLOBAL) **K4 2ND CORE** puts the drums on the second processor core. SAVE with WHAT = DRUMS (or ALL) stores the 8 drum patterns and both kits' sounds; they load at power-on.

![drums](screens/page_DRUMS.png) ![kit](screens/page_DRUM_KIT.png) ![sound](screens/page_SOUND_1.png)

## Wavetables: choosing one

- Turn **PRESETS** to change the wavetable of the oscillator you are looking at (OSC B pages change B, everything else changes A). A box shows the table name for a moment. The three tables: **BASIC SHP**, **FOLD-SINE**, **ODD-EVEN**.
- Or open the **A TABLE / B TABLE** pages (EDIT button): K1 TABLE picks the table, K2 MORPH TO a second table to cross-fade towards, K3 MORPH how far.
- WT POS snaps to each stored frame as the knob passes it, so the clean SAW, SQUARE and so on are easy to land on; turn faster to pass through.
- **BASIC SHP** (Serum's order): triangle, saw, square, sine, then the pulse width narrowing (37, 25, 17, 10, 5 %). The shape at the current WT POS is named beside the table name.

## The step sequencer (SEQ)

On the **STEPS** page the 16 white keys are 16 steps and the black keys pick one of 11 patterns:

- **Tap** an empty step: it switches on with the last note played. Tap a step that has a note: on / off.
- **A key is lit when its step has a note**; the step that is playing dims, and the black key of the current pattern glows dim.
- **Hold a step and press any other key: that key's pitch becomes the step's note** (it sounds, so you can press several to find the one you want; OCT -/+ while holding shifts by an octave).
- **Hold a step and use the knobs: K1 pitch, K2 velocity, K3 gate, K4 length.** K4 sets how many steps the note lasts (1-16; clockwise longer). The note keeps ringing for that long whatever the steps after it hold: steps under a long note can have notes of their own, and in POLY mode they play on top without cutting it off. A bar along the bottom of the cells shows the length, and the keys of the steps it rings over light dim. K3 sets how much of the note's last step it sounds. **Hold ARP and turn K3** for the chance the step plays (%).
- Typing a melody in order: press **REC** (stopped) and play the notes: each key goes into the next step, and **how long you hold the key is the note's length** (measured in step lengths at the current tempo; the next note goes after it). Press **REC** while the sequencer plays and the notes go onto the nearest step as you play them; the steps that pass while you hold a key become its length.
- **Double-tap PLAY** (two presses within half a second): panic. The sequencers and arpeggiator stop and every voice is cut at once. Keys let go on any page always release their notes.
- While a step is held: **ENV** accent, **LFO** slide (glide into the next step), **SAVE** clear the note and its extra steps, **OCT -/+** pitch down / up an octave.
- Not holding anything: **OCT -/+** page through steps 17-64 of a longer pattern. Step cells show the note, a velocity bar, an accent bar on top, a slide line, a tie mark and a blue dot when chance < 100%. The blue outline is the playhead.
- **REC**: stopped, each key played writes the next step; playing, the key writes the nearest step.

![held](screens/steps_held.png) ![playing](screens/steps_playing.png) ![rec](screens/steps_rec.png)

## Every page

### HOME (performance and drums) button

#### PERFORM

![PERFORM](screens/page_PERFORM.png)

Four free macros.

| Knob | Control | What it does |
|---|---|---|
| K1 | MACRO 1 | Free macro: aim it at anything with the matrix (source MACRO 1), or just use it as a performance knob. |
| K2 | MACRO 2 | Free macro 2. |
| K3 | MACRO 3 | Free macro 3. |
| K4 | MACRO 4 | Free macro 4. |

#### MIXER

![MIXER](screens/page_MIXER.png)

Thirteen faders: the synth (SY), the drum machine as a whole (DR), then the 11 drum tracks. K1 picks the channel (or hit a drum pad with a black key), K2 sets its level, K3 pans a drum track, **K4 turns it to MUTE (one click clockwise) and then SOLO (two clicks); anticlockwise goes back to normal**. A drum track's level is its own LEVEL pot, so it also appears on the SOUND pages and is saved with the kit.

#### DRUMS

![DRUMS](screens/page_DRUMS.png)

The drum grid: 11 tracks x 16 steps (see Drums below).

#### DRUM KIT

![DRUM KIT](screens/page_DRUM_KIT.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | KIT | The drum machine: 909 or 808. |
| K2 | LEVEL | Output level of this oscillator (it can be 0 and still modulate the other one with FM / PD). |
| K3 | WITH PLAY | ON: the drum sequencer starts and stops with PLAY. OFF: only the synth sequencer follows PLAY. |
| K4 | PATTERN | Which of the 16 patterns is edited / plays (changes at the end of the playing pattern). |

#### DRUM LENGTH

![DRUM LENGTH](screens/page_DRUM_LENGTH.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | DOUBLE |  |
| K2 | HALVE |  |
| K3 | LOOP BAR |  |

#### DRUM REMOVE BARS

![DRUM REMOVE BARS](screens/page_DRUM_REMOVE_BARS.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | FROM BAR |  |
| K2 | HOW MANY |  |
| K3 | REMOVE |  |

#### DRUM PATTERN

![DRUM PATTERN](screens/page_DRUM_PATTERN.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | LENGTH | Pattern length, 1-64 steps. |
| K2 | RATE | LFO speed. On a pattern page: step length 1/16, 1/16T, 1/32 or 1/8T. On the arpeggiator page: 1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32 of the tempo. |
| K3 | SWING | Swing, 50% (straight) to 75%. |
| K4 | CLEAR | Turn clockwise to empty the current pattern. |

#### DRUM GENERATE

![DRUM GENERATE](screens/page_DRUM_GENERATE.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | STYLE |  |
| K2 | EXTRAS |  |
| K3 | ROLL |  |

#### SOUND 1

![SOUND 1](screens/page_SOUND_1.png)

K1 picks the drum track; K2-K4 are its first three pots (names and ranges come from the 909 / 808 engine).

#### SOUND 2

![SOUND 2](screens/page_SOUND_2.png)

K1 track; K2-K4 its pots 4-6.

#### SOUND 3

![SOUND 3](screens/page_SOUND_3.png)

K1 track; K2-K4 its pots 7-9.

#### SOUND 4

![SOUND 4](screens/page_SOUND_4.png)

K1 track; K2-K3 its last pots.

### EDIT button

#### OSC A

![OSC A](screens/page_OSC_A.png)

The waveform shown is this oscillator's own table at its WT POS (it moves with modulation).

| Knob | Control | What it does |
|---|---|---|
| K1 | WT POS | Position in the wavetable: sweeps through the table's frames, morphing smoothly between neighbours. |
| K2 | DETUNE | Spread of the unison voices (cents, squared curve: fine at the bottom, wide at the top). |
| K3 | UNISON | Voices per note in this oscillator (1-5), each tuned and panned apart. More unison = more CPU. |
| K4 | LEVEL | Output level of this oscillator (it can be 0 and still modulate the other one with FM / PD). |

#### A WARP

![A WARP](screens/page_A_WARP.png)

The waveform shown is this oscillator's own table at its WT POS (it moves with modulation).

| Knob | Control | What it does |
|---|---|---|
| K1 | WARP | Warp mode: OFF, BEND (bend the phase), SYNC (hard sync), MIRROR (fold the wave). |
| K2 | AMOUNT | How far the warp mode is pushed. |
| K3 | FM FROM B | Frequency modulation of this oscillator by oscillator B (linear, through-zero). |
| K4 | PD FROM B | Phase distortion of this oscillator driven by oscillator B. |

#### A TABLE

![A TABLE](screens/page_A_TABLE.png)

The waveform shown is this oscillator's own table at its WT POS (it moves with modulation).

| Knob | Control | What it does |
|---|---|---|
| K1 | TABLE | Which wavetable this oscillator reads (BASIC SHP, FOLD-SINE, ODD-EVEN, or what you loaded from the editor). |
| K2 | MORPH TO | A second table to cross-fade towards (table-to-table morph). |
| K3 | MORPH | How far the cross-fade towards MORPH TO has gone. |
| K4 | PHASE | Start phase of the oscillator on every note (A only). |

#### A TUNE

![A TUNE](screens/page_A_TUNE.png)

The waveform shown is this oscillator's own table at its WT POS (it moves with modulation).

| Knob | Control | What it does |
|---|---|---|
| K1 | OCTAVE | Octave shift. |
| K2 | SEMITONE | Semitone shift. |
| K3 | FINE | Fine tune, cents. |
| K4 | PAN | Stereo position. |

#### FILTER

![FILTER](screens/page_FILTER.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | TYPE | Filter type: OFF, LP12, LP24, HP12, BP12, NOTCH (on FILTER); distortion type (on DISTORTION); tape / digital delay (on DELAY 2). |
| K2 | CUTOFF | Filter cutoff frequency. |
| K3 | RESONANCE | Filter resonance. |
| K4 | DRIVE | Drive into the filter / distortion. |

#### FILTER 2

![FILTER 2](screens/page_FILTER_2.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | KEY TRACK | How much the cutoff follows the key played. |
| K2 | MIX | Dry / filtered mix of the filter. |

#### OSC B

![OSC B](screens/page_OSC_B.png)

The waveform shown is this oscillator's own table at its WT POS (it moves with modulation).

| Knob | Control | What it does |
|---|---|---|
| K1 | OSC B | Switches oscillator B on or off. |
| K2 | WT POS | Position in the wavetable: sweeps through the table's frames, morphing smoothly between neighbours. |
| K3 | UNISON | Voices per note in this oscillator (1-5), each tuned and panned apart. More unison = more CPU. |
| K4 | LEVEL | Output level of this oscillator (it can be 0 and still modulate the other one with FM / PD). |

#### B WARP

![B WARP](screens/page_B_WARP.png)

The waveform shown is this oscillator's own table at its WT POS (it moves with modulation).

| Knob | Control | What it does |
|---|---|---|
| K1 | WARP | Warp mode: OFF, BEND (bend the phase), SYNC (hard sync), MIRROR (fold the wave). |
| K2 | AMOUNT | How far the warp mode is pushed. |
| K3 | FM FROM A | Frequency modulation of this oscillator by oscillator A. |
| K4 | PD FROM A | Phase distortion of this oscillator driven by oscillator A. |

#### B TABLE

![B TABLE](screens/page_B_TABLE.png)

The waveform shown is this oscillator's own table at its WT POS (it moves with modulation).

| Knob | Control | What it does |
|---|---|---|
| K1 | TABLE | Which wavetable this oscillator reads (BASIC SHP, FOLD-SINE, ODD-EVEN, or what you loaded from the editor). |
| K2 | MORPH TO | A second table to cross-fade towards (table-to-table morph). |
| K3 | MORPH | How far the cross-fade towards MORPH TO has gone. |
| K4 | DETUNE | Spread of the unison voices (cents, squared curve: fine at the bottom, wide at the top). |

#### B TUNE

![B TUNE](screens/page_B_TUNE.png)

The waveform shown is this oscillator's own table at its WT POS (it moves with modulation).

| Knob | Control | What it does |
|---|---|---|
| K1 | OCTAVE | Octave shift. |
| K2 | SEMITONE | Semitone shift. |
| K3 | FINE | Fine tune, cents. |
| K4 | PAN | Stereo position. |

#### SUB

![SUB](screens/page_SUB.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | ON | Switches this section on or off. |
| K2 | WAVE | Sub oscillator wave: SINE, TRIANGLE, SQUARE, PULSE. |
| K3 | PULSE W | Pulse width (PULSE wave). |
| K4 | LEVEL | Output level of this oscillator (it can be 0 and still modulate the other one with FM / PD). |

#### SUB 2

![SUB 2](screens/page_SUB_2.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | OCTAVE | Octave shift. |
| K2 | COARSE | Sub tuning in semitones. |
| K3 | PAN | Stereo position. |

#### NOISE

![NOISE](screens/page_NOISE.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | ON | Switches this section on or off. |
| K2 | COLOUR | Noise colour: WHITE, PINK, BROWN, GEIGER, OFF. |
| K3 | LEVEL | Output level of this oscillator (it can be 0 and still modulate the other one with FM / PD). |
| K4 | STEREO | Noise stereo width. |

#### NOISE 2

![NOISE 2](screens/page_NOISE_2.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | FILTER | Noise high/low-pass tilt (on NOISE 2) or the filter section. |
| K2 | PAN | Stereo position. |
| K3 | SAMPLE | The looping sample layered with the noise (CRACKLE, AIR, RUMBLE, or your own). |
| K4 | SMP LEVEL | Level of that sample. |

### ENV button

#### AMP ENV

![AMP ENV](screens/page_AMP_ENV.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | ATTACK | Envelope attack time. |
| K2 | DECAY | Envelope decay time. |
| K3 | SUSTAIN | Envelope sustain level. |
| K4 | RELEASE | Envelope release time. |

#### AMP ENV 2

![AMP ENV 2](screens/page_AMP_ENV_2.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | DELAY | Time before the envelope starts (AMP ENV 2) or the delay effect. |
| K2 | HOLD | Time the envelope holds at full level before decaying. |

#### ENV 2

![ENV 2](screens/page_ENV_2.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | ATTACK | Envelope attack time. |
| K2 | DECAY | Envelope decay time. |
| K3 | SUSTAIN | Envelope sustain level. |
| K4 | RELEASE | Envelope release time. |

#### ENV 3

![ENV 3](screens/page_ENV_3.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | ATTACK | Envelope attack time. |
| K2 | DECAY | Envelope decay time. |
| K3 | SUSTAIN | Envelope sustain level. |
| K4 | RELEASE | Envelope release time. |

#### ENV 2 GOES TO

![ENV 2 GOES TO](screens/page_ENV_2_GOES_TO.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | GOES TO | Where this LFO / envelope sends its modulation (OSC A WT POS first). Chooses the destination in the matrix. |
| K2 | AMOUNT | How far the warp mode is pushed. |

#### ENV 3 GOES TO

![ENV 3 GOES TO](screens/page_ENV_3_GOES_TO.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | GOES TO | Where this LFO / envelope sends its modulation (OSC A WT POS first). Chooses the destination in the matrix. |
| K2 | AMOUNT | How far the warp mode is pushed. |

### LFO button

#### LFO 1

![LFO 1](screens/page_LFO_1.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | SHAPE | LFO shape: SINE, TRIANGLE, SAW, SQUARE, S&H, SMOOTH. |
| K2 | RATE | LFO speed. On a pattern page: step length 1/16, 1/16T, 1/32 or 1/8T. On the arpeggiator page: 1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32 of the tempo. |
| K3 | SYNC TO TEMPO |  |
| K4 | RESTART |  |

#### LFO 1 GOES TO

![LFO 1 GOES TO](screens/page_LFO_1_GOES_TO.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | GOES TO | Where this LFO / envelope sends its modulation (OSC A WT POS first). Chooses the destination in the matrix. |
| K2 | AMOUNT | How far the warp mode is pushed. |
| K3 | POLARITY |  |

#### LFO 2

![LFO 2](screens/page_LFO_2.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | SHAPE | LFO shape: SINE, TRIANGLE, SAW, SQUARE, S&H, SMOOTH. |
| K2 | RATE | LFO speed. On a pattern page: step length 1/16, 1/16T, 1/32 or 1/8T. On the arpeggiator page: 1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32 of the tempo. |
| K3 | SYNC TO TEMPO |  |
| K4 | RESTART |  |

#### LFO 2 GOES TO

![LFO 2 GOES TO](screens/page_LFO_2_GOES_TO.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | GOES TO | Where this LFO / envelope sends its modulation (OSC A WT POS first). Chooses the destination in the matrix. |
| K2 | AMOUNT | How far the warp mode is pushed. |
| K3 | POLARITY |  |

#### MOD 1

![MOD 1](screens/page_MOD_1.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | SOURCE | Matrix source (LFO, envelope, velocity, key, macro, accent...). |
| K2 | DEST | Matrix destination parameter. |
| K3 | AMOUNT | How far the warp mode is pushed. |

#### MOD 2

![MOD 2](screens/page_MOD_2.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | SOURCE | Matrix source (LFO, envelope, velocity, key, macro, accent...). |
| K2 | DEST | Matrix destination parameter. |
| K3 | AMOUNT | How far the warp mode is pushed. |

#### MOD 3

![MOD 3](screens/page_MOD_3.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | SOURCE | Matrix source (LFO, envelope, velocity, key, macro, accent...). |
| K2 | DEST | Matrix destination parameter. |
| K3 | AMOUNT | How far the warp mode is pushed. |

#### MOD 4

![MOD 4](screens/page_MOD_4.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | SOURCE | Matrix source (LFO, envelope, velocity, key, macro, accent...). |
| K2 | DEST | Matrix destination parameter. |
| K3 | AMOUNT | How far the warp mode is pushed. |

#### MOD 5

![MOD 5](screens/page_MOD_5.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | SOURCE | Matrix source (LFO, envelope, velocity, key, macro, accent...). |
| K2 | DEST | Matrix destination parameter. |
| K3 | AMOUNT | How far the warp mode is pushed. |

#### MOD 6

![MOD 6](screens/page_MOD_6.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | SOURCE | Matrix source (LFO, envelope, velocity, key, macro, accent...). |
| K2 | DEST | Matrix destination parameter. |
| K3 | AMOUNT | How far the warp mode is pushed. |

#### MOD 7

![MOD 7](screens/page_MOD_7.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | SOURCE | Matrix source (LFO, envelope, velocity, key, macro, accent...). |
| K2 | DEST | Matrix destination parameter. |
| K3 | AMOUNT | How far the warp mode is pushed. |

#### MOD 8

![MOD 8](screens/page_MOD_8.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | SOURCE | Matrix source (LFO, envelope, velocity, key, macro, accent...). |
| K2 | DEST | Matrix destination parameter. |
| K3 | AMOUNT | How far the warp mode is pushed. |

### SEQ button

#### STEPS

![STEPS](screens/page_STEPS.png)

The step grid (see below).

#### PATTERN

![PATTERN](screens/page_PATTERN.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | LENGTH | Pattern length, 1-64 steps. |
| K2 | RATE | LFO speed. On a pattern page: step length 1/16, 1/16T, 1/32 or 1/8T. On the arpeggiator page: 1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32 of the tempo. |
| K3 | SWING | Swing, 50% (straight) to 75%. |
| K4 | DIRECTION | FORWARD, REVERSE, PING-PONG or RANDOM. |

#### GENERATE

![GENERATE](screens/page_GENERATE.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | DENSITY |  |
| K2 | RANGE |  |
| K3 | SPICE |  |
| K4 | ROLL |  |

#### PATTERN LENGTH

![PATTERN LENGTH](screens/page_PATTERN_LENGTH.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | DOUBLE |  |
| K2 | HALVE |  |
| K3 | LOOP BAR |  |

#### REMOVE BARS

![REMOVE BARS](screens/page_REMOVE_BARS.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | FROM BAR |  |
| K2 | HOW MANY |  |
| K3 | REMOVE |  |

#### PATTERN 2

![PATTERN 2](screens/page_PATTERN_2.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | PATTERN | Which of the 16 patterns is edited / plays (changes at the end of the playing pattern). |
| K2 | TRANSPOSE | Transposes the pattern, +-24 semitones. |
| K3 | CLEAR | Turn clockwise to empty the current pattern. |

#### PLAY SETUP

![PLAY SETUP](screens/page_PLAY_SETUP.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | TEMPO | Tempo in BPM (shared with the delay sync). |
| K2 | ACCENT | How much an accented step lifts the velocity. |
| K3 | SLIDE TIME | Glide time of a slide step. |

### SAVE button

#### SAVE

![SAVE](screens/page_SAVE.png)

Press SAVE once to arm (the screen says PRESS SAVE AGAIN), a second time to store.

| Knob | Control | What it does |
|---|---|---|
| K1 | SLOT | User slot U1-U20 to save into. |
| K2 | WHAT | PATCH, PATTERNS, BOTH, or ERASE the slot. Press SAVE twice to do it. |
| K3 | PLACE |  |
| K4 | LETTER |  |

### FX button

#### MASTER FX

![MASTER FX](screens/page_MASTER_FX.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | DISTORT | Distortion type for this source (OFF, DIODE, CLIP, SAT, BFZ, PDIST, FOLD, CRUSH). |
| K2 | DRIVE | Drive into the filter / distortion. |
| K3 | COMPRESS | Compressor amount. |
| K4 | OUTPUT | Effects output level. |

#### SYNTH FX

![SYNTH FX](screens/page_SYNTH_FX.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | DISTORT | Distortion type for this source (OFF, DIODE, CLIP, SAT, BFZ, PDIST, FOLD, CRUSH). |
| K2 | DRIVE | Drive into the filter / distortion. |
| K3 | DELAY SEND | How much of this source goes to the delay. |
| K4 | REVERB SEND | How much of this source goes to the reverb. |

#### SIDECHAIN

![SIDECHAIN](screens/page_SIDECHAIN.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | DUCK |  |
| K2 | RECOVER |  |

#### DRUM FX

![DRUM FX](screens/page_DRUM_FX.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | DISTORT | Distortion type for this source (OFF, DIODE, CLIP, SAT, BFZ, PDIST, FOLD, CRUSH). |
| K2 | DRIVE | Drive into the filter / distortion. |
| K3 | DELAY SEND | How much of this source goes to the delay. |
| K4 | REVERB SEND | How much of this source goes to the reverb. |

#### DELAY

![DELAY](screens/page_DELAY.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | SYNTH SEND | How much of the synth goes to this effect. |
| K2 | TIME | Delay time as a tempo division. |
| K3 | FEEDBACK | Delay repeats. |
| K4 | TEMPO | Tempo in BPM (shared with the delay sync). |

#### DELAY 2

![DELAY 2](screens/page_DELAY_2.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | TONE | Tone of the effect. |
| K2 | RETURN | Level of the effect returned to the mix. |
| K3 | HI-PASS | High-pass on the effect. |
| K4 | TYPE | Filter type: OFF, LP12, LP24, HP12, BP12, NOTCH (on FILTER); distortion type (on DISTORTION); tape / digital delay (on DELAY 2). |

#### TAPE

![TAPE](screens/page_TAPE.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | WEAR | Tape wobble / wear. |
| K2 | PING-PONG | Delay bounces between left and right. |

#### REVERB

![REVERB](screens/page_REVERB.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | SYNTH SEND | How much of the synth goes to this effect. |
| K2 | DECAY | Envelope decay time. |
| K3 | TONE | Tone of the effect. |
| K4 | RETURN | Level of the effect returned to the mix. |

#### REVERB 2

![REVERB 2](screens/page_REVERB_2.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | HI-PASS | High-pass on the effect. |

#### EQ

![EQ](screens/page_EQ.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | LOW | EQ low shelf gain, +-12 dB. |
| K2 | MID | EQ peak gain, +-12 dB. |
| K3 | HIGH | EQ high shelf gain, +-12 dB. |
| K4 | EQ | EQ on / off (it is bypassed while all three gains are 0). |

#### EQ 2

![EQ 2](screens/page_EQ_2.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | LOW FREQ | Low shelf corner, 40-400 Hz. |
| K2 | MID FREQ | Centre of the peak, 200 Hz - 8 kHz. |
| K3 | MID Q | Width of the peak (higher = narrower). |
| K4 | HIGH FREQ | High shelf corner, 2-12 kHz. |

### ARP button

#### ARP

![ARP](screens/page_ARP.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | ARP | Arpeggiator on / off. The ARP button lights while it is on. |
| K2 | MODE | Voice page: POLY, MONO or LEGATO. Arpeggiator page: UP, DOWN, UP-DOWN, DOWN-UP, RANDOM, PLAYED (order you pressed), CHORD. |
| K3 | RATE | LFO speed. On a pattern page: step length 1/16, 1/16T, 1/32 or 1/8T. On the arpeggiator page: 1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32 of the tempo. |
| K4 | OCTAVES | How many octaves the arpeggio climbs (1-4). |

#### ARP 2

![ARP 2](screens/page_ARP_2.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | GATE | Arpeggiator: how long each note sounds, % of the step. |
| K2 | SWING | Swing, 50% (straight) to 75%. |
| K3 | LATCH | Arpeggiator: keeps playing after you let go; the next chord replaces it. |

### GLOBAL button

#### VOICE

![VOICE](screens/page_VOICE.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | MODE | Voice page: POLY, MONO or LEGATO. Arpeggiator page: UP, DOWN, UP-DOWN, DOWN-UP, RANDOM, PLAYED (order you pressed), CHORD. |
| K2 | GLIDE | Portamento time. |
| K3 | BEND RANGE | Pitch bend range, semitones. |
| K4 | TUNE | Master tune, cents. |

#### SCALE

![SCALE](screens/page_SCALE.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | SCALE |  |
| K2 | ROOT |  |
| K3 | HOLD SEQ TO IT |  |

#### MIDI

![MIDI](screens/page_MIDI.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | IN CHANNEL |  |
| K2 | DRUM CHANNEL |  |
| K3 | OUT CHANNEL |  |
| K4 | USB AUDIO |  |

#### SYNC

![SYNC](screens/page_SYNC.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | CLOCK FROM |  |
| K2 | START / STOP |  |

#### PERFORMANCE

![PERFORMANCE](screens/page_PERFORMANCE.png)

#### LEVELS

![LEVELS](screens/page_LEVELS.png)

| Knob | Control | What it does |
|---|---|---|
| K1 | VELOCITY | How much key velocity affects loudness. |
| K2 | MASTER | Overall output level. |
| K3 | CPU MODE | FULL (no limiter, may break up), AUTO (sheds unison lanes when the CPU runs out), SAVE (always lean). |
| K4 | 2ND CORE | ON: the drums render on the FM-1's second processor core (more headroom). OFF: everything on one core. |
