# rc12 parameter-lock screen golden changes

Baseline: rc11 `030c0b8` (all 165 rc11 screens re-rendered from an archive of 030c0b8 match the rc11 manifest byte-for-byte). rc12 adds on-device parameter locks to STEP EDIT (WT-2 only).

1 changed; 8 new; 164 byte-identical; 173 screens checked.

## Changed (screen / pixels)

- `139_rc10_step_edit_page2.ppm`: 2104. Page 2/2 K4 is now the LOCK dial (`C OFF`, label `LOCK`) and the footer reads `SEL+K4 PICK PARAM · SEL+REC UNLOCK` (the `SEL PAGE` hint is dropped by the existing fit rule).

## New

- `165_rc12_step_edit_lock.ppm`: step 16, cutoff lock `C 62` on K4, lock dot on the step.
- `166_rc12_step_edit_lock_off.ppm`: step 13, no lock, `C OFF`.
- `167_rc12_step_edit_lock_wide.ppm`: step 8, OSC A warp lock at -100: too wide for the dial, so the dial shows `-100` and the label `LOCK XA`.
- `168_rc12_lock_pick.ppm`: SEL+K4 picking a parameter (toast `LOCK PARAMETER / RESONANCE`).
- `169_rc12_lock_needs_note.ppm`: K4 on an empty step (toast `LOCK NEEDS A NOTE / PLAY A KEY FIRST`).
- `170_rc12_locks_cleared.ppm`: SEL+REC on page 2/2 (toast `LOCKS CLEARED / STEP 16`).
- `171_rc12_grid_locks.ppm`: GRID with lock dots on steps 3, 8, 11 and 16.
- `172_rc12_grid_playhead_lock.ppm`: playhead on a locked step; the dot turns black on the green fill.

Audio goldens, patch format, SysEx and both wasm builds are unchanged.
