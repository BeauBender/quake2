# TASK435: a lost speed gain of the ray-traced looks is noticed

Card: TASK435 (#1823), findings AR-3, AR-5 and AR-11 of [the review of 2027-01-01](../reviews/2027-01-01-window-7dab4b16.md).

[TASK414](TASK414.md), [TASK417](TASK417.md), [TASK419](TASK419.md) and [TASK420](TASK420.md) made *Enhanced* and *Ray traced* faster by
leaving work out. A later change that does this work again draws the same picture, so no picture test sees it. `tests/check-ref-metal.sh`
counts the work now. It measures no time.

## What is counted, and where

On the GPU, in `tests/metal/rmb_light_probe.m` (`counts`), with the back ends and the kernels as they ship. The name is what the check
prints when the work is done again.

| name | decided in | counted by | now | when it is lost |
| --- | --- | --- | --- | --- |
| the sun's tiles with nothing to filter (420) | `rm_rtsun_denoise`, `mtl_rtd_tile_idle` | library | 0 pixels read of 576 | 576 |
| the sun's tiles of one value (420) | `rm_rtsun_denoise`, `mtl_rtd_tile_same` | library | 0 filtered in shadow, 432 at an edge | 576 |
| the sun's tiles without a sample (420) | `rm_rtsun_temporal`, `mtl_rtd_tile_leave` | library | 0 histories written | 576 |
| the sun's rays (420) | `rm_rtsun_px_trace`, the view's `dir[3]` | the light | 0 pixels lit | 336 |
| the sun's one pass (420) | `rmb_rtsun_trace` | threads | 0 of `rm_rtsun_trace` | 576 a view |
| the water's search, and its blur (420) | `rmb_rtw_trace_ws`, `rmb_rtw_blur` | threads | 0 and 0 | 64 and 64 |
| the AO at its traced size (417) | `rmb_rtao_trace` | threads | 16 in each of three steps | 64 |
| the lights a pixel reads (414) | `rm_rtdir_direct`, the cell's list | library | 462 by 64 pixels, 480 at most | 3072 |
| the shadow rays of light that cannot show (419) | `rm_rtdir_direct`, `mtl_rtdir_weight` | `r_rt_stats`' count | 58, 64 at most | 360 |

The light: the view says that no ray can meet the sky, and the sun stands where a ray would, so a lit pixel had its ray. Threads: the probe
puts itself in front of three Metal methods and adds up what each kernel is given. Library: `hl_count` in the check builds the three shaders
once more, with a counter at each place. Nothing of it is in the game.

On the host, in `test_counts` of `tests/metal/rm_rtdir_test.c`, which runs in CI too:

| name | now | bound |
| --- | --- | --- |
| cells tried for far lights: four lights whose reach meets a corner of the grid, four whose reach does not (AR-5) | 1,331,000 | each of the first against every cell, twice; none of the others |
| cells tried for a map's lights, 300 of them | 928,166 | the cells of each light's own box, twice |
| lights listed in the cells | 270,960 | 347,709 |
| shadow rays of 2,000 pixels with 40 lights | 40,320 | 41,000; 63,933 with every light whole |

The small map of the card is in the probe too: 48 lights, points, spots and emissive faces, over a floor of 1024 units. The light by the cells'
lists is that of a walk over all lights to the byte, for the view that the frame uses and for `r_rt_direct_show 2`. One line of text is held
besides: the scene tells the water's back end that a view can show no water.

Each name has a mutant that does the work again, and the check wants a failure by that name. They are built into four programs and libraries, so
that the check gets no more than about ten seconds longer, and each of these has to fail by the names of its own mutants and by no other. Ten
of the GPU's eleven were run alone once too, with the same one line each. The tiles without a sample have two: the test of the tile gone, and the test there
but its answer not asked, which was only run together with the others of its build. For the second the counter has to stand at the work, and not beside the
decision.

## When it is red

`FAIL ... (the water's search, step 0, r_hdr 0)` names the saving, and the table above the place. When a change means to do that work, correct the
number and say in its page what it costs, with `scripts/bench/bench.sh` before and after.

## What it cannot see

- **How long the work takes.** A slower shader with the same counts passes, and so does a copy of the candidates by value, which was the larger part of
  TASK414's gain. For that there is a run of `scripts/bench/presets.sh` in step 6 of [Making a release](../../doc/070_packaging.md#making-a-release).
  A person reads it, and it stops nothing by itself ([record 0014](../decisions/0014-no-performance-gating.md)).
- **A pass that comes back by another call.** The threads are counted at `dispatchThreads`, which these passes use. The sun's one pass and the AO's third step
  are only asked to be none, so either of them through `dispatchThreadgroups` would not be counted.
- **A ray that is cast and not used.** The sun's rays are counted by what they light.
- **CI.** The hosted Macs trace no rays, so only the host's counts run there, with the text pins of `rm_rtdir_direct`. The last line of the check begins
  `ok, WITHOUT THE GPU PROBE OF THE LIGHT` then, with the reason. The local gate on a Mac with ray tracing runs all of it.
- **Whether a view is judged well.** `tests/metal/rm_rtsunscene_test.c` has the rules for no sky and no water, on small maps.
- **The bound that AR-5 asks for.** A light that touches the grid is tried against every cell, so 2,048 of them still cost 4.3e9 tries while a map
  loads. The check holds the cost of one. A bound on all of them, with larger cells past it, is not built.

## The cases on demo2

`look-5k-enhanced-1-demo2.case` (TASK434) is `preset-5k-enhanced-1.case` on demo2: the same settings but for the demo and its number of frames.
`look-5k-raytraced-0.5-demo2.case` is new and the same for `preset-5k-raytraced-0.5.case`. It was not run for this card.
