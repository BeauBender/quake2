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
39.8 ms a frame. At the lane's last commit of code, d5c09b47f, a set of 12-31 gives 24.2 (23.7 to 24.5), 41.3 ms a frame;
`bench.sh drift` right after it stayed inside its own set.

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

Two things were added after the review. `mtl_rtdir_grid_cell` hands the three converted numbers to
`mtl_rtdir_grid_index`, which compares them with the grid's counts as integers and gives the cell of every light when one
is too large: the test for a point that is not a number is a float comparison, which a shader built with
`-fmetal-math-mode=fast` may be compiled without, and the integer comparison is not. The builder passes over a light
whose reach ends short of the grid's box before it tries the cells of that light's box one by one: 2048 lights at
(18192, 18192, 18192) with the largest intensity cost 4.2e9 tries and 2.7 s of a map's load before (the security
review's measurement), and none now. `rm_rtdir_grid_tested` counts the tries for the test that holds this.

The kernel still applies `mtl_rtdir_reach` and `mtl_rtdir_contrib` to each light it reads, in ascending index, so the
candidates, their order into the ranking and the counts of `r_rt_stats` are the ones of the loop over all lights. The
lights of the buffer change only at a map's load; dynamic lights and lightstyles never were in it.

## Same picture

`scripts/pins.sh` with `PINS_SEED=7`, the build of `origin/main` (40975c151) against the lane's, `--threshold 0
--bad-threshold 0`. All 19 scenarios that set `r_presentation 3` (`rtprimary-*`), 23 frames each, are `failed=0 worst=0
worst_bad=0`, and every frame is the same file byte for byte (`cmp`):

- 18 of them with the plain game data, the lane at f6dfedeb8 (the kernel with the integer comparison) against the
  records of main made on 12-30.
- `rtprimary-models-md5` with the game data that holds the re-release's models, recorded on 12-31 by both builds: each
  engine log has the line `r_md5: models/monsters/soldier/tris.md2: drawn from its MD5`, which the scenario asks for.
  `rtprimary-models` was recorded with that data too, as a control, with the same result. The first round had no record
  of this scenario, because it ran with the plain data, which has no MD5 file.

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

Which of them keeps 30 frames a second: **`r_metalfx_scale 0.36`**, in the sense that 95 % of the frames take 33.3 ms
or less (30.5 ms in the table; 99 % of the 705 frames of that run are within 33.3 ms, and its median of 23.0 ms is 43
frames a second). At 0.42 only the median is under 33.3 ms: a third of its frames take longer, so it averages 32.7
frames a second and does not keep 30. The picture for the owner is of that same setting,
`pictures/compare-0.5-left-0.36-right.png` in the card's folder of artifacts: one view of `base1` at 5120x2880, 0.5 on
the left and 0.36 on the right (`small-compare.png` is the same at a quarter of the size).

This is said for demo1 only. On demo2 (the level `waste2`, with many more lights in reach of a pixel) the look is
slower: 19.45 frames a second at 0.5 on the same Mac, so no size named here keeps 30 there. TASK421 (#1795) follows
that.

## Enhanced and stock

Measured on 12-31 on the same Mac with `bench.sh baseline put`, three runs a set, frames a second in the order of the runs:

| case | commit | runs | stored |
|---|---|---|---|
| `preset-5k-enhanced-1` | 40975c151 | 30.8, 31.0, 31.1 | yes, all quiet |
| `preset-5k-enhanced-1` | d5c09b47f | 31.3, 31.3, 31.5 | no: the second run was not quiet |
| `preset-5k-enhanced-1` | d5c09b47f | 31.3, 31.3, 31.4 | no: the first two were not quiet |
| `preset-5k-stock` | 40975c151 | 2024, 1850, 2048 | no |
| `preset-5k-stock` | 40975c151 | 2036, 1977, 2616 | no |
| `preset-5k-stock` | d5c09b47f | 1695, 2048, 2054 | no |

The bench stores no set that has a run beside which something else used the graphics chip, so there is no stored set of
Enhanced after the change and `bench.sh drift` could not judge it. The three quiet runs of it, 31.3, 31.5 and 31.4, are
each faster than every run before the change. The stock look's demo lasts a third of a second here, its runs differ by a
third from each other on one commit, and no set was quiet: these numbers show no difference and could not show a small
one. What the change can do to these looks is also known from the code: the grid is built once, when a map's lights are
uploaded, and only the kernels of the Ray traced look's direct light read it.

## What each line of the card rests on

1. *At most 60 ms a frame at 0.5.* `bench.sh baseline put` of `scripts/bench/cases/preset-5k-raytraced-0.5.case`, three
   runs a side: 9.4, 9.5 and 9.5 frames a second at 40975c151, 25.1 in each run at 47cc1e739. The bench's figure is a
   run's mean rate, so the line's number is the median of three runs' means, 39.8 ms a frame against 105. The median
   over the frames of one run, 39.5 to 40.1 ms, is from the measuring build's frame log and is not the bench's. At
   d5c09b47f, the lane's last commit of code, 23.7, 24.2 and 24.5: a median of 41.3 ms.
2. *A setting that keeps 30.* The section above: one run each, from the frame log of the measuring build
   (`metal_frame_log`, a tool that does not land).
3. *The same pictures in every pin.* The section "Same picture": 19 of 19 scenarios at f6dfedeb8.
4. *665 lights more that reach nothing cost at most 1 ms.* One run with them and two without, of a measuring build
   whose cvar `metal_far_lights` adds such lights and is not part of this change: `rm_rtdir_trace` 26.8 ms a frame with
   them, 26.9 and 26.9 without, and 25.0 frames a second against 25.0 and 24.9. In the tree, `test_grid` adds one far
   light to 700 and holds that every cell's list is unchanged, and builds the grid for 2048 lights whose reach misses
   it without trying a cell; neither is a time.
5. *The NaN guards under any math mode.* The change sets no build flag, so the shaders are built as on main (safe
   math), and the guards' own cases are those of `tests/check-ref-metal.sh`. The one guard this change adds is held
   twice, by a float comparison and by integers (`mtl_rtdir_grid_index`), the second in case the first is compiled
   away; `test_grid` runs the integer part on every combination of small, edge and wild words.
6. *Enhanced and stock not slower.* The section above: Enhanced by its quiet runs, without `drift`; stock by nothing
   better than the code. The verdict is on the card.
7. *`scripts/test.sh` green.* Not run by the lane; the gate is the orchestrator's.

