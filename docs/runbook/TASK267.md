# One reader of a frame's GPU time (TASK267)

With `MTL_GPU_TIME` set, `ref_metal` prints one `ref_metal: gpu_ms` line for each command buffer. A frame
has up to seven of them in the recorded logs, and the last ends in ` frame`. The bench adapter added them up.
The MetalFX report took the last one alone.

## The definition

A frame's GPU time is the sum of its `gpu_ms` lines, up to and with the one that ends in ` frame`.
`doc/040_cvarlist.md` says so at `MTL_GPU_TIME`. `scripts/lib/gpu_ms.awk` is the one reader:

- `adapter_metrics` in `scripts/bench/adapters/quake2.sh` takes the frames past `skip=` and before the
  timedemo line;
- `gpu_frames` in `scripts/metalfx-report/mfx.py` takes every frame of the log.

A `gpu_ms` line that is not one as the renderer writes it (no number, cut by another writer) counts in no
frame. When it was the line that closes a frame, the lines before it count in the next frame: the adapter
then has one frame fewer, and one sum of two frames. The adapter names the first such line on standard
error, and its metrics are those of the other lines. The report refuses the log, and the scenario's rows
say `error` with the line.

`q2_check_log` in the adapter reads a log line with `Setting mode` as `adapter_metrics` does: where two mode
lines ran together on one log line, the first counts. Before, the last one did, so the check and
`metric.fullscreen` could differ.

## What the recorded logs show

364 logs were read: TASK243's, FIX234's and three of a 640x360 run. In 321 of them there are both `gpu_ms`
lines and a timedemo result. None has a line that cannot be read. The adapter before and after this change
prints the same metrics for all 364 logs, byte for byte.

The last line alone leaves out much of the frame. Medians per run, over the timedemo's frames; "Left out" is
the share of the run's total:

| Runs | Lines a frame | Sum, ms | Last line, ms | Left out |
|---|---|---|---|---|
| 132 bench runs at 5120x2880 (TASK243) | 2.0 to 4.6 | 2.65 to 57.6 | 0.94 to 27.9 | 2 to 96 % |
| 15 runs at 5120x2880 (FIX234) | 2.0 to 4.0 | 12.5 to 14.5 | 5.07 to 13.8 | 4 to 61 % |
| 640x360, stock | 2.7 | 0.101 | 0.097 | 7 % |
| 640x360, ray traced, full size | 5.6 | 7.98 | 0.059 | 99 % |

One `metal_stats 2` log (`rtcost-5k-a-all-default`, 20261130T005242Z, run 1, the demo's 689 frames), frame by frame: the sum is 4.13 to 10.9 ms
above the last line, median 8.31.

## The limit: buffers that overlap

The copy to the window is committed after the ` frame` line. Its line counts in the next frame's sum.
Buffers that run at the same time count twice in a sum, so the sum over a timedemo can pass its wall time.
Both over the frames the timedemo counted, the wall time from the printed fps:

| Runs | Sum above the wall time | By |
|---|---|---|
| display sync on (the bench's runs and dry runs, and FIX234's) | 3 of 195 | 0.5 to 0.6 % |
| display sync off (the bench's pre-warm runs) | 35 of 123 | 0.2 to 5.5 %; 10.5 % in one 1.1 ms Retro run |

A run is in the table only when its sum is above the longest wall time that the rounding of the fps allows; one
more pre-warm run is above the printed one by less.

- The three with display sync on are the stored baseline of one case, `rtcost-5k-den2-ao` (denoised ambient
  occlusion with MetalFX at 5120x2880), so those runs count some GPU time twice.
- The log does not say which buffers ran at the same time. With display sync off the copy has its own queue and
  nothing waits for it.
- The excess is a lower bound. A sum below the wall time does not prove that no buffers overlapped.
- The MetalFX report runs with `r_vsync 0`, so its GPU column can be too high in this way.

## Numbers read before this change

`docs/runbook/FIX86.md` draws a conclusion from the report's old column and is marked there. A GPU column of
an older report does not compare with one made now.
