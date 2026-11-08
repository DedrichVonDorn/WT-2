#!/bin/sh
# Render every WT-2 screen with the firmware's own UI code: ./tools/screens/build.sh [outdir]
set -e
cd "$(dirname "$0")/../.."
OUT=${1:-build/screens}
[ -f build/gen/felucca_font.h ] || { echo "needs build/gen/felucca_font.h (run ./build-fw.sh once)"; exit 1; }
mkdir -p "$OUT/raw" && rm -rf "$OUT"/raw/*.ppm "$OUT"/native "$OUT"/x4 "$OUT"/framed
# Do not wipe __attribute__: on Linux that turns glibc's extern inline into a second copy of atoi and the link fails.
# X0X_HOST (set by ui_host.c) already drops the device-only section attributes.
cc -g -O1 -std=gnu99 -w -ffp-contract=off -DWT_NODRUMS=1 -Icore -Ifirmware/src -Ifirmware/src/app -Ibuild/gen \
   -o build/screens_host tools/screens/screens_host.c core/wt_patch.c core/wt_tables.c core/wt_build.c core/wt_fx.c core/wt_seq.c core/wt_synth.c -lm
./build/screens_host "$OUT"
python3 tools/screens/make_screens.py "$OUT"
