# WT-2 rc38 screen golden changes (cards #2462, #2463, #2464)

Base: rc37 + effects knob fix `af3dc65` goldens (288; that commit's screens_host reproduces all 288). New: branch `cursor/wt2-rc38-lfo-live`. 299 screens (the af3dc65 run beside the new one, compared pixel by pixel).

- Version string rc37 to rc38: 3 (017_landing 94 px, 089_page_about 65 px, 276_rc24c_landing_1850 94 px), only the last digit.
- SAVE screens 132, 133, 134, 135, 136, 138, 139: 97 px each, all in x 178..189, y 229..237: the store line's object length 3824B -> 3837B (the 13-byte OIN1 footer that keeps A_INTERP / B_INTERP beside the 206-word records). Nothing else on them.
- New (11), appended at the end, nothing renumbered: rc38_lfo1_shape_shark_fin / _3_fins / _stairs_up_4 / _pulse_12, rc38_lfo2_shape_stairs_dn_4 (the built-in shapes on LFO 1 / LFO 2 K1), rc38_picker_open / _2_fins / _wrap / _loaded, rc38_shape_draw_2_fins, rc38_picker_curve_stairs_dn (the starter-shape picker, sketch 04 B).
- Removed: 0
