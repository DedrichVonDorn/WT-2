# rc10-sequencer screen golden changes

Baseline: e7cffbf (rc9 42fc89b + rc10 SAVE cap, Sub/Noise, trig names; all 165 goldens unchanged by those). This commit redraws only the WT-2 STEPS page (the sequencer's four modes) and replaces the old step-mode screens (F#/G# chords, black-key step editor, Sel+Rec) with the new modes in the same positions, so numbering is unchanged. Every other screen is byte-identical. Screens that show STEPS underneath (the SEQ shortcut list, the pattern toast) change with it.

11 changed, 7 new, 7 removed, 147 byte-identical; 165 screens checked.

## Changed (screen / pixels)

- `057_page_steps.ppm`: 34939
- `105_shortcuts_seq.ppm`: 8955
- `113_steps_empty.ppm`: 33733
- `114_steps_pattern.ppm`: 35274
- `115_steps_held.ppm`: 35184
- `116_steps_page2.ppm`: 35291
- `117_steps_playing.ppm`: 35362
- `118_steps_rec.ppm`: 34919
- `119_steps_loop_bar.ppm`: 12829
- `153_rc8_list_SEQ.ppm`: 9223
- `156_rc8_pattern_popup.ppm`: 22291

## New

- `138_rc10_step_edit.ppm`
- `139_rc10_step_edit_page2.ppm`
- `140_rc10_step_edit_cond.ppm`
- `161_rc10_step_entry.ppm`
- `162_rc10_accent.ppm`
- `163_rc10_grid.ppm`
- `164_rc10_grid_playhead_accent.ppm`

## Removed

- `138_rc6_step_entry.ppm`
- `139_rc6_step12_editor.ppm`
- `140_rc6_step17_editor.ppm`
- `161_rc8_fsharp_jump.ppm`
- `162_rc8_gsharp_select.ppm`
- `163_rc8_step_editor_on.ppm`
- `164_rc8_step_editor_off.ppm`
