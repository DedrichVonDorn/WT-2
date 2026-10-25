#!/usr/bin/env python3 -I
"""Builds docs/WT-1-controls.md and its pictures from the real screens: run tests/run_tests.sh first (it writes build/ui/*.ppm).
Pages and knob labels are read from firmware/src/app/wt_ui.c, so the manual follows the firmware."""
import re, glob, os, sys
from PIL import Image, ImageDraw, ImageFont
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(root)
src = open('firmware/src/app/wt_ui.c').read()
body = src[src.index('static const wpage_t PAGES[] = {'):src.index('#define NPAGE')]
pages = []
for m in re.finditer(r'\{"([^"]+)", (B_\w+), (K_\w+), \{([^}]*)\}, \{([^}]*)\}\}', body):
    t, btn, kind, p, l = m.groups()
    labs = [x.strip().strip('"') for x in l.split(',')]
    pages.append(dict(title=t, btn=btn[2:], kind=kind, labels=[x for x in labs if x != '0']))
BTN = {'HOME': 'HOME (performance and drums)', 'EDIT': 'EDIT', 'ENV': 'ENV', 'LFO': 'LFO', 'SEL': 'SEL', 'SEQ': 'SEQ', 'FX': 'FX', 'GLO': 'GLOBAL', 'SAVE': 'SAVE', 'ARP': 'ARP'}

DESC = {
 'MACRO 1': 'Free macro: aim it at anything with the matrix (source MACRO 1), or just use it as a performance knob.',
 'WT POS': 'Position in the wavetable: sweeps through the table\'s frames, morphing smoothly between neighbours.',
 'DETUNE': 'Spread of the unison voices (cents, squared curve: fine at the bottom, wide at the top).',
 'UNISON': 'Voices per note in this oscillator (1-5), each tuned and panned apart. More unison = more CPU.',
 'LEVEL': 'Output level of this oscillator (it can be 0 and still modulate the other one with FM / PD).',
 'WARP': 'Warp mode: OFF, BEND (bend the phase), SYNC (hard sync), MIRROR (fold the wave).',
 'AMOUNT': 'How far the warp mode is pushed.',
 'FM FROM B': 'Frequency modulation of this oscillator by oscillator B (linear, through-zero).',
 'FM FROM A': 'Frequency modulation of this oscillator by oscillator A.',
 'PD FROM B': 'Phase distortion of this oscillator driven by oscillator B.',
 'PD FROM A': 'Phase distortion of this oscillator driven by oscillator A.',
 'TABLE': 'Which wavetable this oscillator reads (BASIC SHP, FOLD-SINE, ODD-EVEN, or what you loaded from the editor).',
 'MORPH TO': 'A second table to cross-fade towards (table-to-table morph).',
 'MORPH': 'How far the cross-fade towards MORPH TO has gone.',
 'PHASE': 'Start phase of the oscillator on every note (A only).',
 'OSC B': 'Switches oscillator B on or off.',
 'OCTAVE': 'Octave shift.', 'SEMITONE': 'Semitone shift.', 'FINE': 'Fine tune, cents.', 'PAN': 'Stereo position.',
 'ON': 'Switches this section on or off.', 'WAVE': 'Sub oscillator wave: SINE, TRIANGLE, SQUARE, PULSE.', 'PULSE W': 'Pulse width (PULSE wave).',
 'COARSE': 'Sub tuning in semitones.', 'COLOUR': 'Noise colour: WHITE, PINK, BROWN, GEIGER, OFF.', 'STEREO': 'Noise stereo width.',
 'FILTER': 'Noise high/low-pass tilt (on NOISE 2) or the filter section.', 'SAMPLE': 'The looping sample layered with the noise (CRACKLE, AIR, RUMBLE, or your own).',
 'SMP LEVEL': 'Level of that sample.',
 'TYPE': 'Filter type: OFF, LP12, LP24, HP12, BP12, NOTCH (on FILTER); distortion type (on DISTORTION); tape / digital delay (on DELAY 2).',
 'CUTOFF': 'Filter cutoff frequency.', 'RESONANCE': 'Filter resonance.', 'DRIVE': 'Drive into the filter / distortion.',
 'KEY TRACK': 'How much the cutoff follows the key played.', 'MIX': 'Dry / filtered mix of the filter.',
 'ATTACK': 'Envelope attack time.', 'DECAY': 'Envelope decay time.', 'SUSTAIN': 'Envelope sustain level.', 'RELEASE': 'Envelope release time.',
 'DELAY': 'Time before the envelope starts (AMP ENV 2) or the delay effect.', 'HOLD': 'Time the envelope holds at full level before decaying.',
 'SHAPE': 'LFO shape: SINE, TRIANGLE, SAW, SQUARE, S&H, SMOOTH.', 'RATE': 'LFO speed. On a pattern page: step length 1/16, 1/16T, 1/32 or 1/8T. On the arpeggiator page: 1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32 of the tempo.',
 'SOURCE': 'Matrix source (LFO, envelope, velocity, key, macro, accent...).', 'DEST': 'Matrix destination parameter.',
 'LENGTH': 'Pattern length, 1-64 steps.', 'SWING': 'Swing, 50% (straight) to 75%.', 'DIRECTION': 'FORWARD, REVERSE, PING-PONG or RANDOM.',
 'PATTERN': 'Which of the 16 patterns is edited / plays (changes at the end of the playing pattern).', 'TRANSPOSE': 'Transposes the pattern, +-24 semitones.',
 'CLEAR': 'Turn clockwise to empty the current pattern.', 'TEMPO': 'Tempo in BPM (shared with the delay sync).',
 'ACCENT': 'How much an accented step lifts the velocity.', 'SLIDE TIME': 'Glide time of a slide step.',
 'SLOT': 'User slot U1-U20 to save into.', 'WHAT': 'PATCH, PATTERNS, BOTH, or ERASE the slot. Press SAVE twice to do it.',
 'COMPRESS': 'Compressor amount.', 'OUTPUT': 'Effects output level.', 'SEND': 'How much of the sound goes to this effect.',
 'TIME': 'Delay time as a tempo division.', 'FEEDBACK': 'Delay repeats.', 'TONE': 'Tone of the effect.', 'RETURN': 'Level of the effect returned to the mix.',
 'HI-PASS': 'High-pass on the effect.', 'WEAR': 'Tape wobble / wear.', 'PING-PONG': 'Delay bounces between left and right.',
 'DECAY ': '', 'MODE': 'Voice page: POLY, MONO or LEGATO. Arpeggiator page: UP, DOWN, UP-DOWN, DOWN-UP, RANDOM, PLAYED (order you pressed), CHORD.', 'GLIDE': 'Portamento time.', 'BEND RANGE': 'Pitch bend range, semitones.', 'TUNE': 'Master tune, cents.',
 'VELOCITY': 'How much key velocity affects loudness.', 'MASTER': 'Overall output level.',
 'CPU MODE': 'FULL (no limiter, may break up), AUTO (sheds unison lanes when the CPU runs out), SAVE (always lean).',
 'ARP': 'Arpeggiator on / off. The ARP button lights while it is on.', 'OCTAVES': 'How many octaves the arpeggio climbs (1-4).',
 'GATE': 'Arpeggiator: how long each note sounds, % of the step.', 'LATCH': 'Arpeggiator: keeps playing after you let go; the next chord replaces it.',
 'LOW': 'EQ low shelf gain, +-12 dB.', 'MID': 'EQ peak gain, +-12 dB.', 'HIGH': 'EQ high shelf gain, +-12 dB.', 'EQ': 'EQ on / off (it is bypassed while all three gains are 0).',
 'LOW FREQ': 'Low shelf corner, 40-400 Hz.', 'MID FREQ': 'Centre of the peak, 200 Hz - 8 kHz.', 'MID Q': 'Width of the peak (higher = narrower).', 'HIGH FREQ': 'High shelf corner, 2-12 kHz.',
 'KIT': 'The drum machine: 909 or 808.', 'WITH PLAY': 'ON: the drum sequencer starts and stops with PLAY. OFF: only the synth sequencer follows PLAY.',
 '2ND CORE': 'ON: the drums render on the FM-1\'s second processor core (more headroom). OFF: everything on one core.',
 'GOES TO': 'Where this LFO / envelope sends its modulation (OSC A WT POS first). Chooses the destination in the matrix.', 'DISTORT': 'Distortion type for this source (OFF, DIODE, CLIP, SAT, BFZ, PDIST, FOLD, CRUSH).', 'SYNTH SEND': 'How much of the synth goes to this effect.', 'DELAY SEND': 'How much of this source goes to the delay.', 'REVERB SEND': 'How much of this source goes to the reverb.',
 'MACRO 2': 'Free macro 2.', 'MACRO 3': 'Free macro 3.', 'MACRO 4': 'Free macro 4.',
}
PAGE_NOTE = {
 'MIXER': 'Thirteen faders: the synth (SY), the drum machine as a whole (DR), then the 11 drum tracks. K1 picks the channel (or hit a drum pad with a black key), K2 sets its level, K3 pans a drum track, **K4 turns it to MUTE (one click clockwise) and then SOLO (two clicks); anticlockwise goes back to normal**. A drum track\'s level is its own LEVEL pot, so it also appears on the SOUND pages and is saved with the kit.',
 'DRUMS': 'The drum grid: 11 tracks x 16 steps (see Drums below).', 'SOUND 1': 'K1 picks the drum track; K2-K4 are its first three pots (names and ranges come from the 909 / 808 engine).', 'SOUND 2': 'K1 track; K2-K4 its pots 4-6.', 'SOUND 3': 'K1 track; K2-K4 its pots 7-9.', 'SOUND 4': 'K1 track; K2-K3 its last pots.',
 'PERFORM': 'Four free macros.', 'STEPS': 'The step grid (see below).', 'SAVE': 'Press SAVE once to arm (the screen says PRESS SAVE AGAIN), a second time to store.',
}
def shot(name):
    f = sorted(glob.glob('build/ui/*_page_%s.ppm' % name.replace(' ', '_')))
    return f[0] if f else None
def png(ppm, out, scale=2):
    im = Image.open(ppm).convert('RGB')
    im = im.resize((im.width * scale, im.height * scale), Image.NEAREST)
    im.save(out)
os.makedirs('docs/screens', exist_ok=True)
for pg in pages:
    f = shot(pg['title'])
    if f: png(f, 'docs/screens/page_%s.png' % pg['title'].replace(' ', '_'))
extra = {'steps_held': 'A step held: its values, and the hints for the buttons that edit it', 'steps_playing': 'Playing: the playhead is blue',
         'steps_rec': 'REC armed, stopped: keys write steps one by one', 'mod_mode_before': 'SEL on: pick the modulation source with ALGORITHM',
         'mod_mode_after': 'SEL held and K1 turned: LFO 2 now moves WT POS (blue)', 'osc_a_modulated': 'The waveform and the dial follow an LFO live',
         'save_armed': 'SAVE page after the first press', 'save_done': 'After the second press', 'pattern2_cleared': 'PATTERN 2', 'page_arp_demo': 'ARP', 'page_eq_demo': 'EQ'}
for k in extra:
    f = sorted(glob.glob('build/ui/*_%s.ppm' % k))
    if f: png(f[0], 'docs/screens/%s.png' % k)

# the panel map
W, H = 1000, 560
im = Image.new('RGB', (W, H), (24, 24, 30)); d = ImageDraw.Draw(im)
def font(sz):
    for p in ('/System/Library/Fonts/Helvetica.ttc', '/System/Library/Fonts/Supplemental/Arial.ttf'):
        if os.path.exists(p): return ImageFont.truetype(p, sz)
    return ImageFont.load_default()
F, FS, FB = font(15), font(12), font(20)
d.text((20, 12), 'WT-1 on the M-Vave FM-1: controls (schematic, not to scale)', font=FB, fill=(240, 240, 240))
d.rectangle((380, 50, 620, 290), outline=(120, 120, 130), width=3); d.text((455, 160), 'SCREEN 240 x 240', font=F, fill=(160, 160, 170))
def knob(x, y, name, sub):
    d.ellipse((x - 26, y - 26, x + 26, y + 26), outline=(255, 190, 70), width=3); d.line((x, y, x + 12, y - 14), fill=(255, 190, 70), width=3)
    d.text((x - 40, y + 32), name, font=F, fill=(240, 240, 240)); d.text((x - 55, y + 52), sub, font=FS, fill=(150, 150, 160))
knob(140, 90, 'SELECT', 'steps through ALL pages'); knob(140, 210, 'ALGORITHM', 'patch  /  SEL held: mod source')
knob(860, 90, 'PRESETS', 'wavetable of the osc shown'); knob(860, 210, 'MASTER', 'output level')
for i in range(4): knob(300 + i * 130, 335, 'K%d' % (i + 1), 'the 4 dials on screen')
btns = [('FX', 'effects pages'), ('SEL', 'modulation assign mode'), ('ENV', 'envelopes'), ('LFO', 'LFOs + MOD 1-8'), ('EDIT', 'oscillators, filter'),
        ('GLOBAL', 'voice, levels'), ('HOME', 'performance macros'), ('SAVE', 'save / load'), ('ARP', 'arpeggiator'), ('SEQ', 'step sequencer'),
        ('PLAY', 'start / stop'), ('REC', 'record keys'), ('OCT -', 'octave / grid page'), ('OCT +', 'octave / grid page')]
for i, (n, s) in enumerate(btns):
    x = 30 + (i % 7) * 138; y = 436 + (i // 7) * 56
    d.rounded_rectangle((x, y, x + 118, y + 34), 8, outline=(110, 190, 255), width=2)
    d.text((x + 10, y + 3), n, font=F, fill=(255, 255, 255)); d.text((x + 10, y + 20), s[:26], font=FS, fill=(150, 150, 160))
d.text((30, 412), 'BUTTONS: press once = its first page, press again = next page.', font=FS, fill=(200, 200, 210))
im.save('docs/panel.png')

L = []
w = L.append
w('# WT-1 controls\n')
w('A Serum-style wavetable synth for the M-Vave FM-1. This page is generated from the firmware\'s own page table (`tools/make_manual.py`) and the screens are the real ones, drawn by the same code that runs on the device.\n')
w('![panel](panel.png)\n')
w('## Quick jump: hold a button, press a white key\n')
w('Hold a page button and the white keys light: each one is a shortcut to a page of that button, and the screen lists them. Let go of the button and the keys play again.\n')
w('| Hold | Key 1 | 2 | 3 | 4 | 5 | 6 | 7 |\n|---|---|---|---|---|---|---|---|\n| **EDIT** | OSC A | OSC B | **FILTER** | SUB | NOISE | | |\n| **FX** | MASTER FX | SYNTH FX | DRUM FX | SIDECHAIN | DELAY | REVERB | EQ |\n| **ENV** | AMP ENV | ENV 2 | ENV 3 | ENV 2 GOES TO | | | |\n| **LFO** | LFO 1 | LFO 2 | MOD 1 | | | | |\n| **HOME** | PERFORM | MIXER | DRUMS | DRUM KIT | SOUND 1 | DRUM GENERATE | DRUM LENGTH |\n| **SEQ** | STEPS | PATTERN | PATTERN LENGTH | REMOVE BARS | GENERATE | PLAY SETUP | |\n| **GLOBAL** | VOICE | LEVELS | SCALE | MIDI | SYNC | PERFORMANCE | |\n')
w('Pressing EDIT five times also gets to the FILTER (it comes right after OSC A\'s four pages).\n')
w('## How the controls work\n')
w('- **Four dials (K1-K4)** edit what the screen shows. An amber arc is the value; a **blue ring** outside it is how far modulation can move it, and a bright blue dot follows the modulated value live.')
w('- **Buttons have pages:** press a button for its first page, press it again to flip to its next page. **SELECT** steps through every page in order.')
w('- **ALGORITHM** loads the next / previous patch (the 11 factory patches, then your saved ones). **PRESETS** switches the wavetable of the oscillator shown (A, or B on the OSC B pages).')
w('- **Keyboard** plays the synth. **OCT -/+** shift the octave (on the STEPS page they page the step grid).')
w('- **ARP** turns the keys into an arpeggio (pages on the ARP button).')
w('- **PLAY** starts / stops the sequencer; **REC** turns the keys into a step recorder.')
w('- The header shows the page, its number, the loaded patch, and `CPU` (with LIMIT / SAVE when the CPU governor is working).\n')
w('## Assigning modulation (LFOs, envelopes, velocity ... to a knob)\n')
w('1. **Tap SEL** (it stays on, the SEL light stays lit), or hold it. The screen shows `MOD` and the current source.')
w('2. Turn **ALGORITHM** to pick the source: LFO 1, LFO 2, ENV 2, ENV 3, velocity, key, macros, accent ...')
w('3. **Turn the knob of the parameter** you want to modulate (on any page). Clockwise = positive, anticlockwise = negative. The dial turns blue and shows the amount.')
w('4. Tap **SEL again** to end the mode (if you held it instead, just let go). The blue ring shows the range and the blue dot moves live.\n')
w('![before](screens/mod_mode_before.png) ![after](screens/mod_mode_after.png) ![live](screens/osc_a_modulated.png)\n')
w('Destinations: both oscillators\' WT POS, WARP, DETUNE, LEVEL, PAN, pitch (SEMITONE), FM and MORPH; filter CUTOFF, RESONANCE and DRIVE; sub PULSE W. The pages MOD 1-8 (press the LFO button 3+ times) list the 8 matrix slots with source, destination and amount; their knobs edit the slots directly, also in the assign mode.\n')
w('## Effects: global or per source\n')
w('- **FX button pages:** MASTER FX (distortion on everything, **compressor**, output), SYNTH FX and DRUM FX (each source has its own distortion type and drive, and its own delay and reverb send), then DELAY, REVERB and EQ. Compress globally; send, distort or leave dry per source. For a global delay or reverb, set both sources\' sends the same.')
w('- On the DELAY and REVERB pages K1 is the synth\'s send; the drums\' send is on DRUM FX (it scales the per-sound sends of the drum engines, so a track keeps its own REV / DLY pots).\n')
w('## Modulating with LFOs and envelopes (the easy way)\n')
w('Open **LFO 1** or **LFO 2** (LFO button): K3 **GOES TO** picks the destination (the first one after NONE is OSC A WT POS), K4 **AMOUNT** sets how much (plus or minus). The ENV button has **ENV 2 GOES TO** and **ENV 3 GOES TO** pages the same way. These use the first free matrix slot; the full list stays on MOD 1-8, and hold-SEL assigning still works. LFO shapes: SINE, TRIANGLE, SAW UP, SQUARE, S&H, SMOOTH, SAW DOWN. **Tempo sync:** on the LFO 1 / LFO 2 pages K3 **SYNC TO TEMPO** makes the LFO run in note values of the tempo instead of the RATE knob: 4 BARS, 2 BARS, 1 BAR, 1/2 (also dotted), 1/4 (dotted, triplet), 1/8 (dotted, triplet), 1/16 (dotted, triplet), 1/32. FREE uses RATE. A synced LFO follows PLAY SETUP tempo, or the external MIDI clock, and its cycle restarts with the sequencer Start. The goes-to and amount are on the **LFO 1 GOES TO** / **LFO 2 GOES TO** pages.\n')
w('## Saving\n')
w('Press **SAVE**: K1 picks the slot U1-U20, K2 what to do (PATCH / PATTERNS / BOTH / ERASE). Press **SAVE again** to confirm. Saved patches appear after the factory ones when you turn ALGORITHM. Patterns (all 16) are loaded again at power-on.\n')
w('![armed](screens/save_armed.png) ![done](screens/save_done.png)\n')
w('## Arpeggiator (ARP) and EQ (FX button)\n')
w('Press **ARP**, turn K1 to ON, hold a chord: the notes play one at a time in time with the tempo (set on PLAY SETUP). Pages: ARP (on, mode, rate, octaves) and ARP 2 (gate, swing, latch). With ARP on, the keys feed the arpeggiator; the step sequencer is unaffected. The EQ pages follow the reverb pages on the FX button.\n')
w('![arp](screens/page_arp_demo.png) ![eq](screens/page_eq_demo.png)\n')
w('## Pattern length: double, halve, loop a bar, remove bars (up to 4 bars = 64 steps)\n')
w('A bar is 16 steps and a pattern is at most 4 bars (64 steps), for the synth sequencer and for the drums. On **SEQ > PATTERN LENGTH** (synth) or **HOME > DRUM LENGTH** (drums):\n')
w('- **K1 DOUBLE:** turn clockwise to double the length (1 bar to 2, 2 to 4) **and copy the notes** into the new half, so the pattern repeats across the longer length. At 64 steps it says it is already the most.')
w('- **K2 HALVE:** turn clockwise to cut the pattern in half and **keep the first half**, anticlockwise to keep the **second half** (it moves to the start).')
w('- **K3 LOOP BAR:** play just one bar of the pattern over and over (OFF, or BAR 1 to 4), for example to isolate bar 3 of a 4 bar loop. Nothing is deleted: the other bars wait, greyed out on the grid, and OFF plays everything again. The grid shows LOOPING BAR n. (Doubling, halving or removing bars switches the loop off.)\n')
w('On **SEQ > REMOVE BARS** (or **HOME > DRUM REMOVE BARS**): **K1 FROM BAR** (1-4), **K2 HOW MANY** (1-3), then turn **K3 REMOVE** clockwise: those bars are taken out and what follows moves up, so \"start at bar 1 and remove 2 bars\" of a 4 bar pattern leaves bars 3 and 4 as a 2 bar pattern. It will not remove everything. There is no undo, so SAVE first if you want the old version.\n')
w('![length](screens/page_PATTERN_LENGTH.png) ![remove](screens/remove_bars.png) ![loop](screens/steps_loop_bar3.png)\n')
w('The web editor has the same: Double, Halve (keep 1st / keep 2nd), Loop (all, bar 1-4) and Remove (from bar, count) under the step grids of the Sequencer and the Drums panels.\n')
w('## Sync: slaving the sequencers to a MIDI clock (GLOBAL, SYNC page)\n')
w('**K1 CLOCK FROM**: **INTERNAL** (its own tempo, PLAY SETUP), **MIDI IN** (the 3.5 mm TRS jack) or **USB** (the USB-C port). Choose the port Ableton\'s clock arrives on; a clock on the other port is ignored. **K2 START / STOP**: ON means Start, Continue and Stop from the clock start and stop the synth sequencer and the drums (Start begins at step 1 on the first tick, Continue picks up where it stopped); OFF means only the clock\'s tempo is used and PLAY / STOP stay yours. The drum and synth sequencers and the arpeggiator all run on the clock, and the delay time follows its tempo. The SYNC page shows **WAITING FOR CLOCK** until ticks arrive, then **LOCKED** with the measured BPM. In Ableton, switch on Sync for the FM-1\'s MIDI port (Settings, Link / Tempo / MIDI, the port\'s Sync), and play. With a clock chosen the sequencers move only when ticks arrive, so PLAY alone will not run them; set INTERNAL to play without Ableton. The setting is stored with SAVE, WHAT = DRUMS+SETUP.\n')
w('## Mute and solo\n')
w('On the **MIXER** page turn **K4** clockwise once: MUTE (an M above the fader, the fader dims); again: SOLO (an S). Anticlockwise returns to normal. This works on the synth (SY), on the drum machine as a whole (DR) and on each drum track, and the drum grid shows a muted track dim and a soloed one green. A solo silences everything that is not soloed: solo the synth and the drums stop; solo a drum track and you hear only that track; solo DR and every drum track plays without the synth. A muted drum track does not sound but the bass-drum sidechain still ducks for a muted kick. The mute / solo state is not changed by loading a patch.\n')
w('## MIDI and USB audio (GLOBAL, MIDI page)\n')
w('**K1 IN CHANNEL**: the channel the synth listens to over USB MIDI (ALL, or 1-16). **K2 DRUM CHANNEL**: the channel that plays the drums (OFF, or 1-16; default 10): General MIDI drum notes hit the tracks of the current kit (36 kick, 38 and 40 snare, 41 / 43 low tom, 45 / 47 mid tom, 48 / 50 high tom, 37 rim, 39 clap, 42 and 44 closed hat, 46 open hat, 49 / 52 / 55 / 57 crash (909) or cymbal (808), 51 / 53 / 59 ride (909) or cymbal (808), 56 cowbell (808)). A drum channel that is also the synth\'s channel goes to the drums. **K3 OUT CHANNEL**: notes you play, and the sequencer and arpeggiator notes, are sent out over USB MIDI on this channel (OFF, or 1-16); notes that came in are not echoed. **K4 USB AUDIO**: ON sends the stereo mix to the computer as USB audio; OFF stops it. The settings stay when you change patches; SAVE with WHAT = DRUMS+SETUP (or ALL) keeps them across power-off.\n')
w('## Sidechain\n')
w('FX button, **SIDECHAIN** page: **K1 DUCK** is how far the bass drum pushes the synth down (the synth\'s reverb and delay sends duck with it), **K2 RECOVER** how long it takes to come back. Any bass drum hit triggers it: the drum sequencer, the pad, or the muted kick (mute the kick to hear only the pump). Off at 0.\n')
w('## Scale mode (GLOBAL, SCALE page)\n')
w('Pick a **SCALE** (MAJOR, MINOR, DORIAN, PHRYGIAN, LYDIAN, MIXOLYDIAN, LOCRIAN, HARM MINOR, MEL MINOR, MAJ PENT, MIN PENT, BLUES, WHOLE TONE, PHRYG DOM, IN) and a **ROOT**. While it is on: the keys and USB MIDI play the nearest note of the scale; a held step\'s pitch (K1 steps through the scale\'s notes, a pressed key snaps to it); the random generator uses it. **K3 HOLD SEQ TO IT** also holds the sequencer\'s playback to the scale, so the pattern TRANSPOSE stays in key. The scale and root show in the header.\n')
w('## Random patterns\n')
w('**SEQ → GENERATE**: K1 DENSITY (how many steps have notes), K2 RANGE (octaves), K3 SPICE (accents, slides, long notes, chance); turn **K4 ROLL** for a new random pattern in the current scale (minor pentatonic when the scale is off) on the current pattern. **HOME → DRUM GENERATE**: K1 STYLE (FOUR FLOOR, BREAK, RANDOM), K2 EXTRAS (ghost notes, toms, rim / clap), turn K3 ROLL. Roll again until you like it; undo is not available, so SAVE first if you want to keep what you had.\n')
w('## Mixer (HOME button, second page)\n')
w('One screen with a fader for the synth, the drums as a whole and each drum track: K1 channel, K2 level, K3 pan (drum tracks), K4 mute / solo. The faders\' lengths show the levels; a muted track is dim and a track flashes when it plays.\n')
w('![mixer](screens/page_MIXER.png)\n')
w('## Drums (HOME button: 909 and 808)\n')
w('The drums are X0X\'s TR-909 and TR-808 engines. Press **HOME** until you reach DRUMS. Eleven tracks (909: BD SD LT MT HT RS CP CH OH CR RD; 808: BD SD LT MT HT RS CP CB CY OH CH).\n')
w('- **Black keys are the pads:** each hits its track and selects it. **White keys are steps** of the selected track (16 per page; OCT -/+ page to steps 17-32). Tap a step to switch it on or off; hold a step and turn **K2** for velocity, press **ENV** for accent, **SAVE** to clear it.')
w('- **PLAY** starts the drums with the synth sequencer (the DRUM KIT page can make them independent). **REC** on the DRUMS page: hit the pads while it plays to write them into the pattern.')
w('- **DRUM KIT** page: kit, level, whether the drums follow PLAY, which of the 8 drum patterns plays. **DRUM PATTERN**: length (up to 32), rate, swing, clear. **SOUND 1-4**: every pot of the selected track (K1 chooses the track).')
w('- On the LEVELS page (GLOBAL) **K4 2ND CORE** puts the drums on the second processor core. SAVE with WHAT = DRUMS (or ALL) stores the 8 drum patterns and both kits\' sounds; they load at power-on.\n')
w('![drums](screens/page_DRUMS.png) ![kit](screens/page_DRUM_KIT.png) ![sound](screens/page_SOUND_1.png)\n')
w('## Wavetables: choosing one\n')
w('- Turn **PRESETS** to change the wavetable of the oscillator you are looking at (OSC B pages change B, everything else changes A). A box shows the table name for a moment. The three tables: **BASIC SHP**, **FOLD-SINE**, **ODD-EVEN**.')
w('- Or open the **A TABLE / B TABLE** pages (EDIT button): K1 TABLE picks the table, K2 MORPH TO a second table to cross-fade towards, K3 MORPH how far.')
w('- WT POS snaps to each stored frame as the knob passes it, so the clean SAW, SQUARE and so on are easy to land on; turn faster to pass through.')
w('- **BASIC SHP** (Serum\'s order): triangle, saw, square, sine, then the pulse width narrowing (37, 25, 17, 10, 5 %). The shape at the current WT POS is named beside the table name.\n')
w('## The step sequencer (SEQ)\n')
w('On the **STEPS** page the 16 white keys are 16 steps and the black keys pick one of 11 patterns:\n')
w('- **Tap** an empty step: it switches on with the last note played. Tap a step that has a note: on / off.')
w('- **A key is lit when its step has a note**; the step that is playing dims, and the black key of the current pattern glows dim.')
w('- **Hold a step and press any other key: that key\'s pitch becomes the step\'s note** (it sounds, so you can press several to find the one you want; OCT -/+ while holding shifts by an octave).')
w('- **Hold a step and use the knobs: K1 pitch, K2 velocity, K3 gate, K4 length.** K4 sets how many steps the note lasts (1-16; clockwise longer). The note keeps ringing for that long whatever the steps after it hold: steps under a long note can have notes of their own, and in POLY mode they play on top without cutting it off. A bar along the bottom of the cells shows the length, and the keys of the steps it rings over light dim. K3 sets how much of the note\'s last step it sounds. **Hold ARP and turn K3** for the chance the step plays (%).')
w('- Typing a melody in order: press **REC** (stopped) and play the notes: each key goes into the next step, and **how long you hold the key is the note\'s length** (measured in step lengths at the current tempo; the next note goes after it). Press **REC** while the sequencer plays and the notes go onto the nearest step as you play them; the steps that pass while you hold a key become its length.')
w('- **Double-tap PLAY** (two presses within half a second): panic. The sequencers and arpeggiator stop and every voice is cut at once. Keys let go on any page always release their notes.')
w('- While a step is held: **ENV** accent, **LFO** slide (glide into the next step), **SAVE** clear the note and its extra steps, **OCT -/+** pitch down / up an octave.')
w('- Not holding anything: **OCT -/+** page through steps 17-64 of a longer pattern. Step cells show the note, a velocity bar, an accent bar on top, a slide line, a tie mark and a blue dot when chance < 100%. The blue outline is the playhead.')
w('- **REC**: stopped, each key played writes the next step; playing, the key writes the nearest step.\n')
w('![held](screens/steps_held.png) ![playing](screens/steps_playing.png) ![rec](screens/steps_rec.png)\n')
w('## Every page\n')
cur = None
for pg in pages:
    if pg['btn'] != cur:
        cur = pg['btn']
        w('### %s button\n' % BTN.get(cur, cur))
    w('#### %s\n' % pg['title'])
    f = 'screens/page_%s.png' % pg['title'].replace(' ', '_')
    if os.path.exists('docs/' + f): w('![%s](%s)\n' % (pg['title'], f))
    if pg['title'] in PAGE_NOTE: w(PAGE_NOTE[pg['title']] + '\n')
    if pg['kind'] in ('K_DSOUND',) and False: pass
    if pg['kind'] in ('K_OSC_A', 'K_OSC_B'): w('The waveform shown is this oscillator\'s own table at its WT POS (it moves with modulation).\n')
    if pg['labels']:
        w('| Knob | Control | What it does |\n|---|---|---|')
        for i, lab in enumerate(pg['labels']):
            w('| K%d | %s | %s |' % (i + 1, lab, DESC.get(lab, '')))
        w('')
open('docs/WT-1-controls.md', 'w').write('\n'.join(L))
print('pages', len(pages), 'written docs/WT-1-controls.md')
