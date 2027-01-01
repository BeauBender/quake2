# TASK404: the graphics presets know an iPad Pro with M4 and an iPhone 15 Pro

Card: #1761. Both were taken for a family 9 GPU that nobody measured, a third of an M6 ([TASK374](TASK374.md)). Each has a row of
its own in `gfx_speeds` (`src/client/menu/vidrules.c`) now, as the M1 Max has ([TASK401](TASK401.md)).

## What was measured

2026-12-29, commit d3af39cda, `demo1`, full screen at the game's default size, display sync on (it cannot be off there), HDR off, **one run
each**, about ten seconds between runs. The rates are the card's. "Share" is the time that TASK374's table gives the M6 at that size over the
measured one, so for Enhanced at 2/3 on the iPad (0.3 + 21.4 x 0.2603) / 13.9 ms, where 0.2603 is 2384x1610 over 5120x2880.

| Look | iPad Pro (M4), 2384x1610: fps, ms, share | iPhone 15 Pro Max (A17 Pro), 2442x1230: fps, ms, share |
| --- | --- | --- |
| Stock | 119.7, the display's rate | 115.7, about the display's rate |
| Enhanced, full size | 46.6, 21.5, 0.367 | 18.2, 54.9, 0.113 |
| Enhanced, 3/4 | 59.8, 16.7, 0.407 | 18.5, 54.1, 0.100 |
| Enhanced, 2/3 | 71.8, 13.9, 0.421 | 24.8, 40.3, 0.116 |
| Enhanced, 1/2 | 104.2, 9.6, 0.418; after 10 minutes 103.9 | 58.9, 17.0, 0.185; after 3 minutes 42.7, 0.134; after 20 35.1, 28.5, 0.110 |
| Enhanced, 0.34 (no look of the list) | 119.2, the display's rate | 60.0, 16.7, 0.112 |
| Ray traced, 1/2 | 13.3, 75.2, 0.375 | 5.5, 181.8, 0.123 |
| Ray traced, 0.34 (no look of the list) | 27.0, 37.0, 0.381 | 11.2, 89.3, 0.127 |

## What was decided

- **The names** are `Apple M4 GPU` and `Apple A17 Pro GPU`, from the renderer's line "Metal device:" on the two devices, families apple5 to
  apple9, so `r_gpu` is `9 Apple M4 GPU` and `9 Apple A17 Pro GPU`. A Mac's is `Apple M4`: it has another row, the guess, as before.
- **iPad: 0.36**, a little under its smallest share. A Ray traced look keeps 0.85 of it, a little under 0.375 / 0.418.
- **iPhone: 0.099**, a little under its smallest share, and under the 0.110 that it has warm. One speed does not fit this phone: at 1/2 it has
  0.185 cool, and the larger sizes were slower than that from the start. The row is the slow side. A Ray traced look keeps 0.7: it was not timed
  warm, and 0.123 less what Enhanced at 1/2 lost (35.1 / 58.9) is 0.074.
- **"measure speed" on an A17 Pro counts for no more than the row** (`warms`; since [TASK434](TASK434.md) the times are compared, and the item shows what was measured). It takes seconds, so a cool phone reads about 0.185, and Quality
  would be Enhanced at 2/3, measured at 24.8 frames a second. A lower speed counts as it is.
- **Quality on the iPhone 15 Pro Max is Stock with HDR**, not Enhanced at 1/2 without. The preset turns HDR on, and its time is counted for every
  GPU; where it does not fit the look gives way, as at 2752x2064 on a GPU not measured (TASK374). Warm, Enhanced at 1/2 takes 28.5 ms, and HDR 7.0
  more by the table: 28 frames a second for 30. A Quality without HDR would be a rule for one phone, and it was an iPhone on which the owner missed
  HDR ([STRUCTURE](../menus/STRUCTURE.md)).

## What the presets give

The expected ms are for Quality with HDR. A size in brackets is worked out: the panel less the same insets as on the measured device.

| Device, output | Performance | Balanced | Quality |
| --- | --- | --- | --- |
| iPad Pro 11, 2384x1610 | Stock | Enhanced, 2/3 (16.3 ms) | Enhanced, full (23.4 ms) |
| iPad Pro 13, (2716x2006) | Stock | Enhanced, 1/2 (15.8 ms) | Enhanced, full (32.9 ms); at 2752x2064 3/4 |
| iPhone 15 Pro Max, 2442x1230 | Stock | Stock | Stock (Enhanced at 1/2: 39.5 ms) |
| iPhone 15 Pro, (2202x1119) | Stock | Stock | Enhanced, 1/2 (32.4 ms) |

## Limits

- **Only the first size of each chip was timed.** The 15 Pro is the smaller phone and may get slower than the 15 Pro Max: Quality there needs 0.0963.
- **Stock on the iPhone had 115.7 frames a second for Performance's 120.** There is no lighter look.
- **HDR was not measured on either**; the time is the M6's, by the pixels and the speed.
- **"measure speed" was run on neither.** On the iPad it would read about 0.42, by the rate at 1/2, and Balanced would be Enhanced at 3/4, measured
  at 59.8 frames a second for 60.
- **Other devices have the same names.** The [iPad Air with M4](https://support.apple.com/en-us/126472) has 9 GPU cores and not 10: with a tenth less
  speed Quality on the 13-inch one is about 28 frames a second. The menu says "speed measured" there too; "measure speed" replaces the row's
  number by the device's own. The [iPad mini](https://support.apple.com/en-us/121456) has the A17 Pro with 5 cores
  and not 6, and has Stock throughout, also after "measure speed". Neither was timed.

Checks: `vidrules_gfx_*` in `tests/unit/test_vidrules.c`, `test_graphics_speed` for the menu, `tests/metal/rm_fx_test.c` for `r_gpu`.
