# TASK419: the Ray traced look sends no shadow ray for light that the picture cannot show

Card: TASK419 (#1793). Code: `mtl_rtdir_weight`, `mtl_rtdir_top` and the walk's state (`mtl_rtdir_begin`,
`mtl_rtdir_found`, `mtl_rtdir_capped`) in `src/client/refresh/metal/common/mtl_rtdir_math.h`, the walk of
`rm_rtdir_direct` in `rm_rtdir.metal`. Tests: `test_weight`, `test_rest` and the kernel's text in
`tests/metal/rm_rtdir_test.c`.

## What the rays were sent for

Under `r_presentation 3` a pixel ranks the lights that reach it, at most 32, and walks them strongest first with one
shadow ray each until 16 reached it. Counted by a kernel that walks to the bounds and notes where the rule would have
ended, over demo1 (686 frames) and demo2 (615 frames) at 5120x2880 with `r_metalfx_scale 0.5`, world pixels alone. The counting
build is made from d05959044, this card before the merges of TASK420 and main, with safe math:

| | demo1: mean | median | 95 % of the pixels | demo2: mean | median | 95 % |
|---|---|---|---|---|---|---|
| shadow rays a pixel, the walk to its bounds (before) | 15.1 | 15 | 32 | 26.0 | 28 | 32 |
| shadow rays a pixel, now | 10.9 | 10 | 25 | 20.6 | 22 | 32 |

In demo1 seven of ten rays were sent toward a light behind a wall. And the light is in few hands: of the summed
strength of a pixel's candidates, before any shadow, those from rank 5 on hold 17 % on average, those from rank 9 on
6.7 %, those from rank 17 on 1.1 %.

## The rule

A light's strength is its contribution times the largest channel of its colour, its lightstyle and `r_modulate`: the
light it is written with, before the exposure. The candidates are kept and ranked by it, so a light that is switched off
is no candidate. Strength times the exposure is in steps of 1/255 of the light on a white surface. The limit is

- 2 steps plus a tenth of the light already found (`MTL_RTDIR_REST_STEP`, `MTL_RTDIR_REST_SHARE`), and
- 7 steps at most (`MTL_RTDIR_REST_MOST`).

Before each candidate the walk adds up what is left: this candidate and all after it, whether a wall hides them or not,
and a part of those before it that are less than twice as strong. From the limit up the candidate is written whole, from
half of the limit down not at all, in a line between, and the walk ends at the first that is not written.

- **The bound.** The strongest candidate that is not written whole has all the other such ones after it, and what was
  left there was under the limit. So a pixel is darker than with every ray by less than the limit, whatever the styles
  do. `test_rest` holds it over 20,000 random pixels of up to 40 lights, styles from off to 25/6 and exposures of 0.25 to
  16. It is a bound against the walk to the bounds over the same candidates.
- **No step.** The first version ended the walk at the limit at once. A light that fell slowly along a wall then went
  out from one pixel to the next, 7 steps at a time, and drew a curve there. With the fade the largest step between two
  neighbours of 1.2 million on made walls, where the walk to the bounds has less than a tenth of a step, is 0.12
  steps. The part for the stronger candidates is there for two lights that change places in the order.
- **The same view gives the same pixel.** The rule reads the pixel's candidates and the exposure, nothing of the frame
  before and no random number.
- **Views.** `r_rt_direct_show 2` and up walk to the bounds with every light whole; view 1 shows the light the frame
  uses. The models' pixels take the same function.
- **`r_rt_stats 2`.** A pixel counts as past the bound only when the walk itself ended there, not when the rule ended it.
- **Not a number.** The two guards test the bits, which relaxed shader math keeps; the compiled kernel has them in safe,
  relaxed and fast math.

The exposure is still fitted at the map's load to every light whole (`rm_rtdir_fit_light`), so it did not change.

## Which numbers, and why

Measured with the first version of the rule (a hard end at the limit, without the styles), demo1 on an M6, 5120x2880 with
`r_metalfx_scale 0.5`, the step timer and relaxed shader math, one run each, so good for choosing and not for a claim of
speed; the pins are `rtprimary-direct` (the light on white) and `rtprimary-world`, the largest mean difference of a
frame and the largest share of pixels more than 8 steps off:

| the walk ends at | rays a pixel | frames a second | `rm_rtdir_trace` | direct: mean, share | world: mean |
|---|---|---|---|---|---|
| its bounds (before) | 15.1 | 25.8 | 25.6 ms | | |
| 1 step + 2 % | 9.9 | 29.7 | 20.9 ms | 0.0026, none | 0.0008 |
| 1 step + 5 %, no limit | 8.5 | 31.3 | 19.3 ms | 0.0041, 1.5 % (fails) | 0.0011 |
| 1 step + 5 %, 7 at most | 8.5 | 31.1 | 19.4 ms | | |
| 2 steps + 5 %, 7 at most | 7.8 | 31.9 | 18.7 ms | | |
| 2 steps + 10 %, 7 at most (kept as the limit) | 7.2 | 32.5 | 18.0 ms | 0.0061, none | 0.0019 |

A pixel whose light is at the limit of its format in every channel needs no further ray either, but that is one pixel in a
thousand, so it was left out.

## Speed

Medians of three quiet runs each, *Ray traced* at 5120x2880 with `r_metalfx_scale 0.5`, full screen on the M6 on 2026-12-31, stored with
`bench.sh baseline put`:

| | before: TASK420, 5cf9c547c | with this card, 642fca805 |
|---|---|---|
| demo1 | 26.0 frames a second | 27.3 |
| demo2 (the level `waste2`) | 15.8 | 15.9 |

**The card asked for 32 in demo1, and this misses it.** The first version of the rule reached 32.8 there with 7.2 rays a pixel, but a
light that fell slowly through the hard limit drew a line on the wall. The fade that repairs it sends 10.9. Ray traced at half of the width holds 30
frames a second in neither demo; TASK421 (#1795) takes that up.

## The picture

**As it is built now**, with relaxed shader math (FIX571) on both sides, f5b4808b5 against TASK420 at e921ef356, `PINS_SEED=7`:

- the 19 `rtprimary-*` scenarios, 23 frames each, are within 0.02 and 0.005: the largest mean difference of a frame is 0.0026
  (`rtprimary-direct`), the largest share of pixels more than 8 steps off 0.0075 % (`rtprimary-weapon`); `-bounce`, `-sky`, `-sun`,
  `-vis` and `-noshadow` are the same to the byte;
- 23 frames of the preset at 5120x2880: the largest mean difference of a frame is 0.0006, the largest share of pixels more than 8 steps
  off 0.0004 %, the largest single pixel 28 steps;
- from each frame to the next over demo1, 688 pairs at 1280x720: mean 0.038935 before and 0.038873 now, the stillest tenth 0.002395
  and 0.002390.

The records below are older, with safe math on both sides, from before FIX571.

The build before is TASK414's; its pictures are the same to the byte as those of its reworked head and of main.

- **The pins**: all 19 `rtprimary-*` scenarios against f6dfedeb8 pass at the limits of `pins.sh compare` (0.02 and 0.005),
  `PINS_SEED=7`, 23 frames each. The largest mean difference of a frame is 0.0026 (`rtprimary-direct`, the light on
  white; 0.0061 with the first version), 0.0025 in `rtprimary-models-vis` and at most 0.0008 in the others; the largest share of
  pixels more than 8 steps off is 0.0075 % (`rtprimary-weapon`). `-bounce`, `-sky`, `-sun`, `-vis` and `-noshadow` are
  the same to the byte. `rtprimary-models-md5` was recorded with the game data that holds the detailed models; its log
  has the soldier drawn from its MD5, and its largest mean difference is 0.0007.
- **Curves on walls**: horizontal neighbours in `rtprimary-direct` that differed by 0 or 1 step before and by 4 or more
  now (green channel, 640x480):

  | frame | 4 | 6 | 12 | 16 | 22 | all 23 |
  |---|---|---|---|---|---|---|
  | first version | 22 | 375 | 4 | 25 | 69 | 2557 |
  | now | 1 | 0 | 0 | 0 | 0 | 4 |

- **From each frame to the next** over demo1, 688 pairs at 1280x720 with the preset's settings (`framediff`'s score):
  mean 0.038935 before and 0.038873 now; the stillest tenth of the pairs 0.002395 and 0.002390; the largest rise of any
  pair 0.000146.
- **Pairs** at 1:1, 720x720 pixels of a 5120x2880 frame of the preset, looked at beside each other with the difference
  times 4 below. In none of them is a difference to be seen; what there is, in steps of 255:
  - a dark corner (frame 17, at 80,560, brightened three times): mean 0.18, largest 2, spread over the near girder;
  - a room with many lights (frame 17, at 1760,880): mean 0.12, largest 4, on the edges of the crate;
  - a monster (frame 12, at 2000,1000): mean 0.07, largest 6, in single pixels of the wall and the outlines;
  - a fast turn (frame 7, at 2200,1080): mean 0.07, largest 2, spread over the floor and the far wall.

## What was tried and left out

- Ways to send fewer rays with the fade, counted in the same run (demo1, demo2, mean rays a pixel; no picture was
  recorded of them): without the part for the stronger candidates 9.6 and 18.4, but then two lights that change places
  make a step; the fade from 0.7 of the limit in place of half of it 10.0 and 19.5; 3 steps in place of 2 10.7 and 20.1.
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
