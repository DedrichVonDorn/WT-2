# WT-2: wavetable synth firmware for the M-VAVE FM-1

WT-2 is open-source firmware that turns the M-VAVE FM-1 into a polyphonic wavetable synthesizer: two wavetable oscillators
(warp, morph, FM / PD between them, unison), sub and noise layers, a multimode filter, three envelopes, two LFOs with drawn
and built-in shapes, an 8-slot modulation matrix, a sequencer and arpeggiator, and effects (distortion, compressor, chorus,
delay, reverb, EQ, clipper). The same integer synth core (`core/`) builds for the keyboard and for a Mac test harness, and
the tests check that the two render the same samples.

**Licence: GPL-3.0-only.** The full text is in [`LICENSE`](LICENSE); where each part comes from and the third-party
material are listed in [`LICENSING.md`](LICENSING.md) (see also Licence and credits below). If you distribute firmware built from
this repository, you must offer its complete corresponding source under the same licence.

The user manual is [`docs/WT-2-FM1-manual.md`](docs/WT-2-FM1-manual.md).

## What is in this repository

| Path | What |
|---|---|
| `core/` | the synth engine (C, integer and libm-free float, shared by the firmware and the Mac harness) |
| `firmware/` | the FM-1 platform layer (hardware, USB MIDI and audio, storage, screens) and the WT-2 instrument; `firmware/loader/` is the update loader that goes into the package |
| `host/`, `build-host.sh` | the Mac / Linux harness: `build/wtrender` renders scripts (`demos/*.wts`) to WAV |
| `tests/` | engine, device-path, screen and storage tests (`tests/run_tests.sh`) |
| `tools/` | firmware build and packaging (`build.py`, `fm1pkg_make.py`, `rename_pkg.py`), recovery (`fm1_rescue.py`), generators |
| `factory/`, `assets/` | the factory patches and wavetables, fonts |
| `docs/` | manual, specification, screen pictures |
| `factory-firmware/` | M-VAVE's own stock FM-1 firmware, kept for restoring the keyboard (see below) |

## Building

Engine and tests (macOS or Linux, a C compiler and Python 3):

```
./build-host.sh                                  # build/wtrender
./build/wtrender demos/02_pad.wts out/02_pad.wav
WT_FIRMWARE_ONLY=1 ./tests/run_tests.sh           # all firmware and engine tests
```

Firmware package for the FM-1:

```
tools/get_toolchain.sh                           # the JieLi compiler, into ~/.jieli (or set JIELI_TOOLCHAIN)
export AC79_SDK=/path/to/fw-AC79_AIoT_SDK        # a checkout of the JieLi AC79 SDK
VARIANT=wt2 ./build-fw.sh                         # needs Docker (e.g. OrbStack) and Python 3 with Pillow
```

The build writes an installable `.fwsc` package to `build/` (package identity `FM-1_7302`). Install it with M-VAVE's
M-UPGRADE tool as described in section 2 of the manual; `tools/rename_pkg.py` gives a package a new identity when
M-UPGRADE refuses one that matches the installed firmware, and `tools/fm1_rescue.py` is the recovery path.

**The JieLi toolchain and SDK are not part of this repository.** The build reads three files from your own AC79 SDK
checkout (`uboot.boot`, `cfg_tool.bin`, `cfg/eq_cfg_hw.bin`; the SDK is Apache-2.0,
<https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK>) and places them in the package. You have to get the toolchain and the SDK
yourself.

## factory-firmware/ is not GPL

`factory-firmware/` holds M-VAVE's original FM-1 firmware packages (factory versions 15 and 16), **unmodified**, so the
keyboard can always be put back to stock. They are M-VAVE's files under M-VAVE's terms: they are **not** covered by this
repository's GPL-3.0 licence, and they are not built from this source.

## Licence and credits

WT-2 is free software under the GPL-3.0 (`GPL-3.0-only`, see [LICENSE](LICENSE)). It stands on the work of:

- [Felucca](https://github.com/hugelton/Felucca) by Leo Kuroshita (@kurogedelic), Hügelton Instruments: the platform code and the update loader.
- X0X (GPL-3.0-only): the effects chain, the sequencer design, and the input and storage code.
- 9W9 by A Thousand Details - [https://github.com/athousanddetails/schwung-9W9](https://github.com/athousanddetails/schwung-9W9) (Copyright (C) 2026 A Thousand Details, GPL-3.0 with section 7 additional terms), itself after [ER-99](https://github.com/matthewcieplak/er-99) by Matthew Cieplak. WT-2's effects are a modified port of 9W9's (changed for the FM-1, via X0X). This is not the original 9W9 and is not made or endorsed by A Thousand Details.
- 8W8 by A Thousand Details - [https://github.com/athousanddetails/schwung-8W8](https://github.com/athousanddetails/schwung-8W8): a modified port of its 808 engine sits in `core/drums/`, not linked into the WT-2 firmware.
- The SMK-37 Pro port by M. Geisler.
- Fonts: Barlow Semi Condensed and Terminus (SIL OFL 1.1).

All the details, including 9W9's and 8W8's additional terms, are in [LICENSING.md](LICENSING.md).

## No warranty, not affiliated

WT-2 comes with no warranty of any kind. "M-VAVE" and "FM-1" are trademarks of their respective owners. WT-2 is independent firmware; it is not affiliated with,
endorsed by or supported by M-VAVE. Installing third-party firmware is at your own risk; keep the factory firmware at hand.
