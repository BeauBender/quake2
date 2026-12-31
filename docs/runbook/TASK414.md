# TASK414: the Ray traced look reads the lights of a pixel's cell, and keeps its candidates in place

Card: TASK414 (#1787). Code: `rm_rtdir_grid_build` in `src/client/refresh/metal/rm_rtdir.c`, `mtl_rtdir_grid_cell`,
`mtl_rtdir_keep` and `mtl_rtdir_keep_rank` in `common/mtl_rtdir_math.h`, the loop of `rm_rtdir_direct` in `rm_rtdir.metal`.
Test: `test_grid` in `tests/metal/rm_rtdir_test.c`.

## What was slow

Under `r_presentation 3` each world pixel, and each model pixel, walked every light of the map (665 on `base1`), tested its
reach, and handed each light in reach to `mtl_rtdir_keep`, which took and returned the pixel's 264-byte set of candidates by
value. Measured on an M6 at 2560x1440 for a 5120x2880 display, demo1, the step timer of the measuring build on:

| | frame | `rm_rtdir_trace` | `rm_rtm_temporal` | runs |
|---|---|---|---|---|
| before | 103.8 ms | 86.7 ms | 10.0 ms | 1 |
| the lights by cell | 75.0 ms | 58.4 ms | 5.7 ms | 1 |
| and the candidates kept in place | 40.7 ms | 26.9 ms | 2.8 ms | 3 |

Without the step timer, the card's case (`scripts/bench/cases/preset-5k-raytraced-0.5.case`, three runs each, the same
evening): 9.5 frames a second at 40975c151 (9.4 to 9.5), 25.1 with both changes (25.1 in each run), which is 105 and
39.8 ms a frame.

The values of the table are means over the demo's frames. With 665 more lights that reach nothing the trace took 117.3 ms before and
takes 26.8 ms now (one run), against 26.9 to 27.0 without them.

Where the time went was found with two kernels that draw a wrong picture, at 2560x1440 with no ray
(`r_rt_direct_show 3`): the trace takes 34.2 ms as it was after the lists, 33.3 ms without the ranking, and 5.4 ms with a
keep that stores one light. So the copies of the set cost about 28 ms and the insertion sort under 1 ms. With the set
changed in place the same view takes 7.7 ms.

`rm_rtm_temporal` is the same direct light for the pixels of the models, in a dispatch of its own over the whole view: its
time is a tenth of the trace's at every step above. Nothing else was found in it.

## The lists

`rm_rtdir_grid_build` runs when the map's lights are uploaded (`rmb_rtdir_set_lights`). It lays a grid of cubes of 64 units
over the box of all the lights' reaches, held to 8192 units from the origin on each axis, and lists in each cell, in the
order of the light buffer, every light whose reach meets the cell. A light's reach is where `mtl_rtdir_reach` ends: its
intensity, or the square root of it for an emissive face; a margin of a thousandth and a quarter unit covers the kernel's
float arithmetic. The cell after the last lists every light: `mtl_rtdir_grid_cell` gives it for a point outside the grid or
one that is not a number, so such a pixel does what every pixel did before. The lists have no fixed length: each cell has
its start in a table, and the cells double in size while there are more than 256 on an axis, 1,048,576 in all, or
4,194,304 entries. One cell holds every light at most, which always fits.

The kernel still applies `mtl_rtdir_reach` and `mtl_rtdir_contrib` to each light it reads, in ascending index, so the
candidates, their order into the ranking and the counts of `r_rt_stats` are the ones of the loop over all lights. The
lights of the buffer change only at a map's load; dynamic lights and lightstyles never were in it.

## Same picture

`scripts/pins.sh` with `PINS_SEED=7`, the build of `origin/main` (40975c151) against this one, `--threshold 0
--bad-threshold 0`: 18 scenarios of `rtprimary-*`, 23 frames each, `failed=0 worst=0 worst_bad=0` in every one.
`rtprimary-models-md5` was recorded by neither build: the game data of the host draws no MD5 soldier.

## What was tried and left out

- A first shadow ray that takes any hit, before the ray that takes the nearest: 26.1 ms against 26.9 to 27.0 (one run),
  and it is not the same picture where an opaque face lies within 0.01 units behind a water or translucent face.
- Cells of 32 units in place of 64: the trace 26.8 ms against 26.9 to 27.0 (one run). Left at 64.
- The sky ray and the bounce ray together cost 3.1 ms of the trace (`r_rt_direct_sky 0`, `r_rt_direct_bounce 0`, one
  run). Leaving out a sky ray where no sky can be seen needs to know that, and the map's visibility data does not say it
  for a ray that passes water and translucent faces by their surface flags. Not done.

## Traced size and frame rate

Same M6, same demo, one run each, a frame's own time on the graphics chip:

| `r_metalfx_scale` | traced | median | 95 % of the frames within | worst |
|---|---|---|---|---|
| 0.5 | 2560x1440 | 39.5 to 40.1 ms | 53.0 to 53.7 ms | 63.8 ms |
| 0.42 | 2151x1210 | 31.2 ms | 40.8 ms | 48.4 ms |
| 0.36 | 1844x1037 | 23.0 ms | 30.5 ms | 36.0 ms |
