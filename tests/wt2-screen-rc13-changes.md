# rc13 screen golden changes (cards 971 knob restyle, 972 PRESETS)

Baseline: rc12 `541b6f5` (its 173 screens re-rendered in the rc12 worktree). rc13 changes only WT-2 colours of the knobs and the two PRESETS screens.

128 changed; 2 new; 2 removed; 43 byte-identical; 173 screens checked.

## What changed in the pixels

- Every knob's dial track: dim green RGB(0,80,16) -> grey RGB(74,74,82) (RGB565 0x4A4A), on the page dials, the sequencer's small dials and the popup knobs (metronome, transpose). The orange value arc (C_AMB 245,160,64 / C_KARC 246,161,65) is unchanged.
- The modulation (LFO, envelope, any source) range ring outside a knob: blue RGB(40,100,200) -> terminal green RGB(64,255,96) (C_TERM_FG); the moving 'now' dot on it: light blue RGB(170,215,255) -> white.
- Anti-aliased value text that overlaps a track blends with grey instead of green (A TABLE / B TABLE, SAVE WHAT: a few dozen edge pixels).
- Every pixel change was checked by script to be one of the three colour swaps above or such edge blending, except the two new screens.

## Removed / new (card 972)

- Removed `107_toast_table_osc_a.ppm`, `108_toast_table_osc_b.ppm`: PRESETS no longer changes a wavetable on WT-2, so the table toast cannot appear.
- New `107_presets_next_osc_a.ppm`: PRESETS turned on OSC A loads the next preset (name top right).
- New `108_presets_next_steps.ppm`: PRESETS turned on the step sequencer loads the next preset; the page and mode stay. The script restores the sound afterwards, so later screens are drawn from the same state as rc12.

## Changed (screen / pixels)

- `018_first_screen.ppm`: 2924
- `019_page_perform.ppm`: 2924
- `020_page_osc_a.ppm`: 826
- `021_page_a_warp.ppm`: 1368
- `022_page_a_table.ppm`: 1336
- `023_page_a_tune.ppm`: 1368
- `024_page_filter.ppm`: 2305
- `025_page_f1_setup.ppm`: 361
- `026_page_filter_2.ppm`: 2225
- `027_page_f2_setup.ppm`: 2188
- `028_page_flt_route.ppm`: 1940
- `029_page_osc_b.ppm`: 633
- `030_page_b_warp.ppm`: 1368
- `031_page_b_table.ppm`: 1272
- `032_page_b_tune.ppm`: 1310
- `033_page_sub.ppm`: 2184
- `034_page_sub_2.ppm`: 2056
- `035_page_noise.ppm`: 2782
- `036_page_noise_2.ppm`: 2544
- `037_page_amp_env.ppm`: 886
- `038_page_amp_env_2.ppm`: 1462
- `039_page_env_2.ppm`: 2330
- `040_page_env_3.ppm`: 2330
- `041_page_env_2_goes_to.ppm`: 1457
- `042_page_env_3_goes_to.ppm`: 1457
- `043_page_lfo_1.ppm`: 2800
- `044_page_lfo_1_goes_to.ppm`: 2075
- `045_page_lfo_2.ppm`: 2620
- `046_page_lfo_2_goes_to.ppm`: 2188
- `049_page_mod_1.ppm`: 2017
- `050_page_mod_2.ppm`: 1680
- `051_page_mod_3.ppm`: 2188
- `052_page_mod_4.ppm`: 2188
- `053_page_mod_5.ppm`: 2188
- `054_page_mod_6.ppm`: 2188
- `055_page_mod_7.ppm`: 2188
- `056_page_mod_8.ppm`: 2188
- `058_page_pattern.ppm`: 2752
- `059_page_generate.ppm`: 1885
- `060_page_pattern_length.ppm`: 2188
- `061_page_remove_bars.ppm`: 2193
- `062_page_pattern_2.ppm`: 2188
- `063_page_play_setup.ppm`: 1220
- `064_page_save.ppm`: 1215
- `065_page_synth_fx.ppm`: 2693
- `066_page_synth_fx_2.ppm`: 380
- `067_page_chorus.ppm`: 2294
- `068_page_compress.ppm`: 731
- `069_page_delay.ppm`: 1883
- `070_page_delay_2.ppm`: 1759
- `071_page_tape.ppm`: 1092
- `072_page_reverb.ppm`: 1664
- `073_page_reverb_2.ppm`: 1831
- `074_page_eq.ppm`: 2178
- `075_page_eq_2.ppm`: 2253
- `076_page_fx_reset.ppm`: 731
- `077_page_arp.ppm`: 2479
- `078_page_arp_2.ppm`: 1764
- `079_page_voice.ppm`: 2484
- `080_page_unison.ppm`: 731
- `081_page_scale.ppm`: 2193
- `082_page_midi.ppm`: 1462
- `083_page_sync.ppm`: 731
- `085_page_levels.ppm`: 857
- `087_sel_list_top.ppm`: 86
- `089_header_scale_on.ppm`: 2309
- `090_header_cpu_save.ppm`: 2309
- `091_patch_changed.ppm`: 989
- `092_effect_bypassed.ppm`: 2294
- `093_synth_fx2_clip_active.ppm`: 545
- `094_synth_fx2_clip_inactive.ppm`: 545
- `095_osc_b_off.ppm`: 1220
- `096_sync_waiting.ppm`: 361
- `097_sync_locked.ppm`: 361
- `098_shortcuts_sel.ppm`: 44
- `099_shortcuts_edit.ppm`: 989
- `100_shortcuts_home.ppm`: 109
- `101_shortcuts_arp.ppm`: 1147
- `102_shortcuts_fx.ppm`: 130
- `103_shortcuts_env.ppm`: 478
- `104_shortcuts_lfo.ppm`: 130
- `106_shortcuts_glo.ppm`: 132
- `109_toast_panic.ppm`: 1819
- `118_steps_rec.ppm`: 1434
- `120_pattern2_cleared.ppm`: 1457
- `121_generate_rolled.ppm`: 1154
- `122_length_doubled.ppm`: 1177
- `123_save_patch.ppm`: 1235
- `124_save_naming.ppm`: 1230
- `125_save_armed.ppm`: 1230
- `126_save_saved.ppm`: 1230
- `127_save_what_patterns.ppm`: 1147
- `128_save_what_setup.ppm`: 1049
- `129_save_what_all.ppm`: 967
- `130_save_what_erase.ppm`: 888
- `131_save_erased.ppm`: 888
- `132_save_failed.ppm`: 1230
- `133_update_mode_countdown.ppm`: 2225
- `134_rc6_metronome_off.ppm`: 581
- `135_rc6_metronome_on.ppm`: 95
- `137_rc6_transpose_d_sharp.ppm`: 106
- `138_rc10_step_edit.ppm`: 555
- `139_rc10_step_edit_page2.ppm`: 1648
- `140_rc10_step_edit_cond.ppm`: 621
- `141_rc8_filter2_lp24.ppm`: 1869
- `142_rc8_filter2_vowel.ppm`: 1384
- `143_rc8_f2_setup.ppm`: 1346
- `144_rc8_f1_setup.ppm`: 731
- `145_rc8_filter_routes.ppm`: 1451
- `147_rc8_list_EDIT.ppm`: 1125
- `148_rc8_list_HOME.ppm`: 132
- `149_rc8_list_ARP.ppm`: 1147
- `150_rc8_list_FX.ppm`: 130
- `151_rc8_list_ENV.ppm`: 507
- `152_rc8_list_LFO.ppm`: 130
- `154_rc8_list_GLO.ppm`: 130
- `155_rc8_effects_reset.ppm`: 492
- `157_rc8_save_confirm.ppm`: 1199
- `158_rc8_metronome_reference.ppm`: 95
- `160_rc8_transpose.ppm`: 106
- `161_rc10_step_entry.ppm`: 1434
- `162_rc10_accent.ppm`: 163
- `165_rc12_step_edit_lock.ppm`: 1391
- `166_rc12_step_edit_lock_off.ppm`: 1648
- `167_rc12_step_edit_lock_wide.ppm`: 1632
- `168_rc12_lock_pick.ppm`: 1648
- `169_rc12_lock_needs_note.ppm`: 1648
- `170_rc12_locks_cleared.ppm`: 1648

Audio goldens, the 206 parameters, the patch format, SysEx and both wasm builds are unchanged.
