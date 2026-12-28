#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Build and run the WT-1 core tests, then print the aliasing comparison of the candidate configurations.
set -e
cd "$(dirname "$0")/.."
mkdir -p build
SRC="tests/wt_test.c core/wt_patch.c core/wt_tables.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_drums.c core/wt_synth.c"
cc -O2 -std=gnu99 -Wall -Wextra -ffp-contract=off -o build/wt_test $SRC -lm
./build/wt_test --golden tests/golden.txt "$@"
# the device code path (const generated data, integer table builder) must render exactly like the normal build
./build-host.sh >/dev/null
mkdir -p build/gen
cc -O2 -std=gnu99 -ffp-contract=off -Icore -o build/gen/gen_wt_data tools/gen_wt_data.c core/wt_tables.c core/wt_build.c -lm
./build/gen/gen_wt_data build/gen/wt_data.c build/gen/wt_data.h 2>/dev/null
# WT-2's own constant data (rc22, card #1463): its in-between frames and level scaling are not WT-1's
mkdir -p build/gen_wt2
cc -O2 -std=gnu99 -ffp-contract=off -DWT_NODRUMS=1 -Icore -o build/gen_wt2/gen_wt_data tools/gen_wt_data.c core/wt_tables.c core/wt_build.c -lm
./build/gen_wt2/gen_wt_data build/gen_wt2/wt_data.c build/gen_wt2/wt_data.h factory/wt2-tables.wtp 2>/dev/null
# rc22: the factory tables as built, pinned: WT-1's as rc20b made them; WT-2's with the WT POS holes closed and its levels
# turned down where they used to clip; and the device's generated data gives the firmware exactly WT-2's host tables
for V in "" "-DWT_NODRUMS=1"; do
  cc -g -O1 -std=gnu99 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined -ffp-contract=off $V -Icore -o build/wt_tables_test tests/wt_tables_test.c core/wt_tables.c core/wt_build.c -lm
  ./build/wt_tables_test
done
cc -g -O1 -std=gnu99 -Wall -Wextra -fno-builtin -fsanitize=address,undefined -fno-sanitize-recover=undefined -ffp-contract=off -DWT_NODRUMS=1 -DWT_DEVICE=1 -Icore -Ibuild/gen_wt2 -o build/wt_tables_test tests/wt_tables_test.c core/wt_build.c build/gen_wt2/wt_data.c -lm
./build/wt_tables_test
# rc23: WT-2's packed wavetables: the file, the firmware's copy of it, damaged tables, and table numbers with nothing loaded
cc -g -O1 -std=gnu99 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined -ffp-contract=off -DWT_NODRUMS=1 -Icore -o build/wt_pack_test tests/wt_pack_test.c core/wt_patch.c core/wt_tables.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_synth.c core/wt_pack.c -lm 2>/dev/null
./build/wt_pack_test
cc -g -O1 -std=gnu99 -Wall -Wextra -fno-builtin -fsanitize=address,undefined -fno-sanitize-recover=undefined -ffp-contract=off -DWT_NODRUMS=1 -DWT_DEVICE=1 -Icore -Ibuild/gen_wt2 -o build/wt_pack_test tests/wt_pack_test.c core/wt_patch.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_synth.c core/wt_pack.c build/gen_wt2/wt_data.c -lm 2>/dev/null
./build/wt_pack_test
cc -O2 -std=gnu99 -fno-builtin -ffp-contract=off -DWT_DEVICE=1 -Icore -Ibuild/gen -o build/device_core_test tests/device_core_test.c core/wt_synth.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_drums.c core/wt_patch.c build/gen/wt_data.c 2>/dev/null
for P in pad space; do
  printf "patch $P\nnote 52 90 5\nnote 59 90 5\nnote 64 90 5\nlen 1\n" > build/dev_ref.wts
  ./build/wtrender build/dev_ref.wts build/dev_ref_$P.wav >/dev/null
  echo "scene $P:"; ./build/device_core_test build/dev_ref_$P.wav $P
done
printf "patch pluck\nplay\nlen 1\n" > build/dev_ref.wts          # the sequencer: its bass line through the pluck patch
./build/wtrender build/dev_ref.wts build/dev_ref_seq.wav >/dev/null
echo "scene seq:"; ./build/device_core_test build/dev_ref_seq.wav pluck seq
# rc23 (card #1461): the directory of user wavetables in the flash, against a model of the flash (power cuts, rubbish, a full area)
cc -g -O1 -std=gnu99 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined -ffp-contract=off -DWT_NODRUMS=1 -Icore -o build/wt_utab_test tests/wt_utab_test.c core/wt_utab.c core/wt_pack.c core/wt_tables.c core/wt_build.c -lm
./build/wt_utab_test
# rc25: user tables over USB (core/wt_utab.c writer, firmware/src/app/wt_usx.c messages), power cut at every flash operation
cc -g -O1 -std=gnu99 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined -ffp-contract=off -DWT_NODRUMS=1 -Icore -o build/wt_usx_test tests/wt_usx_test.c core/wt_utab.c core/wt_pack.c core/wt_tables.c core/wt_build.c -lm
./build/wt_usx_test
# rc29 (card #1530, QA round 1): the packer's own math, its choices on boundary frames, and its error figure against an independent sum
cc -g -O1 -std=gnu99 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined -ffp-contract=off -DWT_NODRUMS=1 -Icore -o build/wt_packer_test tests/wt_packer_test.c core/wt_pack.c core/wt_tables.c core/wt_build.c -lm 2>/dev/null
./build/wt_packer_test
# rc38 (card #2463): Smooth, the spectral in-between frames for the packer and the editor (the factory in-between frames, exactly, at their counts)
cc -g -O1 -std=gnu99 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined -ffp-contract=off -DWT_NODRUMS=1 -Icore -o build/wt_smooth_test tests/wt_smooth_test.c core/wt_build.c -lm
./build/wt_smooth_test
# rc23: WT-2's tables in RAM (firmware/src/app/wt_tabs.c): room, eviction, moves, building a frame at a time, 6000 random patch changes
cc -g -O1 -std=gnu99 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined -ffp-contract=off -DWT_NODRUMS=1 -Icore -o build/wt_tabs_test tests/wt_tabs_test.c core/wt_patch.c core/wt_tables.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_synth.c core/wt_pack.c -lm 2>/dev/null
./build/wt_tabs_test
# the drums: every track of both kits, the drum sequencer's timing, one core = two cores, under the memory and undefined-behaviour checkers
cc -g -O1 -std=gnu99 -fsanitize=address,undefined -fno-sanitize-recover=undefined -ffp-contract=off -Icore -o build/drum_test tests/drum_test.c core/wt_patch.c core/wt_tables.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_drums.c core/wt_synth.c -lm
./build/drum_test
# the drawn LFO shapes (WT2): the breakpoints' tables and the LFO reading them
cc -g -O1 -std=gnu99 -fsanitize=address,undefined -fno-sanitize-recover=undefined -ffp-contract=off -DWT_LFOSHAPES=1 -Icore -o build/lfo_test tests/lfo_test.c core/wt_patch.c core/wt_tables.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_drums.c core/wt_synth.c -lm
./build/lfo_test
# rc38 (card #2463): A_INTERP / B_INTERP, Between frames: Spectral / Linear / Step (WT-2)
cc -g -O1 -std=gnu99 -fsanitize=address,undefined -fno-sanitize-recover=undefined -ffp-contract=off -DWT_NODRUMS=1 -Icore -o build/interp_test tests/interp_test.c core/wt_patch.c core/wt_tables.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_synth.c -lm
./build/interp_test
# WT-2 chord headroom, the gain rider, unison shedding, and a host CPU/RAM printout
cc -O2 -std=gnu99 -Wall -Wextra -ffp-contract=off -DWT_NODRUMS=1 -Icore -o build/chord_test tests/chord_test.c core/wt_patch.c core/wt_tables.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_synth.c -lm
./build/chord_test
# Orchid-style Chord Mode: voicing, diatonic harmony, strum, and key-up
cc -g -O1 -std=gnu99 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined -ffp-contract=off -DWT_NODRUMS=1 -Icore -o build/chordmode_test tests/chordmode_test.c core/wt_patch.c core/wt_tables.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_synth.c -lm
./build/chordmode_test
# rc40 (Dec 8, 2026): the flash ids the storage accepts, FL_JEDEC_OK: 856014 (Puya P25Q80) and B36014 (UC25HQ80, newer FM-1 units), both boards
cc -g -O1 -std=gnu99 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined -Ifirmware/hal -o build/rc40_flash_id_test tests/rc40_flash_id_test.c
./build/rc40_flash_id_test
cc -g -O1 -std=gnu99 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined -DBOARD_SMK37=1 -Ifirmware/hal -o build/rc40_flash_id_test_smk tests/rc40_flash_id_test.c
./build/rc40_flash_id_test_smk
echo "--- rc39: unipolar LFO retrig start, Clipper before the effects"
cc -g -O1 -std=gnu99 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined -ffp-contract=off -DWT_NODRUMS=1 -Icore -o build/rc39_test tests/rc39_test.c core/wt_patch.c core/wt_tables.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_synth.c -lm
./build/rc39_test
# rc31 (cards #1649, #1650, #1652): every effects knob is a mod matrix destination (ids 32..62 after MASTER). Old patches must render what the rc25c core
# rendered (tests/fxmod_golden.txt: 13 factory patches and 300 random ones, written by that core); each destination moves the sound; the drive does not click.
cc -g -O1 -std=gnu99 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined -ffp-contract=off -DWT_NODRUMS=1 -Icore -Ifirmware/src/app -o build/fxmod_test tests/fxmod_test.c core/wt_patch.c core/wt_tables.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_synth.c -lm
./build/fxmod_test --golden tests/fxmod_golden.txt
cc -g -O1 -std=gnu99 -Wall -Wextra -fno-builtin -fsanitize=address,undefined -fno-sanitize-recover=undefined -ffp-contract=off -DWT_NODRUMS=1 -DWT_DEVICE=1 -Icore -Ifirmware/src/app -Ibuild/gen_wt2 -o build/fxmod_test_dev tests/fxmod_test.c core/wt_synth.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_patch.c build/gen_wt2/wt_data.c -lm
./build/fxmod_test_dev
# rc32: the QA agent's checks of rc31 (stage restore after a route, a knob turned during one, the drive's chord scaling, the 2-span clamp, glide rate, saturation, a bypassed EQ band, hostile ids)
cc -g -O1 -std=gnu99 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined -ffp-contract=off -DWT_NODRUMS=1 -Icore -o build/fxmod_qa_test tests/fxmod_qa_test.c core/wt_patch.c core/wt_tables.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_synth.c -lm
./build/fxmod_qa_test
# rc8: Filter 2 on the actual integer device code path; includes pre-F2 WT-2 golden hashes.
cc -g -O1 -std=gnu99 -fno-builtin -fsanitize=address,undefined -fno-sanitize-recover=undefined -ffp-contract=off -DWT_NODRUMS=1 -DWT_DEVICE=1 -Icore -Ibuild/gen_wt2 -o build/filter2_test tests/filter2_test.c core/wt_synth.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_patch.c build/gen_wt2/wt_data.c -lm
./build/filter2_test
cc -O2 -std=gnu99 -fno-builtin -ffp-contract=off -DWT_NODRUMS=1 -DWT_DEVICE=1 -Icore -Ibuild/gen_wt2 -o build/filter2_bench tests/filter2_test.c core/wt_synth.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_patch.c build/gen_wt2/wt_data.c -lm
./build/filter2_bench --bench
# rc16: the reverb's HI CUT on the device code path; open = rc15 bit for bit (tests/rv_hicut_golden.txt, rendered by the rc15 core)
cc -g -O1 -std=gnu99 -fno-builtin -fsanitize=address,undefined -fno-sanitize-recover=undefined -ffp-contract=off -DWT_NODRUMS=1 -DWT_DEVICE=1 -Icore -Ibuild/gen_wt2 -o build/rv_hicut_test tests/rv_hicut_test.c core/wt_synth.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_patch.c build/gen_wt2/wt_data.c -lm
./build/rv_hicut_test
# rc19 (card #1415): the core's CPU work must not change a sample: 51 sustained-chord scenes on the device code path against the
# hashes the rc17 core gave, and the 32-bit arithmetic that replaced 64-bit arithmetic against the rc17 lines (tests/cpu_bench.c).
cc -O2 -std=gnu99 -fno-builtin -ffp-contract=off -DWT_NODRUMS=1 -DWT_DEVICE=1 -Icore -Ibuild/gen_wt2 -o build/cpu_bench tests/cpu_bench.c core/wt_synth.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_patch.c build/gen_wt2/wt_data.c
./build/cpu_bench --check
./build/cpu_bench --math
# rc6 metronome: dry stereo click, timing, accent, count-in and external clock hold.
cc -g -O1 -std=gnu99 -fsanitize=address,undefined -fno-sanitize-recover=undefined -ffp-contract=off -DWT_NODRUMS=1 -Icore -o build/metronome_test tests/metronome_test.c core/wt_patch.c core/wt_tables.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_synth.c -lm
./build/metronome_test
cc -g -O1 -std=gnu99 -fsanitize=address,undefined -fno-sanitize-recover=undefined -ffp-contract=off -DWT_NODRUMS=1 -Icore -o build/transpose_test tests/transpose_test.c core/wt_patch.c core/wt_tables.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_synth.c -lm
./build/transpose_test
# rc7: real LCD driver with traced SPI/backlight HAL, plus actual startup variant ordering.
for NODRUMS in 0 1; do
  cc -g -O1 -std=gnu99 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined -DWT_NODRUMS=$NODRUMS -Ifirmware/src -o build/lcd_boot_test_$NODRUMS tests/lcd_boot_test.c
  ./build/lcd_boot_test_$NODRUMS
done
python3 tests/boot_order_test.py
# the device's screens and controls on the Mac, under the memory and undefined-behaviour checkers (needs build/gen/felucca_font.h: run ./build-fw.sh once)
if [ -f build/gen/felucca_font.h ]; then
  mkdir -p build/ui
  cc -g -O1 -std=gnu99 -fsanitize=address,undefined -fno-sanitize-recover=undefined -ffp-contract=off -D'__attribute__(x)=' -Icore -Ifirmware/src -Ifirmware/src/app -Ibuild/gen \
     -o build/ui_host tests/ui_host.c core/wt_patch.c core/wt_tables.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_drums.c core/wt_synth.c -lm
  ./build/ui_host build/ui
  mkdir -p build/ui_p37
  cc -g -O1 -std=gnu99 -fsanitize=address,undefined -fno-sanitize-recover=undefined -ffp-contract=off -DWT_P37=1 -D'__attribute__(x)=' -Icore -Ifirmware/src -Ifirmware/src/app -Ibuild/gen \
     -o build/ui_host_p37 tests/ui_host.c core/wt_patch.c core/wt_tables.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_drums.c core/wt_synth.c -lm
  ./build/ui_host_p37 build/ui_p37
  mkdir -p build/ui_w2
  cc -g -O1 -std=gnu99 -fsanitize=address,undefined -fno-sanitize-recover=undefined -ffp-contract=off -DWT_NODRUMS=1 -D'__attribute__(x)=' -Icore -Ifirmware/src -Ifirmware/src/app -Ibuild/gen \
     -o build/ui_host_w2 tests/ui_host.c core/wt_patch.c core/wt_tables.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_synth.c core/wt_pack.c core/wt_utab.c -lm
  ./build/ui_host_w2 build/ui_w2
  # rc9: exact screen hashes; native PPM only (no 4x renders/contact sheet/editor build).
  SCREEN_DIR=${WT_TEST_TMPDIR:-build/screen_goldens}
  mkdir -p "$SCREEN_DIR/raw"
  rm -f "$SCREEN_DIR"/raw/*.ppm            # (a renumbered or removed screen must not leave an old file to be compared)
  cc -g -O1 -std=gnu99 -fsanitize=address,undefined -fno-sanitize-recover=undefined -ffp-contract=off -DWT_NODRUMS=1 -Icore -Ifirmware/src -Ifirmware/src/app -Ibuild/gen \
     -o "$SCREEN_DIR/screens_host" tools/screens/screens_host.c core/wt_patch.c core/wt_tables.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_synth.c core/wt_pack.c core/wt_utab.c -lm
  "$SCREEN_DIR/screens_host" "$SCREEN_DIR"
  python3 tests/screen_golden_test.py "$SCREEN_DIR"
fi
./build-host.sh >/dev/null
if [ "${WT_FIRMWARE_ONLY:-0}" = 1 ]; then
  echo "Firmware-only validation: editor/WASM rebuild and WASM suites explicitly skipped (WT_FIRMWARE_ONLY=1)."
elif [ ! -d web ]; then
  echo "Note: no web/ folder in this tree (firmware-only repo): the editor/WASM suites are skipped."
elif command -v emcc >/dev/null 2>&1; then
  ./web/build.sh >/dev/null && node web/test_wasm.mjs && ./web/build-wt2.sh >/dev/null
  # rc26 (card #1460): the editor's 32 tables against the Mac build of the core
  cc -O1 -std=gnu99 -ffp-contract=off -DWT_NODRUMS=1 -Icore -o build/wt2_table_ref tests/wt2_table_ref.c core/wt_patch.c core/wt_tables.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_synth.c core/wt_pack.c -lm && ./build/wt2_table_ref > build/wt2_table_ref.txt
  node web/test_wasm2.mjs
  # rc28 (card #1543): the Serum 1 .fxp converter (the real-file checks need FXP_DIR / FXP_REF_DIR, see web/test_fxp.mjs)
  node web/test_fxp.mjs
  # rc29 (card #1530): a WAV packed in the browser path against the Mac packer (wt_pack_tool --one), byte for byte
  node web/test_tpack.mjs
  # rc29 (card #1528): the editor's table messages (web/usx.js) against the keyboard's own handler (tests/wt_usx_link.c): send, read back, replace, delete, lost answers, cancel
  node web/test_usx.mjs
  node web/test_usend_wav.mjs
  # rc30 (cards #1529, #1531, #1536, #1532): the keyboard's own tables in the editor and their management, against the same handler; then the real page in a muted headless Chrome (skipped when Chrome is not installed)
  node web/test_ktab.mjs
  node web/test_ktpage.mjs
  # rc31 (cards #1649, #1650, #1652): the route picker lists the 62 destinations grouped, every effects knob rings, in the same muted headless Chrome
  node web/test_fxpage.mjs
fi
if [ -n "$WT_MATRIX" ]; then
  echo; echo "== configuration matrix (aliased energy vs total, worst case C3..C8; lower is better) =="
  for N in 256 512; do
    cc -O2 -std=gnu99 -ffp-contract=off -DWT_N=$N -o build/wt_test_$N $SRC -lm
    for I in 1 3; do for B in 2 4 8; do for T in 0 60; do
      ./build/wt_test_$N --interp $I --bwdiv $B --taper $T --matrix | sed -n '1p;3p' | tr '\n' ' '; echo
    done; done; done
  done
fi
