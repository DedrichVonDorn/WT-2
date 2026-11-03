# WT-2 firmware (FM-1): manual notes

This is the living list of what the WT-2 firmware and the web editor can do, for the user manual. The format follows `new-app-startup.md` §7. Each entry gives the commit, the date it landed (US Central) and the branch it is on.

## To add to the manual

### Factory presets (wt2j)
- **What:** 13 factory sounds in slots F01–F13:
  - F01 init, F02 pad, F03 neuro-1, F04 neuro-2, F05 lead, F06 d-planet, F07 d-quantum
  - F08 growl-1, F09 reece1, F10 m-gun, F11 sq-wub, F12 reese-2, F13 sludge
- **Where:** On the keyboard, scroll the patch list past the user slots. In the web editor, use the factory list.
- **Limits:**
  - F01 init is the clean starting patch.
  - The older names (bass, pluck, sweep, fmbell, tmorph, subnoise, space, crunch) still load by name.
- **Landed:**
  - reece1 in ca9e923, 2026-10-31.
  - reese-2 and sludge in 8eda006 and 1fed407, 2026-10-31.
  - The dupstep set in bc11f46, 2026-10-31 (branch `cursor/wt2-factory-dupstep`, PR #7).
  - Combined with the sequencer core in `cursor/wt2j-seq-v2`, 2026-11-02.

### Reverb spaces
- **What:** A SPACE setting with 11 reverb rooms: CLASSIC, which is the original reverb, then 10 rooms up to CATHEDRAL. Each room has its own size, pre-delay, diffusion, width and damping.
- **Where:**
  - On the keyboard: the SPACE dial on the REVERB 2 page.
  - In the web editor: the Space menu on the Reverb panel.
- **Limits:** The default is CLASSIC. Patches saved before this feature sound the same.
- **Landed:** 846e484, 2026-10-31.
- **Branch:** `cursor/wt2-reverb-spaces`. This is not yet in `cursor/wt2j-seq-v2` or the Apple apps.

### Filter bypass (FLT ROUTE)
- **What:** Turns the filter on or off separately for oscillator A, oscillator B, the sub and the noise. A source with its filter off plays dry, past the filter.
- **Where:**
  - On the keyboard: the FLT ROUTE page.
  - In the web editor: a "Through filter" switch on each source.
- **Landed:** 846e484, 2026-10-31.
- **Branch:** `cursor/wt2-reverb-spaces`. This is not yet in `cursor/wt2j-seq-v2`.

### Sequencer core (v2)
- **Chords:** Each step can hold a chord.
- **Note length:** 1 to 64 steps.
- **Parameter locks:** Set a parameter's value on a single step.
- **Trig conditions:** Stored in the step's probability byte.
- **Older patterns:** Patterns saved in sequencer v1 still load.
- **Slides:** A sliding note glides into the next one, even with GLIDE at 0 (about 60 ms, set by SLIDE). Each slide lands on its target note. In poly mode, slides pass over notes that are still ringing.
- **Incidentals:** A note marked incidental is not snapped to the scale.
- **Landed:**
  - Sequencer v2 in d048b95, 2026-11-01.
  - Slides and incidentals in 52bc397, 2026-11-02.
- **Branch:** `cursor/wt2-seq-v2`, also in `cursor/wt2j-seq-v2`. Not flashed.

## Added to the manual
