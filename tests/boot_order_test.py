#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Preprocess the real startup paths: WT-2 has no black clear before first UI frame."""
import pathlib, re, subprocess

def preprocess(text, **defs):
    cmd = ["cc", "-E", "-P", "-x", "c", "-"] + [f"-D{k}={v}" for k, v in defs.items()]
    return subprocess.check_output(cmd, input=text, text=True)

main = pathlib.Path("firmware/src/app/main_wt.c").read_text()
hal = pathlib.Path("firmware/hal/fm1_lcd_hw.h").read_text()
# Keep register expressions, strip includes/pragmas; the preprocessor needs no chip headers.
hal = re.sub(r"^#(?:include|pragma).*", "", hal, flags=re.M)
for variant, nodrums, p37, board in [("WT-2", 1, 0, 0), ("WT-1", 0, 0, 0), ("P37", 0, 1, 1)]:
    defs = dict(WT_NODRUMS=nodrums, WT_P37=p37, BOARD_SMK37=board)
    code = preprocess(main, **defs).split("static void fm1_main(void)", 1)[1].split("wui_frame();", 1)[0]
    black_clear = re.search(r"lcd_fill\(0, 0, 240, 240, C_BLACK\)", code)
    pins = preprocess(hal, **defs).split("void fm1_lcd_hw_init(void)", 1)[1].split("void fm1_lcd_baud", 1)[0]
    if variant == "WT-2":
        assert not black_clear, "WT-2 inserts black frame before UI"
        assert code.index("lcd_init();") < code.index("boot_landing();") < code.index("lcd_boot_present();")
        assert "fm1_lcd_backlight(0);" in pins, "WT-2 backlight not held off in HAL"
    else:
        assert black_clear, f"{variant} legacy clear unexpectedly changed"
        assert "lcd_boot_present();" not in code
        if not board:
            assert "fm1_lcd_backlight(1);" in pins
    print(f"boot order ({variant}): passed")
