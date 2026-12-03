# The ray-traced effects' GPU time at 5120x2880, and the Retro pass (TASK243)
<!-- index: the ray-traced effects' GPU time per frame at 5120x2880 and the Retro pass before and after, from the `rtcost-5k-*` bench cases (skeleton: the cases, the adapter's frame metric and the dry runs; the window's numbers are not in yet) -->

TASK243 carries the timing rows of TASK109, TASK126, TASK190, TASK191 and TASK113 and the TASK61 and INFORM16 decision
(render stage or compute dispatch), measured in one window on the M6 with the screen unlocked, and the Retro pass
before and after (TASK201). The plan is kept outside the repository. This file has the headings the results fill in
after the window; it holds no number yet.

## What the quake2 adapter reads

The frame's GPU time, the passes' times and the render stage flags, as `doc/100_renderpins.md` ("Timings with
bench.sh") lists them: `gpu_frame_ms` (median, p90, p95, count), `rtdt_ms`, `rtmodels_ms`, `rtwater_ms`,
`stage_shadows` and `stage_ao`. For the shadow cells it also reports `gpu_frame_ms_lit` and `gpu_frame_ms_unlit`
(each with `_p90`, `_p95`, `_n`), the frames that ran the shadow pass apart from the frames that did not, so judge a
shadow cell's spread on the lit set (TASK265, `docs/runbook/TASK265.md`). `env.MTL_GPU_TIME=1` is a case setting, `BENCH_Q2_DEMOS` supplies `water.dm2`.

## The cases

The `rtcost-5k-*` cases in `scripts/bench/cases/`, by the plan's batch.

| Batch | Cases | Rows they feed |
|---|---|---|
| B1 | `a-all-default`, `e-all-s0`, `e-all-s1`, `a-all-s0`, `a-all-s1`, `d-all-s0`, `d-all-s1` | TASK61, INFORM16, TASK109 |
| B2 | `e-shadows-s0/s1`, `e-ao-s0/s1`, `a-shadows-s0/s1`, `a-ao-s0/s1` | TASK61, TASK109, TASK126 |
| B3 | `a-sun`, `a-water`, `h-all`, `e-sun-half`, `e-water-half` | TASK109, TASK126 |
| B4 | `pm8`, `rtprimary-weapon` | TASK190, TASK191 |
| B5 | `den{0,1,2}-{shadows,ao}` | TASK113 |
| Retro | `retro`, `retro-filter` | TASK201 |

## Dry runs, screen locked

The adapter's argument list against the engine once per case, with `MTL_GPU_TIME=1`, fed to the metric parser: the
argument count, the path line of each render-stage cell, the timedemo line before `seconds=` ends, and the metrics.

## The window

The host, the clocks, the thermal state and the order the cells ran in.

## Results

### Configuration A, E, D and H

### The render stage against the compute dispatch

### The denoiser rows

### The RT-primary rows

### The Retro pass before and after

## What the window did not show
