# WT-2 rc36 screen golden changes (card #2389)

Base: rc35 `38adae3` goldens (280). New: branch `cursor/wt2-alg-all-screens`. 285 screens (rc35 build run beside the new one, compared pixel by pixel).

- ENV DELAY is page 24 (index 23) (a copy of ENV HOLD, right after it): the page count is /75, so every page's counter changed and every screen from 042 on is renumbered.
- Counter only (`n/74` to `n/75`, top right, x 126..228, y 29..50): 133
- Version string rc35 to rc36: 3 (017_landing, 088_page_about, 275_rc24c_landing_1850; the About page also has its counter)
- AMP ENV / ENV 2 / ENV 3 (page_amp_env, page_env_2, page_env_3, the 12 rc15_*_zero / max / delay_hold / lit shots, rc17_amp_env_hints): the `ALG DELAY n%` hint row (y 204) is gone and nothing replaces it; `[SEL] + ALG JUMP LIST` (y 222) stays; the graph is unchanged (it still draws DLY): 16
- ENV shortcut list (shortcuts_env, rc8_list_ENV): one more row, ENV DELAY (key 5); ENV 2 GOES TO moves to key 6: 2
- New (5): page_env_delay, rc36_env_delay, rc36_amp_env_no_alg_hint, rc36_alg_amp_env_next, rc36_alg_env_wrap
- Removed: 0
