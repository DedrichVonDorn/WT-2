# WT-2 screen goldens: rc22 changes

Baseline: rc20b `e1aa909` (258 screens). rc22 (card #1463) changes the wavetables' in-between frames and levels in WT-2; no screen was redesigned.

Changed (4), the version string only (`rc20b` > `rc22`):
- `017_landing.ppm`: the line near the bottom reads `version rc22`.
- `088_page_about.ppm`: the VERSION line reads `rc22`.
- `002_boot_after_crash.ppm`, `003_boot_table_build_failed.ppm`: drawn over the landing screen, so they carry its version line.

Identical to rc20b: the other 254 screens, byte for byte. That includes every screen that draws a wavetable: none of them shows one of the four internal frames rc22 changed (FOLD-SINE 11, 13, 23; ODD-EVEN 29).
Added: none. Removed: none.
