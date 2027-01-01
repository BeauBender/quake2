# TASK434: the graphics presets know that Enhanced got faster

Card: TASK434 (#1822). A preset picks the best look whose expected time holds its rate ([TASK374](TASK374.md)). The times were of 2026-12-26,
and [TASK417](TASK417.md) and [TASK420](TASK420.md) have made *Enhanced* faster since: 29.4 ms a frame at full size and 5120x2880 on an M6 by
the table, about 17 measured. So Balanced drew half of the width there where two thirds hold 60.

## What was measured

An Apple M6 on 2027-01-01, commit 4ca6dd61b (`main` with TASK417, TASK419, TASK420 and TASK427), full screen, Game Mode on, display sync off,
each set quiet, stored with `bench.sh baseline put`. Frames a second: the median of three runs, and the three runs. The cases are
`look-*.case` in `scripts/bench/cases/`, and for demo1 at full size, 3/4 and 1/2 `preset-5k-enhanced-1`, `-quality` and `-balanced`, and for Stock in demo1 `preset-5k-performance`.

| Enhanced at | demo | 5120x2880 | 2560x1440 | 5120x2880, HDR on |
| --- | --- | --- | --- | --- |
| full size, no scaler | demo1 | 60.5 (60.7, 60.5, 60.3) | 233.7 (231.9, 233.7, 234.7) | 53.1 (52.7, 53.1, 53.2) |
| full size, no scaler | demo2 | 58.7 (58.6, 58.8, 58.7) | 226.4 (227.3, 226.4, 225.4) | 51.8 (50.9, 51.9, 51.8) |
| 3/4 | demo1 | 55.8 (55.7, 55.9, 55.8) | not measured | not measured |
| 3/4 | demo2 | 55.3 (54.9, 55.3, 55.6) | 215.4 (215.4, 215.7, 214.3) | 48.0 (48.0, 48.1, 48.0) |
| 2/3 | demo1 | 64.1 (63.9, 64.1, 64.2) | not measured | not measured |
| 2/3 | demo2 | 63.4 (63.4, 63.9, 63.1) | not measured | not measured |
| 1/2 | demo1 | 84.2 (84.1, 84.2, 84.3) | not measured | not measured |
| 1/2 | demo2 | 84.7 (84.7, 85.1, 84.6) | 327.1 (327.1, 328.7, 326.3) | not measured |
| *Stock*, full size | demo1 | 1522 (1433, 1522, 1557) | not measured | not measured |
| *Stock*, full size | demo2 | 1412 (1353, 1412, 1483) | not measured | not measured |

The times that the table has now, in ms. The slower demo counts for the time at 5120x2880. The part that does not shrink with the output is
(4 x small - large) / 3 from demo2's two outputs.

| Enhanced at | 5120x2880 | does not shrink | HDR adds | before: the same three |
| --- | --- | --- | --- | --- |
| full size | 17.0 | 0.2 | 2.3 | 29.4, 0.3, 2.1 |
| 3/4 | 18.1 | 0.2 | 2.8 | 25.3, 0.3, 3.8 |
| 2/3 | 15.8 | 0.2, taken | 2.8, taken | 21.7, 0.3, 3.8 |
| 1/2 | 11.9 | 0.1 | 2.8, taken | 15.4, 0.0, 3.8 |
| *Stock*, full size | 0.71 | 0.0, taken | 2.1, taken | 0.66, 0.0, 2.1 |

**3/4 is slower than full size now**, at both outputs: the temporal scaler takes 3.7 ms at 5120x2880, more than the smaller view saves. The
fit never gives it by the new times. It stays in the list, for the GPUs that go by the old times have it at some sizes, and a setting saved
with it keeps its name.

## What was decided

- **The other GPUs go by the old times.** The speeds of the M1 Max, the iPad's M4 and the iPhone's A17 Pro are shares of the M6's times of
  2026-12-26, with the same engine on both sides, and the two guesses were set against them too. Nobody has timed the new engine on any of them.
  The old shares of the new times would promise rates that nobody measured. So each look has two sets of times, `now` and `old`, and a row of
  `gfx_speeds` says which one its speed is a share of. The looks of these GPUs are the same as before at every size. A GPU that is timed
  again gets a new speed and the new times together.
- **A speed that "measure speed" took is a share of the new times**, on every GPU: the device drew it with this engine.
- **The iPhone that gets warm.** Its row, 0.099, was the limit of a measured speed, which a cool phone reads too high ([TASK404](TASK404.md)).
  The two numbers are shares of different times now: at 2442x1230 Enhanced at 1/2 has 31.7 ms by the row, which as a share of the new times is
  0.079. That number would depend on the look and the size. So the times are compared and not the speeds: on such a GPU a look takes the longer
  of the table's time and the measured one. A measurement can make a look slower than the table has it, and never faster, as before. "measure
  speed" shows what it measured, which is above 0.10 on a cool phone; before it showed the limit.
- **The mark of a kept speed is `v3`.** A speed with `v2` is a share of the old times, drawn by the older engine, and has no size in it to work it out
  anew. It is put aside, like one without a mark.
- **Ray traced keeps its times.** It waits for #1795 (TASK421), which changes it again. It is faster than its rows:
  at 1/2 and 5120x2880 27.3 frames a second in demo1 and 15.9 in demo2 on 642fca805 ([TASK419](TASK419.md)), where the row has 9.6, from demo1.
  At 5120x2880 no preset would have it by those rates either: both miss Quality's 30. In a smaller window Quality can have *Enhanced* where
  *Ray traced* would hold 30 by now, or a smaller *Ray traced* size than it could. By these rates the error is on the side of a rate that is higher than
  promised. When it is timed, demo2 has to count.

## What the presets give

| Device, output | | Performance | Balanced | Quality |
| --- | --- | --- | --- | --- |
| M6, 5120x2880 | before | Stock | Enhanced, 1/2 | Enhanced, full size |
| | now | Stock | **Enhanced, 2/3** | Enhanced, full size |
| | measured, demo1 and demo2 | 1522 and 1412 | 64.1 and 63.4 | 53.1 and 51.8 (HDR on) |
| M6, 2560x1440 | before and now | Enhanced, full size | Enhanced, full size | Ray traced, 1/2 |
| | measured, demo1 and demo2 | 233.7 and 226.4 | 233.7 and 226.4 | 36.8 (demo1, old, HDR off) |
| M6, 3840x2160 | before | Stock | Enhanced, 3/4 | Enhanced, full size |
| | now, by the table | **Enhanced, 1/2** | **Enhanced, full size** | Enhanced, full size |
| M6, 6016x3384 | before | Stock | Stock | Enhanced, 1/2 |
| | now, by the table | Stock | **Enhanced, 1/2** | **Enhanced, full size** |
| M1 Max, 3456x2234 | before and now | Stock | Enhanced, 1/2 | Enhanced, full size |
| iPad Pro 11 (M4), 2384x1610 | before and now | Stock | Enhanced, 2/3 | Enhanced, full size |
| iPhone 15 Pro Max (A17 Pro), 2442x1230 | before and now | Stock | Stock | Stock |

Balanced is not at full size at 5120x2880, for demo2 misses 60 by 1.3 there. Performance is Stock, for Enhanced at 1/2 has 84 of 120.

## What a player sees after the update

- **A preset that is in force stays as it is.** Balanced on an M6 at 5120x2880 goes on with Enhanced at 1/2, and its line says "aims at 60 fps;
  Enter fits it again". Nothing is written until the player presses Enter there, or picks the preset again. So it was after each change of the
  times (`gfxleave_an_update_leaves_a_preset_as_it_was`).
- **A speed that was measured before no longer counts.** An M6, an M1 Max, an iPad Pro and an iPhone 15 Pro go by the table, and "measure
  speed" says "speed known". Any other GPU goes by the guess, and the item says "speed guessed". The guess is cautious, so Enter on the preset's line can
  give a plainer look than the measured one did: measure first, then pick.

## Limits and what is open

- **Balanced has little room at 5120x2880.** "measure speed" read 11.90, 11.93 and 12.01 ms there (1.00, 1.00 and 0.99 times an M6) and 3.00 and
  3.04 ms at 2560x1440 (1.02 and 1.00), by a build of this card. The presets stay the same there from a speed of 0.95 to 1.01
  (`vidrules_gfx_speed_error_the_presets_bear`): under that Balanced is Enhanced at 1/2, and above 1.02 it is full size, which has 58.7 in demo2.
  At 2560x1440 it is 0.85 to 1.42. None of the five readings is above it: 3.00 ms is a speed of 1.017. One that were would give Balanced full
  size, 1.3 frames short of 60.
- **Ray traced was not timed again**, and has no time of demo2 in its rows.
- **The M1 Max, the iPad and the iPhone have to be timed again** before they gain from TASK417 and TASK420 without a measurement of their own.
- HDR was not measured at 2560x1440, nor at 2/3 and 1/2.
- A rate is an average over a demo; a heavy scene is slower.

## Checks

In `tests/unit/test_vidrules.c`: `vidrules_gfx_times_are_the_measured_ones` and `vidrules_gfx_presets_hold_their_rate_on_the_m6` (the rates
above, both demos, with and without a measured speed), `vidrules_gfx_new_times_are_the_m6s_alone` (the looks of five other GPUs at each 1024 pixels up
to 7680x4320, as the code before gave them), `vidrules_gfx_a_measurement_makes_the_warm_iphone_no_faster`,
`vidrules_gfx_a_speed_of_the_old_table_is_put_aside`. In `tests/unit/test_gfx_saved.c`: `gfxleave_an_update_leaves_a_preset_as_it_was`.
