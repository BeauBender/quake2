# TASK401: the graphics presets know the Apple M1 Max

Card: #1751. The presets had no ray tracing on any GPU below Apple family 9, a guess, since none had been measured
([TASK374](TASK374.md)). The M1 Max has been measured now, and has a row of its own in `gfx_speeds`
(`src/client/menu/vidrules.c`).

## What was measured

An Apple M1 Max on 2026-12-29, commit 30dfe8d8b: macOS 27.3.1, full screen at 3456x2234 pixels, `demo1`, display sync off, HDR off
(`r_hdr 0`), Game Mode on, the median of three runs, which lie within 4 percent for each look. The commit is a branch's, with the scripts
of the run; its `src/` is that of ca572afe0 on `main`. The rates are the card's.

"M6 there" is the time that the table of TASK374 gives the M6 at that size, and "share" is that time over the measured one.
"Expected" is what the presets go by now.

| Look | Frames a second | ms | M6 there, ms | Share | Expected, ms |
| --- | --- | --- | --- | --- | --- |
| Enhanced, full size | 33.4 | 29.9 | 15.5 | 0.52 | 30.5 |
| Enhanced, 3/4, temporal | 45.1 | 22.2 | 13.4 | 0.60 | 26.3 |
| Enhanced, 2/3, temporal | 54.0 | 18.5 | 11.5 | 0.62 | 22.6 |
| Enhanced, 1/2, temporal | 81.4 | 12.3 | 8.1 | 0.66 | 15.8 |
| Stock, full size | 3406 | 0.29 | 0.35 | 1.18 | 0.68 |
| Ray traced, 0.34, temporal | 12.7 | 78.7 | 26.9 (a) | 0.34 | no look of the list |
| Enhanced, 0.34, temporal | 133.0 | 7.5 | 4.8 (a) | 0.64 | no look of the list |
| Enhanced, 2/3, spatial | 63.7 | 15.7 | not measured | | no look of the list |
| Enhanced, 1/2, spatial | 99.1 | 10.1 | not measured | | no look of the list |

(a) from the M6's 20 and 109 frames a second at 5120x2880 (eb4b281e5, the comment of 2026-12-24 on #1612), with the parts that do not
shrink of its presentation, 1.5 and 0 ms.

With display sync on, Enhanced at 1/2 drew 80.4 frames a second and showed 78.2.

## What was decided

- **The speed is 0.51 of an M6**, a little under the smallest share of the four Enhanced looks. So no look that was timed is taken for
  faster than it was, and the smaller sizes are taken for up to 29 percent slower. It is the name's alone, whole, as the M6's is: an M1, an
  M1 Pro and an M1 Ultra have other numbers of GPU cores, were not measured and keep the guess.
- **A Ray traced look keeps half of the speed** (`traced`, a second number in the row). One number does not do. Quality has Enhanced at
  full size at 3456x2234 from 0.4991 on, and Ray traced at 1/2 at 1920x1080 from 0.4943 on, which would take 46 ms there by the one Ray
  traced look that was timed, 22 frames a second for 30. The M1 Max has no ray tracing in hardware, so such a look loses more
  there: 0.34, half of the 0.66 of Enhanced at 1/2.
- **Half, not two thirds** (0.34 of 0.51), because it counts for a speed that "measure speed" took on an M1 Max too. That one comes from
  Enhanced at 1/2, about 0.66, and two thirds of it would be too fast. The speed of a Ray traced look is 0.26 by the table and 0.33 by such a
  measurement.
- **Every other GPU had 1 there then** ([TASK404](TASK404.md) added two), so its looks stay: `vidrules_gfx_other_gpus_keep_their_looks` holds them at 11 sizes.
- **Nothing is drawn below 1/2 of the width**, TASK374's rule. So Enhanced at 0.34 is no candidate for Performance.
- **"measure speed"** said "speed of an M6" on a GPU of the table. It says "speed known".

## What the presets give

| M1 Max, output | Performance | Balanced | Quality |
| --- | --- | --- | --- |
| 3456x2234, before | Stock, full | Stock, full | Stock, full |
| 3456x2234 | Stock, full | Enhanced, 1/2 | Enhanced, full |
| 5120x2880 | Stock, full | Stock, full | Stock, full |
| 3840x2160 | Stock, full | Stock, full | Enhanced, 3/4 |
| 2560x1440 | Enhanced, 1/2 | Enhanced, full | Enhanced, full |
| 1920x1080 | Enhanced, 3/4 | Enhanced, full | Enhanced, full |
| 1280x720 | Enhanced, full | Enhanced, full | Ray traced, 1/2 |

Before, it was Stock at full size at each of them. `vidrules_gfx_fits_the_measured_gpu` holds the rows. Only the size 3456x2234 was
timed; the others rest on how the M6's times shrink with the output.

## Limits

- **HDR is not measured on this chip.** Quality's look has the table's own allowance for it, the M6's 2.1 ms at 5120x2880, which is 2.2 ms
  at this size and speed: 29.9 + 2.2 = 32.1 of the 33.3 ms. Enhanced at full size leaves 3.4 ms, so where HDR takes more than that, Quality is
  under 30 frames a second with HDR on. The allowance is counted on every display, one without HDR too (TASK374). At 3456x2234 the look is
  the same with it and without it; at 3840x2160 it is what makes Quality 3/4 and not full size.
- **The M1 Max comes with 24 or with 32 GPU cores** ([Apple's data for the 16-inch MacBook Pro of
  2021](https://support.apple.com/en-us/111901)), and `r_gpu` has one name for both. The card does not say which of the two was measured. If
  it was the one with 32, the other has a quarter fewer cores, and Quality at 3456x2234 can be under 30 frames a second on it: about 25 if the
  rate goes with the cores. "measure speed" replaces the row by that Mac's own speed.
- **0.51 is too low for the small looks**, so Balanced at 3840x2160 is Stock, where Enhanced at 1/2 would have about 76 frames a second by its
  measured time, and Quality at 5120x2880 is Stock, where the same look would have about 32 with the allowance for HDR. "measure
  speed" there gives about 0.66, and with it both presets have Enhanced at 1/2.
- **A measured speed on another GPU without ray tracing in hardware** (below family 9: an M1 Ultra, an M2 Max) still counts whole for a
  Ray traced look, as before. By this chip it is up to twice too high for one, so Quality can have a Ray traced look that is too slow there.
  The guess is so low that it never gives one.
- **The rates are averages over a demo**; a heavy scene is slower.

## What was run on that Mac

The game was built there, from the same commit, and the part of `scripts/check-mac-download.sh` that needs nobody passed: the
signature, the start, a map drawn, a save and the settings after a restart, and the demo in each preset. Sound, mouse, keyboard, controller
and the first opening after a download were not tested. `README.md` and the read-me text of `scripts/release-mac.sh` say so.

## Checks

In `tests/unit/test_vidrules.c`: `vidrules_gfx_presets_hold_their_rate_on_the_m1_max` (the measured rates against the times that the fit goes
by, and against each preset's target), `vidrules_gfx_ray_traced_holds_its_rate_on_the_m1_max` (every 1024 pixels up to 7680x4320, by the table's
speed and by a measured one: a Ray traced look that a preset has there holds the target by the time that was measured for the pixels it
draws), and the two named above. `test_graphics_speed` in `tests/menu/videomenu_test.c`: the line of "measure speed", and that the menu
passes the second number.

Nothing was timed for this change: the machine it was made on is a virtual one without ray tracing.
