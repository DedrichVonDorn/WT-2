# WT-2 screen goldens: rc33 changes

Baseline: rc32 (`04709b3`, 273 screens). rc33: three new pages (CLIPPER, FX LEVELS, REVERB 3) appended after ABOUT; the version is `rc33`.
Compared pixel by pixel with rc32 (file names matched without their number): 276 screens now.
- **New (3):** `page_clipper`, `page_fx_levels`, `page_reverb_3` (numbers 089 to 091). The screens after them are numbered 3 higher; their pictures are the same.
- **Changed, only the page counter `n/NPAGE` in the top-right corner (the total 71 > 74): 143 screens** (every page screen and the pop-ups that show it). Their changed pixels lie in the top-right header and nowhere else.
- **Changed, other (5):** `landing` and `rc24c_landing_1850` (the version text), `page_about` (the version text and the counter), `rc8_list_FX` and `shortcuts_fx` (the FX jump list now has rows 8 to 10: CLIPPER, FX LEVELS, REVERB 3).
- **Unchanged: 125 screens.** No page changed its own number.
The manifest `wt2_screen_golden.sha256` is rewritten from the 276 screens; the 3 new ones are the only new pictures, the others are the counter / version changes above.

## rc33b (QA of rc32, #1689 fix)
Version `rc33` > `rc33b`: `017_landing`, `088_page_about`, `275_rc24c_landing_1850` (the version text). No other screen changed.
