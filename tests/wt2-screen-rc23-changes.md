# WT-2 screen goldens: rc23 changes

Baseline: rc22 `558db4d` (258 screens). rc23 (cards #1456 to #1459): 29 more wavetables, kept packed in the flash and built into RAM when a patch names them.

Changed (4), the version string only (`rc22` > `rc23`): `017_landing.ppm`, `088_page_about.ppm`, `002_boot_after_crash.ppm`, `003_boot_table_build_failed.ppm`.

Added (5), group rc23, all on the A TABLE page:
- `258_rc23_table_building.ppm`: K1 turned to RESO SAW, a moment after the knob rests. The name is there at once (top left and in the dial); the wave panel reads `BUILDING 25 %`.
- `259_rc23_table_built.ppm`: the same table once it is in RAM: its wave at WT POS.
- `260_rc23_table_no_room.ppm`: SQR SYNC while the patch also names BASIC SHP, FOLD-SINE and ODD-EVEN: the notice `TABLE MEMORY FULL / NO ROOM FOR A 4TH`.
- `261_rc23_table_no_room_panel.ppm`: the same after the notice has gone: the wave panel reads `NO ROOM FOR A 4TH TABLE`.
- `262_rc23_table_none.ppm`: a patch that names table number 40, which this keyboard does not have: `NO SUCH TABLE / PLAYING BASIC SHP`, the dial reads `NO TABLE`, the panel shows BASIC SHP.

Identical to rc22: the other 254 screens, byte for byte (the first three tables are built by the new loader and come out the same).
Removed: none.
