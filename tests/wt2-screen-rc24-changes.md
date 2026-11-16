# WT-2 screen goldens: rc24 changes

Baseline: rc23b `70b4be1` (267 screens). rc24 (cards #1489, #1494, #1495): the knobs in SHRUB's style, four in a row on a knob strip, the patch name large and orange, the filter curve, the last-turned knob read out above the dials.

Changed (211 from rc23b): every screen with a header or dials: the header's patch name is large and orange (every page), the dials are the new knob (every page with dials), four in one row where they were 2x2, the FILTER page has its curve, the other dial pages read out the last-turned knob, the GOES TO and SYNC pages' text moved up. The list is `build/changed_screens_rc24.txt` in a test run; the pages unchanged are the pop-up-only screens, STEPS and the sequencer pages (they draw their own header), (the table list and the table notices from rc23 changed too: they carry the new header).
Of those, 4 differ only in the version string besides: `002_boot_after_crash`, `003_boot_table_build_failed`, `017_landing`, `088_page_about` (`rc23b` > `rc24c`).
Added: none. Removed: none.
