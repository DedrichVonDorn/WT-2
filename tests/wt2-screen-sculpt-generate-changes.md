# FM-1 SCULPT / GENERATE screen golden changes

Baseline: `main` at `691280d`. This branch adds the SCULPT page after STEPS, redraws GENERATE, and adds held-SEQ shortcuts 8 SCULPT and 9 PATTERN 2.

- New screen: `060_page_sculpt`.
- `061_page_generate` and `128_generate_rolled` are the new GENERATE layout (Root / Scale / Rhythm / Roll, two rows of eight steps).
- Every later page shot is renumbered by one, and every page header total is `/76`.
- STEPS itself is unchanged: K1–K4 stay PAT LEN / RATE / BPM / METRONOME.
