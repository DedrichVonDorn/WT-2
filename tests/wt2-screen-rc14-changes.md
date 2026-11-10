# rc14 screen golden changes (PR #10 pop-up restyle on rc13)

Baseline: rc13 `94d53ef` (180 screens). rc14 renders 182: 22 changed, 2 new, none removed. Every other screen is byte-identical to rc13; the shots after each new one only moved up one or two numbers.

## Changed (all pop-ups, intentional)
- SAVE confirm, armed: `126_save_armed`, `159_rc8_save_confirm`. PRESS SAVE AGAIN is replaced by the confirm sheet: SAVE PATCH? (M), what it does in XS, NO (K1-K4) / YES (SAVE, a solid green bar), footer K1-K4  SAVE.
- Shortcut lists while a page button is held: `098`-`106_shortcuts_*`, `148`-`156_rc8_list_*`, `087_sel_list_top`, `088_sel_list_scrolled`. One sheet from y 27 to the bottom (2 px green margin, 1 px border, black fill); every row shown at once (lists are at most 9, so rc13's 7-row scrolling is no longer used: `088_sel_list_scrolled` now shows all 8 OSC rows with B TUNE selected); the current page a bright green bar with black text, the others dim green RGB(0, 80, 16); n / total under the list; footer WHITE KEY  RELEASE.
- The title band above the sheet is dimmed with the same black checkerboard as the metronome / transpose / count-in pop-ups (WT-2 only; the WT-1 and P37 builds keep PR #10's grey wash), so the screen stays black.

## New
- `107_shortcuts_glo_mid`: hold GLO on SCALE (5 / 9 selected mid-list).
- `132_save_erase_confirm`: ERASE, SAVE once: ERASE SLOT? with the slot's name.

## Unchanged
- Metronome, transpose, count-in, PRESET toast, battery pages and the low-battery dot (still drawn last, over every pop-up; over the list sheet it sits inside the top-right corner of the black fill).
