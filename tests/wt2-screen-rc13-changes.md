# rc13 screen golden changes (cards 970 battery, 971 knobs, 972 PRESETS, 973 sequencer hints)

Final rc13 build, following UI Designer's rc13 spec (`/workspace/wt2-shots/rc13-design/spec.md` on the bot's box). Baseline: rc12 `541b6f5` (its 173 screens re-rendered in the rc12 worktree). This replaces the first rc13 pass (`f83cf9c`).

149 changed; 9 new; 2 removed; 22 byte-identical; 180 screens checked.

## What changed in the pixels

- **Knobs (971), every WT-2 page dial and the sequencer dials:** track grey RGB(72,72,72) (RGB565 0x4A49), 4 px; the orange value arc (0xF508) drawn on top, unchanged; the modulation range is a 2 px bright green (0x47EC) arc 4 px outside the track radius (1 px black gap), its moving dot white. The metronome / transpose popup knobs get the grey track at their old stroke. Anti-aliased text over a track blends with the new grey.
- **STEPS (973), all four modes:** cells 48x22 (rows y 40/66/92/118, columns x 12 + 56 n); dials centred at y 164; a dim rule at y 198 and two hint rows at y 204 / 222 (button = green chip with black text, combo = [SEL]+[SEQ], knob = 12 px hollow green circle + its name, keyboard = KEYS chip; white action words). The accent outline is red 2 px outside the cell, the cursor white (on the cell edge for an accent, 3 px outside otherwise). STEP EDIT's header line 2 reads `S05  C4` / `S05  ---` and the knob page `1/2` / `2/2` sits at x 232 (right edge), y 148. The old key-cap rows and dotted footers are gone. GRID's LEN / RATE / BPM line moved to y 152; ACCENT's info box to y 148.
- **Removed / new (972):** `107_toast_table_osc_*` replaced by `107_presets_next_osc_a` / `108_presets_next_steps` (PRESETS loads presets; a PRESET toast `NN NAME`).
- **New (970):** `173_rc13_battery` (72 %, ON BATTERY), `174_rc13_battery_low` (8 %, red fill and dot), `175_rc13_battery_usb` (USB POWER, green fill, no dot), `176_rc13_battery_alert_off` (LOW ALERT OFF), `177_rc13_low_dot_grid`, `178_rc13_low_dot_popup` (over the metronome popup), `179_rc13_low_dot_page` (FILTER: over the CPU readout). BATTERY is skipped in the page loop and shot at the end, so every earlier screen keeps its number.
- The identical screens are the boot / update / crash / landing screens and four screens with no knob at all (lists and the count-in panel).

## Low-battery dot overlaps (x 228-235, y 33-40, checked by script on every screen)
- Synth / FX / global pages and their toasts: the bottom right of the CPU readout's `%` (x 228-232, y 33-37).
- Shortcut / hold lists: the same `%` and the list frame's top edge (y 38-39).
- STEPS (all modes), BATTERY, SEQ list: the bright green header rule (y 36-37) only; no header text.
- Metronome / transpose / count-in popups: the popup's green frame (x 228-229, y 34-40).
- Boot, update and crash screens are not drawn by the UI loop, and the 3.5 s landing screen skips the dot: no dot on them.

## Changed (screen / pixels)

- `018_first_screen.ppm`: 2953
- `019_page_perform.ppm`: 2953
- `020_page_osc_a.ppm`: 1313
- `021_page_a_warp.ppm`: 1868
- `022_page_a_table.ppm`: 1834
- `023_page_a_tune.ppm`: 1856
- `024_page_filter.ppm`: 2381
- `025_page_f1_setup.ppm`: 390
- `026_page_filter_2.ppm`: 2254
- `027_page_f2_setup.ppm`: 2217
- `028_page_flt_route.ppm`: 1969
- `029_page_osc_b.ppm`: 1127
- `030_page_b_warp.ppm`: 1868
- `031_page_b_table.ppm`: 1766
- `032_page_b_tune.ppm`: 1800
- `033_page_sub.ppm`: 2213
- `034_page_sub_2.ppm`: 2085
- `035_page_noise.ppm`: 2811
- `036_page_noise_2.ppm`: 2573
- `037_page_amp_env.ppm`: 915
- `038_page_amp_env_2.ppm`: 1491
- `039_page_env_2.ppm`: 2359
- `040_page_env_3.ppm`: 2359
- `041_page_env_2_goes_to.ppm`: 1486
- `042_page_env_3_goes_to.ppm`: 1486
- `043_page_lfo_1.ppm`: 2829
- `044_page_lfo_1_goes_to.ppm`: 2104
- `045_page_lfo_2.ppm`: 2649
- `046_page_lfo_2_goes_to.ppm`: 2217
- `047_page_shape_draw.ppm`: 29
- `048_page_shape_curve.ppm`: 29
- `049_page_mod_1.ppm`: 2046
- `050_page_mod_2.ppm`: 1709
- `051_page_mod_3.ppm`: 2217
- `052_page_mod_4.ppm`: 2217
- `053_page_mod_5.ppm`: 2217
- `054_page_mod_6.ppm`: 2217
- `055_page_mod_7.ppm`: 2217
- `056_page_mod_8.ppm`: 2217
- `057_page_steps.ppm`: 17690
- `058_page_pattern.ppm`: 2781
- `059_page_generate.ppm`: 1914
- `060_page_pattern_length.ppm`: 2217
- `061_page_remove_bars.ppm`: 2222
- `062_page_pattern_2.ppm`: 2217
- `063_page_play_setup.ppm`: 1249
- `064_page_save.ppm`: 1748
- `065_page_synth_fx.ppm`: 2722
- `066_page_synth_fx_2.ppm`: 409
- `067_page_chorus.ppm`: 2323
- `068_page_compress.ppm`: 760
- `069_page_delay.ppm`: 1912
- `070_page_delay_2.ppm`: 1788
- `071_page_tape.ppm`: 1121
- `072_page_reverb.ppm`: 1693
- `073_page_reverb_2.ppm`: 1860
- `074_page_eq.ppm`: 2207
- `075_page_eq_2.ppm`: 2282
- `076_page_fx_reset.ppm`: 760
- `077_page_arp.ppm`: 2508
- `078_page_arp_2.ppm`: 1793
- `079_page_voice.ppm`: 2513
- `080_page_unison.ppm`: 760
- `081_page_scale.ppm`: 2222
- `082_page_midi.ppm`: 1491
- `083_page_sync.ppm`: 760
- `084_page_performance.ppm`: 29
- `085_page_levels.ppm`: 933
- `086_page_about.ppm`: 58
- `087_sel_list_top.ppm`: 86
- `089_header_scale_on.ppm`: 2387
- `090_header_cpu_save.ppm`: 2387
- `091_patch_changed.ppm`: 1478
- `092_effect_bypassed.ppm`: 2323
- `093_synth_fx2_clip_active.ppm`: 574
- `094_synth_fx2_clip_inactive.ppm`: 574
- `095_osc_b_off.ppm`: 1713
- `096_sync_waiting.ppm`: 390
- `097_sync_locked.ppm`: 390
- `098_shortcuts_sel.ppm`: 73
- `099_shortcuts_edit.ppm`: 1478
- `100_shortcuts_home.ppm`: 138
- `101_shortcuts_arp.ppm`: 1176
- `102_shortcuts_fx.ppm`: 159
- `103_shortcuts_env.ppm`: 507
- `104_shortcuts_lfo.ppm`: 159
- `105_shortcuts_seq.ppm`: 5312
- `106_shortcuts_glo.ppm`: 161
- `109_toast_panic.ppm`: 1848
- `110_toast_lfo_shape.ppm`: 29
- `111_shape_draw_point1.ppm`: 29
- `112_shape_curve_point1.ppm`: 29
- `113_steps_empty.ppm`: 10136
- `114_steps_pattern.ppm`: 17626
- `115_steps_held.ppm`: 17298
- `116_steps_page2.ppm`: 20335
- `117_steps_playing.ppm`: 20200
- `118_steps_rec.ppm`: 19131
- `119_steps_loop_bar.ppm`: 10502
- `120_pattern2_cleared.ppm`: 1486
- `121_generate_rolled.ppm`: 1183
- `122_length_doubled.ppm`: 1206
- `123_save_patch.ppm`: 1766
- `124_save_naming.ppm`: 1758
- `125_save_armed.ppm`: 1758
- `126_save_saved.ppm`: 1758
- `127_save_what_patterns.ppm`: 1670
- `128_save_what_setup.ppm`: 1571
- `129_save_what_all.ppm`: 1493
- `130_save_what_erase.ppm`: 1412
- `131_save_erased.ppm`: 1412
- `132_save_failed.ppm`: 1758
- `133_update_mode_countdown.ppm`: 2254
- `134_rc6_metronome_off.ppm`: 581
- `135_rc6_metronome_on.ppm`: 95
- `137_rc6_transpose_d_sharp.ppm`: 106
- `138_rc10_step_edit.ppm`: 19805
- `139_rc10_step_edit_page2.ppm`: 19863
- `140_rc10_step_edit_cond.ppm`: 19880
- `141_rc8_filter2_lp24.ppm`: 1898
- `142_rc8_filter2_vowel.ppm`: 1413
- `143_rc8_f2_setup.ppm`: 1375
- `144_rc8_f1_setup.ppm`: 760
- `145_rc8_filter_routes.ppm`: 1480
- `147_rc8_list_EDIT.ppm`: 1627
- `148_rc8_list_HOME.ppm`: 161
- `149_rc8_list_ARP.ppm`: 1176
- `150_rc8_list_FX.ppm`: 159
- `151_rc8_list_ENV.ppm`: 536
- `152_rc8_list_LFO.ppm`: 159
- `153_rc8_list_SEQ.ppm`: 5312
- `154_rc8_list_GLO.ppm`: 159
- `155_rc8_effects_reset.ppm`: 521
- `156_rc8_pattern_popup.ppm`: 11142
- `157_rc8_save_confirm.ppm`: 1728
- `158_rc8_metronome_reference.ppm`: 95
- `160_rc8_transpose.ppm`: 106
- `161_rc10_step_entry.ppm`: 19755
- `162_rc10_accent.ppm`: 18076
- `163_rc10_grid.ppm`: 18212
- `164_rc10_grid_playhead_accent.ppm`: 18121
- `165_rc12_step_edit_lock.ppm`: 19942
- `166_rc12_step_edit_lock_off.ppm`: 19959
- `167_rc12_step_edit_lock_wide.ppm`: 20118
- `168_rc12_lock_pick.ppm`: 12912
- `169_rc12_lock_needs_note.ppm`: 13083
- `170_rc12_locks_cleared.ppm`: 12848
- `171_rc12_grid_locks.ppm`: 18022
- `172_rc12_grid_playhead_lock.ppm`: 17960

## New

- `107_presets_next_osc_a.ppm`
- `108_presets_next_steps.ppm`
- `173_rc13_battery.ppm`
- `174_rc13_battery_low.ppm`
- `175_rc13_battery_usb.ppm`
- `176_rc13_battery_alert_off.ppm`
- `177_rc13_low_dot_grid.ppm`
- `178_rc13_low_dot_popup.ppm`
- `179_rc13_low_dot_page.ppm`

## Removed

- `107_toast_table_osc_a.ppm`
- `108_toast_table_osc_b.ppm`

## rc13 UI review (UI Designer, after 166500f)

142 screen goldens changed on purpose, none added or removed. Every change is one of:

- **Header band, every synth page, list and pop-up over a page (120 screens):** the CPU readout's right edge moves from x 232 to x 224 on every page, all the time, clear of the low-battery dot (x 229-234, y 34-39). The % is right-aligned at x 224; CPU and SAVE / LIMIT sit at fixed places left of the widest "100%", so nothing jumps and SAVE no longer overlaps CPU.
- **Shortcut / hold lists (087, 088, 098, 100, 104, 106, 146, 148, 152, 154):** the CPU change, and the list's `n/N` counter ends at x 224 (was 225).
- **STEP EDIT (116, 117, 138-140, 165-170):** the knob page `1/2` / `2/2` leaves the knob row (it touched the COND / LOCK ring) and ends header line 2: `S05  C4  1/2`.
- **175 BATTERY on USB:** ON USB POWER (was USB POWER) and `--%` instead of a number (the reading on USB is the charging voltage). The fill stays green and the dot stays hidden.

Overlap re-check over x 228-235, y 33-40 on all 180 screens (text drawn vs not drawn): 0 screens with text pixels there (29 before); only rules, frames, dial rings and the dot remain.

## rc13 UI review3

- `175_rc13_battery_usb.ppm` only: on USB power (ON USB POWER, `--%`) the battery outline is drawn empty, with no fill bar, because the level is unknown there.
