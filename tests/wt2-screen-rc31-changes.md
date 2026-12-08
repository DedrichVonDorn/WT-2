# WT-2 screen goldens: rc31 changes

Baseline: rc30 firmware state `6f6bb77` (273 screens). rc31 (cards #1649, #1650, #1652): the mod matrix has 63 destination numbers (0..62; the range was 0..31).
Changed (7 of 273):
- `017_landing`, `088_page_about`, `272_rc24c_landing_1850`: the version line (`rc25c` > `rc31`).
- `045_page_lfo_1_goes_to`, `050_page_mod_1`, `051_page_mod_2`, `247_rc18_goes_to_slot`: the destination dial's orange arc is drawn against the new range (0..62), so it is about half as long for the same destination.
Added: none. Removed: none. Every other screen is the same pixel for pixel.
