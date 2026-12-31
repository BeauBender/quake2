# TASK419: the Ray traced look sends no shadow ray for light that the picture cannot show

Card: TASK419 (#1793). Code: `mtl_rtdir_rest_dark` and `mtl_rtdir_keep_sum` in
`src/client/refresh/metal/common/mtl_rtdir_math.h`, the walk of `rm_rtdir_direct` in `rm_rtdir.metal`.
Test: `test_rest` in `tests/metal/rm_rtdir_test.c`.

## What the rays were sent for

Under `r_presentation 3` a pixel ranks the lights that reach it, at most 32, and walks them strongest first with one
shadow ray each until 16 reached it. Counted over demo1 at 2560x1440 traced (685 frames, 3.3 million world pixels a
frame, a kernel that only counts):

| | mean | median | 95 % of the pixels |
|---|---|---|---|
| shadow rays a pixel, before | 15.1 | 15 | 32 |
| shadow rays a pixel, now | 7.2 | 6 | 16 |

Of the 15.1 rays 4.4 reached the pixel: seven of ten were sent toward a light behind a wall. And the light is in few
hands: of the summed strength of a pixel's candidates, before any shadow, those from rank 5 on hold 17 % on average,
those from rank 9 on 6.7 %, those from rank 17 on 1.1 %; in 97 of 100 pixels rank 17 on holds under a tenth.

## The rule

The walk knows what it can still add: it sums 16 lights at most, so with some summed it is the contributions of the
next ones up to 16, one candidate further for each ray that did not reach the pixel. A shadow ray can only take from
that. A contribution times the exposure is in steps of 1/255 of the light a pixel is written with, before the colour of
the light, which is at most 1. The walk ends when what it can still add is at most

- 2 steps plus a tenth of the light already found (`MTL_RTDIR_REST_STEP`, `MTL_RTDIR_REST_SHARE`), and
- 7 steps in any case (`MTL_RTDIR_REST_MOST`).

So a pixel's light is never more than 7 steps of 255 darker than it was, on a white surface; a texture takes its share
of that. The pins count a pixel as different when it is more than 8 steps off (`scripts/pins/framediff.c`). The rule reads the pixel's own
candidates and the exposure, nothing of the frame before and no random number: the same view gives the same pixel, and
no noise is added. `r_rt_direct_show 2` (the share of the rays that reached) and `3` (no shadow) walk to the bounds as
before, so these two views show what they showed; view 1 shows the light the frame uses. The models' pixels take the
same function (`rm_rtm_temporal`).

## Which numbers, and why

Demo1 on an M6, 5120x2880 with `r_metalfx_scale 0.5`, the measuring build with the step timer and relaxed shader
math on both sides, one run each; the pins are `rtprimary-direct` (the light on white) and `rtprimary-world` against
the build before, the largest mean difference of a frame and the largest share of pixels more than 8 steps off:

| the walk ends at | rays a pixel | frames a second | `rm_rtdir_trace` | direct: mean, share | world: mean |
|---|---|---|---|---|---|
| its bounds (before) | 15.1 | 25.8 | 25.6 ms | | |
| 1 step + 2 % | 9.9 | 29.7 | 20.9 ms | 0.0026, none | 0.0008 |
| 1 step + 5 %, no limit | 8.5 | 31.3 | 19.3 ms | 0.0041, 1.5 % (fails) | 0.0011 |
| 1 step + 5 %, 7 at most | 8.5 | 31.1 | 19.4 ms | | |
| 2 steps + 5 %, 7 at most | 7.8 | 31.9 | 18.7 ms | | |
| 2 steps + 10 %, 7 at most (kept) | 7.2 | 32.5 | 18.0 ms | 0.0061, none | 0.0019 |

The limit of 7 steps costs no ray that could be measured, and with it no world pixel's light is more than 8 steps
off by construction. A pixel whose light is at the limit of its format in every channel needs no further ray either, but that
is one pixel in a thousand, so it was left out.

## Measured

The card's case (`scripts/bench/cases/preset-5k-raytraced-0.5.case`), three quiet runs each through
`bench.sh baseline put`, relaxed shader math on both sides: 25.9 frames a second before (25.8 to 26.0), 32.8 now (32.8
in each run). One run each with the step timer:

| | before | now |
|---|---|---|
| `r_metalfx_scale 0.5` on 5120x2880, frames a second | 25.8 | 32.5 |
| a frame's own time, median and 95 % of the frames within | 37.9 and 51.8 ms | 29.3 and 41.6 ms |
| `r_metalfx_scale 0.42`, frames a second | 34.7 | 43.3 |
| a frame's own time, median and 95 % within | 28.3 and 38.2 ms | 22.1 and 31.0 ms |
| full size on 2560x1440, frames a second | 29.0 | 37.9 |
| a frame's own time, median and 95 % within | 33.5 and 47.1 ms | 24.9 and 36.8 ms |

The rooms with many lights are still the slow frames: one frame in twenty takes more than 41.6 ms at half the width.

## The picture

- The pins: every `rtprimary-*` scenario against the build before at the limits of `pins.sh compare` (0.02 and
  0.005), `PINS_SEED=7`, 23 frames each: 18 scenarios pass. The largest mean difference of a frame is 0.0061
  (`rtprimary-direct`, the light on white; 0.0060 in `rtprimary-models-vis`) and 0.0019 in the others that differ; the
  largest share of pixels more than 8 steps off is 0.011 % (`rtprimary-weapon`, on the models). `rtprimary-bounce`,
  `-sky`, `-sun`, `-vis` and `-noshadow` are the same to the byte. `rtprimary-models-md5` is recorded by neither build on the measuring host,
  whose game data draws no MD5 soldier.
- Change from each frame to the next over demo1, 688 pairs at 1280x720 with the preset's settings
  (`scripts/pins/framediff.c`'s score): mean 0.037432 before and 0.037269 now; the stillest tenth of the pairs
  0.002405 before and 0.002392 now; the largest rise of any pair 0.000086.
- 23 frames of the preset at 5120x2880, before against now: the mean difference of a frame is 0.05 to 0.42 steps of
  255, and at most 7 pixels in a million are more than 8 steps off. Those are on the outline of a bright model in front
  of a dark wall (the muzzle flash), where the scaler puts an edge a pixel further.

## What was tried and left out

- The light of the candidates left out taken as lit like the ones before them (the share found of the rays sent): worse,
  `rtprimary-world` 0.0061 against 0.0011 for leaving it out. The weak lights of a pixel are behind a wall far more
  often than its strong ones.
- A first shadow ray that takes any hit (TASK414's experiment) on top of the rule: 32.1 frames a second against 31.9
  (one run each), within what two runs differ by.
- One ray for the left-out light, chosen by weight: it is off by as much as leaving the light out, in single pixels,
  so the pins allow it no more than they allow the rule; not built.
- Lights that no pixel of a cell can see are most of the rays that are left (seven of ten rays reached nothing before
  the rule). The map's visibility data could take them out of a cell's list when the map loads, but a shadow ray passes
  water and translucent faces by their surface flags and that data stops at opaque water. Not done.
