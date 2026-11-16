# WT-2 firmware (FM-1): manual notes

This is the living list of what the WT-2 firmware and the web editor can do, for the user manual. The format follows `new-app-startup.md` §7. Each entry gives the commit, the date it landed (US Central) and the branch it is on.

## To add to the manual

### 32 wavetables: 29 new ones, packed in the flash and built into RAM when a patch names them (rc23, WT-2 only, cards #1456 to #1459)
- **Branch** `claude/wt2j-rc23` (2026-11-15 CT), on top of rc22 `558db4d` (so it has the FOLD-SINE fix; it does not have rc21, audio from RAM). Built as `out/wt2j-rc23.fwsc` (609680 bytes, identity FM-1_922), SHA-256 `7b15f4ec2382110ac619a11bd63568ec010f122da8a3f4cc464a124a32b12585`, from commit `3c20168`. The WT-1 FM-1 and SMK-37 packages built from the same tree are byte-identical to rc20b's (`d7f896a5...`, `2b6e784b...`). The WT-2 image holds the packed table file whole; WT-1's and SMK-37's do not hold it. (`BOARD=smk37 VARIANT=wt2` does not compile: its screens use drum names that WT-2 does not have. That was so before rc23; this variant is not shipped.)
- **No independent QA yet:** Manish put the QA agent on hold on 2026-11-15; everything below is the developer's own testing on the Mac. Nothing has run on an FM-1.
- **The tables:** numbers 0 to 2 are BASIC SHP, FOLD-SINE and ODD-EVEN, exactly as in rc22. Numbers 3 to 31 are new: PWM, SAW SYNC, SQR SYNC, TRI FOLD, OCT STACK, SINE DRIVE, TILT SAW, RESO SAW, COMB SAW, ADD SAW, HARM 1-8, PRIMES, ORGAN, PLUCK, FM 1-1, FM 1-2, FM 1-3, FM FEEDBK, FM BELL, FM TINE, PD RESO, BIT SINE, GLASS, METAL BAR, FORMANT, VOWELS, CHOIR AH, GROWL, SCREECH. They are the set on card #1455 (all 29; Manish has not yet chosen which to keep). They were generated for this project (`tools/wavetables/gen_factory2.c`); none comes from another product.
- **Choosing one:** on **A TABLE** and **B TABLE**, K1 **TABLE** and K2 **MORPH TO** now step through all 32, one table a detent, and stop at each end. The dial and the line above the wave show the table's name. The wave panel follows.
- **BUILDING:** only the tables a patch names are in RAM. When a new one is chosen, its name shows at once and the wave panel reads `BUILDING` and a percentage until it is ready; that oscillator is silent until then (the other oscillator, the sub and the noise play on). A knob that is still turning builds nothing: the table is built once the knob has rested for 0.15 s, or at once if a note is held. Tables that were used stay in RAM until the room is needed, so going back to one is immediate. How long a build takes on the FM-1 is not measured yet (a new table is 16 frames; the first three took a share of the power-on time as before).
- **How many at once:** a patch names up to four tables (TABLE and MORPH TO on each oscillator). Every combination fits except one: BASIC SHP, FOLD-SINE and ODD-EVEN all three together with a fourth table. Then the fourth stays silent, a notice reads `TABLE MEMORY FULL / NO ROOM FOR A 4TH`, and the wave panel reads `NO ROOM FOR A 4TH TABLE` until one of the three is let go. (The first three have in-between frames and take 71 KB each; a new table takes 37 KB; there are 221 KB.)
- **New tables have no in-between frames:** they are 16 frames with a plain crossfade. Measured on the rc22 engine they are as even along WT POS that way as with in-between frames, or evener (SQR SYNC 2.8 dB against 12.1); only PD RESO is 0.6 dB better with them.
- **Packed storage (`core/wt_pack.c`, `factory/wt2-tables.wtp`):** a new table is kept as each frame's harmonics 1 to 127 (strength in steps of 0.38 dB, phase in up to 8 bits), not as samples: 56,204 bytes for the 29 (the frames themselves are 475,136). The table built from the packed data is within 37 to 56 dB of the table built from the frames (largest difference in any frame against the loudest frame). Packer and measurement: `tools/wavetables/wt_pack_tool.c`. The first three tables are stored as before.
- **Patches:** A_TABLE, A_TABLE2, B_TABLE and B_TABLE2 now go from 0 to 63 on WT-2 (0 to 31 are the tables above; 32 to 63 are kept for user tables, card #1461). The parameter count (206), the patch format and SysEx are unchanged; only the allowed values grew. Every older patch (tables 0 to 2) loads and plays as before. A patch that names a number this keyboard has no table for plays BASIC SHP and says `NO SUCH TABLE / PLAYING BASIC SHP`. A patch that uses a new table, loaded into rc22 or older, is held to table 2 (ODD-EVEN) by the older firmware.
- **Numbers:** app image 510,344 B of 581,564 (rc22: 449,320): the packed tables are 56 KB, the code about 5 KB. RAM .data+.bss 91,672 of 98,304 (rc22: 84,552): the table bookkeeping, and the flash scratch and the sub's saw moved here from the pool. Pool 335,576 of 344,064, 8 KB spare as the build requires (the six table units are 221,184 B; the three fixed tables were 214,272).
- **Joining with rc21 later:** rc21 gives 40 KB of RAM to code and leaves .data+.bss 88 KB; rc23 needs 91.7 KB there. The two fit together (85.5 KB + 341.7 KB of 434 KB), but the map has to be laid out again and the pool's 8 KB spare rule looked at. Not done.
- **Not built, each waiting for Manish:** a list view of the tables (the card asks for the gesture to be proposed first); user tables (#1461, #1462); new factory presets that use the new tables (which sounds, how many: his call); the web editor (it needs `emcc`, not on the MacBook: until it is rebuilt the editor knows three tables and holds TABLE to 0..2... it will not match an rc23 patch that uses a new table).
- **Not changed:** WT-1 FM-1 and SMK-37 (packages byte-identical to rc20b / rc22's), the three first tables and every sound that uses only them (the 51 held-chord scenes, filter 2 and reverb goldens all match), 254 of the 258 earlier screens (the other four carry the version string).
- **Tests:** `tests/wt_pack_test.c` (every packed table builds, pinned by hash, the same from the file and from the firmware's copy; 20,000 damaged tables refused or unpacked inside their own bytes; a number with nothing loaded is silent and noted); `tests/wt_tabs_test.c` (the loader: the first three tables frame by frame are bit for bit the one-call tables; 6,000 random patch changes with every rule checked after each step, 24.7 million checks); `tests/ui_host.c` (the knob through the list, names, the notices); five new screen goldens (`tests/wt2-screen-rc23-changes.md`).
- **To try on the FM-1:** see card #1457's checklist. The risks that only the keyboard can show: the build time; a click or dropout while a table builds or is swapped; the hand-over between the main loop and the audio interrupt (`tab_port_set` in `wt_app.c`).

### FOLD-SINE and ODD-EVEN no longer drop out as WT POS moves; high-note levels are turned down, not clipped (rc22, WT-2 only, card #1463)
- **Branch** `claude/wt2j-rc22` (2026-11-15 CT), on top of rc20b `e1aa909`. It does not contain rc21 (audio from RAM, card #1453, `claude/wt2j-rc21`), which is waiting for its test on the device. Putting the two together later is a small merge by hand: they change different code, but both set the version string, both edit `tools/build.py`, the same four screen goldens and this file. Built as `out/wt2j-rc22.fwsc` (609680 bytes, identity FM-1_922), SHA-256 `ec8b5d574e30c190f39cd1b22b5aefb5b7949fc5a0f66025f5253c7e2096ead4`, from commit `a457a53`, and byte for byte the same again from `ca73e7f` (the last change is in code the firmware does not contain): app image 449320 B (224 more than rc20b), RAM .data+.bss 84552 of 98304 and pool 334808 of 344064 (both unchanged), no soft-double. The WT-1 FM-1 and SMK-37 packages built from the same tree, after the WT-2 build, are byte-identical to rc20b's (`d7f896a5...` and `2b6e784b...`). Checked in the built images: WT-2's holds the rc22 tables whole and no longer the old FOLD-SINE and ODD-EVEN; WT-1's and SMK-37's hold the rc20b tables whole. (A first rc22 package, `ef13452c...` from `69cf359`, was never published.)
- **What was wrong (found by measurement, card #1455's QA):** the oscillator crossfades between neighbouring internal frames of a table (the 16 stored frames plus the in-between frames made by the spectral morph). Where a table's fundamental passes through zero, the in-between frame came out with harmonics opposite to both of its neighbours, and the crossfade cancelled. FOLD-SINE had four notches between WT POS 34 and 46 % (at 34.9, 38.4, 41.7 and 44.8 %; about 7, 15, 18 and 13 dB under the level either side, one held A2, 0.1 % steps) and a shallow one near 78 %; ODD-EVEN lost about 2 dB around 95 %. These tables have shipped this way since the first WT-2.
- **What rc22 does (`core/wt_tables.c`, `spectral_mix`, WT-2 only):** (1) the harmonics' phases are anchored to the fundamental only when both frames have one (one frame anchored and the other not made the anchor turn to an arbitrary zero); (2) when the anchor would turn by more than a quarter cycle between two frames, both readings are tried, "the cycle has shifted" and "the fundamental has changed sign", and the one that turns the other harmonics less against the anchor is used (a tie counts as a shift, so a cycle that really shifts is carried round as a moving shape exactly as in rc20b); (3) a fundamental that has changed sign is turned through the half cycle the shorter way round, by rule and not by the last bit of the arithmetic, so the in-between frame has it a quarter cycle from both neighbours.
- **What you hear:** FOLD-SINE sweeps evenly through 33 to 47 % and 73 to 80 %. At one held A2, 0.1 % steps: up to 18.6 dB louder than before (at 41.7 %), up to 1.3 dB quieter (at 36.7 %, where the old in-between frame was too loud), up to 1.9 dB louder around 78 %. ODD-EVEN is up to 2 dB louder between 93.4 and 99.9 %. The level along WT POS now follows the stored frames: FOLD-SINE varies by 3.5 dB over the whole sweep (was 21.7), ODD-EVEN by 6.0 (was 7.1). The same from A2 to F6; from F#6 to C7 FOLD-SINE's whole-sweep range is 5.8 dB (was 22.1) and the largest gain 19.0 dB. **A patch that sits in one of those ranges, or sweeps through it, sounds different (mostly louder there) than on rc21 and earlier.** None of the 10 factory presets or the built-in patches plays those frames.
- **Top of the keyboard:** from G#7 a table is played with three harmonics, and above about 7.4 kHz with its fundamental alone. FOLD-SINE has very little there around 40 % and 76 % whatever the frames between do (its fundamental passes through zero), so those dips remain: at C8 the deepest is 11 dB (was 18), at C9 it is 29 dB as before. rc22 is not worse than rc20b at any level. (The first build of this fix blended a flipped fundamental through zero, which made a new null in the fundamental-only level; the QA pass found it and rule (3) replaced it.)
- **Which frames:** of the 87 internal frames of the three tables, four changed: FOLD-SINE 11, 13 and 23 (WT POS 36.7, 43.3 and 76.7 %) and ODD-EVEN 29 (96.7 %). BASIC SHP's frames are untouched. `tests/wt_tables_test.c` pins this: one hash of all the other frames is shared by the WT-1 and WT-2 builds.
- **Levels (`core/wt_build.c`, WT-2 only):** each frame is also stored with fewer harmonics for higher notes. Leaving harmonics out can raise the peak past full scale, and the builder clipped such a cycle. It now makes that cycle again, turned down to fit. Eight cycles of the 609 are affected: FOLD-SINE internal frames 26 to 28 at level 4 (notes from about F#6 to G7, WT POS 83.4 to 96.6 %; 0.6 to 0.7 dB quieter than the clipped ones were) and 4 to 6 at level 6 (the top notes, WT POS 10 to 23 %; 0.1 to 0.3 dB), BASIC SHP frame 11 at level 5 (from G#7, WT POS 41.7 to 49.9 %; 0.25 dB) and frame 7 at level 6 (WT POS 25 to 33 %; 0.32 dB). A cycle that fits is built once and is identical to before. Each level of a frame is turned down on its own, so a hot table can step by a fraction of a dB between note ranges (a point for user tables, card #1461: import should leave headroom). The in-between frames themselves are still made the old way (`wt_synth_cycle` still clips): changing that would have moved six of BASIC SHP's in-between frames by 0.7 to 1.7 dB and one of FOLD-SINE's by 0.3 dB, which nobody asked for.
- **So, where WT-2 differs from rc20b:** the WT POS ranges above for the four frames (all notes) and for the eight cycles (high notes only). Everywhere else every sample is as before.
- **WT-2's table data is its own now:** the firmware's constant data (`build/gen/wt_data.c`) is made by `tools/gen_wt_data`, which `tools/build.py` now builds with `-DWT_NODRUMS=1` for `VARIANT=wt2`. Each product's `wt_data.c` refuses to compile into the other, and `wt_app.c` refuses WT-1's `wt_data.h` in a WT-2 build. `build.py` and `tests/run_tests.sh` make the data afresh every time; `run_tests.sh` keeps WT-2's in `build/gen_wt2/`. Do not run two builds in one tree at the same time: they share `build/gen` (a torn or wrong file stops the build; it does not make a wrong package).
- **Not changed:** WT-1 FM-1 and SMK-37 (the same switch leaves their code and tables as they were; their packages are compared with rc20b's), 206 parameters, the patch format, SysEx, every screen but the version string (goldens 002, 003, 017, 088), RAM, and the cost of playing a note (the tables are built once at power-on). The audio goldens that already existed (filter 2, reverb HI CUT, the 51 held-chord scenes) all still match: none of them plays the changed frames.
- **Imported tables (the editor):** a table whose cycle shifts or changes polarity between frames gets the same in-between frames as in rc20b (28 hand-made saw, square, pulse and formant tables with shifts of 0.26 to 0.5 of a cycle and polarity changes, and the QA agent's 51: identical, but for top-level cycles of square tables that rc20b clipped and rc22 turns down by at most 0.11 dB). On 600 generated stress tables, the worst dip between neighbouring frames at level 0: tables with amplitudes swinging through zero, 126 of 150 shallower by more than 0.5 dB (up to 12 dB) and none deeper; drifting phases and shifting cycles, no change; random phases in every frame, 35 shallower and 4 deeper (by up to 1.4 dB). The QA agent's own sets agree in kind and are a little harsher: amplitudes through zero, 211 of 500 shallower and none deeper at any level; a random shift of the cycle at every frame (like unaligned slices of audio), 33 of 300 shallower and 4 deeper (worst 2.7 dB, at level 4); random phases, 97 of 300 shallower and 15 deeper (worst 2.2 dB at level 0, 6.0 dB at level 5). So a table whose frames are not lined up with each other can come out somewhat worse, and is more often better; a table with lined-up frames does not get worse. (A second way of voting, counting what ends up opposite its neighbours, did better on random phases but changed shifted and inverted tables; it was dropped after QA round 2.)
- **Same result on every build:** the three shipped tables come out identical at every optimisation level and under the checkers. Like rc20b, the table code must be built with `-ffp-contract=off` (every script does): without it some tables differ.
- **The web editor:** its WT-2 build compiles the same two files with the same switch, so it gets the same tables when it is next built (`web/build-wt2.sh`, needs `emcc`, not on the MacBook). Until then the editor still plays the old FOLD-SINE and ODD-EVEN in those ranges and will not match an rc22 device there. `node web/test_wasm2.mjs` has not been run against this change.
- **For the new tables (cards #1455, #1456), level 0, one held A2:** TRI FOLD's hole goes from 17.4 dB to 1.3, FM 1-1's from 16.0 to 3.4, FM 1-3's from 3.4 to 0.9; none of the 29 is worse. Whether those three can drop "morph off" needs their upper levels looked at too (TRI FOLD keeps 3 dB dips in the two top levels). SAW SYNC and SQR SYNC still need it (their holes are in the sync shapes themselves).
- **Tests:** `tests/wt_tables_test.c` (new; WT-1, WT-2, and WT-2 on the device's code path): the frames and all levels of both products pinned; no hole between neighbouring internal frames at any level in WT-2; the turn-down; and the rules above on twelve two-frame tables made for the purpose, their expected results worked out by hand. 24 of 27 deliberate breakages of the new code fail it; the three that do not (flip on an exact tie, the flipped anchor left unwrapped, the clip test off by one) change nothing in the shipped tables; the first two do change tables that sit exactly on a tie or a half-turn boundary (a sine and its inverse; TRI FOLD), where the last bit of the arithmetic decides, as in rc20b, and which the test leaves alone on purpose. The QA agent's larger set (53 breakages, 38 caught) adds finer shifts of the thresholds and weights that the twelve cases do not separate.
- **Not checked:** on the FM-1 itself; by ear.

### Landing screen redesign with the version (rc20, firmware only, card #1447)
- **Branch** `claude/wt2j-rc20` (2026-11-15 CT), commit `178b730`, on top of rc19 `85d58b4`. Built as `out/wt2j-rc20.fwsc` (609680 bytes, identity FM-1_922), SHA-256 `637367650be91a054d41bce8c9063efe9e2dfa2c95410a0c48e59492cc2df520`: app image 449080 B (+16448), RAM .data+.bss 84552 of 98304 (unchanged), pool unchanged, no soft-double. The WT-1 FM-1 and SMK-37 packages built from this commit are byte-identical to rc19's (`wt1.fwsc` d7f896a5..., `wt1-smk37.fwsc` 2b6e784b...). Not flashed; no on-device check yet. From Manish's reference picture (Nov 15): "redesign the opening screen using the attached as a reference for style and content. I want to include version on it."
- **The landing screen** (power-on, until any key or button, or 3.5 s) is now black instead of white: **WT-2** as a large logo in bright green, `Firmware for FM-1` and `Manual & Editor At` in green, `thatsoundshot.com/wt-2/` in orange, and `version rc20b` in green near the bottom. The colours are the reference's (green 0, 255, 29; orange 255, 122, 2). The type is the firmware's own Barlow Semi Condensed Bold, at 60 px for the logo and 19 px for the lines (the reference used a rounder face that the firmware does not have).
- **Version:** the landing screen and GLOBAL > ABOUT show the same string. A normal WT-2 build shows the build's name (`rc20b`; `WT2_VERSION` in `firmware/src/app/wt_ui.c`, to be set with each build; it used to read `dev`). A `--release` build still shows its release version on both.
- **How long, how it ends, what comes after:** unchanged (the first press only dismisses it; then PERFORM).
- **Not changed:** every other screen (256 of 258 goldens identical; ABOUT changes only its version line), 206 parameters, the patch format, SysEx, `core/`. The change is inside `#if WT_W2`: the WT-1 FM-1 and SMK-37 builds keep their white landing screen and `dev`. Flash: about 16 KB more (the two faces, `firmware/src/app/wt2_landing.h`, generated by `tools/gen_wt2_landing.py` and committed).
- **After the QA pass (rc20b, same branch):** (1) The boot notices drawn over the landing screen, `RESTARTED AFTER A CRASH` with `PC ...` (2.5 s after a crash) and `TABLE BUILD FAILED`, sat where the new version line is; they are now in the free rows between the address and the version line. (2) A release version too long for the 19 px face steps down to the 15 px and then the 12 px face on the same baseline (the first fallback sat 1 px low). (3) The build's name on the screen is `rc20b`, the same as the package's. Built from commit `c59d906` as `out/wt2j-rc20b.fwsc` (609680 bytes, identity FM-1_922), SHA-256 `4dca77acdb0c470f0507695eb8f6066a9ee45156745ea4a3b72e7deacb1917ac`: app image 449096 B, RAM and pool unchanged; it replaces `wt2j-rc20.fwsc` (moved to `out/superseded-nov15/`). The WT-1 FM-1 and SMK-37 packages are still byte-identical to rc19's. Not flashed. Tests: the two green lines are counted separately, the version line is compared pixel for pixel with "version " + the firmware's version string, long versions and both notices are drawn and checked.
- **Open questions for Manish:** (1) the reference reads "Firmware for Fm1"; the screen keeps the product's name, "FM-1". (2) the version reads `rc20b` for this build; say if it should be another form (a number, a date).
- **Docs to update once accepted:** the cheat sheet (v6, Power-on page) and the manuals still say the landing screen is black on white, and that a normal build's ABOUT says `dev`.

### The synth core uses less CPU on held chords (rc19, core only, card #1415)
- **Branch** `claude/wt2j-rc19` (2026-11-15 CT) = rc18b `fc0419c` + `claude/wt2j-cpu` (six commits, `core/wt_synth.c`, `core/wt_core.h`, `core/wt_seq.c`, `tests/cpu_bench.c`, `docs/rc18-cpu-notes.md`). Built as `out/wt2j-rc19.fwsc` (609680 bytes, identity FM-1_922), SHA-256 `73b1386b2c2e0153bdbf35b7a3166dacdf2d26db953b1e43658fd7a5b497fef7`: app image 432616 B, RAM .data+.bss 84536 of 98304 (+320 B), pool unchanged, no soft-double. Not flashed; nothing measured on an FM-1.
- **What changed:** nothing you can hear. Every sample is the same as rc17's (51 held-chord scenes hash the same on the device code path; 40,000 random patches and performances compared between the rc17 and rc19 cores; the audio goldens are untouched). The voice now renders a control block (16 samples) at a time for each unison lane instead of deciding everything again for every sample, the per-block work has no 64-bit divides, a held note keeps its lane settings instead of recomputing them, and the chain after the voices (chorus, level, master) has no 64-bit divides either.
- **How much:** on the Mac, compiled the way the device compiles the core, a held 6-note pad with reverb, tape delay and chorus costs about half of what it did, and the whole 51-scene bench costs 58 % of rc17's. That ranks two builds; it is not an FM-1 percentage. On the chip the gain may be larger (rc17 made about 435,000 64-bit divide calls a second in such a chord; rc19 makes none while the filter holds still) or smaller: the CPU readout on the PERFORMANCE page, holding the chords that broke up before, is the test.
- **To watch on the device:** the second core's stack (the voice path uses more of it than before: about 760 bytes, 930 with warp or table morph, of 2816; a crash or reset when a warp or morph patch plays chords would point here), and the CPU % on PERFORMANCE.
- **Not changed:** the CPU governor (it can only shed unison lanes, an eighth of the budget every 11.6 ms; options for a faster or second-stage shed are in `docs/rc18-cpu-notes.md` and need the device to tune), 206 parameters, patch format, SysEx, every screen (goldens identical to rc18b). The core is shared, so the WT-1 FM-1 and SMK-37 firmware and the web editor's WASM also change when rebuilt (same samples); both device builds pass their checks. The WASM suites were not run (no emcc on this Mac).
- **Tests:** `tests/run_tests.sh` now also runs `cpu_bench --check` (51 scenes against rc17's hashes) and `cpu_bench --math` (the 32-bit rewrites against the rc17 arithmetic, 1.16 thousand million comparisons).

### Sequencer knobs and pages, mod matrix, pattern slots, metronome (rc18, firmware only, cards #1406 #1407 #1408 #972 #1409 #1414)
- **Branch** `claude/wt2j-rc18` (2026-11-15 CT), commit `918d2c1`, on top of rc17 `83a79e5`. From Manish's Nov 15 hardware test. Built as `out/wt2j-rc18.fwsc` (609680 bytes, identity FM-1_922), SHA-256 `e87be8c8d52b84ee1f2df9d07c28f2b583a1ea19f3937086dc652292f262078a`: app image 428072 B, RAM .data+.bss 84216 of 98304, pool 334808 of 344064, no soft-double. Built on the MacBook (Docker Desktop, the Studio's JieLi toolchain copied over); the same setup rebuilds rc17 to its published SHA-256 `69f31e4c...`. Not flashed; no on-device check yet.
- **STEPS (the grid), nothing held:** the knob row is four dials the knobs turn. K1 **PAT LEN** (1-64 steps), K2 **RATE**, K3 **BPM** (1 BPM a detent), K4 **METRONOME** (right ON, left OFF). SWING stays on the PATTERN page. Hints: `KEYS TAP ON/OFF  HOLD EDIT` and `SELECT STEP EDIT  [REC] ENTRY`. While a bar is looped the header's second line reads `LOOP BAR 2  PG 1/4`; while recording live it reads `REC LIVE  PG 1/4`.
- **A step's white key:** a tap (shorter than about a third of a second) switches the step on or off; its note stays (a step switched off shows its note in green). A long press never switches it off: hold it and the knob row shows that step's dials, K1 **NOTE**, K2 **VEL**, K3 **NOTE LEN** (1-16 steps), K4 **GATE** (with ARP held: the chance). Still with the step held: another key sets that pitch, ENV accent, LFO slide, SAVE clear, OCT- / OCT+ an octave down / up (hints on the screen). An empty step still gets a note as soon as it is pressed.
- **SEL + ALGORITHM on STEPS (any mode):** shifts every note of the pattern one step later (right) or earlier (left) for each click, around the pattern's length. Parameter locks move with their steps. Steps past PAT LEN stay where they are. ALGORITHM alone still loads patches.
- **STEP EDIT knob pages:** three pages, turned with **OCT-** / **OCT+** (around; a SEL tap also steps to the next). The header shows `S05  C4  1/3`. 1/3: NOTE, VEL, GATE, COND. 2/3: **NOTE LEN**, SLIDE, TIE, LOCK (SEL + K4 picks the locked parameter, as before). 3/3: this step's own **CUTOFF**, **RESO**, **DRIVE** and **WT POS** (oscillator A): each knob is a parameter lock for that step. `--` means no lock (the sound's own value); turning right records one starting from the sound's value; turning below the bottom removes it. A step needs a note to take one. SEL + REC on 1/3 clears the step; on 2/3 and 3/3 it clears only the step's locks. In STEP EDIT the keyboard octave is **SEL + OCT-** / **SEL + OCT+** (as in STEP ENTRY); SEL + OCT does not change the pattern there.
- **STEP ENTRY:** **REC** now moves the cursor on one step without writing anything (press it again for the next step). **SEQ** (or EDIT) leaves STEP ENTRY. K3 is labelled NOTE LEN. Hints: `KEYS WRITE NOTE  [REC] NEXT STEP` and `[OCT-] REST  [OCT+] TIE  [SEQ] DONE`.
- **LFO / ENV GOES TO:** a GOES TO page uses one slot of the modulation matrix. When all eight slots are in use (d-planet, d-quantum and sludge among the factory presets) the dial used to move and spring back to NONE with no explanation. It now stays at NONE and a pop-up says `MOD MATRIX IS FULL / FREE A SLOT`. Turning AMOUNT before a destination is chosen says `NOTHING TO MOVE YET / SET GOES TO`. The bottom right of each GOES TO page shows `MOD SLOT n` (or NOT ASSIGNED), `+n MORE` when that source has more destinations than the page shows, `n OF 8 FREE` (or MATRIX FULL 8/8 in amber) and `GLO: MOD MATRIX`.
- **MOD MATRIX (new page):** GLO, second press (or hold GLO, white key 2). All eight slots on one screen: number, source > destination, amount. K1 moves the cursor; K2 SOURCE, K3 DEST, K4 AMOUNT (1 % a detent) edit that slot. A slot with no source, no destination or no amount is free and shows in green; turning a source down to NONE frees a slot. The MOD 1-8 pages (LFO double tap) are unchanged and edit the same slots.
- **PERFORM (GLO, first press):** one row for each macro: a small dial with its value, MACRO n, and under it every destination the matrix sends that macro to (NOT ASSIGNED when none). K1-K4 still turn the macros. To assign a macro: MOD MATRIX, pick a free slot, set SOURCE to MAC1..MAC4 and a DEST.
- **What is moving a knob:** a dial with the green modulation ring now names its source under its value, in the ring's green (for example MAC4 on DELAY > SYNTH SEND, ENV2 on OSC A > WT POS). A `+` after the name means more than one source (ENV2+): the MOD MATRIX page lists them. Not shown on the envelope pages (no room).
- **SAVE, WHAT:** six choices: PATCH, **PATTERN**, **ALL PATTERNS** (was PATTERNS), SETUP+SHAPES, ALL, ERASE.
- **SAVE > PATTERN:** saves the pattern being edited into a pattern slot. K1 **SLOT** picks P01..P16 (it starts on the pattern being edited); K3 PLACE / K4 LETTER type the pattern's name (8 places). The screen lists the pattern slots with their names: NO NAME (a pattern without one), EMPTY, EDITING (the pattern being edited), UNSAVED (notes that are not in the flash). Press SAVE: the confirm reads `SAVE PATTERN? / PATTERN P01 TO SLOT P03` and either `SLOT IS EMPTY` or `REPLACES: name`. Press SAVE again: the pattern (with its parameter locks) is copied into that slot and only that slot is written to the flash. The other patterns are not saved by the way. (The first save into a group of slots that has never been saved, P01-P06, P07-P12 or P13-P16, stores that group as it is.) A different slot does not change which pattern is playing.
- **Every confirm says what it stores:** PATCH: `THIS SOUND ONLY, TO U3` and `REPLACES: name` or `SLOT U3 IS EMPTY`. ALL PATTERNS: `ALL 16 PATTERN SLOTS`. SETUP: `MIDI, SCALE, CLOCK, SHAPES`. ALL: `PATCH + ALL PATTERNS + SETUP`. ERASE: `EMPTIES PATCH SLOT U3` and `ERASES: name`.
- **METRONOME:** besides the SEL + SEQ pop-up (which opens on every page except STEPS, where SEL + SEQ is ACCENT), the metronome is now (1) K4 on the STEPS grid, also while recording live, and (2) its own page, **METRONOME**, SEQ's last page (hold SEQ, white key 7): K1 ON / OFF, K2 VOLUME, K3 COUNT-IN. It clicks while the sequencer plays or records. Its settings are saved with SETUP+SHAPES or ALL, as before.
- **After the first QA pass (rc18b, same branch):** (1) Coming to the SAVE page with WHAT = PATTERN, the slot always starts on the pattern being edited now (it used to keep the slot of the last save); and if a queued pattern comes in while the SAVE page is showing, the confirm drops and the slot moves with the pattern being edited (a slot picked by hand stays) (rc18c); the confirm is also only good for the pattern it was shown for, so SAVE pressed in the instant a queued pattern comes in saves nothing (rc18d). (2) The SAVE confirm: turning any of K1-K4 cancels it and does nothing else (K3, and a knob already at its end stop, used not to cancel); arming it clears any pop-up message over it. (3) A pattern save that cannot keep everything says so over PATTERN SAVED: `LOCK SPACE IS FULL / n LOCKS LEFT OUT` (the group of six patterns holds 162 locks; 175 counting what the flash already has), or `LOCKS FILL THE SPACE / NAME NOT KEPT`. (4) The source tag on the small oscillator-page dials sits under the dial's arc and above its label, so the whole name and its `+` show (ENV2+, MAC4+). (5) With REC on and the sequencer stopped the grid reads `REC` and `KEYS WRITE STEP BY STEP`; `REC LIVE` and `KEYS WRITE THE NEAREST STEP` only while it plays. (6) A step's hold ends when a page button takes you off STEPS (it used to stay "held" after coming back; this was in rc17 too).
- **Pages:** 71 (the page counters read /71): MOD MATRIX is page 2, METRONOME page 47.
- **Storage:** pattern names are stored after the patterns and their locks (`PNM1`, 8 bytes a pattern), only when a pattern has a name. New locks can fill 162 for each group of six patterns (was 175), which leaves room for the names; saves with up to 175 still load. Going back to rc12-rc17 with rc18 pattern saves: the patterns load; a group that has both names and locks loses its locks there.
- **Not changed:** 206 parameters, the patch format, SysEx, the synth core (no change in `core/` from these cards) and the web editor. Every change is inside `#if WT_W2`, and the WT-1 FM-1 and SMK-37 device builds are byte-identical to rc17 (`wt1.fwsc`, `wt1-smk37.fwsc` and both app images compared; their ui_host suites are unchanged: 261 and 39 checks). Goldens: `tests/wt2-screen-rc18-changes.md`.
- **Open questions for Manish (my readings of the card):** (1) "STEP ENTRY moves the note forward one at a time (by pressing REC)" is built as REC = move the cursor on one step, so REC no longer leaves STEP ENTRY (SEQ does). (2) STEP EDIT 3/3 has DRIVE and WT POS as well as the cutoff and resonance asked for. (3) Count-in still only starts from REC pressed while stopped on a page other than STEPS (on STEPS that press is STEP ENTRY).

### SELECT is only a shift, HOME list, envelope jump list, ENV HOLD page (rc17, firmware only, card #1187)
- **Commit** on `cursor/wt2j-rc17` (2026-11-10 CT), on top of rc16 `9faac99`. Built as `out/wt2j-rc17.fwsc` (609680 bytes, identity FM-1_922), SHA-256 `69f31e4c1c925978de612b8864faf1b55c4b2a1868b2b228b3675ab1f46e8122`. Not flashed; no on-device check yet.
- **SEL:** a shift key only. Holding it opens no list any more and its keys do not light; every SEL + button / knob combination works as before. SEL + a white key no longer jumps to an oscillator page (use HOME's list, EDIT, or SELECT on an oscillator page).
- **HOME held:** after about 0.2 s, a list of 13 pages on one screen: FILTER, F1 SETUP, FILTER 2, F2 SETUP, FLT ROUTE (white keys 1-5), then OSC A, A WARP, A TABLE, A TUNE, OSC B, B WARP, B TABLE, B TUNE (white keys 6-13). The top line reads HOME and PRESS A WHITE KEY:. It always opens on row 1. A white key goes to its page at once. Turning **ALGORITHM** or **SELECT** moves the highlight a row a click; it stops at rows 1 and 13. Letting go of HOME goes to the highlighted page (if you turned), otherwise you stay on the page HOME's tap opened. While HOME is held, ALGORITHM and SELECT do nothing else: no preset change, no effect on/off, no DELAY. HOME tapped still steps the filter pages; on BATTERY it still goes back.
- **SEL + ALGORITHM on AMP ENV, ENV 2 or ENV 3:** opens a jump list of five screens: OSC A (OSC A, A WARP, A TABLE, A TUNE), OSC B TUNE (B TUNE, OSC B, B WARP, B TABLE), SUB (SUB, SUB 2), NOISE (NOISE, NOISE 2), FILTER (FILTER, F1 SETUP, FILTER 2, F2 SETUP, FLT ROUTE). The top line shows the screen's name, PRESS A WHITE KEY: and 1/5 .. 5/5. Turning ALGORITHM (or SELECT) moves the highlight; past a screen's last row it goes to the next screen's first row, and back past row 1 to the previous screen's last row; it stops at the first and last rows. It always opens on 1/5, row 1. Letting go of SEL goes to the highlighted page. The white keys are numbered per screen (1 .. 4 at most; the FM-1 has 16 white keys and the list 17 rows) and only the lit ones act. The knobs still set A D S R while SEL is held.
- **DELAY / HOLD:** ALGORITHM alone is still DELAY on the envelope pages (hint `ALG DELAY 20%`). The second hint row reads `[SEL]+ALG JUMP LIST`. HOLD has its own page, **ENV HOLD** (ENV, the fourth press; also in ENV's hold list after ENV 3): K1 AMP HOLD, K2 ENV 2 HOLD, K3 ENV 3 HOLD, K4 empty. The envelope graphs still draw the hold. 69 pages (the page counters read /69).
- **Not changed:** 206 parameters, the patch format, SysEx and both wasm builds (byte-identical), the WT-1 FM-1 and SMK-37 builds (byte-identical to rc16). Goldens: `tests/wt2-screen-rc17-changes.md`.

### Pop-ups: confirms and list pickers (rc14, firmware only)
- **Commits** on `cursor/wt2j-rc14` (2026-11-09 CT), on top of rc13 `94d53ef`: PR #10 (`cursor/wt2-popup-style-169d`: 3b9c6f2, 5c5d982, landed 2026-11-07) merged in, with the rc13 screens kept. Built as `out/wt2j-rc14.fwsc` (identity FM-1_922). Not flashed.
- **Panel:** The SAVE confirm and the shortcut lists are a black sheet with green text, the same greens as the Metronome pop-up (bright green RGB(64, 255, 96), dim green RGB(0, 80, 16), black fill). The sheet runs from under the page title to the bottom of the screen, with a 2px green margin, a 1px green border and 8px of padding. The page title above it is dimmed with the same black checkerboard as the Metronome, Transpose and Count-in pop-ups, so every WT-2 pop-up dims the same way and the screen stays black. The fonts are unchanged: XS 12px, S 15px, M 23px. M can now draw a question mark, so a title can end in ?.
- **Confirm:** The SAVE page, once armed, asks in M: SAVE PATCH?, SAVE PATTERNS?, SAVE SETUP?, SAVE ALL? or ERASE SLOT?. One or two lines in XS say what will happen (and the name in the slot). NO is on the left and YES is on the right. A small XS hint above each names the key: K1-K4 cancels (turning those knobs already did) and SAVE confirms. YES is a solid green bar with black text. The bottom row reads K1-K4  SAVE. It still cancels itself after 5 seconds. This replaces PRESS SAVE AGAIN.
- **List picker:** Hold a page button and its shortcut list uses the same sheet. All rows of the list show at once (up to 9, so the rc13 scrolling is no longer needed). The current page is a solid green bar with black text. The other rows are dim green bars. Under the list, XS shows n / total (for example 5 / 9). The bottom row reads WHITE KEY  RELEASE. A white key still jumps, SELECT still moves through the list, and letting go still closes it. The list does not open while the Metronome or Transpose pop-up is up.
- **Not changed:** the Metronome, Transpose, Count-in and PRESET pop-ups, the low-battery dot (still drawn last, over every pop-up), 206 parameters, the patch format, SysEx and the wasm.

### Sequencer hints, Battery page, knob colours, PRESETS knob (rc13, firmware only)
- **Commits** on `cursor/wt2j-rc13` (2026-11-09 CT), on top of rc12 `541b6f5`: first pass `998f18c` / `665130a` / `f83cf9c` / `85255db` / `d9a3e25`, then the final pass to UI Designer's rc13 spec (see the commits after `d9a3e25`), then UI Designer's review fixes `6884552` / `4aae594`, then review3 (the empty battery outline on USB). Kanban cards 970 / 971 / 972 / 973 on "App - WT-2 FM-1".
- **Sequencer (card 973):**
  - In **GRID**, the first turn of **SELECT** opens **STEP EDIT** on the first step of the page shown (that first detent only selects). From there SELECT moves the cursor step by step and the page follows. **EDIT** still enters and leaves STEP EDIT. SELECT no longer pages the grid in GRID.
  - In STEP EDIT a key replaces the step's note (velocity, gate and accent kept; keys within 50 ms make a chord), and **K1 NOTE** transposes the step (the chord too).
  - The STEPS screen is more compact in every mode: smaller step cells, the four knobs higher, and two rows of hints at the bottom. Hints read: a green chip is a button (`[EDIT] STEPS`), two chips joined by `+` are pressed together (`[SEL]+[SEQ] ACCENTS`), a small hollow circle is a knob (`SELECT PICK STEP`, `K4 LOCK`), and `KEYS` means the keyboard. The **SELECT** knob is always called SELECT, the SEL button always SEL.
  - STEP EDIT shows the step and its note under the page number (`S05  C4`, or `S05  ---` for an empty step) followed by the knob page: `S05  C4  1/2` (`2/2` on the second knob page). The knob row no longer carries the page number.
  - Hints per mode: GRID `SELECT PICK STEP`, `[EDIT] STEPS`, `[REC] STEP ENTRY`, `[SEL]+[SEQ] ACCENTS`. STEP EDIT `SELECT STEP`, `KEYS NOTE`, `[SEL] MORE KNOBS`, `[SEL]+[REC] CLEAR` (page 2/2: `K4 LOCK` and `[SEL]+[REC] UNLOCK`). STEP ENTRY `KEYS WRITE NOTE`, `[OCT-] REST`, `[OCT+] TIE`, `[REC] DONE`. ACCENT `KEYS TOGGLE ACCENT`, `SELECT PAGE`, `[SEQ] DONE`.
- **Battery page (card 970):**
  - **GLO → BATTERY**, right after PERFORMANCE: tap GLO until it shows, or use SELECT. It is not in the GLO hold list, which is full.
  - The page shows a battery icon filled to the level, the level in %, and **ON BATTERY**. When a computer is connected by USB it reads **ON USB POWER** and the level shows `--%`, because the reading there is the charging voltage, not the battery's level (the battery outline is drawn empty).
  - **K1 LOW ALERT:** OFF, or 5-30 % in steps of 5 (default 10 %). At or below it the fill turns red and a small red dot shows at the top right of every screen, over pop-ups too. It never shows on USB power or with LOW ALERT OFF. **HOME** goes back to the page you came from.
  - LOW ALERT is saved by SAVE with WHAT = SETUP+SHAPES or ALL, like the metronome settings.
  - The level is an estimate: the full end is calibrated from another FM-1 firmware, the empty end is not yet checked on hardware. On USB power the reading is the (higher) charging voltage.
  - The FM-1 has no charge-status signal, so the firmware cannot show CHARGING or FULL. A wall charger looks the same as running on battery.
- **Header:** on every page the CPU readout ends a little further left (its right edge at x 224), so the low-battery dot never covers it; the `n/N` counter on the hold lists ends in the same place. SAVE / LIMIT no longer overlap the word CPU.
- **Knob colours (card 971):** every knob has a grey track, with the orange value arc on top. When an LFO (or any other modulation) is routed to a knob, a thin bright green arc just outside it shows the range, with a small black gap between them; the white dot on it still shows the live value.
- **PRESETS (card 972):** turning **PRESETS** loads the next / previous preset on every page, the step sequencer included (factory presets first, then your saved ones; empty slots are skipped; it wraps). A **PRESET** pop-up shows the number and name. It no longer changes a wavetable: use the **A TABLE** / **B TABLE** pages for that. On the sequencer the page and mode stay. ALGORITHM still loads presets too.
- **Build:** `out/wt2j-rc13.fwsc`, 609680 bytes, identity **FM-1_922** (unchanged), SHA-256 `1c6cd111ffe95a62a0afc7bc58be8ee556eadfd7eaccbe61ca4e0ca68501dcf5` (after the UI review fixes and review3's empty outline on USB; was `c4b782cd…`, before that `7b4e466b…`). App image 413540 bytes; data+BSS 74344 / 98304 bytes; pool 334808 / 344064 bytes (unchanged). Never flashed; no on-device check.
- Goldens: 149 screens changed, 9 new and 2 removed, 22 identical (`tests/wt2-screen-rc13-changes.md`); the UI review then changed 142 more (CPU readout, list counter, STEP EDIT header, battery on USB), none new. The 206 parameters, the patch format, SysEx and both wasm builds are unchanged. The setup object gains a 5-byte `BAT1` block (outside the patch format), which older firmware skips.

### Parameter locks (rc12, firmware only)
- **Commits** on `cursor/wt2j-rc12` (2026-11-09 CT), on top of rc11 `030c0b8`: `494a01b` parameter locks, `0ce2f1f` tests, `e4b4b99` screens.
- **Record:** in STEP EDIT select a step that has a note, go to page 2/2 (SEL) and turn **K4**. The dial shows the locked parameter and its value (`C 62` = cutoff at 62 % of its range; centred parameters read -100..100). Turning K4 the first time starts from the sound's current value. The sound itself is not changed.
- **Pick the parameter:** hold **SEL** and turn **K4**. 36 parameters can be locked: cutoff, resonance, drive; OSC A and B table position, warp, morph, FM, detune, level, pan; sub level and pulse width; noise level; amp attack/decay/sustain/release; env 2 decay; LFO 1/2 rate; macros 1-4; glide; synth drive; chorus mix; delay and reverb send. A toast names the parameter.
- **Clear:** turn K4 down past the bottom until it reads `OFF` to remove that one lock. **SEL+REC** on page 2/2 removes all locks on the step and keeps the note; SEL+REC on page 1/2 clears the step and its locks. A step with no note cannot hold a lock (`LOCK NEEDS A NOTE`).
- **Playback:** a lock applies only while its step plays and only when the step actually fires, so trig conditions and chance also gate the locks. Turning the same knob during a locked step takes effect when the step ends.
- **On screen:** a locked step shows a small 4x4 dot in its lower right corner in GRID and STEP EDIT (black on the green playhead).
- **Limits:** 64 locks per pattern, 175 per group of saved patterns (patterns 1-6, 7-12, 13-16). `LOCKS FULL` when there is no room.
- **Pattern tools:** DOUBLE copies locks with the steps, HALVE keeps the half you keep, REMOVE BARS drops the removed bars' locks, CLEAR removes them, GENERATE keeps them.
- **Saving:** locks save and load with the patterns. Older saves load with no locks. A save with locks will not load on rc11 or older firmware (that group of patterns is skipped).
- **Build:** `out/wt2j-rc12.fwsc`, 609680 bytes, identity **FM-1_922** (unchanged), SHA-256 `ce48572dbe61650b8d73ca7be84df9c22627cdc2bf1bc6f71251e9a43e2eef1a`. App image 404308 bytes; data+BSS 74328 / 98304 bytes (+6608); pool 334808 / 344064 bytes (unchanged). Never flashed; no on-device check.
- Goldens: 1 STEPS screen changed, 8 new, 164 identical (`tests/wt2-screen-rc12-changes.md`). Patch format, SysEx, the 206 parameters and both wasm builds unchanged.

### Sequencer screen polish (rc11, firmware only)
- A TIE step is joined to the note before it by a 2 px **white** connector across the gap (no velocity bar of its own). Red is used only for the accent outline and a velocity-127 bar, which always stays inside its own cell.
- The white cursor is drawn last: 3 px outside a normal cell, or 2 px inside the red outline of an accented step (as the playhead fill is).
- Headers read `P01 PG 1/4` (a space after PG) in every mode. Footer hint groups are separated by a small dim green dot in a 12 px gap (`KEY NOTE · SEL PAGE · SEL+REC CLEAR`); if a footer ever does not fit, its last (least-used) hint is dropped, never shrunk. Key-cap rows (EDIT STEP / REC ENTRY / SEL+SEQ ACC, and OCT- REST / OCT+ TIE / SEL+OCT OCT) sit 8 px from the screen edges and 8 px apart.
- A step switched off that still holds a note shows its note in green inside the normal dim green outline (the same as an empty step's).
- Goldens: 18 STEPS screens changed, 147 identical (`tests/wt2-screen-rc11-changes.md`). Formats unchanged; never flashed.

### Sequencer modes, green terminal, Sub/Noise and SAVE slots (rc10, firmware only)
- **Commits** on `cursor/wt2j-rc3` (2026-11-09 CT), on top of rc9 `42fc89b`: `296bc3e` SAVE slot cap, `6b392be` Sub/Noise reachable again, `e7cffbf` trig-condition names, `380021d` sequencer modes, `d861c9b` green terminal reskin.
- **Build:** `out/wt2j-rc10.fwsc`, 609680 bytes, identity **FM-1_922** (unchanged), SHA-256 `81ec27d42be6088b3233590bc86767c273fd214ea9f8c4d23ba9acf3337049cc`. App image 400628 bytes; data+BSS 67720 / 98304 bytes (unchanged); pool 334808 / 344064 bytes. Never flashed; no on-device check.
- **Supersedes** the rc6 "Step entry mode" (Sel + Rec, black-key editor, Octave paging) and the rc8 "F# step jump", "G# step selection" and "Step editor controls" notes below: all of those keys are gone.
- **Unchanged:** 206 parameters, the patch format, SysEx and the pattern storage format (a pattern written in the new modes saves and loads byte for byte). No parameter locks yet (LOCK, K4 on STEP EDIT page 2, is phase 2 and hidden). The web editor was not rebuilt.

#### The sequencer has four modes, all on the STEPS page
| Mode | Enter | Leave |
|---|---|---|
| GRID | SEQ (from any page) | any page button; SEQ again goes on to the next SEQ page, as before |
| STEP EDIT | EDIT on STEPS (cursor on the first step of the page shown) | EDIT or SEQ (back to GRID) |
| STEP ENTRY | REC while stopped (from GRID: first step of the page shown; from STEP EDIT: at the cursor) | REC, EDIT or SEQ (back to GRID) |
| ACCENT | SEL + SEQ on STEPS | SEL + SEQ, SEQ or EDIT (back to GRID) |
Any other page button leaves the sequencer, and the mode returns to GRID.

#### Full key map
**GRID**
- White key 1-16: tap = step on/off. Hold a step and turn K1 note, K2 velocity, K3 gate, K4 length (ARP held: K3 chance); held step + ENV = accent, + LFO = slide, + ARP = tie, + SAVE = clear, + OCT -/+ = that note an octave down/up; held step + another key = that key's note. (Unchanged, GRID only.)
- Black keys: queue a pattern. SEL + OCT -/+: previous / next pattern.
- SELECT: previous / next page of 16 steps. OCT -/+: the keyboard octave (no longer pages the grid).
- EDIT: STEP EDIT. REC: STEP ENTRY when stopped; while playing (or counting in) REC is live record, as before. SEL + SEQ: ACCENT. SEL + EDIT: OSC B, as on every page.
- ENV, LFO, ARP and SAVE with no step held now open their pages (they only act as step modifiers while a step is held).
**STEP EDIT**
- SELECT: moves the white cursor (stops at the first and last step; the page follows). Moving never changes a step.
- Any key (white or black): replaces the cursor step's note (an empty step is switched on; velocity, gate, condition and flags of a step that has a note are kept). Keys pressed within 50 ms make a chord of up to 4 notes. The note sounds while the key is held.
- Page 1 (1/2): K1 NOTE (moves the note or the whole chord; in a scale, by scale steps), K2 VEL 1-127, K3 GATE 5-100 %, K4 COND (chance 5-100 % in steps of 5, then past 100 % the 80 trig conditions one detent each, by name). SEL + K3: slide on (right) / off (left).
- SEL tap: page 2 (2/2): K1 LEN 1-16 steps, K2 SLIDE off/on, K3 TIE off/on. Tap SEL again for page 1. (SEL used with a knob, SELECT or OCT is not a tap.)
- SEL + REC: clears the cursor step (the only destructive key here).
- SEL + OCT -/+: previous / next pattern. Holding a page button + a white key still jumps to that page (for example HOME + white 3-6: SUB, SUB 2, NOISE, NOISE 2).
- LEDs: the cursor step bright, other steps with notes dim.
**STEP ENTRY**
- Any key: writes the cursor step (note, K1 velocity or the key's own velocity when VEL is PLAY, K2 gate, K3 length; chance 100 %) and moves the cursor on by INC, wrapping at the pattern's end. Keys within 50 ms make a chord in one step.
- OCT -: REST (switches the cursor step off) and moves on. OCT +: TIE (the note before holds through this step) and moves on. SEL + OCT -/+: the keyboard octave.
- K1 VEL (PLAY, 1-127), K2 GATE 5-100 %, K3 LEN 1-16, K4 INC 1 / 2 / 4 / 8. SELECT moves the cursor (wraps). The REC light stays on.
**ACCENT**
- White key 1-16: toggles the accent of that step (empty steps ignore it). K1: the patch's accent amount (PLAY SETUP's ACCENT, shown in %). SELECT pages.
- LEDs: accented steps bright and blinking at 2 Hz, other notes dim, empty steps off. Accents are drawn as a red outline on screen (the keys have no red).

#### Trig conditions (COND past 100 %)
The names come from the playback decoding (`wt_tc_name` in `core/wt_seq.c`), so the knob shows what playback does: 101-135 `A:B` (1:2, 2:2, 1:3, 2:3, 3:3, 1:4 … 8:8: play on loop A of every B), 136 FILL, 137 !FILL, 138 PRE, 139 !PRE, 140 NEI, 141 !NEI, 142 1ST, 143 !1ST, 144-178 `!A:B` (!1:2 … !8:8), 179 LST, 180 !LST. A step with a chance below 100 % or a condition shows a small hollow square.

#### The STEPS screen
- Header: the mode in large white (STEPS, STEP EDIT, STEP ENTRY, ACCENT); right: the pattern (P01) and page (PG 1/4), then mode details (S05 1/2: cursor step and knob page; INC 1 S08; accents on this page). The global page number is not shown here.
- 16 cells: empty = black with a dim green outline; a note = dim green fill, bright green outline, white note (chords: C3+2) and a velocity bar coloured from green (soft) through yellow and orange to red (127). TIE cells show TIE with the bar joined from the step before. A step switched off but holding a note shows its note in green on black. Slide: a small diagonal; chance/condition: a hollow square. Steps past the pattern length are not drawn; steps outside a looped bar show only their outline.
- **Accent: a 2 px red outline** (0xF986) around the cell, in GRID and ACCENT. The playhead (bright green fill, black note) and the white cursor are drawn 2 px inside the red outline on an accented step.
- GRID lower area: LEN / RATE / BPM (LOOP BAR n while a bar loops), or the held step's note, velocity and length, or a REC line during live record; key caps EDIT STEP, REC ENTRY, SEL+SEQ ACC. STEP EDIT / ENTRY / ACCENT: small knobs (dim green track, amber arc) with white values and labels.
- Not drawn yet: the old long-note bar along a step's bottom (a note's length shows on the knob and in the held-step line).

#### Green terminal reskin (all WT-2 pages)
- Palette: black ground; bright green `0x47EC` (64,255,96) for secondary text; dim green `0x0282` (0,80,16) for rules and knob tracks; white for titles, labels and values (no lavender, no grey); knob value arcs amber `0xF508` and modulation rings blue, unchanged. Red `0xF986` only for accents and velocity 127.
- The wave and LFO-shape panels are black; a switched-off oscillator's wave is dim green. OSC B OFF and WAITING FOR CLOCK are white; FAILED (save) and CPU at 90 % or more are amber instead of red.
- Unchanged: the white landing page, the crash / UBOOT screens, the metronome-palette pop-ups and lists. Boot screens use the palette's label colour, so their grey text is now white. WT-1 and SMK-37 keep their palettes.

#### Sub and Noise, SAVE slots
- EDIT's ring is now OSC A, A WARP, A TABLE, A TUNE, OSC B, B WARP, B TABLE, B TUNE, **SUB, SUB 2, NOISE, NOISE 2**, then OSC A again. HOME held + white 3-6 reach SUB, SUB 2, NOISE, NOISE 2 again (a held page button wins over the step keys). On STEPS, EDIT is STEP EDIT instead (see above); everywhere else it steps this ring.
- SAVE: the K1 slot knob stops at **U18**, the last user slot that exists (it used to show U19/U20, which could not be stored).

#### Tests and goldens
- `WT_FIRMWARE_ONLY=1 tests/run_tests.sh` passes: core 446, drums 333, LFO 1152, chord 66, filter 2 116, metronome 141958, transpose 4, LCD boot WT-1 751 / WT-2 815, UI 255 / P37 39 / WT-2 754, 165 screen goldens; zero failures. New UI tests cover all four modes (cursor, replace, chord timing and 4-note cap, every COND value 100-180 with names, page 2, SEL + REC, ENTRY velocity/gate/length/INC/wrap/REST/TIE/octave, ACCENT toggles and blinking LEDs, mode exits, pattern save/load unchanged), Sub/Noise from STEP EDIT and the palette.
- Goldens: sequencer commit 11 changed, 7 replaced (the rc6/rc8 step-mode shots became rc10 shots in the same places), 147 identical (`tests/wt2-screen-rc10-seq-changes.md`); reskin commit 144 changed, 21 identical (`tests/wt2-screen-rc10-reskin-changes.md`).

### Solid black page background (rc9, firmware only)
- All normal WT-2/FM-1 pages now start from **C_BLACK / RGB565 0x0000**, instead of the former charcoal `RGB(30,31,35)` / `0x18e4`. WT-1 and SMK-37 backgrounds are unchanged. Step cards, knob tracks, rules and coloured highlights retain their existing semantic colours; only the page ground changes.
- The white landing screen and all opaque green-terminal popup panels, text and inverted list selections are unchanged. Existing anti-aliased glyph edges naturally blend against black instead of grey. No fonts, layout, control mappings or foreground colour constants changed.
- Visibility audit found **no black-on-grey foreground text or symbols** requiring recolouring. The black text on the white landing page and black selected-row text on green remain readable and unchanged. The six themes retain nonblack label/value colours, and all 68 normal pages are checked for a black ground.
- Screen regression goldens: 165 deterministic raw firmware renders, **147 changed / 18 unchanged** versus rc8 `6bbc966`; every normal page plus its visible background behind overlays changes, while the landing and 17 system fixtures are byte-identical. A counterfactual render restoring only the old C_BG reproduces all 165 rc8 frames exactly, including anti-aliasing. Full changed-file/pixel list: `tests/wt2-screen-rc9-changes.md`; fixed hash baseline: `tests/wt2_screen_golden.sha256`. There previously was no automated screen-hash baseline; legacy WT-1 manual images and audio goldens are not rewritten.
- No new params/storage; still 206 parameters and the same patch/SysEx formats. Firmware-only tests use `WT_FIRMWARE_ONLY=1`; editor/WASM are not rebuilt. Per the follow-up request, screen images/contact sheet are not delivered. Never flashed.

### Second filter and routing (rc8, firmware only)
- FILTER remains F1's mode/cutoff/resonance/drive page. Its former second page is renamed **F1 SETUP** (key tracking/mix). The new **FILTER 2** has K1 mode, K2 cutoff, K3 resonance, K4 drive; **F2 SETUP** has K1 key tracking, K2 mix, K3 signed ENV 2 amount, K4 F1 OUTPUT. The seven modes match F1: off/bypass, LP12, LP24, HP, BP, notch, vowel. Vowel cutoff morphs A/E/I/O/U; like F1, vowel mode does not use key tracking.
- **FLT ROUTE**: OSC A/B, Sub and Noise each choose DIRECT / F1 / F2 / F1 + F2. Noise's sample layer follows the Noise route. F1 OUTPUT chooses OUT / F2 / OUT + F2 / NEITHER. Thus serial F1→F2, parallel filters, a direct source and independent F2 sources are all possible. F2 OFF passes its input unchanged rather than muting it. Parallel feeds add, not average: turn down source/mix levels if needed.
- F2 has independent per-voice stereo state, resonance, drive, wet mix, key tracking and dedicated ENV2 cutoff depth (±600 cutoff units at full depth); existing ENV2 timing controls apply. The original eight-slot modulation matrix and its destinations still address F1; no second general matrix is added.
- **Storage:** still 206 int16 parameter words and the same patch/SysEx formats. FM-1's unused fader-assignment words **196..202 (FDR0..FDR6)** now hold tagged F2 data: 196 = `0x6e00 | mode | (F1 destination << 3)`, 197 cutoff (0..1350), 198 resonance, 199 drive, 200 key tracking, 201 mix (each 0..1000), 202 signed ENV2 depth (−1000..1000). FDR7 / 203 remains reverb low cut. Untagged old patches ignore all seven old words: F2 bypassed, F1 to OUT. Config activation is queued after its data words. SAVE > PATCH stores these words with the patch, not SETUP. No automatic storage writes.
- Existing source-route words are extended from 0/1 (DIRECT/F1) to 0..3; their old defaults are unchanged. Thirteen factory-patch device-core chord/release renders are bit-identical to hashes captured before adding F2; the unchanged old golden suite also passes. A new patch opened on older firmware loses F2 behaviour, and old editors do not expose these controls; an editor that rewrites fader words or source switches can discard them. An arbitrary foreign SMK-37 patch whose first fader word coincides with the tag is not a legacy FM-1 patch.
- **Keys/conflicts:** HOME hold + white 1..6 retain their old targets (FILTER, F1 SETUP, SUB, SUB 2, NOISE, NOISE 2); white 7/8/9 now reach FILTER 2, F2 SETUP, FLT ROUTE. No new physical chord. F#/G# chord precedence and tap-release tradeoff are documented below. No changes to Sel+Seq/Play/Rec or the plain transport.
- **Budget/validation:** JieLi target data+BSS is 67,720 / 98,304 bytes (+704 bytes vs rc7); the allocated pool remains 334,808 / 344,064 bytes (9,256 bytes free). The independent stereo F2 state itself is 76 bytes per voice. Target checks pass (including no soft doubles); no flashing or physical FM-1 timing was performed. The Filter 2 tests compile the `WT_DEVICE=1` integer/const-data core, including all modes, all source routes, F1-equivalent drive/mix/key/ENV2, extreme resonance and release. Mac CPU timings are device-code-path host measurements, not on-device percentages. Existing hardware load governor remains active; use SAVE mode/reduced unison/polyphony if the device CPU meter is high.
- Full firmware tests run with `WT_FIRMWARE_ONLY=1 tests/run_tests.sh`: all native/device/audio/UI/LCD suites run, while editor/WASM builds and WASM suites are explicitly skipped to honour “don't rebuild the editor”. Default script behaviour without this option is unchanged.

### G# step selection (rc8) (superseded in rc10)
- In step mode, hold second black key G# and tap a white key to select its step on the current 16-step page, without changing its ON/OFF state or opening an editor. The selected step determines the matching black-key bank.
- A quick G# tap retains its existing bank-relative step-2 editor job, deferred to release just like F#. Holding F# and G# together with a white key is deliberately ignored (and neither modifier then fires its tap action), avoiding ambiguous edits. Other keyboard modes and Sel combinations are unchanged.

### F# step jump (rc8) (superseded in rc10)
- In step mode, hold the first black key F# and tap white 1..16 to focus that absolute step in the current pattern, returning to page 1 and its matching 1..8 / 9..16 black-key bank. This never toggles the note or opens the editor. Octave keys still reach later 16-step pages.
- A quick F# tap (released within 250 ms, without a white-key chord) still opens its former note editor. Opening is deferred until release to avoid a spurious editor while forming the chord. A longer unused hold does nothing. Outside step mode, F# is unchanged.

### Step editor controls and state (rc8) (superseded in rc10)
- The note editor keeps K1 note, K2 octave, K3 duration and K4 velocity. The bank label (KEYS 1-8 / KEYS 9-16) is removed. Its place shows ON / OFF; enabled steps have a green box around ON. No knob assignment or toggle semantics changed.

### Green terminal overlays (rc8)
- All WT-2 modal panels (transpose, note editor, count-in), shortcut lists and toasts (including pattern changes and EFFECTS RESET) now share the metronome's exact black `C_TERM_BG` and `RGB(64,255,96)` green `C_TERM_FG`; dim knob tracks use its existing dark green. Selected list rows invert to green fill / black text. Layout, fonts, keys and the white power-on landing page are unchanged.
- This branch has the original inline SAVE confirmation, not the separate draft PR #10 confirm-dialog layout. Its existing confirmation notice is now green on black too; no dialog/layout from another branch was imported or merged.

### Landing startup without a black frame; 3.5 s hold (rc7)
- Normal WT-2 startup had two firmware-controlled sources of black: `lcd_init()` enabled the PA2 backlight before panel reset/setup, cleared GRAM black and enabled the display; later `fm1_main()` cleared the screen black again immediately before the first UI frame. The vendor boot ROM was not responsible for those code paths.
- WT-2 now keeps PA2/backlight off during LCD initialization, primes panel memory white, draws all four landing bands while the display is hidden, waits for DMA, sends DISPON, allows about one refresh, then enables the backlight. The later black clear is skipped only for WT-2. WT-1 / SMK-37 behavior and safe-mode/crash/error displays are unchanged. Any transient before this application gains control cannot be ruled out without device testing; no boot ROM or updater changes.
- The landing hold is now 3500 ms after the synth/UI is ready (previously about 4000 ms), still skippable by any new key/button without acting on that press.
- Firmware-only rc7; no flash or on-device verification. Params, patches, setup and SysEx are unchanged.

### Release candidate 6 (2026-11-07 CT, cursor/wt2j-rc3)
- **Features:** metronome (`36d602d`), non-destructive transpose (`c76af4e`), step entry (`5822c91`); control/render refinements in `ba2e387`, `4b55efe`, `f5153b7`. Details and key conflicts are recorded below, not marked as added to the published manual.
- **Build:** `out/wt2j-rc6.fwsc`, 609680 bytes, identity **FM-1_922** (unchanged; M-UPGRADE may reject it over another FM-1_922 build). SHA-256 `d9658a3d4b1fd3badac2589a6566323eceb8c51c4e5be287608bee5604005a04`. No flashing or device validation; no editor delivered or published.
- **Validation:** `tests/run_tests.sh` passes: core 292, drums 333, LFO 1152, WT-2 chord/FX 66, metronome audio 141958, transpose 4, UI 255 / P37 39 / WT-2 600 checks, all zero failures; native/device golden renders and both WASM suites pass. Existing warnings: unused `byp_mix` and a chord-test counter.
- **Build limits:** app image 392468 bytes; data+BSS 67016/98304 bytes; pool 334808/344064 bytes. Register-access and soft-double checks pass. C click uses bounded integer products and a cached beat period; no sample assets or stolen synth voices.
- **Screens:** `tools/screens` renders seven new rc6 screens at 4x (960x960). On the box: `/workspace/wt2-shots/rc6/132_rc6_metronome_off.png` through `138_rc6_step17_editor.png`. Full local render set and build/test logs are in `_scratch/wt2/rc6/`.

### Step entry mode (rc6) (superseded in rc10)
- Sel + Rec toggles explicit STEP ENTRY on/off and opens the step grid. It is separate from ordinary Rec/live recording. No transport start/stop on this chord; it cancels a pending count-in/record arm. Plain Rec (with the editor closed) exits step mode and retains normal recording behavior.
- White keys 1..16 toggle the current page's steps immediately. LEDs stay on after release for enabled notes, and off for disabled steps, including during playback. Turning a step off keeps its note/settings ready to turn back on. Empty steps use the last note snapped to the current scale.
- There are 11 black keys for 16 white keys: black 1..8 edit steps 1..8 of the current page, or 9..16 in the second bank. **Black 9 switches banks**; the editor displays KEYS 1-8 / KEYS 9-16. Tapping a white key also selects its bank. **Black 10/11 edit previous/next step** (bounds do not wrap). Keys are numbered left to right.
- Black-key edit pop-up: solid white panel over the dimmed page. K1 cycles the current scale's note letters within the octave (scale OFF = all 12 letters), K2 octave, K3 duration 1..16 sequencer steps, K4 velocity 1..127. Duration uses the existing step flags' high nibble; the existing gate sets the final step's fractional duration. Editing an off step does not silently turn it on. Existing extra chord notes remain untouched. The monophonic editor edits its first note.
- Octave Left/Right pages through the current pattern's 16-step pages (up to 64); inside the editor it selects the new page's first step. Set length on PATTERN first to access longer patterns. Sel + Octave still queues previous/next pattern. Seq closes the editor but leaves step mode active; Sel + Rec exits it. While step mode is active, the keyboard edits steps even if browsing another page; Sel-held page shortcuts retain their priority.
- Key audit: Sel+Rec was previously plain Rec, so the chord is now consumed before recording/navigation. Black keys used to select patterns on STEPS; only in explicit STEP ENTRY they edit notes instead. Normal STEPS, normal Rec and other Sel combos are preserved. No new synth params, patch words or SysEx fields; SAVE > PATTERNS persists notes/length/velocity in the existing pattern format.

### Sequence transpose (rc6)
- Sel + Play/Stop opens a solid white transpose panel over a dimmed page, without starting/stopping or panicking playback. K1 changes the entire current pattern in exact semitones, -24..+24. The panel shows the resulting root letter (global scale root + offset, C when unset); Seq closes it.
- Non-destructive: uses the existing pattern `trans` byte (24 = zero), as PATTERN 2 already did. It affects all notes/chords on playback, not live keyboard pitch. SAVE > PATTERNS persists it in the unchanged pattern format. No new params or SysEx fields.
- When scale-hold is enabled, source notes snap to the scale **before** the transpose, so +1 always means a half step (the whole scale moves). MIDI range edges clamp at 0/127. Existing held notes release normally; the new offset affects subsequent triggers.
- Testing exposed a pre-existing signed-left-shift in WT-2 output gain on negative samples; replaced it with range-guarded multiplication (same audio, defined C behavior).
- Key audit: Sel+Play was previously plain Play (including panic double-tap). The new chord is intercepted and clears the double-tap timer; unshifted Play retains its normal behavior.

### Metronome and count-in (rc6)
- Sel + Seq opens the solid black / bright green terminal panel. K1 on/off (right on, left off), K2 volume 0..100, K3 count-in off / one bar. Seq closes it; the page beneath cannot be edited through it.
- Dry C-synthesised click, stereo centre, 4/4: higher/louder first beat, independent of pattern rate/swing/length, following the same internal or external clock as the sequencer. Heard during playback or count-in, not while stopped. Master hardware volume still applies.
- With count-in enabled, Rec from stopped counts four beats, then starts recording at step 1. No notes are written during the count. Rec or Play cancels. Rec during playback still arms live recording immediately.
- Metronome settings are global/session settings. SAVE > SETUP stores an optional 7-byte `MTR1` extension after the existing setup bytes and before the existing shape footer. Older setup files default to off / volume 60 / no count-in; patch words, 206 params, pattern format and SysEx unchanged. No automatic flash writes.
- Key audit: Sel+Seq had no prior shifted assignment (it previously performed plain Seq navigation); the shifted chord is consumed before navigation. Plain Seq, Rec, Play/double-tap panic, Sel+Edit and Sel+Octave remain.

### Shortcut lists scroll; one landing screen, 4 s (rc5)
- **Shortcut lists:** hold a page button (SEL, LFO, GLOBAL, ...) and the list of its pages shows seven rows at a time. Turning SELECT while it is held moves the cursor through that list (and opens the page), and the list scrolls so the highlighted row stays on screen, centred where it can be. A long list shows the position at the top right (for example 8/8) and small amber marks where there are more rows above or below. Previously the 9-row LFO and GLOBAL lists ran off the bottom of the screen.
- **SEL's list** is now all eight oscillator pages: OSC A, A WARP, A TABLE, A TUNE, OSC B, B WARP, B TABLE, B TUNE. Hold SEL and press white keys 1-8 to jump to them (keys 5-8 are new and open the B pages).
- **Power-on:** only the white landing screen shows. The old black "WT-2 / WAVETABLE SYNTH" boot text (and "BUILDING WAVETABLES...") is gone from WT-2; the landing screen is drawn as soon as the display starts and stays while the tables build. A failed table build still shows its error. WT-1 is unchanged.
- **Landing time:** about 4 s once the synth is ready (was 2 s), or until any button or key; that first press only dismisses it.
- **Build:** `out/wt2j-rc5.fwsc`, identity FM-1_922. Editor not rebuilt.

### Sel is only a shift; Edit steps both oscillators; landing screen (rc4)
- **Sel:** only a shift now. A tap on its own never changes the page, on any page (sequence pages included). Its combinations still work: Sel + Edit, Sel + Octave Left/Right (previous/next pattern on a sequence page), Sel + Algorithm (patch), and hold Sel + a white key (jump to an OSC A page).
- **Edit:** each press steps OSC A, A WARP, A TABLE, A TUNE, OSC B, B WARP, B TABLE, B TUNE, then back to OSC A. From any other page the first press opens OSC A.
- **Sel + Edit:** always jumps to OSC B, the start of the B pages. Edit then carries on with B WARP.
- **Landing screen:** at power-on WT-2 shows, black on white: "WT-2" (M), "Firmware for FM-1", "Manual & Editor At", "thatsoundshot.com/wt-2/" (S). It stays about 2 s, or until any button or key is pressed; that first press only dismisses it.
- **Build:** `out/wt2j-rc4.fwsc`, identity FM-1_922 (the same as rc1-rc3). The editor was not rebuilt; rc3's editor still matches (206 params, nothing stored changed).

### Release candidate 3 (cursor/wt2j-rc3)
- **What it is:** rc2 (Clip threshold) plus the knob arcs and oscillator navigation, the reverb low cut, Reset effects, Sel + Octave pattern change, and the filter routing notes below. Built 2026-11-07 as `out/wt2j-rc3.fwsc` (identity FM-1_922, the same as rc1 and rc2, so M-UPGRADE may refuse it over rc2 until it is renamed with `tools/rename_pkg.py`) and `out/wt2j-rc3-editor.html`. Not flashed or tested on the FM-1.
- **Parameters:** still 206. Intentional change: the WT-2 slot that was FDR7 (the eighth fader assignment, unused on the FM-1) is now RV_LCUT. Its stored word 8203 is Off, so older patches sound the same; a patch with the low cut turned up reads as a different fader assignment on older firmware. Defaults render bit-identically (golden, device core and wasm checks pass).
- **Screens:** every screen is rendered in `_scratch/wt2/firmware-screens-rc3/` (129 screens, including FX RESET and REVERB 2 with LOW CUT).

### Knob arcs, Edit / Sel, and the oscillator page knob (WT-2)

- **Thicker dials:** On every screen, the knob track and the value arc are drawn one pixel thicker (the small row goes from 2px to 3px, the large 2×2 dials from 3px to 4px). The blue modulation ring is one pixel thicker as well. The position dot is unchanged.
- **Type inside the knobs:** It stays on the bitmaps already in use. The faces are fixed sizes: XS is 12px (line height 15), S and B are both 15px (line height 16; B is the bold cut of the same size), M is 23px (line height 24), and L is 31px digits only. The four knobs on an oscillator page sit on 60px centres, radius 21. The longest label there is "FM FROM A" / "PD FROM A" (52px in XS, 62px in S) and the longest value that still belongs on that row is "FOLD-SINE" / "BASIC SHP" (49–52px in XS, 62–64px in S). S crosses the next knob and, on the right-hand knob, the edge of the screen. M is about 95–100px and does not fit. L cannot draw letters. So the largest size that stays on one line on that row is XS, which is what those knobs already use. The large dials keep stepping up to S or B when the words fit ("SYNC TO TEMPO" is 96px in S and the cell allows 110). One size for every screen would have to be XS, which would shrink those dials.
- **Edit:** A press opens Oscillator A (OSC A, then A WARP, A TABLE, A TUNE, then back). This used to be Sel's ring. Edit's hold-and-white-key shortcuts are still the B pages, so those jumps are not lost.
- **Sel:** A tap still opens Oscillator A, so the old Sel button is not removed. The page changes when you let go, which lets Sel act as shift. Hold Sel and press Edit to open Oscillator B (then B WARP, B TABLE, B TUNE). Hold Sel and the first white keys still jump to the A pages. Sel does not bring back the old modulation-assign mode: Algorithm still loads a patch, including while Sel is held.
- **Page knob on oscillator pages:** Select (the page knob, not Algorithm) steps OSC A, OSC B, A WARP, A TABLE, A TUNE, B WARP, B TABLE, B TUNE, then back to OSC A. The header reads the page name, two spaces, and the place in that list, for example `OSC B  2/8`. There are eight oscillator pages, so the example's "2/4" is 2/8. Off those pages, Select still walks every page in order. Algorithm is unchanged.
- **Not changed:** 206 parameters, the patch format, SysEx, and the wasm.
- **Branch:** `cursor/wt2-knob-arc-osc-nav-8bdc`, off `cursor/wt2j-screen-shots`. Not flashed.
- **Landed:** b28cef9, 2026-11-07.

### Reverb low cut
- **What:** A Low cut knob on the reverb. It is a high-pass on the reverb's wet signal only, so the dry sound is left alone and the tail loses low end as you turn it up. The bottom of the knob is Off, which is completely flat. The first step up is about 20 Hz and the top is 1 kHz. The screen and the web editor show the cutoff in Hz.
- **Where:** REVERB 2, the third dial (LOW CUT), next to HI-PASS. In the web editor, the Low cut knob on the Reverb card.
- **Default:** Off. Existing patches sound the same.
- **Patches and SysEx:** It reuses the slot the FM-1 never used (the last fader assignment, FDR7). The param count stays 206. The stored default, 8203, is Off. A patch that held some other fader word outside the knob's range also loads Off. The JSON name on a new save is RV_LCUT. An older file's FDR7 key is ignored and the knob comes up Off, which is the same word those files already store.

### Reset effects
- **What:** The last page of the FX button, FX RESET. Turn the RESET dial past halfway (a small nudge does nothing) and every effect goes back to the init patch: distortion, chorus, delay, reverb, EQ, compressor, widener and clipper, including the low cut. A pop-up says EFFECTS / RESET for a moment. This is not a stored parameter.
- **Where:** On the web editor, the Reset effects button at the right of the signal-chain strip. It does the same thing and confirms with "Effects reset".

### Pattern from Sel + Octave
- **What:** On any sequence page, hold Sel and press Octave Right for the next pattern, or Octave Left for the previous one. The patterns wrap (after 16 comes 1). The new pattern number shows briefly. While the sequencer is playing, the change waits for the end of the pattern, the same way the black keys do.
- **What Sel + Octave did before:** On WT-2 it had no combined action. Sel by itself still opens oscillator A (the page changes when you let go, if you did not use Octave). Octave by itself is unchanged: on STEPS it pages the grid, with a step held it shifts that step's note, and on other pages it changes the keyboard octave.
- **Not changed on WT-1:** There Sel is the modulation shift, and Octave keeps its own job while Sel is held. That combination was left as it is.

### Filter routing
- **What:** Each source can skip the filter. Oscillator A, oscillator B, the sub and the noise each have a switch. Off, that source is mixed in after the filter. On is the default, and it is exactly the sound the synth already had.
- **Where:** The FLT ROUTE page (OSC A, OSC B, SUB, NOISE, each FLT ON or FLT OFF). In the web editor, the Filter switch on oscillator A, oscillator B, the sub and the noise.
- **Patches:** These are the existing A_FLT, B_FLT, SUB_FLT and NOI_FLT parameters. Nothing new was stored, and the count stays 206.

### Distortion: Clip threshold (WT-2)
- **What:** A Threshold knob on the synth Distortion card (SYNTH FX 2 page on the device, CLIP THRESH). It sets where the Clip mode starts to clip, from −24.0 to 0.0 dB in 0.5 dB steps, the same scale as the master clipper's threshold. Lower settings clip earlier and lower the output peak. The knob only affects the Clip mode, and it is dimmed for the other modes.
- **Default:** 0.0 dB. That is exactly the old Clip sound, bit for bit, so existing patches are unchanged.
- **Patches and SysEx:** Stored in the slot WT-2 did not use (the drum mute, DR_MUTE). The param count stays 206, and the patch and SysEx formats do not change. Older patches load at 0 dB. A patch with a threshold loads on older WT-2 firmware with the threshold ignored (0 dB). A patch change sets the threshold, so it is no longer a kept setting the way the drum mute was.

### Clipper
- **What:** A clipper at the very end of the signal path (after the effects, EQ, master volume and the gain rider). It has five types:
  - Soft: rounds off peaks above the threshold, never more than 6 dB over it.
  - Hard: a flat cut at the threshold.
  - Tube: uneven. The negative half bends earlier and flatter than the positive half.
  - Fold: peaks past the threshold fold back down.
  - Crush: a hard clip followed by coarse steps (16 levels across the range).
- **Controls:**
  - Type.
  - Drive: 0 to +24 dB.
  - Threshold: −24 to 0 dB.
  - Mix: 0 to 100%.
  - Output: −24 to +6 dB.
  - The knobs move in 0.5 dB steps (1% for Mix).
- **Where:**
  - The Apple editor: the Clipper card on the FX page.
  - The core and the WT-2 wasm: parameters CLIP_TYPE, CLIP_DRIVE, CLIP_THR, CLIP_MIX and CLIP_OUT.
  - The web editor: the Clipper card on the FX page (see "Web editor: Clipper, trig conditions and Fill" below).
  - Not yet on the keyboard's own screens.
- **Limits:**
  - The defaults are Soft, Drive 0, Threshold 0 dB, Mix 100% and Output 0 dB. This is exactly the old plain clamp at full scale, so patches saved before the Clipper sound the same.
  - It uses five drum slots that WT-2 never plays (DR_SEQ, DR_DRIVE, DR_DLSEND, DR_ACCENT, DR_SOFT). Their values are stored with an offset, so the old stored values mean the defaults. The patch store stays at 206 parameters, with the same 18 user slots and the same SysEx.
- **Landed:** 314da06, 2026-11-02.
- **Branch:** `cursor/wt2j-clipper`, off `cursor/wt2j-seq-v2`. It has not been flashed.

### Factory presets (wt2j)
- **What:** 13 factory sounds in slots F01–F13:
  - F01 init, F02 pad, F03 neuro-1, F04 neuro-2, F05 lead, F06 d-planet, F07 d-quantum
  - F08 growl-1, F09 reece1, F10 m-gun, F11 sq-wub, F12 reese-2, F13 sludge
- **Where:** On the keyboard, scroll the patch list past the user slots. In the web editor, use the factory list.
- **Limits:**
  - F01 init is the clean starting patch.
  - The older names (bass, pluck, sweep, fmbell, tmorph, subnoise, space, crunch) still load by name.
- **Landed:**
  - reece1 in ca9e923, 2026-10-31.
  - reese-2 and sludge in 8eda006 and 1fed407, 2026-10-31.
  - The dupstep set in bc11f46, 2026-10-31 (branch `cursor/wt2-factory-dupstep`, PR #7).
  - Combined with the sequencer core in `cursor/wt2j-seq-v2`, 2026-11-02.

### Reverb spaces
- **What:** A SPACE setting with 11 reverb rooms: CLASSIC, which is the original reverb, then 10 rooms up to CATHEDRAL. Each room has its own size, pre-delay, diffusion, width and damping.
- **Where:**
  - On the keyboard: the SPACE dial on the REVERB 2 page.
  - In the web editor: the Space menu on the Reverb panel.
- **Limits:** The default is CLASSIC. Patches saved before this feature sound the same.
- **Landed:** 846e484, 2026-10-31. Rebased onto the WT-2 stack as 3859178 and 8adac87, 2026-11-03.
- **Branch:** `cursor/wt2-reverb-spaces` (the original), and `cursor/wt2j-reverb-spaces`, which sits on `cursor/wt2j-trigcond` with the Clipper and trig conditions. On WT-2, RV_SPACE shares the parameter slot with nothing else (the Clipper uses DR_DRIVE, DR_DLSEND and the other drum slots, not DR_RVSEND). Not in the Apple apps. Not flashed.

### Filter bypass (FLT ROUTE)
- **What:** Turns the filter on or off separately for oscillator A, oscillator B, the sub and the noise. A source with its filter off plays dry, past the filter.
- **Where:**
  - On the keyboard: the FLT ROUTE page.
  - In the web editor: a "Through filter" switch on each source.
- **Landed:** 846e484, 2026-10-31.
- **Branch:** `cursor/wt2-reverb-spaces`. This is not yet in `cursor/wt2j-seq-v2`.

### Sequencer core (v2)
- **Chords:** Each step can hold a chord.
- **Note length:** 1 to 64 steps.
- **Parameter locks:** Set a parameter's value on a single step.
- **Trig conditions:** Stored in the step's probability byte.
- **Older patterns:** Patterns saved in sequencer v1 still load.
- **Slides:** A sliding note glides into the next one, even with GLIDE at 0 (about 60 ms, set by SLIDE). Each slide lands on its target note. In poly mode, slides pass over notes that are still ringing.
- **Incidentals:** A note marked incidental is not snapped to the scale.
- **Landed:**
  - Sequencer v2 in d048b95, 2026-11-01.
  - Slides and incidentals in 52bc397, 2026-11-02.
- **Branch:** `cursor/wt2-seq-v2`, also in `cursor/wt2j-seq-v2`. Not flashed.

### Web editor: Clipper, trig conditions and Fill
- **Clipper card (FX page, last card; "Clipper" in the chain strip):**
  - A curve preview: the input level across, the output level up. The dashed diagonal is "no change" and the blue lines are ± the threshold. The curve comes from the synth core itself (`wt_clip_curve` in the wasm), so it is exactly what you hear. Tap the preview to step to the next type.
  - Type: a menu of the five types, each with a one-line description.
  - Knobs: Drive, Threshold, Mix and Output, shown in dB (Mix in %). There is no bypass chip: the defaults (Soft, Drive 0, Threshold 0 dB, Mix 100%, Output 0 dB) are the old plain clamp.
- **Trig condition panel (Seq page, under the steps):** It edits the selected step. It has three modes:
  - Chance: 5 to 100%.
  - Every A:B: "Every B passes" (2 to 8) and "On pass A" (1 to B), with an Invert chip (!A:B skips those passes). A strip shows which of the first 16 passes play.
  - Logic: FILL, !FILL, PRE, !PRE, 1ST, !1ST, LST, !LST. NEI and !NEI are hidden because WT-2 has one track.
  - A caption under the panel says in words when the step plays. A step with a condition shows it in amber in place of its number (for example 3:4, !1:2, FILL, 50%).
- **Fill button (Seq header, next to Play):** Hold it for a momentary fill (it ends when you let go). A quick tap (under 250 ms) latches it ("Fill · latched"), and another tap releases it. FILL steps play only while it is on, and !FILL steps only while it is off.
- **Where:** The web editor (WT-2 build) only. The wasm gains `wt_w_seq_fill`, and `wt_w_step_set` now accepts condition bytes 101 to 180 (before, it clamped them to 100). Audio rendering is unchanged: the default and random-patch renders are bit-identical to `cursor/wt2j-trigcond`.
- **Branch:** `cursor/wt2j-web-clip-trig`, off `cursor/wt2j-trigcond`. Not flashed.

### Synth distortion: soft onset (cursor/wt2j-dist-click)

- A note that starts from silence fades the distortion in over 20 ms, from the clean signal to the full distortion. Before this, a high drive (up to about 64x gain on quiet signals) pushed a pad's slow attack to full level in about 1 ms, which you heard as a click.
- "Silence" means the synth was below about -60 dB for 50 ms. Notes played over a sound that is already going are unchanged, and so is the sustain.
- At the end, once the tail has been silent for 50 ms, the distortion fades back out. Quiet tails stop being lifted by the drive, so there is no click there either.
- Switching distortion on while a sound is playing also fades it in over 20 ms.
- With distortion Off nothing changes: the sound is bit-identical. No params were added.

### FX on/off switches (cursor/wt2j-rc1)

- **Every FX card has a power switch (⏻)** at the right end of its header: Distortion, Chorus, Delay, Reverb, 3-Band EQ, Compressor, Widener and Clipper. Orange means on. A bypassed card shows a "Bypassed" tag and its controls dim, but they stay editable, so you can set up an effect before you turn it on.
- **Turning a knob on a bypassed effect's amount turns it back on.** That applies to Drive mode/Bus, Chorus Mix, Delay Send, Reverb Send, Comp Amount, Hyper and Clip type, and it works the same on the hardware knobs (the screen shows BYPASSED for a bypassed value).
- **No clicks:** switching an effect fades it in or out over about 10 ms. Delay and reverb tails ring out when you bypass them, because only the send is closed.
- **EQ:** the EQ card has a master switch, and the Low, Mid and High bands each have their own switch. A bypassed band is drawn dashed grey on the curve and left out of it. Turning the master off keeps each band's state, so turning it back on gives you the same setup.
- **Signal chain strip:** click a node to toggle that effect. Alt-click (Option on Mac) solos it, which bypasses all the others, and Alt-click again or Esc restores them. Solo is meant for listening only, so end it before you save.
- **Keyboard:** focus a card (Tab) and press B to toggle it. On a focused EQ band, B toggles just that band.
- **An effect at zero:** an effect whose amount is 0 (for example the init patch's Delay Send) shows as off. Its switch turns it on at a default amount (Delay or Reverb send 40, Chorus mix 400, Comp 70, Hyper 4, Distortion mode 6).
- **In the patch:** a bypassed effect is saved as its amount with a minus sign, so the setting is kept. Older patches load unchanged, and with every effect on the sound is bit-identical to before.
- **Master bus distortion** also gets the soft 20 ms onset from silence, like the synth distortion.

## Added to the manual

## Trig conditions: the full Elektron set (core, cursor/wt2j-trigcond)

The step's `prob` byte holds a chance (0..100) or a condition (101..180). It stays one byte, so the file format is unchanged.

| Code | Condition | Plays when |
|---|---|---|
| 0..100 | chance % | the dice pass (this counts as an evaluated condition for PRE) |
| 101..135 | A:B (1:2 2:2 1:3 .. 8:8) | pass n with (n-1) % B == A-1. 1:4 → passes 1 5 9; 4:4 → 4 8 |
| 136 / 137 | FILL / !FILL | Fill is on / off (the app's Fill button, held or latched; the device holds PLAY) |
| 138 / 139 | PRE / !PRE | the most recent evaluated condition on this track passed / failed. PRE, !PRE, NEI and !NEI read it but don't set it |
| 140 / 141 | NEI / !NEI | WT-2 has one melodic track and so no neighbour. NEI never plays; !NEI always plays (Elektron: NEI is false when the neighbour track has no conditions) |
| 142 / 143 | 1ST / !1ST | pass 1 only / every pass except pass 1 |
| 144..178 | !A:B (new) | every pass except the ones A:B plays on |
| 179 / 180 | LST / !LST (new) | the last pass before a pattern change, i.e. while another pattern is queued / every other pass |

- A pass is one play-through of the loop range. In ping-pong mode one pass is there and back; before this change each end counted as its own pass.
- The pass counter resets on play and when a queued pattern takes over.
- Firmware older than this treats 144..180 as "always plays".
- Tests: `test_trig_conds` in tests/wt_test.c. It checks all 35 A:B and 35 !A:B conditions over 24 passes, plus 1ST, NEI, FILL, LST, the PRE chain, chance feeding PRE, the reset on play and on pattern change, and ping-pong.

## rc16: REVERB 2 HI CUT (card #1099)

REVERB 2 is now PRE-DELAY, TONE, LO CUT, HI CUT. HI CUT is a real low-pass on the reverb's wet return, separate from TONE (which damps the tail inside the reverb loop). With the knob at the top it reads OPEN and the filter is out of the path. Turning it down goes from 18 kHz to 1.0k.

- Filter: 12 dB/oct, two one-pole low-passes in series, per channel, after the reverb's low cut, on the return only (the dry signal and the delay are untouched). Corner = 1 kHz x 18^((127 - n) / 126) for stored n = 1..127. The coefficient glides (about 15 ms), so turning the knob, or switching it in and out, does not click. Back at OPEN it glides to y = x and then leaves the path.
- Storage: no new parameter. HI CUT shares the RV_PRE word (the old MIDI_DRCH slot, ID 185): bits 0..7 are PRE-DELAY ms + 17 (17..217, as in rc15), bits 8..14 are HI CUT (0 = open, 127 = 1 kHz), bit 15 is 0. The descriptor range is 17..32729. Still 206 parameters, the same patch and SysEx layout.
- Old patches: every word before rc16 is 0..217, so HI CUT is 0 = open. The engine test `tests/rv_hicut_test.c` checks that rc16 with HI CUT open renders bit for bit what the rc15 core did (`tests/rv_hicut_golden.txt`, 19 scenes, rendered by rc15 44e2985).
- Web editor: the Reverb card has Pre-delay and Hi cut knobs, and each edits only its own half of the word. "Reset effects" resets RV_PRE too.
- **Downgrade catch (rc16 to rc15):** an rc16 patch with HI CUT set has an RV_PRE word above 217. rc15 firmware reads that as no pre-delay (0 ms) on a patch slot or over SysEx. rc15's text-patch loader clamps it to 217, which is 200 ms. Either way the pre-delay is wrong, and HI CUT is ignored. Patches with HI CUT at OPEN go back to rc15 unchanged.
