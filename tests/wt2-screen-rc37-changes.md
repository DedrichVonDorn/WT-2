# WT-2 rc37 screen golden changes (card #2390)

Base: rc36 `867bb67` goldens (285). New: branch `cursor/wt2-usb-out-level`. 288 screens (rc36 run beside the new one, compared pixel by pixel).

- GLOBAL > MIDI (085_page_midi): K4 USB OUT appears (50 % at power-on); 2043 pixels, all in x 186..235, y 158..232 (the fourth knob's place). K1..K3 and the readout above unchanged (K1 IN CHANNEL is still the last knob turned there).
- Version string rc36 to rc37: 3 (017_landing, 089_page_about, 276_rc24c_landing_1850), only the last digit's pixels.
- New (3), appended at the end, nothing renumbered: rc37_midi_usb_out (K4 turned: readout USB OUT 50%), rc37_midi_usb_out_zero (0%), rc37_midi_usb_out_max (100%).
- Removed: 0
