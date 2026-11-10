# WT-2 rc17 screen golden changes (card #1187)

Base: rc16 `9faac99` goldens (217, all reproduced by the rc16 build). New: branch `cursor/wt2j-rc17`. 227 screens.

- Byte-identical, same number: 51
- Byte-identical, renumbered only: 32
- Page counter only (`n/68` to `n/69`, ENV HOLD is page 22), with any renumbering: 111
- Real content changes: 18
- New: 15
- Removed: 5

## Content changes

| rc16 | rc17 | Changed area (x0,y0,x1,y1) | Why |
|---|---|---|---|
| 037_page_amp_env.ppm | 037_page_amp_env.ppm | [29, 29, 123, 235] | hint row 2: [SEL]+ALG JUMP LIST (was HOLD n%); counter |
| 038_page_env_2.ppm | 038_page_env_2.ppm | [29, 29, 123, 235] | same |
| 039_page_env_3.ppm | 039_page_env_3.ppm | [29, 29, 123, 235] | same |
| 099_shortcuts_home.ppm | 099_shortcuts_home.ppm | [3, 36, 237, 232] | HOME list: 13 rows, filters first, sub-header (the jump list) |
| 102_shortcuts_env.ppm | 102_shortcuts_env.ppm | [11, 68, 229, 168] | ENV list gains ENV HOLD (5 rows) |
| 152_rc8_list_ENV.ppm | 150_rc8_list_ENV.ppm | [11, 68, 229, 168] | ENV list gains ENV HOLD |
| 181_rc15_amp_env_zero.ppm | 179_rc15_amp_env_zero.ppm | [29, 29, 123, 235] | hint row 2: [SEL]+ALG JUMP LIST; counter |
| 182_rc15_amp_env_max.ppm | 180_rc15_amp_env_max.ppm | [29, 29, 129, 235] | hint row 2: [SEL]+ALG JUMP LIST; counter |
| 183_rc15_amp_env_delay_hold.ppm | 181_rc15_amp_env_delay_hold.ppm | [29, 29, 123, 235] | hint row 2: [SEL]+ALG JUMP LIST; counter |
| 184_rc15_amp_env_lit.ppm | 182_rc15_amp_env_lit.ppm | [8, 29, 162, 235] | DELAY lit by ALGORITHM (was HOLD by SEL+ALGORITHM); hints |
| 185_rc15_env_2_zero.ppm | 183_rc15_env_2_zero.ppm | [29, 29, 123, 235] | hint row 2: [SEL]+ALG JUMP LIST; counter |
| 186_rc15_env_2_max.ppm | 184_rc15_env_2_max.ppm | [29, 29, 129, 235] | hint row 2: [SEL]+ALG JUMP LIST; counter |
| 187_rc15_env_2_delay_hold.ppm | 185_rc15_env_2_delay_hold.ppm | [29, 29, 123, 235] | hint row 2: [SEL]+ALG JUMP LIST; counter |
| 188_rc15_env_2_lit.ppm | 186_rc15_env_2_lit.ppm | [8, 29, 162, 235] | same |
| 189_rc15_env_3_zero.ppm | 187_rc15_env_3_zero.ppm | [29, 29, 123, 235] | hint row 2: [SEL]+ALG JUMP LIST; counter |
| 190_rc15_env_3_max.ppm | 188_rc15_env_3_max.ppm | [29, 29, 129, 235] | hint row 2: [SEL]+ALG JUMP LIST; counter |
| 191_rc15_env_3_delay_hold.ppm | 189_rc15_env_3_delay_hold.ppm | [29, 29, 123, 235] | hint row 2: [SEL]+ALG JUMP LIST; counter |
| 192_rc15_env_3_lit.ppm | 190_rc15_env_3_lit.ppm | [8, 29, 162, 235] | same |

## New

- 040_page_env_hold.ppm
- 087_home_list_top.ppm
- 088_home_list_bottom.ppm
- 215_rc17_home_list.ppm
- 216_rc17_home_list_row10.ppm
- 217_rc17_home_list_row13.ppm
- 218_rc17_amp_env_hints.ppm
- 219_rc17_env_jump_1of5.ppm
- 220_rc17_env_jump_2of5.ppm
- 221_rc17_env_jump_3of5.ppm
- 222_rc17_env_jump_4of5.ppm
- 223_rc17_env_jump_5of5.ppm
- 224_rc17_env_jump_5of5_row5.ppm
- 225_rc17_env_jump_5of5_clamp.ppm
- 226_rc17_env_hold.ppm

## Removed

- 086_sel_list_top.ppm (SEL has no list in rc17)
- 087_sel_list_scrolled.ppm (SEL has no list in rc17)
- 097_shortcuts_sel.ppm (SEL has no list in rc17)
- 147_rc8_list_SEL.ppm (SEL has no list in rc17)
- 149_rc8_list_HOME.ppm (HOME list is the rc17 jump list (home_list_*, rc17_home_list*))
