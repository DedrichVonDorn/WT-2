# WT-2 screen goldens: rc20 changes

Baseline: rc19 `85d58b4` (258 screens). rc20 (card #1447): the landing screen is redesigned from Manish's reference picture and shows the version.

Changed (4):
- `017_landing.ppm`: was black text on white (WT-2 / Firmware for FM-1 / Manual & Editor At / thatsoundshot.com/wt-2/). Now black, with WT-2 as a large logo in green (0, 255, 29), "Firmware for FM-1" and "Manual & Editor At" in green, the address in orange (255, 122, 2), and "version rc20b" in green near the bottom. New faces: Barlow Semi Condensed Bold 60 px (the logo, 42 rows) and 19 px (the lines).
- `088_page_about.ppm`: the VERSION line reads `rc20b` (was `dev`): the landing screen and ABOUT show the same string.
- `002_boot_after_crash.ppm`, `003_boot_table_build_failed.ppm` (rc20b, QA): now drawn as WT-2 really draws them, over the landing screen: RESTARTED AFTER A CRASH and PC ... on rows 156..189, TABLE BUILD FAILED on rows 172..187, between the address and the version line. (They were rendered over the WT-1 style splash, which WT-2 never shows; on rc20 the notices would have landed on the version line.)

Identical to rc19: the other 254 screens, byte for byte.
Added: none. Removed: none.
