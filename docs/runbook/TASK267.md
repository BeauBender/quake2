# TASK267: one definition of a frame's GPU time, one parser of the `ref_metal: gpu_ms` line

Card TASK267 (#933), architecture review finding AR-34. The bench adapter and the MetalFX report read the same `ref_metal: gpu_ms` lines two ways.

## Experiment (synthetic log)

No real `metal_stats 2` log was used: the artifacts folder holds none that was kept with its `gpu_ms` lines, so the log is **synthetic**, built from the renderer's format (`rmb_device.m` prints `ref_metal: gpu_ms %.4f` for every completed command buffer, with ` frame` appended for the buffer labelled `ref_metal frame`). Frames are split over several lines, one line has another writer's text before it, one line has text after ` frame`, and one sum never ends in a frame:

| Fixture lines | Adapter (sum to the ` frame` line) | Report before (`GPU_FRAME_RE.findall`) |
| --- | --- | --- |
| `1.0`, `Map: base1ref_metal: gpu_ms 2.0`, `3.0 frame` | 6.0 | 3.0 |
| `4.0 frame` | 4.0 | 4.0 |
| `5.0`, an unrelated line, `6.0 frame` | 11.0 | 6.0 |
| `9.0 frame trailing` | not a frame | 9.0 (counted: the regex was not anchored) |
| `100.0` with no ` frame` after it | not a frame | not a frame |

So on one log the adapter's median frame was 6 ms and the report's was 4 ms, and the report counted a fourth frame the adapter refused.

## The definition

A frame's GPU time is the **sum** of the `gpu_ms` values up to and including the ` frame` line. Reason: the renderer prints one line per command buffer and marks only the frame's last one (`rmb_device.m`), and `metal_stats 2` splits the frame around the MetalFX scaler into several buffers (`rmb_frame_cut`), so the last buffer alone leaves out most of the frame. The adapter already summed, and its stored baselines and tests depend on it, so the report adopts the adapter's rule rather than the reverse.

## One parser

The report's `mfx.py` now has `gpu_frames(text)`, which reads a line the way the adapter's metrics awk does: from the first `ref_metal: gpu_ms ` on the line, only a line that ends after the number or after ` frame`. The adapter's awk is unchanged. The two are kept equal by the same fixture and the same numbers in both checks, not by shared code (a shell awk and a Python module share no code without a new process hop).

The report does not cut the frames at the timedemo line or skip a warm-up the way the adapter's `skip=` and timedemo cut do; it takes the median of every frame in its own timed run. That difference is unchanged and not part of this card.

## Setting mode

`q2_check_log` read the window's `vid_fullscreen` with a greedy, unanchored sed (the last `Setting mode` on a line); the metrics awk reads from the first `Setting mode ` on a line and anchors there. `q2_check_log` now uses an awk with the same `from` and the same pattern, so the refusal and the metric read one line the same way.

## Tests

- `tests/check-bench-quake2.sh`, test `gpu-fixture`: the fixture reads as 6, 4, 11 (median 6, p90 and p95 11, n 3). Mutants: the last buffer instead of the sum, and every line taken for a frame's end. Both are caught by `gpu-fixture`.
- `tests/check-metalfx-report.sh`, assertion `frames-gpu`: `mfx.gpu_frames` on the same fixture gives `[6.0, 4.0, 11.0]`. Mutants `gpu-last-buffer` and `gpu-unanchored` are caught by `frames-gpu`.
- `doc/040_cvarlist.md`: the `MTL_GPU_TIME` entry defines a frame's GPU time.

The renderer's output and the frozen harness primitives are untouched.
