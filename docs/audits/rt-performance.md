# Audit of the ray-traced effects' GPU time (TASK243)

Scope: the GPU time of a frame and of each ray-traced pass on the M6 at 5120x2880, from the `rtcost-5k-*` bench cases
(see [TASK243](../runbook/TASK243.md)). Each row gives the median and p95 per-frame GPU time, the fps, `scaler_ms` and
the per-pass times, with the internal, effect and output sizes, the case, the inputs id and the host token. No number
is in this file yet: the window fills it in.

## Method

How the figures were measured: `MTL_GPU_TIME=1`, the frame cut, the frames counted, the host's state.

## Configuration A

## Configuration E

## Configuration D

## Configuration H

## Render stage and compute dispatch

## RT-primary

## Denoiser

## The Retro pass
