# The water's and the sun's queries on the render stage (TASK25, slices 1 and 2)

Card: TASK25 (#32). TASK61 moved the dlight shadows' and the ambient occlusion's ray queries into
fragment shaders behind `r_rt_stage 1`, on a device whose gate says render-stage (apple9 with
`supportsRaytracingFromRender`). Slice 1 does the same for `r_rt_water`, slice 2 for `r_rt_sun` (its own
section, *Slice 2: the sun*, at the end). `r_rt_stage 0`, the default, draws what it drew.

Of the card's acceptance the two slices cover the picture: the same on both paths, for the water on
`base1` (the map of `water.dm2`) and for the sun on `base2` (of `demo1.dm2`). The times per effect and
an apple7 machine are left, and the card stays open.

The sections from here to *Slice 2* are slice 1's.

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

A pipeline that cannot be made, or a pass or its upsample that cannot be bound or encoded, says so once
on stderr, releases its pipelines and is not tried again until the water pass closes (`vid_restart`,
`r_rt_water 0`). The compute dispatch draws that same frame. Where the dispatch cannot be bound either, or
the counts of a pass that was drawn without its upsample cannot be zeroed before it, the frame has no
reflections, nothing is refused and the next frame tries again. The console's line comes
with that view for a pipeline and with the next for a pass that was not bound:
`ref_metal: rt water: compute dispatch (r_rt_stage 1: the render stage's pass was refused; the reason is
on stderr)`. The water's was the first; [FIX364](FIX364.md) made it the rule of all four effects, in one
helper.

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

## Slice 2: the sun

### Where the query runs

In a fragment pass of its own between the G-buffer and the lighting resolve, where the dispatch is, at
every `r_rt_sun_scale`: a full-screen triangle over the two textures the kernel writes. At scale 1 they
are the class (R8Uint) and the light the resolve reads (RGBA16Unorm); below 1 the traced size's class
and visibility (R32Float), and `rm_rtsun_up` follows as it follows the kernel.

The other shape was the term inside the resolve. It would cover scale 1 alone, so the pass would be
needed below it all the same, and it gives up the class texture, which `r_rt_sun_show` draws.

The pass reads no texture it writes. The light it reads is the one the resolve would have read, the
AO's or the raster's; the one it writes is the sun's own, as in the kernel.

The rule is `rm_rtg_stage_sun` (`rm_rtgate.c`): `r_rt_stage` asks, the device's path is render-stage,
the scale's divisor is 1 to 3, and RT7 does not accumulate the sun (`r_rt_temporal` 0). The sun's
denoiser runs only with that accumulation, so it has no condition of its own. `r_rt_sun_show` has none
either, unlike what slice 1 expected here: its view reads the class, which the pass draws. On a map
whose sky is under 2 % no sun is traced and no line is printed.

### The other effects

The order of `rm_rtfx_order` holds on both stages: the AO's light is made before the sun's pass reads
it, or the AO is in the resolve and the sun is off. So the AO's rule is as it was:

| `r_rt_ao_scale` | The AO, with the sun tracing on either stage | Why |
|---|---|---|
| 1 | compute | on the render stage the AO would be drawn in the resolve, after the sun's pass had read its light; only the reason's words changed, since the sun's pass is no longer always a compute one |
| 0.5 (the default), 0.33 | the render stage | its own pass and upsample write the light before the sun's pass |

So with every effect on at its default scale and `r_rt_temporal 0` all four query their rays on the
render stage. At the default `r_rt_temporal`, 0.9, the AO and the sun stay on compute, for the history
needs the compute pass's textures; only the shadows and the water move. The shadows and the water read nothing of the sun's, and their rules do not ask for it.

### One copy of the trace

`rm_rtsun_px_trace` (class, visibility and N.L), `rm_rtsun_px_light` (the light) and
`rm_rtsun_px_count` (the counts) in `rm_rtsun.metal` are `always_inline`; `rm_rtsun_trace`,
`rm_rtsun_trace_lo` and the two fragments of `rm_rtsun_rs.metal` call them. Before, the two kernels
each had a copy. `rm_rtsun_rs.metal` includes `rm_rtsun.metal` with `RM_RTSUN_LO_TU` and
`RM_RTSUN_RS_TU`, as the water's does. In a fragment's SIMD group a helper lane counts nothing and the
first lane that is not one adds the sums.

### The fallback

Both pipelines are made at the first view that asks. Where one cannot be, stderr says so once, both are
released, nothing is tried again until the sun's pass closes (`vid_restart`, `r_rt_sun 0`, a map under 2 % sky), and the rule's answer for
that same view is the compute dispatch, so the console's line and the frame agree:
`ref_metal: rt sun: compute dispatch (r_rt_stage 1: the render stage's pass was refused; the reason is on
stderr)`. Since [FIX364](FIX364.md) a pass or an upsample that cannot be encoded ends the same way, with
the dispatch drawing that frame; before, that frame had no sun and nothing was said.

A scene that cannot be bound is no fallback: `rmb_rt_bind_scene_fragment` refuses on the conditions
`rmb_rt_bind_scene` refuses on, so the dispatch could not bind it either. That frame has no sun, as on
the compute path, nothing is refused and the next frame tries again.

### Results

One apple9 host, `PINS_SEED=12345`, 640 x 480 unless said. `demo1.dm2` plays on `base2`, every 12th
frame (58) unless said. The default `r_rt_sunfloor` (0.5) lets the sun reach a pixel in 37 of its 687
frames, so most runs also have a copy with `r_rt_sunfloor 1`: there it does in 80 frames, up to 98,538
of the 307,200 pixels, and in 21 of the 173 captures of every 4th frame (31,734 pixels on average over
those). Each run's log named the path. Two records of one build were byte-identical on each path.

| Compared | Result |
|---|---|
| `r_rt_stage 1` against `0`: `rt-sun`, `rt-sun-half`, `rt-all-e`, `rt-all-h` | byte-identical, 58 of 58 frames each |
| the same, `rt-all-metalfx2` | 56 of 58 differ; not the sun's, see below |
| the same at `r_rt_sunfloor 1`: scales 1, 0.5 and 0.33, with entities, `r_rt_sun_show 2` at 1 and 0.5, the AO at scale 1 and 0.5 with the sun at 1 and 0.5, the water, the shadows at 0.5, `rt-all-e`, `rt-all-h` | byte-identical |
| the same, the shadows at scale 1, alone or with every effect at 1 | 25 of 58 differ; not the sun's, see below |
| the same, every 4th frame: `rt-sun`; at `r_rt_sunfloor 1` scales 1 and 0.5 and their `r_rt_sun_show 2` | byte-identical, 173 of 173 each |
| the same at 641 x 479, scales 1, 0.5, 0.33 and `rt-all-e` | byte-identical |
| the same, `water.dm2` (`base1`, every 5th frame; its rays reach no sky): `rt-sun`; at `r_rt_sunfloor 1` scales 1 and 0.5, `rt-all-e`, and every effect with entities and the AO at scale 1 | byte-identical, 24 of 24 each |
| the same, `lowsky.dm2` (`fact2`, sky under 2 %) | byte-identical, no sun line |
| the same, `r_rt_temporal 0.9`, scales 1 and 0.5 | byte-identical: the log says compute at both |
| slice 1's build at `r_rt_stage 1` (sun on compute, the others on the render stage) against slice 2's at `1` | byte-identical, 58 of 58 in each of the six compared, those that differ above among them |
| slice 1's build against slice 2's at `r_rt_stage 0`: sun, AO, shadow, water and all-effects scenarios | byte-identical |
| the sun's counts (world, bright, facing away, rays, lit), `1` against `0`, every frame | equal |

The shadows at scale 1 differ in up to 3,109 pixels of a frame by 1 level, and in 6 pixels of the 25
frames together by more, up to 59. `rt-all-metalfx2`, after the scaler, differs in up to some 35,800
pixels of a frame, up to 10 levels, all but 585 pixels of the 56 frames by 1. Slice 1's build,
whose sun is on compute, draws slice 2's frames to the byte in both, so they are TASK61's difference
between the shadows' two paths in the lighting resolve and not the sun's.

A metallib without the sun's fragments drew the compute path's frames at scales 1 and 0.5 (173 of 173
each), with the AO on the render stage and the sun on compute (58 of 58) and in `rt-all-e`, said each
message once and left 0 live objects.

A session on `base2` changed the scale, the AO and its scale, `r_rt_stage`, `r_rt_temporal`, `r_rt_sun`,
the shadows and the water, then ran `vid_restart` and two map changes, one to a map without a sun. The
stage lines followed each change and 0 live objects were left, also under the Metal API validation, with
the shader validation and in an ASAN and UBSAN build, with no message.

Under the API validation the frames are those without it, on both paths. Under the **shader** validation
27 of 58 frames differ by a few pixels from those without it, on both paths alike, and the two paths
still equal each other; no message.

The time of a render-stage pass (the shadows', the water's and the sun's in `r_rt_stats 2`) starts with
its fragment stage. Before the review of this slice it started with the vertex stage, which waits for
nothing and is done in some 0.01 ms, long before the work ahead of the fragments is: in the review's
build that sampled all four points the wait was 0.69 ms of the sun's 0.97 ms at scale 0.5 with entities,
and 0.35 ms of 0.89 ms in `rt-all-e` (medians of 687 frames, shared host, screen locked: the share
counts, not the times). No time of these passes was published before.

No time is given: the host's screen was locked, and this slice measures none. The bench adapter has no
`stage_sun` or `stage_water` yet; the slice that measures adds both. The cases `rtcost-5k-a-all-s1` and
`rtcost-5k-e-all-s1` now trace the sun there too, so their stored baselines are of another configuration;
`rtcost-5k-d-all-s1` sets `r_rt_temporal 0.9` and keeps it on compute. At `r_rt_stage 0` the sun's
textures can now be render targets too, as the other effects' already are; that slice should time it.
