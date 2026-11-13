#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Check actual WT-2 firmware drawing against fixed raw PPM hashes; never auto-update."""
import hashlib
import pathlib
import sys

raw = pathlib.Path(sys.argv[1]) / "raw"
manifest = pathlib.Path(__file__).with_name("wt2_screen_golden.sha256")
expected = {}
for line in manifest.read_text().splitlines():
    if line and not line.startswith("#"):
        digest, name = line.split()
        expected[name] = digest
actual = {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in raw.glob("*.ppm")}
failed = sorted(name for name in expected.keys() | actual.keys() if expected.get(name) != actual.get(name))
for name in failed:
    print("FAIL screen golden:", name, "expected", expected.get(name), "got", actual.get(name))
print(f"WT-2 screen goldens: {len(expected)} screens, {len(failed)} failed")
sys.exit(bool(failed))
