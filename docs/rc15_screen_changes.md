# WT-2 rc15 screen golden changes

Base: rc14 `e35f559` (rendered from a detached worktree at HEAD; reproduces all 182 rc14 goldens). New: branch `cursor/wt2j-rc15` working tree. 215 screens, 0 failed.

- Byte-identical, same number: 26
- Byte-identical, renumbered only (one fewer page before them): 59
- Page counter only (`n/69` to `n/68`, and the page number where it moved), with any renumbering: 73
- Real content changes: 23
- New rc15 screens: 34
- Removed: 038_page_amp_env_2.ppm (AMP ENV 2 page is gone, #1050)

## Content changes

| rc14 | rc15 | Changed area (x0,y0,x1,y1) | Why |
|---|---|---|---|
| 037_page_amp_env.ppm | 037_page_amp_env.ppm | [0, 29, 240, 238] | #1050 ADSR graph + A/D/S/R knobs + DELAY/HOLD hint rows |
| 039_page_env_2.ppm | 038_page_env_2.ppm | [0, 29, 240, 238] | #1050 same |
| 040_page_env_3.ppm | 039_page_env_3.ppm | [0, 29, 240, 238] | #1050 same |
| 065_page_synth_fx.ppm | 064_page_synth_fx.ppm | [12, 6, 151, 38] | #1052 header pill (only change) |
| 066_page_synth_fx_2.ppm | 065_page_synth_fx_2.ppm | [12, 6, 168, 38] | #1052 header pill (only change) |
| 067_page_chorus.ppm | 066_page_chorus.ppm | [12, 6, 135, 37] | #1052 header pill (only change) |
| 068_page_compress.ppm | 067_page_compress.ppm | [6, 6, 159, 38] | #1052 header pill (only change) |
| 069_page_delay.ppm | 068_page_delay.ppm | [12, 6, 121, 38] | #1052 header pill (only change) |
| 070_page_delay_2.ppm | 069_page_delay_2.ppm | [12, 6, 208, 237] | #1056 LO CUT / HI CUT / RETURN / TYPE + pill |
| 071_page_tape.ppm | 070_page_tape.ppm | [12, 6, 109, 38] | #1052 header pill (only change) |
| 072_page_reverb.ppm | 071_page_reverb.ppm | [12, 6, 206, 237] | #1058 SYNTH SEND / SPACE / DECAY / RETURN + pill |
| 073_page_reverb_2.ppm | 072_page_reverb_2.ppm | [12, 6, 204, 237] | #1058 PRE-DELAY / TONE / LO CUT, K4 empty + pill |
| 074_page_eq.ppm | 073_page_eq.ppm | [12, 6, 215, 239] | #1052 EQ ON knob removed (K4 free) + pill |
| 075_page_eq_2.ppm | 074_page_eq_2.ppm | [12, 6, 101, 38] | #1052 header pill (only change) |
| 092_effect_bypassed.ppm | 091_effect_bypassed.ppm | [12, 6, 135, 112] | #1052 knob keeps amount, pill reads OFF |
| 093_synth_fx2_clip_active.ppm | 092_synth_fx2_clip_active.ppm | [12, 6, 168, 38] | #1052 header pill (only change) |
| 094_synth_fx2_clip_inactive.ppm | 093_synth_fx2_clip_inactive.ppm | [12, 6, 168, 38] | #1052 header pill (only change) |
| 099_shortcuts_edit.ppm | 098_shortcuts_edit.ppm | [11, 44, 229, 192] | SUB/NOISE now on EDIT list |
| 100_shortcuts_home.ppm | 099_shortcuts_home.ppm | [11, 38, 229, 202] | FILTER list loses SUB/NOISE (5 items) |
| 102_shortcuts_fx.ppm | 101_shortcuts_fx.ppm | [105, 6, 151, 22] | #1052 pill visible behind the FX list |
| 149_rc8_list_EDIT.ppm | 148_rc8_list_EDIT.ppm | [11, 44, 229, 192] | SUB/NOISE now on EDIT list |
| 150_rc8_list_HOME.ppm | 149_rc8_list_HOME.ppm | [11, 38, 229, 202] | FILTER list loses SUB/NOISE (5 items) |
| 152_rc8_list_FX.ppm | 151_rc8_list_FX.ppm | [105, 6, 151, 22] | #1052 pill visible behind the FX list |

## New rc15 screens

- 181_rc15_amp_env_zero.ppm
- 182_rc15_amp_env_max.ppm
- 183_rc15_amp_env_delay_hold.ppm
- 184_rc15_amp_env_lit.ppm
- 185_rc15_env_2_zero.ppm
- 186_rc15_env_2_max.ppm
- 187_rc15_env_2_delay_hold.ppm
- 188_rc15_env_2_lit.ppm
- 189_rc15_env_3_zero.ppm
- 190_rc15_env_3_max.ppm
- 191_rc15_env_3_delay_hold.ppm
- 192_rc15_env_3_lit.ppm
- 193_rc15_synth_fx_on.ppm
- 194_rc15_synth_fx_off.ppm
- 195_rc15_synth_fx_2_on.ppm
- 196_rc15_synth_fx_2_off.ppm
- 197_rc15_chorus_on.ppm
- 198_rc15_chorus_off.ppm
- 199_rc15_compress_on.ppm
- 200_rc15_compress_off.ppm
- 201_rc15_delay_on.ppm
- 202_rc15_delay_off.ppm
- 203_rc15_delay_2_on.ppm
- 204_rc15_delay_2_off.ppm
- 205_rc15_tape_on.ppm
- 206_rc15_tape_off.ppm
- 207_rc15_reverb_on.ppm
- 208_rc15_reverb_off.ppm
- 209_rc15_reverb_2_on.ppm
- 210_rc15_reverb_2_off.ppm
- 211_rc15_eq_on.ppm
- 212_rc15_eq_off.ppm
- 213_rc15_eq_2_on.ppm
- 214_rc15_eq_2_off.ppm

## Page counter only

- 018_first_screen.ppm -> 018_first_screen.ppm
- 019_page_perform.ppm -> 019_page_perform.ppm
- 024_page_filter.ppm -> 024_page_filter.ppm
- 025_page_f1_setup.ppm -> 025_page_f1_setup.ppm
- 026_page_filter_2.ppm -> 026_page_filter_2.ppm
- 027_page_f2_setup.ppm -> 027_page_f2_setup.ppm
- 028_page_flt_route.ppm -> 028_page_flt_route.ppm
- 033_page_sub.ppm -> 033_page_sub.ppm
- 034_page_sub_2.ppm -> 034_page_sub_2.ppm
- 035_page_noise.ppm -> 035_page_noise.ppm
- 036_page_noise_2.ppm -> 036_page_noise_2.ppm
- 041_page_env_2_goes_to.ppm -> 040_page_env_2_goes_to.ppm
- 042_page_env_3_goes_to.ppm -> 041_page_env_3_goes_to.ppm
- 043_page_lfo_1.ppm -> 042_page_lfo_1.ppm
- 044_page_lfo_1_goes_to.ppm -> 043_page_lfo_1_goes_to.ppm
- 045_page_lfo_2.ppm -> 044_page_lfo_2.ppm
- 046_page_lfo_2_goes_to.ppm -> 045_page_lfo_2_goes_to.ppm
- 047_page_shape_draw.ppm -> 046_page_shape_draw.ppm
- 048_page_shape_curve.ppm -> 047_page_shape_curve.ppm
- 049_page_mod_1.ppm -> 048_page_mod_1.ppm
- 050_page_mod_2.ppm -> 049_page_mod_2.ppm
- 051_page_mod_3.ppm -> 050_page_mod_3.ppm
- 052_page_mod_4.ppm -> 051_page_mod_4.ppm
- 053_page_mod_5.ppm -> 052_page_mod_5.ppm
- 054_page_mod_6.ppm -> 053_page_mod_6.ppm
- 055_page_mod_7.ppm -> 054_page_mod_7.ppm
- 056_page_mod_8.ppm -> 055_page_mod_8.ppm
- 058_page_pattern.ppm -> 057_page_pattern.ppm
- 059_page_generate.ppm -> 058_page_generate.ppm
- 060_page_pattern_length.ppm -> 059_page_pattern_length.ppm
- 061_page_remove_bars.ppm -> 060_page_remove_bars.ppm
- 062_page_pattern_2.ppm -> 061_page_pattern_2.ppm
- 063_page_play_setup.ppm -> 062_page_play_setup.ppm
- 064_page_save.ppm -> 063_page_save.ppm
- 076_page_fx_reset.ppm -> 075_page_fx_reset.ppm
- 077_page_arp.ppm -> 076_page_arp.ppm
- 078_page_arp_2.ppm -> 077_page_arp_2.ppm
- 079_page_voice.ppm -> 078_page_voice.ppm
- 080_page_unison.ppm -> 079_page_unison.ppm
- 081_page_scale.ppm -> 080_page_scale.ppm
- 082_page_midi.ppm -> 081_page_midi.ppm
- 083_page_sync.ppm -> 082_page_sync.ppm
- 084_page_performance.ppm -> 083_page_performance.ppm
- 085_page_levels.ppm -> 084_page_levels.ppm
- 086_page_about.ppm -> 085_page_about.ppm
- 089_header_scale_on.ppm -> 088_header_scale_on.ppm
- 090_header_cpu_save.ppm -> 089_header_cpu_save.ppm
- 096_sync_waiting.ppm -> 095_sync_waiting.ppm
- 097_sync_locked.ppm -> 096_sync_locked.ppm
- 110_toast_panic.ppm -> 109_toast_panic.ppm
- 111_toast_lfo_shape.ppm -> 110_toast_lfo_shape.ppm
- 112_shape_draw_point1.ppm -> 111_shape_draw_point1.ppm
- 113_shape_curve_point1.ppm -> 112_shape_curve_point1.ppm
- 121_pattern2_cleared.ppm -> 120_pattern2_cleared.ppm
- 122_generate_rolled.ppm -> 121_generate_rolled.ppm
- 123_length_doubled.ppm -> 122_length_doubled.ppm
- 124_save_patch.ppm -> 123_save_patch.ppm
- 125_save_naming.ppm -> 124_save_naming.ppm
- 127_save_saved.ppm -> 126_save_saved.ppm
- 128_save_what_patterns.ppm -> 127_save_what_patterns.ppm
- 129_save_what_setup.ppm -> 128_save_what_setup.ppm
- 130_save_what_all.ppm -> 129_save_what_all.ppm
- 131_save_what_erase.ppm -> 130_save_what_erase.ppm
- 133_save_erased.ppm -> 132_save_erased.ppm
- 134_save_failed.ppm -> 133_save_failed.ppm
- 135_update_mode_countdown.ppm -> 134_update_mode_countdown.ppm
- 143_rc8_filter2_lp24.ppm -> 142_rc8_filter2_lp24.ppm
- 144_rc8_filter2_vowel.ppm -> 143_rc8_filter2_vowel.ppm
- 145_rc8_f2_setup.ppm -> 144_rc8_f2_setup.ppm
- 146_rc8_f1_setup.ppm -> 145_rc8_f1_setup.ppm
- 147_rc8_filter_routes.ppm -> 146_rc8_filter_routes.ppm
- 157_rc8_effects_reset.ppm -> 156_rc8_effects_reset.ppm
- 181_rc13_low_dot_page.ppm -> 180_rc13_low_dot_page.ppm

## Renumbered only (byte-identical)

- 057_page_steps.ppm -> 056_page_steps.ppm
- 087_sel_list_top.ppm -> 086_sel_list_top.ppm
- 088_sel_list_scrolled.ppm -> 087_sel_list_scrolled.ppm
- 091_patch_changed.ppm -> 090_patch_changed.ppm
- 095_osc_b_off.ppm -> 094_osc_b_off.ppm
- 098_shortcuts_sel.ppm -> 097_shortcuts_sel.ppm
- 101_shortcuts_arp.ppm -> 100_shortcuts_arp.ppm
- 103_shortcuts_env.ppm -> 102_shortcuts_env.ppm
- 104_shortcuts_lfo.ppm -> 103_shortcuts_lfo.ppm
- 105_shortcuts_seq.ppm -> 104_shortcuts_seq.ppm
- 106_shortcuts_glo.ppm -> 105_shortcuts_glo.ppm
- 107_shortcuts_glo_mid.ppm -> 106_shortcuts_glo_mid.ppm
- 108_presets_next_osc_a.ppm -> 107_presets_next_osc_a.ppm
- 109_presets_next_steps.ppm -> 108_presets_next_steps.ppm
- 114_steps_empty.ppm -> 113_steps_empty.ppm
- 115_steps_pattern.ppm -> 114_steps_pattern.ppm
- 116_steps_held.ppm -> 115_steps_held.ppm
- 117_steps_page2.ppm -> 116_steps_page2.ppm
- 118_steps_playing.ppm -> 117_steps_playing.ppm
- 119_steps_rec.ppm -> 118_steps_rec.ppm
- 120_steps_loop_bar.ppm -> 119_steps_loop_bar.ppm
- 126_save_armed.ppm -> 125_save_armed.ppm
- 132_save_erase_confirm.ppm -> 131_save_erase_confirm.ppm
- 136_rc6_metronome_off.ppm -> 135_rc6_metronome_off.ppm
- 137_rc6_metronome_on.ppm -> 136_rc6_metronome_on.ppm
- 138_rc6_count_in.ppm -> 137_rc6_count_in.ppm
- 139_rc6_transpose_d_sharp.ppm -> 138_rc6_transpose_d_sharp.ppm
- 140_rc10_step_edit.ppm -> 139_rc10_step_edit.ppm
- 141_rc10_step_edit_page2.ppm -> 140_rc10_step_edit_page2.ppm
- 142_rc10_step_edit_cond.ppm -> 141_rc10_step_edit_cond.ppm
- 148_rc8_list_SEL.ppm -> 147_rc8_list_SEL.ppm
- 151_rc8_list_ARP.ppm -> 150_rc8_list_ARP.ppm
- 153_rc8_list_ENV.ppm -> 152_rc8_list_ENV.ppm
- 154_rc8_list_LFO.ppm -> 153_rc8_list_LFO.ppm
- 155_rc8_list_SEQ.ppm -> 154_rc8_list_SEQ.ppm
- 156_rc8_list_GLO.ppm -> 155_rc8_list_GLO.ppm
- 158_rc8_pattern_popup.ppm -> 157_rc8_pattern_popup.ppm
- 159_rc8_save_confirm.ppm -> 158_rc8_save_confirm.ppm
- 160_rc8_metronome_reference.ppm -> 159_rc8_metronome_reference.ppm
- 161_rc8_count_in.ppm -> 160_rc8_count_in.ppm
- 162_rc8_transpose.ppm -> 161_rc8_transpose.ppm
- 163_rc10_step_entry.ppm -> 162_rc10_step_entry.ppm
- 164_rc10_accent.ppm -> 163_rc10_accent.ppm
- 165_rc10_grid.ppm -> 164_rc10_grid.ppm
- 166_rc10_grid_playhead_accent.ppm -> 165_rc10_grid_playhead_accent.ppm
- 167_rc12_step_edit_lock.ppm -> 166_rc12_step_edit_lock.ppm
- 168_rc12_step_edit_lock_off.ppm -> 167_rc12_step_edit_lock_off.ppm
- 169_rc12_step_edit_lock_wide.ppm -> 168_rc12_step_edit_lock_wide.ppm
- 170_rc12_lock_pick.ppm -> 169_rc12_lock_pick.ppm
- 171_rc12_lock_needs_note.ppm -> 170_rc12_lock_needs_note.ppm
- 172_rc12_locks_cleared.ppm -> 171_rc12_locks_cleared.ppm
- 173_rc12_grid_locks.ppm -> 172_rc12_grid_locks.ppm
- 174_rc12_grid_playhead_lock.ppm -> 173_rc12_grid_playhead_lock.ppm
- 175_rc13_battery.ppm -> 174_rc13_battery.ppm
- 176_rc13_battery_low.ppm -> 175_rc13_battery_low.ppm
- 177_rc13_battery_usb.ppm -> 176_rc13_battery_usb.ppm
- 178_rc13_battery_alert_off.ppm -> 177_rc13_battery_alert_off.ppm
- 179_rc13_low_dot_grid.ppm -> 178_rc13_low_dot_grid.ppm
- 180_rc13_low_dot_popup.ppm -> 179_rc13_low_dot_popup.ppm
