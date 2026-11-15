# WT-2 rc18 screen golden changes (cards #1406, #1407, #1408, #1409, #1414)

Base: rc17 `83a79e5` goldens (227, all reproduced by the rc17 build before any change). New: branch `claude/wt2j-rc18`. 258 screens.

- Byte-identical, same number: 18
- Byte-identical, renumbered only: 34
- Page counter only (`n/69` to `n/71`: MOD MATRIX is page 2, METRONOME page 47), with any renumbering: 125
- Real content changes: 50
- New: 31 (the two new pages in the page list, 29 rc18 screens appended as 229..257)
- Removed: 0

Screens after 019 are one number later (MOD MATRIX is 020), and after METRONOME's page two later.

## Content changes

| rc17 | rc18 | Changed area (x0,y0,x1,y1) | Why |
|---|---|---|---|
| 018_first_screen.ppm | 018_first_screen.ppm | [0, 29, 239, 237] | PERFORM is the macro rows (card #1408); counter |
| 019_page_perform.ppm | 019_page_perform.ppm | [0, 29, 239, 237] | PERFORM is the macro rows: each macro's dial, name and destinations (card #1408); counter |
| 020_page_osc_a.ppm | 021_page_osc_a.ppm | [12, 75, 227, 205] | live waveform one frame later (a page was added before it); counter in the title is unchanged |
| 021_page_a_warp.ppm | 022_page_a_warp.ppm | [10, 73, 230, 139] | same (live waveform) |
| 023_page_a_tune.ppm | 024_page_a_tune.ppm | [11, 72, 231, 136] | same (live waveform) |
| 024_page_filter.ppm | 025_page_filter.ppm | [6, 29, 191, 105] | CUTOFF names its modulation source under the value (card #1408); counter |
| 041_page_env_2_goes_to.ppm | 042_page_env_2_goes_to.ppm | [12, 29, 210, 219] | slot info lines bottom right: NOT ASSIGNED, n OF 8 FREE, GLO: MOD MATRIX (card #1407); counter |
| 042_page_env_3_goes_to.ppm | 043_page_env_3_goes_to.ppm | [12, 29, 210, 219] | same |
| 044_page_lfo_1_goes_to.ppm | 045_page_lfo_1_goes_to.ppm | [12, 29, 210, 219] | same (MOD SLOT n when assigned) |
| 046_page_lfo_2_goes_to.ppm | 047_page_lfo_2_goes_to.ppm | [12, 29, 210, 219] | same |
| 057_page_steps.ppm | 058_page_steps.ppm | [4, 145, 234, 237] | the grid's knob row is four dials, PAT LEN / RATE / BPM / METRONOME; new hint rows (cards #1406, #1414) |
| 089_header_scale_on.ppm | 091_header_scale_on.ppm | [6, 29, 191, 105] | CUTOFF's source tag; counter |
| 090_header_cpu_save.ppm | 092_header_cpu_save.ppm | [6, 29, 191, 105] | CUTOFF's source tag; counter |
| 091_patch_changed.ppm | 093_patch_changed.ppm | [17, 197, 42, 205] | WT POS names its source (small dial) |
| 095_osc_b_off.ppm | 097_osc_b_off.ppm | [77, 197, 102, 205] | WT POS names its source (small dial) |
| 104_shortcuts_seq.ppm | 106_shortcuts_seq.ppm | [11, 52, 228, 183] | SEQ's list gains METRONOME (7 rows) |
| 105_shortcuts_glo.ppm | 107_shortcuts_glo.ppm | [6, 6, 170, 201] | GLOBAL's list gains MOD MATRIX (10 rows, 9 shown); the page behind is MOD MATRIX |
| 106_shortcuts_glo_mid.ppm | 108_shortcuts_glo_mid.ppm | [69, 40, 162, 201] | GLOBAL's list gains MOD MATRIX |
| 108_presets_next_steps.ppm | 110_presets_next_steps.ppm | [4, 150, 234, 237] | grid dials and hints |
| 113_steps_empty.ppm | 115_steps_empty.ppm | [4, 145, 234, 237] | grid dials and hints |
| 114_steps_pattern.ppm | 116_steps_pattern.ppm | [4, 145, 234, 237] | grid dials and hints |
| 115_steps_held.ppm | 117_steps_held.ppm | [4, 145, 230, 237] | the held step's four dials (NOTE / VEL / NOTE LEN / GATE) and its hint rows |
| 116_steps_page2.ppm | 118_steps_page2.ppm | [8, 20, 231, 237] | STEP EDIT header 1/3; OCT -/+ KNOBS hint |
| 117_steps_playing.ppm | 119_steps_playing.ppm | [8, 20, 231, 237] | STEP EDIT header 1/3; OCT -/+ KNOBS hint |
| 118_steps_rec.ppm | 120_steps_rec.ppm | [29, 186, 187, 237] | STEP ENTRY: NOTE LEN label; hints REC NEXT STEP, SEQ DONE |
| 119_steps_loop_bar.ppm | 121_steps_loop_bar.ppm | [4, 20, 234, 237] | LOOP BAR n moved to header line 2; grid dials and hints |
| 125_save_armed.ppm | 127_save_armed.ppm | [46, 59, 201, 180] | confirm text: THIS SOUND ONLY, TO U1 / SLOT U1 IS EMPTY (card #1409) |
| 127_save_what_patterns.ppm | 129_save_what_patterns.ppm | [12, 29, 125, 117] | WHAT = ALL PATTERNS (6 choices now); counter |
| 128_save_what_setup.ppm | 130_save_what_setup.ppm | [12, 29, 101, 96] | WHAT knob position (6 choices); counter |
| 129_save_what_all.ppm | 131_save_what_all.ppm | [12, 29, 112, 111] | WHAT knob position (6 choices); counter |
| 131_save_erase_confirm.ppm | 133_save_erase_confirm.ppm | [61, 91, 176, 118] | confirm text: EMPTIES PATCH SLOT U1 / ERASES: name |
| 139_rc10_step_edit.ppm | 141_rc10_step_edit.ppm | [8, 20, 231, 237] | header 1/3; OCT -/+ KNOBS hint |
| 140_rc10_step_edit_page2.ppm | 142_rc10_step_edit_page2.ppm | [8, 20, 231, 237] | header 2/3; NOTE LEN label; OCT -/+ KNOBS hint |
| 141_rc10_step_edit_cond.ppm | 143_rc10_step_edit_cond.ppm | [8, 20, 231, 237] | header 1/3; OCT -/+ KNOBS hint |
| 152_rc8_list_SEQ.ppm | 154_rc8_list_SEQ.ppm | [11, 52, 228, 183] | SEQ's list gains METRONOME (7 rows) |
| 153_rc8_list_GLO.ppm | 155_rc8_list_GLO.ppm | [69, 56, 170, 201] | GLOBAL's list gains MOD MATRIX |
| 155_rc8_pattern_popup.ppm | 157_rc8_pattern_popup.ppm | [4, 150, 234, 237] | grid dials and hints behind the toast |
| 156_rc8_save_confirm.ppm | 158_rc8_save_confirm.ppm | [46, 59, 201, 180] | same confirm text |
| 160_rc10_step_entry.ppm | 162_rc10_step_entry.ppm | [29, 186, 187, 237] | STEP ENTRY: NOTE LEN label; hints REC NEXT STEP, SEQ DONE |
| 162_rc10_grid.ppm | 164_rc10_grid.ppm | [4, 145, 234, 237] | grid dials and hints |
| 163_rc10_grid_playhead_accent.ppm | 165_rc10_grid_playhead_accent.ppm | [4, 145, 234, 237] | grid dials and hints |
| 164_rc12_step_edit_lock.ppm | 166_rc12_step_edit_lock.ppm | [8, 20, 231, 237] | header 2/3; NOTE LEN; hints |
| 165_rc12_step_edit_lock_off.ppm | 167_rc12_step_edit_lock_off.ppm | [8, 20, 231, 237] | same |
| 166_rc12_step_edit_lock_wide.ppm | 168_rc12_step_edit_lock_wide.ppm | [8, 20, 231, 237] | same |
| 167_rc12_lock_pick.ppm | 169_rc12_lock_pick.ppm | [8, 20, 231, 237] | same |
| 168_rc12_lock_needs_note.ppm | 170_rc12_lock_needs_note.ppm | [8, 20, 231, 237] | same |
| 169_rc12_locks_cleared.ppm | 171_rc12_locks_cleared.ppm | [8, 20, 231, 237] | same |
| 170_rc12_grid_locks.ppm | 172_rc12_grid_locks.ppm | [4, 145, 234, 237] | grid dials and hints |
| 171_rc12_grid_playhead_lock.ppm | 173_rc12_grid_playhead_lock.ppm | [4, 145, 234, 237] | grid dials and hints |
| 176_rc13_low_dot_grid.ppm | 178_rc13_low_dot_grid.ppm | [4, 145, 234, 237] | grid dials and hints |

## New

- 020_page_mod_matrix.ppm
- 065_page_metronome.ppm
- 229_rc18_grid.ppm
- 230_rc18_grid_held.ppm
- 231_rc18_step_edit_page1.ppm
- 232_rc18_step_edit_page3.ppm
- 233_rc18_step_entry.ppm
- 234_rc18_step_entry_rec_twice.ppm
- 235_rc18_grid_shifted.ppm
- 236_rc18_grid_rec_live.ppm
- 237_rc18_metronome_page.ppm
- 238_rc18_seq_list.ppm
- 239_rc18_perform_macros.ppm
- 240_rc18_mod_matrix.ppm
- 241_rc18_glo_list.ppm
- 242_rc18_dial_source_filter.ppm
- 243_rc18_dial_source_delay.ppm
- 244_rc18_dial_source_osc_a.ppm
- 245_rc18_goes_to_full_page.ppm
- 246_rc18_goes_to_full_toast.ppm
- 247_rc18_goes_to_slot.ppm
- 248_rc18_save_pattern.ppm
- 249_rc18_save_pattern_confirm.ppm
- 250_rc18_save_pattern_saved.ppm
- 251_rc18_save_pattern_replaces.ppm
- 252_rc18_save_all_patterns_confirm.ppm
- 253_rc18_save_patch_confirm.ppm
- 254_rc18_save_all_confirm.ppm

## Page counter only

026_page_f1_setup.ppm, 027_page_filter_2.ppm, 028_page_f2_setup.ppm, 029_page_flt_route.ppm, 034_page_sub.ppm, 035_page_sub_2.ppm, 036_page_noise.ppm, 037_page_noise_2.ppm, 038_page_amp_env.ppm, 039_page_env_2.ppm, 040_page_env_3.ppm, 041_page_env_hold.ppm, 044_page_lfo_1.ppm, 046_page_lfo_2.ppm, 048_page_shape_draw.ppm, 049_page_shape_curve.ppm, 050_page_mod_1.ppm, 051_page_mod_2.ppm, 052_page_mod_3.ppm, 053_page_mod_4.ppm, 054_page_mod_5.ppm, 055_page_mod_6.ppm, 056_page_mod_7.ppm, 057_page_mod_8.ppm, 059_page_pattern.ppm, 060_page_generate.ppm, 061_page_pattern_length.ppm, 062_page_remove_bars.ppm, 063_page_pattern_2.ppm, 064_page_play_setup.ppm, 066_page_save.ppm, 067_page_synth_fx.ppm, 068_page_synth_fx_2.ppm, 069_page_chorus.ppm, 070_page_compress.ppm, 071_page_delay.ppm, 072_page_delay_2.ppm, 073_page_tape.ppm, 074_page_reverb.ppm, 075_page_reverb_2.ppm, 076_page_eq.ppm, 077_page_eq_2.ppm, 078_page_fx_reset.ppm, 079_page_arp.ppm, 080_page_arp_2.ppm, 081_page_voice.ppm, 082_page_unison.ppm, 083_page_scale.ppm, 084_page_midi.ppm, 085_page_sync.ppm, 086_page_performance.ppm, 087_page_levels.ppm, 088_page_about.ppm, 094_effect_bypassed.ppm, 095_synth_fx2_clip_active.ppm, 096_synth_fx2_clip_inactive.ppm, 098_sync_waiting.ppm, 099_sync_locked.ppm, 111_toast_panic.ppm, 112_toast_lfo_shape.ppm, 113_shape_draw_point1.ppm, 114_shape_curve_point1.ppm, 122_pattern2_cleared.ppm, 123_generate_rolled.ppm, 124_length_doubled.ppm, 125_save_patch.ppm, 126_save_naming.ppm, 128_save_saved.ppm, 132_save_what_erase.ppm, 134_save_erased.ppm, 135_save_failed.ppm, 136_update_mode_countdown.ppm, 137_rc6_metronome_off.ppm, 138_rc6_metronome_on.ppm, 139_rc6_count_in.ppm, 140_rc6_transpose_d_sharp.ppm, 144_rc8_filter2_lp24.ppm, 145_rc8_filter2_vowel.ppm, 146_rc8_f2_setup.ppm, 147_rc8_f1_setup.ppm, 148_rc8_filter_routes.ppm, 156_rc8_effects_reset.ppm, 159_rc8_metronome_reference.ppm, 160_rc8_count_in.ppm, 161_rc8_transpose.ppm, 179_rc13_low_dot_popup.ppm, 180_rc13_low_dot_page.ppm, 181_rc15_amp_env_zero.ppm, 182_rc15_amp_env_max.ppm, 183_rc15_amp_env_delay_hold.ppm, 184_rc15_amp_env_lit.ppm, 185_rc15_env_2_zero.ppm, 186_rc15_env_2_max.ppm, 187_rc15_env_2_delay_hold.ppm, 188_rc15_env_2_lit.ppm, 189_rc15_env_3_zero.ppm, 190_rc15_env_3_max.ppm, 191_rc15_env_3_delay_hold.ppm, 192_rc15_env_3_lit.ppm, 193_rc15_synth_fx_on.ppm, 194_rc15_synth_fx_off.ppm, 195_rc15_synth_fx_2_on.ppm, 196_rc15_synth_fx_2_off.ppm, 197_rc15_chorus_on.ppm, 198_rc15_chorus_off.ppm, 199_rc15_compress_on.ppm, 200_rc15_compress_off.ppm, 201_rc15_delay_on.ppm, 202_rc15_delay_off.ppm, 203_rc15_delay_2_on.ppm, 204_rc15_delay_2_off.ppm, 205_rc15_tape_on.ppm, 206_rc15_tape_off.ppm, 207_rc15_reverb_on.ppm, 208_rc15_reverb_off.ppm, 209_rc15_reverb_2_on.ppm, 210_rc15_reverb_2_off.ppm, 211_rc15_eq_on.ppm, 212_rc15_eq_off.ppm, 213_rc15_eq_2_on.ppm, 214_rc15_eq_2_off.ppm, 215_rc16_reverb_2_hicut_4k.ppm, 216_rc16_reverb_2_hicut_1k.ppm, 220_rc17_amp_env_hints.ppm, 228_rc17_env_hold.ppm

## QA round 1 (same branch, after the first QA pass)

- Changed again: 021_page_osc_a, 093_patch_changed, 097_osc_b_off, 244_rc18_dial_source_osc_a: on small dials (r 21) the source tag now sits under the arc's ends and above the label, so the whole name and its + show (it was trimmed to 30 px between the arc's ends).
- New: 255_rc18_grid_rec_stopped (REC, not REC LIVE, and KEYS WRITE STEP BY STEP when REC is on with the sequencer stopped), 256_rc18_dial_source_small_plus (ENV2+ on OSC A's WT POS), 257_rc18_save_locks_left_out (LOCK SPACE IS FULL / 16 LOCKS LEFT OUT).
- 236_rc18_grid_rec_live is unchanged.
