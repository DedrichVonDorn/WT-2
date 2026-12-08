# WT-2 rc18: CPU work on the synth core (card #1415, "problems with sustained chords")

Base: rc17 `83a79e5`. Branch: `claude/wt2j-cpu`, six commits: one new file in `tests/`, four changes to `core/`, this file.
Every sample the core renders is the same as rc17's. Nothing here was run on an FM-1.

Short version: on the Mac, built the way the device builds the core, a held pad chord (6 notes, 2 oscillators with 5 + 3 unison,
filter, reverb + tape delay + chorus) costs **half** of what it did (650 to 322 ns per output frame); across the 51 bench scenes
the sum is 58 % of rc17's. On top of that, rc17 made about 435,000 64-bit divides a second in such a chord (library calls
on a 32-bit core, invisible on a Mac); rc18 makes none while the filter holds still.

## 1. What a held chord was spending its time on

Measured with `tests/cpu_bench.c` (new) and a sampling profiler on the device-path build, and read off a 32-bit build of the
core (section 4):

1. **The voice's sample loop took every decision again for every lane of every sample.** `voice_render` was one loop over
   the 16 samples of a control block; inside it, for each oscillator and each unison lane, it read the lane's phase, increment,
   table pointers, shift and gains from the voice, and tested FM, PD, warp mode, cubic / linear, two frames, table morph.
   None of that changes inside a block. About 85 instructions per lane and sample on the ARM stand-in, of which about 35 are
   the actual cubic read and mix.
2. **Three envelope ticks per sample**, each a call through a switch, plus (WT-2) a copy of the six amp-envelope parameters
   per sample. ENV 2 and ENV 3 are only read once per block.
3. **The control block (`voice_block`) was full of 64-bit divides**: 22 written per voice and block for the pad patch (two per
   unison lane for its gain, the frame position of each oscillator, the velocity gain, the sub's pulse width and scale even
   with SUB off, the filter coefficient), and two 64-bit square roots. Even Apple's clang 21 turns 21 of them into calls of
   the 64-bit divide routine (section 4): 6 voices x 2756 blocks a second x 21 = about 347,000 calls a second.
4. **The chain after the voices had 64-bit divides per sample**, on the core that also runs the effects: the chorus's sweep
   (two a sample: calls even with Apple's clang 21, 88,200 a second), HYPER's mix (two), SYN_LEVEL (two when it is not 1000);
   and, written as 64-bit divides that a modern compiler narrows by itself but JieLi's clang 4.0.1 may not: the chorus's mix
   (two), the 1/sqrt(voices) ramp (one, also while the chord just holds) and the gain rider (one on every sample over
   -2 dBFS: a loud chord, nearly all of them).
5. **The device's `memset` is a byte loop** (`firmware/src/libc.c`): 180 bytes per voice and block and 128 per block were
   cleared with it.

Items 3 to 5 cost nothing measurable on a Mac (a 64-bit divide is one fast instruction there), so the host numbers below do
not show them. On a 32-bit core every 64-bit divide that is not narrowed is a call into the compiler's runtime (`__divdi3`
or JieLi's equivalent). I do not know that routine's cost on pi32v2; if it is 150 to 400 cycles, the 435,000 certain calls a
second of the pad chord with chorus are 65 to 175 million cycles a second, a fifth to a half of one 360 MHz core (and up to
570,000 calls if the old compiler narrows nothing). That is an estimate, not a measurement.

## 2. What changed (one commit each, in this order)

All of it is "the same arithmetic, less often" or "the same numbers from narrower arithmetic". Each change is marked
`rc18 (card #1415)` in the source with the range argument at the line.

**a. `tests/cpu_bench.c`** (no core change). The bench, the rc17 hashes of its scenes, the fuzz and the arithmetic proof
(section 5).

**b. The control block without 64-bit divides** (`voice_block`, `filter2_prep`).
- Unison lane gains, velocity gain, frame position, FM headroom, the sub's pulse width and scale, the noise filter step: 32-bit
  arithmetic that gives the same numbers. Where the 32-bit form needs a range (for example "the gain is 0..32768"), the code
  tests it and takes the old 64-bit line otherwise, so it is exact for any input, not only for sane ones.
- The unison norm uses a 32-bit square root (the same algorithm as `wt_isqrt`).
- SUB off and NOISE off skip their set-up (it was computed and never read).
- Filter 1 and Filter 2 keep their coefficients while the cutoff step and the resonance are the same as last block
  (`wt_voice_t.fkey`, `wt_filter2_t.key`). The coefficients are a function of those two alone. A moving cutoff still pays
  one 64-bit divide per voice and block, as before.
- The matrix and the pan gains without 64-bit multiplies; word loops instead of `memset`.

**c. The voice renders a control block at a time** (`voice_render`, new `osc_block`, `osc_warp_block`, `osc_fm_block`,
`filt_block`, `svf_lp_block`, `env_skip`).
- Each stage runs over the block's 16 samples into small buses on the stack (direct, into Filter 1, into Filter 2).
- A unison lane is one loop of 16 samples with everything it needs in registers. The loop is chosen once per oscillator:
  cubic or linear, one frame or two. Warp and table morph compute the block's warped phases first, in the warp mode's own
  loop, then read. About 38 instructions per lane and sample on the stand-in (cubic, one frame), 23 linear.
- The amp envelope is ticked per sample only while it moves; in SUSTAIN one tick gives the block's level. ENV 2 / ENV 3
  are stepped 16 ticks after the block's samples, and not at all when held or finished.
- A filter runs one channel at a time with its coefficients and state in registers. Low-pass (12 / 24 dB) has its own loop
  without the band-pass product; MIX at 100 % skips the dry copy and the mix multiply. Filter 2 is not entered when it is
  off and nothing is routed to it.
- FM / PD (an oscillator needs the other's previous sample) keeps rc17's sample loop, moved to `osc_fm_block`.
- Soft clip (twice per voice and sample in a chord), pink and geiger noise, the sub's sine and triangle: 32-bit arithmetic,
  same numbers. Warp: the part that depends only on mode and amount (`warp_k`) is computed once per block instead of per
  lane and sample; BEND, ASYM, QUANTIZE and PWM in 32 bits (BEND and ASYM were written as three 64 x 64-bit multiplies,
  PWM as a 64-bit divide; a modern compiler narrows the PWM divide by itself, whether JieLi's clang 4 does I cannot see).
- Why it is still the same output: every sample's arithmetic is rc17's, and everything that carries state from one sample to
  the next keeps its own order (a lane's phase, the noise's random numbers, each filter channel, each envelope, the sample
  layer's position). Only sums of integers are taken in a different order. The noise is the only stage that draws from the
  synth's random generator, and it still draws once per call in sample order (the generator is deliberately not held in a
  local: on the device two cores share it).

**d. The chain after the voices without 64-bit divides** (`render_chunk`, `wt2_q15_ramp`, `wt2_ride`, `wt_seq_block`).
Chorus sweep and mix, HYPER mix, the voices ramp (no ramp at all while g0 = g1; unity skips the multiply), the rider's
divide, SYN_LEVEL, the master gain, the sequencer's playhead phase: 32-bit, same numbers, old line kept for out-of-range
values. Word loops for the accumulators. The metronome function is called only while a click is sounding.

**e. A held note keeps its lane increments and lane gains** (`voice_block`). The increments are a function of (pitch, detune
spread, lane count), the gains of (blend, level, pan, spread, lane count). The voice already stores both; it now also stores
what they were made from, and a block that asks for the same again skips 5 pitch look-ups, the norm, 10 divides and 5 pan
computations per oscillator. The table level and frame pointers are still redone every block, because a wavetable can be
rebuilt under the same pointer. Vibrato or a pitch bend simply misses the key and pays what it paid before.

RAM: `wt_voice_t` grows 40 bytes (filter keys 8, lane keys 32): **320 bytes** in all (`wt_synth_t` 23,404 to 23,724 on a
32-bit ABI). No new static data. P_COUNT, the patch format and SysEx are untouched.

## 3. Before and after (Mac, M2 Max; ns per output frame, best of at least 5 runs; lower is better)

`cpu_bench`: 0.5 s attack, 2 s of the held chord timed, 0.5 s release. "dev" is the device code path
(`-DWT_DEVICE=1 -DWT_NODRUMS=1 -fno-builtin -ffp-contract=off`, the generated const tables); "novec" adds
`-fno-vectorize -fno-slp-vectorize`, so nothing in the number can come from NEON; "host" is the normal WT-2 host build.
The firmware builds `core/` at -O2 (`tools/build.py`, `O2_UNITS`), the app at -Os.

| scene (notes held) | dev -O2 | dev -Os | dev -O2 novec | dev -Os novec | host -O2 |
|---|---|---|---|---|---|
| pad, as shipped (3 voices) | 303 -> 143 (47%) | 322 -> 153 (48%) | 309 -> 152 (49%) | 325 -> 162 (50%) | 301 -> 149 (49%) |
| pad, 6 notes | 593 -> 281 (47%) | 631 -> 293 (46%) | 608 -> 296 (49%) | 647 -> 309 (48%) | 592 -> 284 (48%) |
| **pad + reverb + tape delay + chorus, 4** | 425 -> 221 (52%) | 450 -> 234 (52%) | 441 -> 230 (52%) | 473 -> 245 (52%) | 423 -> 222 (52%) |
| **pad + reverb + tape delay + chorus, 6** | 611 -> 314 (51%) | 663 -> 331 (50%) | 650 -> 322 (50%) | 686 -> 342 (50%) | 618 -> 312 (50%) |
| pad + HALL + pre-delay + chorus, 6 | 617 -> 309 (50%) | 649 -> 316 (49%) | 645 -> 320 (50%) | 683 -> 331 (48%) | 612 -> 310 (51%) |
| heavy (2 x 5 unison, LP24 + drive, sub, pink noise, chorus, hall, tape delay, comp, EQ), 4 | 504 -> 302 (60%) | 541 -> 319 (59%) | 533 -> 322 (60%) | 586 -> 337 (58%) | 500 -> 302 (60%) |
| heavy, 6 | 727 -> 420 (58%) | 784 -> 442 (56%) | 766 -> 452 (59%) | 839 -> 469 (56%) | 722 -> 423 (59%) |
| heavy, 8 | 942 -> 542 (58%) | 1021 -> 564 (55%) | 1006 -> 584 (58%) | 1085 -> 599 (55%) | 946 -> 542 (57%) |
| heavy, WT POS swept (two frames per read), 6 | 876 -> 524 (60%) | 938 -> 547 (58%) | 923 -> 556 (60%) | 984 -> 572 (58%) | 875 -> 524 (60%) |
| heavy, table morph, 6 | 1167 -> 750 (64%) | 1243 -> 758 (61%) | 1202 -> 765 (64%) | 1293 -> 782 (61%) | 1165 -> 752 (65%) |
| heavy, BEND + PWM warp, 6 | 707 -> 531 (75%) | 754 -> 540 (72%) | 738 -> 551 (75%) | 798 -> 568 (71%) | 702 -> 533 (76%) |
| heavy, Filter 2 in parallel, 6 | 778 -> 505 (65%) | 846 -> 529 (63%) | 819 -> 544 (66%) | 895 -> 561 (63%) | 780 -> 508 (65%) |
| heavy, VOWEL filter, 6 | 732 -> 385 (53%) | 789 -> 409 (52%) | 760 -> 419 (55%) | 832 -> 433 (52%) | 727 -> 385 (53%) |
| oscillators only, 2 x 5 unison, 6 | 567 -> 214 (38%) | 610 -> 221 (36%) | 568 -> 224 (39%) | 616 -> 238 (39%) | 563 -> 212 (38%) |
| FM + PD (reece1), 4 | 225 -> 164 (73%) | 253 -> 170 (67%) | 225 -> 170 (76%) | 258 -> 180 (70%) | 222 -> 165 (74%) |
| factory patches made polyphonic, 6 notes: init | 158 -> 65 | 195 -> 74 | 159 -> 74 | 196 -> 87 | 155 -> 65 |
| neuro-1 / neuro-2 | 279 -> 119 / 242 -> 98 | 324 -> 131 / 279 -> 111 | 282 -> 137 / 247 -> 110 | 326 -> 148 / 282 -> 122 | 274 -> 122 / 237 -> 99 |
| lead / growl-1 | 273 -> 151 / 182 -> 85 | 304 -> 164 / 214 -> 98 | 288 -> 161 / 184 -> 95 | 311 -> 176 / 214 -> 109 | 271 -> 154 / 181 -> 85 |
| d-planet / d-quantum | 396 -> 263 / 148 -> 93 | 433 -> 279 / 160 -> 112 | 410 -> 277 / 151 -> 104 | 454 -> 303 / 168 -> 115 | 384 -> 264 / 145 -> 95 |
| reece1 / m-gun | 332 -> 234 / 256 -> 160 | 370 -> 246 / 288 -> 171 | 324 -> 242 / 276 -> 177 | 373 -> 260 / 308 -> 197 | 322 -> 236 / 252 -> 162 |
| sq-wub / reese-2 / sludge | 270 -> 187 / 411 -> 216 / 396 -> 269 | 323 -> 207 / 449 -> 239 / 436 -> 290 | 295 -> 208 / 430 -> 233 / 426 -> 284 | 341 -> 225 / 483 -> 253 / 493 -> 313 | 276 -> 189 / 412 -> 215 / 394 -> 269 |
| all effects on one plain note | 102 -> 89 (87%) | 114 -> 104 (90%) | 104 -> 90 (86%) | 121 -> 107 (88%) | 100 -> 88 (89%) |
| **sum of the 51 scenes** | 15630 -> 9080 (58%) | 17094 -> 9673 (57%) | 16249 -> 9692 (60%) | 17909 -> 10319 (58%) | 15503 -> 9131 (59%) |

The repo's own benchmark lines, from `tests/run_tests.sh` before and after:

| line | rc17 | rc18 |
|---|---|---|
| wt_test (WT-1 host): 8 voices x (2 osc x 3 unison, LP24, sub, bend warp) | 71 ns per voice-sample, 40.1x realtime | 44 ns, 63.8x |
| chord_test: 4-note heavy (uni 5+5, filter drive) | 1.93 % of realtime | 0.82 % |
| chord_test: heavy + chorus / + hyper / + synth dist / + compressor / + PWM warp | 1.95 / 1.92 / 1.96 / 2.03 / 1.88 % | 0.84 / 0.83 / 0.86 / 0.88 / 0.94 % |
| filter2 --bench (device path), F2 mode 0 / 2 / 4 / 6, 8 voices LP24 | 1.345 / 1.611 / 1.521 / 1.706 % | 0.953 / 1.366 / 1.111 / 1.179 % (same hashes) |

Where the time goes now (sampling profiler, pad 6 notes, dev -O2 novec): the lanes 58 %, the filter 16 %, the rest of the
voice's block (buses, amp, soft clip) 13 %, the control block 10 %, everything after the voices 3 %. In rc17: the sample
loop 81 %, envelope ticks 7 %, the control block 9 % (on a Mac, where its divides are cheap).

## 4. The 32-bit view (a stand-in, not the chip)

There is no pi32v2 toolchain on this Mac. To see what a 32-bit core with a single-precision FPU is asked to do I compiled
`core/` for ARM Cortex-M4F (`clang --target=thumbv7em-none-eabi -mfpu=fpv4-sp-d16 -O2 -fno-builtin -DWT_DEVICE=1
-DWT_NODRUMS=1`) and read the assembly. It cannot be run here; these are static facts about the code, and Apple's clang 21
is a better optimiser than JieLi's clang 4.0.1.

| | rc17 | rc18 |
|---|---|---|
| call sites of the 64-bit divide routine in `voice_block` | 14, on the hot path (velocity gain, frame position, two per lane, sub pulse width, FM headroom, filter coefficient) | 10, none on the hot path (filter coefficient when the cutoff moved, the sample layer's rate, and the fall-backs for out-of-range values) |
| ... in `render_chunk` (inlined in `wt_synth_render`) | 24 (chorus sweep, HYPER, SYN_LEVEL, master gain) | 10, all fall-backs for out-of-range values |
| calls of it per second, pad 6 notes + chorus (counted from the listing and the source) | about 347,000 in the voices + 88,200 after them | 0 while the filter holds still; at most one per voice and block while the cutoff moves |
| `memset` / `memcpy` calls per block on the hot path | 2 per voice + 2 | 0 |
| instructions per lane and sample, cubic, one frame (my count from the listing) | about 85 | 38 |
| `core/wt_synth.c` code, -O2 | 46.1 KB | 55.8 KB (+9.8 KB; -Os: 31.7 to 34.8 KB) |
| stack of the voice path below `voice_job` | about 550 bytes (`voice_block` 400 + a divide call) | 760 bytes plain lanes, 930 with warp or morph (`voice_render` 560 + `osc_warp_block` 330) |

The stack line matters for the second core, whose render stack is 2816 bytes (`firmware/hal/fm1_cpu1.S`). On the same
stand-in, WT-1's drum job on that same stack needs about 1150 bytes (`d8_render` alone 1030), so 930 is inside what the
stack has already carried in WT-1 firmware, but it is more than WT-2 used until now, and pi32v2 frames are not ARM frames.
The first core's interrupt stack is 8 KiB; its deepest path (the effects under `wt_synth_render`) grows from about 2.3 to
about 2.6 KB on the stand-in, because `wt_synth_render`'s own frame is 300 bytes bigger.

## 5. How "not a single sample" was checked

- `tests/run_tests.sh` (WT_FIRMWARE_ONLY=1): exit 0, and every result line (check counts, hashes, "0 samples differ", screen
  goldens) is identical to the rc17 run except the two informational `sizeof` lines. `golden.txt`, `f2_golden.txt`,
  `rv_hicut_golden.txt` untouched, nothing run with `--update`.
- `cpu_bench --check`: the 51 scenes (all 13 factory patches as shipped and polyphonic, the heavy scenes, each effect alone)
  hash the same as the rc17 core, attack, 2 s hold and release, at -O2 and -Os.
- `cpu_bench --fuzz`: rc17 and rc18 binaries built from the same harness, run on the same random cases and compared line by
  line. A case is a random factory or legacy patch with up to 40 random parameters, random Filter 2 settings, sometimes the
  sequencer, the arpeggiator, the metronome or (WT-1) the drums, then 0.75 s of random render sizes with notes on and off,
  parameter moves (half of them aimed at the voice's DSP), bends, slides and governor loads (`wt_synth_load` 0..130 %, so
  lanes are shed and won back mid-note). **40,000 cases identical**: device path -O2 and -Os, with and without the
  second-core hook (`--par`), the WT-2 host build, and WT-1 with drums. Deliberate mutations of the new code (a missing key
  field, a swapped filter stage, a wrong route) are caught by it, and one real bug of mine during the work was caught only
  by it. It did not catch a one-in-32768 rounding mutation of the soft clip, which is what `--math` is for.
- `cpu_bench --math`: every 32-bit rewrite against the rc17 line it replaces, exhaustively over the reachable range or on
  tens of millions of random points: soft clip, the six warp modes for every amount and every 16-bit phase, the pink noise
  poles (and a proof run of how far their states can go), geiger, sub, pan gains, unison gains and the square root,
  velocity gain, matrix, frame position, FM headroom, noise filter step, sequencer phase. 1.16 thousand million
  comparisons, 0 differ; also clean under `-fsanitize=undefined`.
- The fuzz under `-fsanitize=address,undefined`: rc18 reports exactly what rc17 reports, one signed overflow in the noise
  gain multiply at an extreme setting (`(nl * wl) >> 15`, there before; left alone because fixing it would change samples).

The one argument that is not a test: the block filter computes `x - ic2` in 32 bits where rc17 used 64. The filter state
is clamped to +-3,000,000 and no bus can reach 2^31 - 3,000,000 without a 32-bit overflow upstream that rc17 would have
had too. The sanitizer run above would have flagged it, and did not.

## 6. Tried and dropped, or left alone

- **The classic reverb loop with its state in locals** (as the spaces' loop already has): identical, but 0 to 3 % on the
  reverb-only scene at -O2 and nothing at -Os, inside the noise. Dropped (the rule was "measurably faster"). It may help
  on a core with few registers; that needs the chip.
- **Guarding 32 x 32 to 64-bit multiplies with a range test** to use a 32-bit multiply for small values (amp, velocity,
  rider, filter mix): not done. On ARM that multiply is one instruction and the test would cost more than it saves; I do
  not know what it costs on pi32v2. If it is a library call there, the filter (4 per stage and sample) is the next target.
- **The EQ and the compressor**: float, per sample, no exact shortcut; untouched.
- **`voice_start`**: 13 64-bit divides per note-on (phase offsets). Per note, not per sample: left.
- **The sample layer's rate** (`v->sinc`): one 64-bit divide per voice and block while a sample layer plays. No factory
  patch uses it: left.
- **The filter coefficient divide** (2^48 / den) when the cutoff moves: left; once per voice and block at most.
- **Smaller stack by rendering half blocks of 8 samples**: would halve the buses; not done, see section 4 for where it
  stands.

## 7. The governor (not changed)

Read, not altered. Two things in it are worth knowing for this card:

1. It can only shed **unison lanes** (`lane_budget`, floor 16, and every sounding voice keeps at least one lane). The cost
   of a voice that is not lanes (its control block, filter, envelopes, sub, noise, the chord soft clip) and everything
   after the voices cannot be shed. A chord whose cost is mostly that, for example six voices of a patch with two lanes
   and a driven 24 dB filter, stays overloaded however long it is held: the budget sits at its floor above what is in use
   and the governor has nothing left to take. In rc17 that fixed part was large (sections 1.2 to 1.5). This is, from the
   code, the likeliest reason a *sustained* chord kept breaking up rather than settling after the first moments; I have no
   device trace to prove it.
2. It reacts once per half buffer (11.6 ms) and sheds an eighth of the budget plus one per half at 80 % or more. A chord
   that starts at 150 % (and whose load follows its lanes) needs about five halves (58 ms) to get under 80 %, the first four
   of them late.

I did not change either. A faster shed (in proportion to the overload above 100 %) or a second stage at the floor (linear
interpolation, as SAVE mode has) are both easy, but both change what is heard in AUTO, and a single slow half for an
unrelated reason (USB, flash) would then cost more unison for longer. That trade needs the device.

## 8. What I expect is still the biggest cost on the chip, and what to measure there

1. **The lanes.** 38 instructions per lane and sample is close to what the cubic read and the stereo mix need (4 loads, 5
   multiplies). A pad chord of 6 notes x 8 lanes is 2.1 million lane-samples a second. The pad's LFO on WT POS makes osc A
   read two frames per lane; SAVE mode's linear read is 23 instructions. Nothing exact is left here.
2. **The filter**, if pi32v2 has no cheap 32 x 32 to 64 multiply (section 6).
3. **Everything float after the voices on core 0** (reverb, delay, compressor, EQ): untouched by this work except the
   integer parts. With the voices at half, its share is larger; the PERFORMANCE page's split (`prof[]`) will show it.
4. **XIP code fetch.** The core runs from flash. The block loops are small and tight, which should suit an instruction cache
   better than the old 1.5 KB sample loop, but the file is 10 KB bigger at -O2. Unknown until measured.

On the device, in this order: (a) the CPU figure and the voices / effects split holding the pad chord of the card, before
and after; (b) the second core's stack high-water mark (`FM1_C1_MARK`) with a warp or morph patch; (c) that
`./build-fw.sh` links and its target checks pass (flash size, no soft double: none was added); (d) by ear, the factory
patches, although the host says the samples are the same.

## 9. Not verified

- Nothing on hardware: no timing, no stack, no listening. No device build either (no Docker / JieLi toolchain here), so
  the claim that JieLi clang 4.0.1 compiles the new code (C99, `always_inline` / `noinline` attributes as `fx_dsp.h`
  already uses) and that the firmware still fits and links is unproven.
- The WASM suites (`web/test_wasm.mjs`, `web/test_wasm2.mjs`) did not run: no emcc on this Mac. The editors build the same
  core, so they should render the same samples as native; untested.
- The cost of a 64-bit divide and of a 32 x 32 to 64 multiply on pi32v2: assumed, not known.
- All timings are Mac timings. They rank two builds of the same code; they are not FM-1 percentages.
- `docs/manual-notes.md` quotes "F2 state 76 bytes per voice"; it is 80 now (the key). Not edited (docs are someone else's
  this week).

## 10. Running it again

```
cc -O2 -std=gnu99 -fno-builtin -ffp-contract=off -DWT_NODRUMS=1 -DWT_DEVICE=1 -Icore -Ibuild/gen -o build/cpu_bench \
   tests/cpu_bench.c core/wt_synth.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_patch.c build/gen/wt_data.c
./build/cpu_bench                 # the table (about 40 s)
./build/cpu_bench --check         # the 51 scenes against the rc17 hashes
./build/cpu_bench --math          # the 32-bit rewrites against the rc17 lines
./build/cpu_bench --fuzz 4000 11  # prints one hash per case: run the same line on an rc17 build and diff
./build/cpu_bench --only "pad+rv" --spin 10   # holds one scene for a profiler
```
`build/gen/wt_data.c` comes from `tests/run_tests.sh` (or `tools/gen_wt_data`). The file's header has the WT-2 host and
WT-1 build lines. `tests/run_tests.sh` does not call the bench; it is not wired in because that file was not mine to edit.
