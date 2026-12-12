# The water reflections' queries on the render stage (TASK25, slice 1)

Card: TASK25 (#32). TASK61 moved the dlight shadows' and the ambient occlusion's ray queries into
fragment shaders behind `r_rt_stage 1`, on a device whose gate says render-stage (apple9 with
`supportsRaytracingFromRender`). This slice does the same for `r_rt_water`. `r_rt_stage 0`, the
default, draws what it drew.

Of the card's acceptance this slice covers the water's part of the first box: `water.dm2`, the demo of
the comparisons below, plays on `base1`. The sun's queries, the times per effect and an apple7 machine
are left, and the card stays open.

## Where the query runs

In a fragment pass of its own after the lighting resolve, at every `r_rt_water_scale`. It cannot be in
the resolve: a hit the screen shows takes its colour from the resolved picture, at any pixel. The pass
is a full-screen triangle over the trace's two outputs (the reflection, RGBA8Unorm, and the water's
distance, R32Float) at the render size, or over the two reduced-size ones below scale 1. What comes
after the trace reads those textures as before: the blur, the upsample, the blend, the forward pass and
`r_rt_water_show`. The water keeps no history, so `r_rt_temporal` (its blur) does not keep it on
compute either.

The rule is `rm_rtg_stage_water` (`rm_rtgate.c`): `r_rt_stage` asks, the device's path is render-stage,
and the scale's divisor is 1 to 3. No other effect's setting matters to it. RT-primary draws the water
as an overlay and follows the same rule.

Where the world-space path's compute trace reads a list of water pixels made by a first dispatch, the
fragment makes the same test for its own pixel and writes 0, no water, where it fails.

## One copy of the trace

The kernels' bodies are `always_inline` functions in `rm_rtwater.metal`: `rm_rtw_px_listed` (the
list's test), `rm_rtw_ss_px` and `rm_rtw_ws_px` (a pixel's trace) and `rm_rtw_px_count` (the counts).
The kernels call them, and so do the two fragments of `rm_rtwater_rs.metal`, which includes that file
with `RM_RTW_LO_TU` and `RM_RTW_RS_TU`, as `rm_rtwater_lo.metal` does with the first. They were not
moved to a header in `common/`, as TASK262's were: they are some 430 lines, the include arrangement was
there, and the move would have hidden the change in the diff.

## The fallback

A pipeline that cannot be made, or a pass that cannot be bound, says so once on stderr, releases its
pipelines and is not tried again until the water pass closes (`vid_restart`, `r_rt_water 0`). The
compute dispatch draws that same frame. Where the dispatch cannot be bound either, or the upsample has
no encoder, the frame has no reflections, nothing is refused and the next frame tries again. The
console's line comes with that view for a pipeline and with the next for a pass that was not bound:
`ref_metal: rt water: compute dispatch (r_rt_stage 1: the render-stage pass at the effect size could
not be made; the reason is on stderr)`.

## `r_rt_stats 2`

Both paths count the same rays. The render stage adds its counts from the fragment shader, where a
helper lane counts nothing. Its time is the one pass's (with the upsample below scale 1), so the
compact, trace and span times, which belong to the two dispatches, are `-`.

## Results

All on one apple9 host, 640 x 480, `PINS_SEED=12345`, with the pictures of TASK70's `water.dm2` (over
and then under translucent water, every 10th frame) and of `demo2.dm2` (opaque water in some 30 of 616
frames, none in view in the others, every 12th frame, 52 of them). Each run's log named the path.

| Compared | Result |
|---|---|
| `r_rt_stage 1` against `0`, `water.dm2`: `rt-water`, `-half`, `-ss-third`, `-entities`, `-entities-half`, `rt-all-e`, `rt-all-h`, `rt-all-metalfx2` | byte-identical, 12 of 12 frames each |
| the same, `demo2.dm2` | byte-identical, 52 of 52 each, but `rt-all-metalfx2`: 50 of 52 frames differ, by 1 level and in a few pixels 2 |
| the same, the two-path copies: `r_rt_water_hits 0` at scales 1 and 0.5, scale 0.33, `r_rt_temporal 0.9` at 1 and 0.5, `r_rt_water_show 2`, RT-primary | byte-identical |
| `main` at `r_rt_stage 1` against the branch at `1`, shadows, AO and water on | byte-identical (`demo2.dm2` 52 of 52 twice, `water.dm2` 12 of 12) |
| `main` against the branch at `r_rt_stage 0`: the water, all-effects, shadow and AO scenarios | byte-identical |
| the ray counts, `1` against `0`, every frame | equal |

The `rt-all-metalfx2` difference is not the water's, nor is that of two copies at scale 1 without the
scaler: the shadows and the water (`demo2.dm2`, 21 of 52 frames, up to 2,962 pixels by 1 level, one
pixel by 35) and the shadows, the AO and the water (`water.dm2`, 12 of 12 frames, 1 to 3 pixels by 1
level, the same size with `r_rt_water 0`). `main` at `r_rt_stage 1`, with the shadows and the AO on the
render stage and the water on compute, draws the branch's frames to the byte in all three. It is
TASK61's difference between the paths of those two effects in the lighting resolve.

The last frame of `water.dm2` (frame 118) has two versions from run to run, on the compute path too; no
other frame differed in the runs of every frame.

The pipeline failure (a metallib without `rm_rtwater_rs.metal`) and the bind failure (a build whose
bind always fails) each drew the compute path's frames and said each message once, with 0 live objects
at the teardown.

A session with the water in view changed the scale, `r_rt_water_hits`, `r_rt_stage` and `r_rt_water`,
then ran `vid_restart` and two map changes. It left 0 live objects and no message, under the Metal API
validation and in an ASAN and UBSAN build.

Under the Metal API and shader validation both paths ran with no message. Under the API validation
alone the frames are those without it. Under the **shader** validation neither path repeats its own
frames: two runs of `main`'s compute path at `r_rt_water_hits 0` differ in up to some 3,800 pixels of a
frame, and the render stage does so at `1` as well. No ray's result is lost: the pixels hit the water,
but the values set in the eye ray's loop before it ends are gone after it, for 224 to 428 pixels of the
four frames counted on the render stage and 1,651 to 1,936 on compute, and for none without the
validation. Which frames it spoils follows the kind of instrumentation that is on. That points to the
instrumented pipeline and not to an input the engine gives; the compiled code was not read. Without the
shader validation every frame repeated, the one above aside.

No time is given: the host's screen was locked, and this slice measures none.

The bench cases with every effect at `r_rt_stage 1` now trace the water there too, so their stored
baselines are of another configuration. The adapter reports `stage_shadows` and `stage_ao` and has no
`stage_water` yet; the slice that measures adds it.

## What the sun needs

`r_rt_sun` is the one effect left on compute. Its pass is the resolve's input, not its output: it
writes a class per pixel, for the counts, the show view, the accumulation and the upsample, and the
light the resolve reads, which is the light the AO made plus the sun's term. On the render stage it
would need:

- at `r_rt_sun_scale 1`, a fragment pass before the resolve over those two textures, or the term inside
  the resolve. The second gives up the class texture, and the AO's rule, which keeps the AO on compute
  while the sun traces because the sun adds to its light, would have to change with it;
- below 1, a fragment pass at the traced size over the reduced class and visibility textures, with
  `rm_rtsun_up` as it is;
- its rule: `r_rt_temporal` above 0 and `r_rt_sun_show` keep it on compute, as they do the AO;
- the trace shared by `rm_rtsun_trace`, `rm_rtsun_trace_lo` and the fragments, and its counts.

That is a slice of its own, not a few lines.
