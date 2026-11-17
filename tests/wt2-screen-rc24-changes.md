# WT-2 screen goldens: rc24 changes

Baseline: rc23b `70b4be1` (267 screens). rc24 (cards #1489, #1494, #1495): the knobs in SHRUB's style, four in a row on a knob strip, the patch name large and orange, the filter curve, the last-turned knob read out above the dials.

Changed (211 from rc23b): every screen with a header or dials: the header's patch name is large and orange (every page), the dials are the new knob (every page with dials), four in one row where they were 2x2, the FILTER page has its curve, the other dial pages read out the last-turned knob, the GOES TO and SYNC pages' text moved up. The list is `build/changed_screens_rc24.txt` in a test run; the pages unchanged are the pop-up-only screens, STEPS and the sequencer pages (they draw their own header), (the table list and the table notices from rc23 changed too: they carry the new header).
Of those, 4 differ only in the version string besides: `002_boot_after_crash`, `003_boot_table_build_failed`, `017_landing`, `088_page_about` (`rc23b` > `rc24c`).
Added: none. Removed: none.

## rc24d (cards #1490, #1518)
Changed from rc24c: `002_boot_after_crash` and `003_boot_table_build_failed` (the notice is drawn over the landing's first frame, which is black), `017_landing` (the final frame, the same picture as before, 2.1 s after the screen came up), the eight oscillator pages and the screens that show one of them (`021` to `024`, `030` to `033`, `093`, `097`, `100`, `109`, `149`, `244`, `256`, `258` to `266`): the n/8 counter is on the second row and the title is just the page name; `088_page_about` (version rc24d).
Added (6), group rc24c: `267` to `272_rc24c_landing_NNNN`, the landing screen's animation at 0, 450, 800, 1150, 1500 and 1850 ms.

## rc24e (card #1518)
Changed from rc24d: every screen with a page header (210, the landing screens 017 and 272 only in the version line): the patch name is on its own second line in orange, the CPU readout is in the top-right corner of the title row, the page counter and the scale are at the right of the second row. Pages with their own header (STEPS, BATTERY) and the screens that are pop-ups over the page are as before where the header is dimmed or hidden. The version string is `rc24f`.
Added: none. Removed: none.

## rc24g
Changed from rc24f: the screens with a knob that was not the Oscillator page's: PERFORM, METRONOME, SAVE (and its states), STEPS (and its states), the metronome and transpose pop-ups; and the version screens. The list is in a test run's `build/changed_rc24g.txt`.
