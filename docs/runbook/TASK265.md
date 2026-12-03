# The shadow cells' lit and unlit frames (TASK265)
<!-- index: the quake2 bench adapter reports `gpu_frame_ms` for the frames that ran the shadow pass and the frames that did not apart (`_lit`, `_unlit`, each with p90, p95 and n), matched as FIX235 describes; the check has a hand-computed fixture and three mutants -->

FIX235 (`docs/runbook/FIX235.md`) found that the shadow cells' p95 frame is twice their median because the ray-traced
shadow pass runs only on frames with a dynamic light, about half of `demo1.dm2`'s frames. One number over all frames
mixes two populations. The quake2 bench adapter now reports them apart.

## What the adapter reports

`gpu_frame_ms_lit` and `gpu_frame_ms_unlit`, each with `_p90`, `_p95` and `_n` (nearest rank, as `gpu_frame_ms`).
The frames are the ones `gpu_frame_ms` counts: past `skip=` and before the timedemo line. The existing metrics keep
their names and values. A log with no `rt shadows: frame` line (a case without `r_rt_stats 2`, or an AO-only case)
gets no split, since every frame would otherwise read as unlit.

## How a frame is called lit

As FIX235 matched them. Under `MTL_GPU_TIME` frame k's `gpu_ms` lines come before frame k+1's `rt: frame` line, and
the shadow pass's line for frame k is printed during frame k+1. So a shadow line read after k frames have completed
(k lines that end in `frame`) names frame k. The adapter keeps each frame's time and marks frame k lit on such a
line, then splits at the end of the log.

- A shadow line after the timedemo line is ignored: the engine draws on after the demo, and the line could name the
  demo's last frame or a later one. So at most the last demo frame can be read as unlit when its line falls after the
  timedemo line; this moves a set's count by one at most.
- The `skip=` and `after_frame=` filters do not apply to the marking, only to which frames are counted.

## The check

`tests/check-bench-quake2.sh` has a synthetic log with lit and unlit frames (one of each kind split over two `gpu_ms`
lines, a lit frame inside `skip=`, a shadow line after the timedemo line), with the expected sets computed by hand in
a comment. Its mutants (every frame lit, the line read as naming the next frame, the previous frame, and a shadow line after the timedemo line counted) are each
caught.

## Review round 1

The `!td` guard on the lit mark was untested: the fixture's post-timedemo line (`_sh 11`) named a frame an earlier
line had already marked lit. The fixture now has no shadow line for frame 10 before the timedemo line, so frame 10
is unlit (lit 4, 6, 8; unlit 3, 5, 7, 9, 10) and a fourth mutant, which drops `!td`, is caught.

## Still open

The acceptance line that the lit frames of `rtcost-5k-e-shadows-s0` have a p95 within 30 % of their own median needs
a quiet timing window and is not measured here.
