# Image quality of options A, E and the hybrids on ray-traced frames (TASK110, RT12)

TASK110 is RT12 of [`docs/plans/metal-raytracing-design.md`](../plans/metal-raytracing-design.md)
(section 6). It runs section 2's "image-quality program" on ray-traced frames. The program names
its candidates as "Configurations a test names" define them. The card is image quality, not
timing (record 0014), so no slice needs a quiet host or the timing lock beyond what a capture
takes.

**The rename.** The card still says `r_rt_scale`. TASK109's rescope (#263, the owner's direction
of 2026-11-14) removed it: `r_metalfx_scale` is the internal scale for every path, and option A
is `r_metalfx 2`. So in this card:

| Card's text | Here |
|---|---|
| A: `r_rt_scale` at its default, 0, every effect scale at 1 | `r_metalfx 2`, `r_metalfx_scale 0`, every effect scale at 1 |
| A at one other `r_rt_scale` | `r_metalfx 2`, `r_metalfx_scale 0.5` (the other scale; picked here, see slice 3) |
| E: every effect scale at 1/2, `r_rt_scale 1` | `r_metalfx 0`, every effect scale at 1/2 |
| H: `r_rt_scale 0.5`, every effect scale at 1/2 | `r_metalfx 2`, `r_metalfx_scale 0.5`, every effect scale at 1/2 |

The effect scales are `r_rt_shadows_scale`, `r_rt_sun_scale`, `r_rt_ao_scale` and
`r_rt_water_scale` (TASK126). `r_rt_ao_scale` defaults to 0.5, so every configuration sets all
four explicitly.

## The slices

Each slice is its own pull request with its own runbook section here. Nothing derived from game
data is committed or attached anywhere: frames, masks, traces and per-frame tables stay in the
local artifacts folder, and only aggregate numbers (scores, pixel counts, frame numbers) reach
this repository.

### Slice 1: the metric tool (this pull request)

- **Files.** `scripts/pins/imgq.c` (the tool), `tests/imgq/imgq_test.c` (its host test),
  `tests/check-imgq.sh` (the check), and the check's lines in `tests/ci-checks.txt` and
  `tests/ci-map.txt` (the fast group).
- **Acceptance subset.** PSNR and SSIM per region with masks as frames, from the toolchain
  alone. The perceptual metric's absence is stated (below). The regions are mapped to what the
  renderer can produce (below). Criterion 4 (nothing derived from game data is committed) holds,
  since this slice touches no game data.
- **Hold.** None: no engine run, no pin, no game data.

### Slice 2: the cases, picked from the traces

- **Files.** A trace reader beside `tests/refrecord/refrecord-test.c`, built against
  `src/client/vid/refrecord.c`, as TASK117's sprite counter was. It is a host program with a
  host test on a synthetic trace and a check with mutants. The cases' frame lists go in this
  file.
- **What it does.** For `rt-shadows`, `rt-sun`, `rt-ao`, `rt-water` and `world`, it reads the
  trace of each scenario's demo and names the frames of each case:
  - **Still camera.** One frame repeated: the trace's frame with the smallest view change from
    the frame before it, the first such frame after the first 30 frames (section 8's start
    level).
  - **Moving camera.** The demo as recorded: the scenario's own `frames` line.
  - **Fast turns.** The frames whose view yaw changes by more than 5 degrees from the frame
    before. A replay at 120 frames a second halves the step, so the angle is per 1/60 s,
    scaled by the rate.
  - **Muzzle flashes.** The frames with a dlight that was absent from the frame before, within
    64 units of the view origin. The refdef carries no dlight kind, so this is the reading.
  - **Lightstyle changes.** The frames where any `lightstyles[]` value changes.
  - **Disocclusion.** This case needs an engine run, so slice 2 only names the rule: the frames
    whose `r_rt_stats 1` line shows RT7 rejecting more than 10 % of the pixels. Slice 3 takes
    the line from the reference run and adds the frames.

  The design leaves the angle, the distance and the share open. The values above are the
  smallest safe readings and are recorded with the frames. A case with no frame in a scenario is
  recorded as empty, not padded.
- **Replay at 60 and 120 frames a second.** The traces are recorded at the demo's rate. The
  replay feeds the refdef at `cl.time` steps of 1/60 and 1/120 s. The reader lists the events'
  frame numbers at both rates: a muzzle flash lasts about 2 frames at 60 Hz and 4 at 120 Hz, and
  a lightstyle steps every 6 and every 12 frames.
- **Acceptance subset.** Criterion 1, the case naming with frames at both rates (the
  disocclusion frames follow in slice 3). This file records only frame numbers and counts.
- **Hold.** None for the host test. Reading the owner's traces needs the game data on the T2
  host. That is a local run with no timing lock, and only its frame numbers are committed.

### Slice 3: the masks, the reference and the candidate runs

This slice changes the renderer. Above about 1,000 lines it lands as 3a (renderer outputs,
host-tested, no runs) and 3b (the runs).

- **Files, 3a.** `ref_metal` development outputs, each a new `r_rt_gbuffer_show` value or a new
  `*_show` cvar, documented in `doc/040_cvarlist.md`:
  - a region view at the output: one level per region class, written by the passes, not derived
    from the image;
  - a linear depth view in full precision, for the silhouette's depth step;
  - a converged-reference mode for RT7: a running mean in place of the 0.9 blend, and the
    denoiser off. Today `r_rt_temporal` caps at 0.98 and only a young history is a plain mean,
    so no setting gives the reference the program defines.

  Each output gets a host test of its decision in `tests/metal/`, as the other `rm_*_test.c`
  files have.
- **Files, 3b.** One scenario per candidate and the reference, beside `rt-all-e.cfg`,
  `rt-all-h.cfg` and `rt-all-metalfx2.cfg`, in the configurations of the table above. A driver
  replays each case at 60 and 120 frames a second, captures the frames at the output with the 2D
  layer apart (TASK117's `r_hudscale 0`, `scr_centertime 0`, `con_notifytime -1`), and runs
  `imgq` and `framediff` on them. Everything it writes goes to the artifacts folder. The mask
  captures (`r_rt_gbuffer_show 3`) are taken at native scale, `r_metalfx 0`, since an upscaled
  id capture would resample the id edges into values that are no multiple of 40.
- **The candidates.**
  - **A**: `r_metalfx 2`, `r_metalfx_scale 0`.
  - **A at 0.5**: `r_metalfx 2`, `r_metalfx_scale 0.5`. 0.5 is the other scale. It matches H's
    internal size, so A at 0.5 and H differ only in the effect scales.
  - **E**: `r_metalfx 0`, every effect scale at 0.5.
  - **H**: `r_metalfx 2`, `r_metalfx_scale 0.5`, every effect scale at 0.5.
  - **B**: `r_metalfx 3` (the denoised scaler), only where `r_metalfx_modes` says the GPU has it.
    With an effect on, `rm_fx_run` runs it, otherwise it falls back to `2`. Whether it replaces
    RT7, as option B is defined, is TASK113's (#267, open). Slice 3 records what ran, from the
    `metal_stats` line.
  - **D**: not selectable. `r_metalfx_interp 1` is set back to `0` on every GPU (doc/040), so D
    is recorded as absent.
- **Acceptance subset.** Criterion 2: the runs, compared with the converged reference at the
  same output from the same replay. The disocclusion frames of criterion 1. Criterion 4.
- **Hold.** The T2 host with the owner's game data, a fixed `PINS_SEED`, and the effect looks
  accepted on INFORM11 (closed). The reference is not real time: about 2.4 s a frame at 64
  frames of accumulation. So 3b is long but needs no timing lock, only a free GPU.

### Slice 4: the scores and the quality floor

- **Files.** The design document, section 2: a scores table per option, case and region (PSNR,
  SSIM, still-camera stability as `imgq`'s `mad` between consecutive frames, event response as
  the frames until a region's error returns to its level before the event, and `framediff`'s
  score and bad fraction beside them), and a proposed quality floor. Also this file and its
  index line.
- **The floor.** Picked here as the smallest safe reading, since the design asks for a proposal
  from the distributions and names no statistic. Per region, the floor is the 5th percentile of
  the worst-region SSIM of the configuration-C (native, scale 1) frames against the reference,
  less 0.01. An option below the floor in any region of any case is not a default there (policy
  item 2). The owner may set another floor on INFORM12.
- **Findings.** A default that should change is a finding for RT10 (TASK62, #105): a comment
  there, not a change here.
- **Acceptance subset.** Criteria 3 and 5, and `scripts/test.sh` green.
- **Hold.** None. It reads slice 3's tables, offline.

## Slice 1: the metric tool

`scripts/pins/imgq.c` sits beside `framediff.c` and reads the same frames: uncompressed 24- and
32-bit TGA, the pin capture's format. The output file itself is never a symbolic link (a link in
a directory above it is followed), and is never anything but a regular file; the tool truncates
it. A file it cannot read exactly is a format error, exit 3: another type, a colour map, a depth
other than 24 or 32, no pixels, fewer bytes than its header promises, or another row origin
between two inputs. Its metrics are section 9's (TASK117), so slice 4's numbers compare with TASK117's:

- the luma Y = round(0.299 R + 0.587 G + 0.114 B) of the 8-bit frames;
- PSNR = 10 log10(255² / MSE) over a region's pixels;
- SSIM as Wang et al. (2004) define it: an 11 x 11 Gaussian window, sigma 1.5, K1 0.01,
  K2 0.03, L 255, no downsampling. The map is computed where the window lies inside the frame,
  and a region's SSIM is the mean of the map over the window centres in the region.

It also prints `mad`, the mean absolute luma difference over the region's pixels. Between two
consecutive frames of one candidate, that is the program's still-camera stability.

```
imgq REF.tga CAND.tga [--mask NAME=M.tga]...
    imgq region=NAME pixels=<n> mse=<f> psnr=<dB|inf|none> ssim=<f|none> windows=<n> mad=<f> w=<n> h=<n>
    one line for "all", then one per mask in order; "all" is reserved and no mask takes it as its name;
    exit 0, 3 on a format or size mismatch, 1 on usage
imgq --matmask MAT.tga OUT.tga ID[,ID]...   an r_rt_gbuffer_show 3 capture to the mask of those ids
imgq --edge MAT.tga OUT.tga                 the pixels within one pixel of a material-id change
imgq --minus A.tga B.tga OUT.tga            A's pixels less B's
```

A mask marks a pixel when any of its channels is above 0, as `framediff --mask` does. `none`
means a region has no pixel (PSNR) or no window centre (SSIM). For `--matmask` and `--edge`, a
pixel whose channels differ, or are more than 4 levels from a multiple of 40, is no material id:
the mode then writes no mask and exits 2. It does not open OUT in that case, so an OUT that
exists is left as it was: the caller checks the exit status.

**The host test.** `tests/imgq/imgq_test.c` builds the frames itself:

- Identical frames give infinite PSNR and an SSIM of 1.
- A constant offset of 10 gives MSE 100 and 10 log10(65025 / 100) = 28.130804 dB.
- A hand-computed case: an 11 x 11 frame has one window, and pixel pairs mirrored about its
  centre take m + 2 and m - 2, so the weighted mean is exactly m. The weighted variance is then
  4 (1 - wc), wc being the centre's weight 1 / S², with S = Σ exp(-k² / 4.5) = 3.759233. Against
  the inverted frame the SSIM is (C2 - 2 var) / (C2 + 2 var) = 0.774581. Against the frame plus
  10 it is the luminance term alone, 0.997178.
- The test also covers:
  - the regions: the pixel counts, window counts, PSNR and SSIM of each half, and an empty mask;
  - a frame narrower than the window, which has no SSIM;
  - the luma's B, G, R order and its rounding;
  - the material view's decoding;
  - the three mask modes, and `--matmask` with two ids marking every pixel of both.

**The check.** `tests/check-imgq.sh` builds the tool and the test with `cc` alone, runs every
case, and runs the command line on frames that `framediff --gen` and `--block` make. The command
line cases include hostile inputs made from those frames: a read that ends early, another type, no
pixels, a colour map, a depth of 25, a header that promises 17 GB in an 18-byte file, another row
origin and a bad `--matmask` list, each a format or usage error with the message of its own
guard; an image ID field that is skipped; and the output guards, which are a device, a FIFO, a
directory and a shorter image over a longer file. It then builds 36 mutants of `imgq.c`. Each mutant's target text occurs exactly once in the file. Each
mutant must still build and must be refused by the case named on its own line. The targets:

- the luma's channel order and rounding;
- the mask's channel rule;
- the Gaussian's sigma, K1, K2, the covariance's sign and the map's mean;
- the window rows;
- PSNR at 0 MSE and its dB factor;
- the absolute value in `mad`;
- each of the two region tests;
- the material tolerance and grey rule;
- the edge's two sides;
- `--minus`;
- the no-mask-on-unknown rule;
- `O_NOFOLLOW`, the regular-file test and the truncation of the output;
- the size check and the row-origin check;
- the region-name check and the reserved name `all`;
- the reader's guards: the short read, the type, no pixels, the colour map, the depth, the size
  against the file and the image ID skip;
- the `--matmask` id list: the loop over several ids and the range of a digit;
- the regions' output order.

Every program runs under the process supervisor with a 60 s bound. The check takes about 6 s.
It runs in the invariants job's fast group.

**The perceptual metric is absent.** FLIP (Andersson et al., 2020) could be written in C from its
paper with the toolchain alone. But checking such a version against the reference
implementation's outputs needs that implementation or its test images. That is a download or an
install, which this card does not have. A perceptual number that nothing checks is worse than
none, so the report states FLIP absent. A later card may add it once a reference output can be
checked without an install.

**The regions, and what can make each mask.** The design wants the masks from the renderer's
own output for the reference frame at the output size, not derived from the image.
`ref_metal`'s G-buffer material ids are `MTL_GB_MAT_NONE` 0, `WORLD` 1, `ALIAS` 2, `WATER` 3,
`SKY` 4 and `TRANS` 5 (`src/client/refresh/metal/common/mtl_gbuf_math.h`). `r_rt_gbuffer_show 3`
draws each as the id times 40 in every channel (`rm_fragment_show_gbuf`), which
`imgq --matmask` decodes.

| Region | Today | Later slice |
|---|---|---|
| Textured surfaces | `--matmask` ids 1,2 (world and alias) from `r_rt_gbuffer_show 3`, `--minus` the silhouettes | none |
| Silhouettes and thin geometry | the material-id half: `--edge` on the same capture | the depth-step half. `r_rt_gbuffer_show 6` draws the raw depth buffer (0 to 1, not linear), which loses the ratio at 8 bits, so it needs a linear full-precision depth view (3a) |
| Particles, sprites and beams | none. They are drawn by the forward pass, which writes no material id, and TASK117 found no cvar that removes sprites or beams alone | the region view (3a): the pixels the forward pass writes |
| Water | `--matmask` id 3 | none |
| Sky | `--matmask` id 4 | none |
| The view weapon | none. `RF_WEAPONMODEL` entities take the forward path (`rm_gb_entity_split`) and have no id of their own | the region view (3a): the `RF_WEAPONMODEL` entity's pixels |
| 2D and the HUD | TASK117's way: the pixels where the 2D-on and 2D-off captures differ. 2D draws after the 3D frame in every option, so it is reported apart | none needed. The region view may add it for symmetry |

The `r_rt_*_show` views (`r_rt_shadows_show`, `r_rt_sun_show`, `r_rt_ao_show`,
`r_rt_water_show`, `r_rt_direct_show`) show the effects' own traces, not where a surface class
lies. They make no region mask. They help to read a case, for example where the shadows trace
at all.

**Checks run on this slice:** `tests/check-imgq.sh`, `tests/check-ci-map.sh`,
`tests/check-ci-parity.sh`, `tests/check-runbook-index.sh` and `tests/check-doc-links.sh`. The
full gate, `scripts/test.sh`, is the parent's to run.

## Slice 2: the cases

`tests/refrecord/iqcases.c` sits beside `charscan.c` and is built, as it is, against the real
`src/client/vid/refrecord.c`, so it reads a trace exactly as the replayer's reader does. A demo
frame is a `REC_RENDERFRAME`, numbered from 0 in file order; the loading console's frames draw no
3D view and are not demo frames.

```
iqcases <trace>
    iqcases: <trace>: <n> demo frames, <first>..<last> ms
    iqcases thresholds still-from=30 turn-deg-per-60th=5 flash-units=64 disocclusion-reject-pct=10
    then per rate (trace, 60, 120); for 60 and 120 first
    iqcases rate=<R> replay-frames=<n> turn-deg-per-frame=<deg>
    and one line per case (still, moving, turn, flash, lightstyle, disocclusion)
    iqcases rate=<rate> case=<case> count=<n> frames=<a,b..c,...|empty>
    exit 0; 1 on a refused trace, with one line on stderr; 2 on usage
```

**The replay frames.** Replay frame k at rate R lies k / R s after the first demo frame and holds
the last demo frame at or before that time, which is how a replay that feeds the refdef at
`cl.time` steps of 1/R s sees a trace recorded at the demo's rate (a timedemo pin run records one
demo frame per server frame, 100 ms). A demo frame no replay frame holds, two demo frames inside
one step, is seen by no replay frame. An event's frame at a rate is the first replay frame that
holds its demo frame; at 100 ms a demo frame, that is 6 i at 60 Hz and 12 i at 120 Hz. The
arithmetic is in integer milliseconds times the rate, so a boundary is exact.

**The readings.** The rules of "Slice 2: the cases, picked from the traces" above leave these open; each is the smallest one that names the
frames the rule describes.

- **Still camera.** The view change is the origin's distance plus the three angles' changes, each
  taken across 180 / -180. The still frame is the first demo frame from 30 (frames 0 to 29 are the
  first 30) whose change is the smallest; at a rate, its first replay frame, repeated.
- **Moving camera.** Every frame: demo frames 0 to n - 1, replay frames 0 to the last.
- **Fast turns.** A step of the demo of dt ms is fast when its yaw change, across 180 / -180, is
  more than 5 x 60 x dt / 1000 degrees, that is more than 5 degrees a 1/60 s; exactly 5 is not
  fast. At a rate, every replay frame inside a fast step is listed; the step per replay frame is
  then more than 5 x 60 / R degrees (5 at 60 Hz, 2.5 at 120 Hz), printed as `turn-deg-per-frame`.
- **Muzzle flashes.** A dlight within 64 units of the view origin, 64 included, that the frame
  before did not have. A dlight is the same one only at the same origin in the same colour: the
  refdef carries no kind or id. A light that moves is therefore new in each frame it moves.
- **Lightstyle changes.** Any of the 256 lightstyles' red, green, blue or white differs from the
  frame before.
- **Disocclusion.** Printed as `count=pending frames=slice3`: slice 3 takes the frames from the
  reference run's `r_rt_stats 1` lines.

Lists are ascending, adjacent frames folded into `a..b`. A case with no frame is
`count=0 frames=empty`, never padded. A trace is refused when it cannot be read, has a bad header
or layout (an unfinished trace), has `REFREC_FLAG_TRUNCATED` set, holds a record the format's
reader refuses, holds a view, time or dlight that is not finite, or has a demo frame whose time
is before the one's before it.

**The host test.** `tests/refrecord/iqcases-test.c` writes its traces through the real recorder:
two console frames, then demo frames 100 ms apart from 1000 ms. Its cases, each at the trace's
rate and at 60 and 120 Hz:

- `still-frame30`: frames 29, 30 and 31 do not move the view; the still frame is 30 (180, 360).
- `still-origin`: a frame that moves the view without turning is not still.
- `moving`: 35 frames over 3400 ms are 205 replay frames at 60 Hz and 409 at 120 Hz.
- `turn-boundary`: yaw 0, 30, 61, 31, 0: steps of exactly 30 degrees in 100 ms are not fast, the
  steps of 31 and -31 are (replay frames 7..12 and 19..24 at 60 Hz, 13..24 and 37..48 at 120 Hz).
- `turn-wrap`: 170 to -160 and back are 30 degrees, 170 to -159 is 31.
- `flash-boundary`: a new light exactly 64 units away is a flash, at 65 or 100 (above) it is
  not; the same light in the next frame is not new, the same light in another colour is.
- `lightstyle`: a change of one style's red alone, of another's white alone, and of the last
  style's blue alone.
- `replay-held`: a flash in a demo frame no replay frame holds is in no replay frame, and a
  demo frame 6.12 replay frames in is first held by replay frame 7.
- `empty-case`, `thresholds`, `empty-trace` (a finished trace with no demo frame: every case
  empty), and the refusals: `refuse-truncated`, `refuse-junk`, `refuse-half`,
  `refuse-backwards`, `refuse-nonfinite`, `refuse-absent`.

**The check.** `tests/check-iqcases.sh` builds the reader and the test with `cc` alone, runs the
17 cases and 3 command-line cases (`cli-ok`, `cli-refused`, `cli-usage`), then builds 33 mutants
of `iqcases.c`, each target found exactly once, each refused by the case on its own line: the
still frame's start, its first-such rule, its origin term and its replay frame; the turn's
threshold, absolute value, yaw, both sides of the wrap, its replay frames and its step per frame;
the rate, the first frame's time, the last replay frame, the held rule and its rounding up, the
demo frames; the flash's distance, its z term, its view origin, the absent rule, its colour and
origin identity and its replay frame; the lightstyle's channels, its white and its last style; the
empty word; and the guards: the truncation, the layout, the backward clock, the finite view and
the argument count. Every program runs under the process supervisor with a 60 s bound. It runs in
the invariants job's fast group.

**The hold.** A local run with the game data and no timing lock: for `rt-shadows`, `rt-sun`,
`rt-ao`, `rt-water` (on `water.dm2`) and `world`, `scripts/pins.sh record metal <scenario>` with
`PINS_SEED=1` writes the trace, and `iqcases` reads it. Only the frame numbers and counts below
come from it.

### The cases' frames

Filled from the hold's output. `n` is the count, then the frames.

| Scenario | Demo frames | Rate | Still | Moving | Fast turns | Muzzle flashes | Lightstyle changes | Disocclusion |
|---|---|---|---|---|---|---|---|---|
| `rt-shadows` | (to fill) | trace | (to fill) | (to fill) | (to fill) | (to fill) | (to fill) | slice 3 |
| | | 60 | (to fill) | (to fill) | (to fill) | (to fill) | (to fill) | slice 3 |
| | | 120 | (to fill) | (to fill) | (to fill) | (to fill) | (to fill) | slice 3 |
| `rt-sun` | (to fill) | trace | (to fill) | (to fill) | (to fill) | (to fill) | (to fill) | slice 3 |
| | | 60 | (to fill) | (to fill) | (to fill) | (to fill) | (to fill) | slice 3 |
| | | 120 | (to fill) | (to fill) | (to fill) | (to fill) | (to fill) | slice 3 |
| `rt-ao` | (to fill) | trace | (to fill) | (to fill) | (to fill) | (to fill) | (to fill) | slice 3 |
| | | 60 | (to fill) | (to fill) | (to fill) | (to fill) | (to fill) | slice 3 |
| | | 120 | (to fill) | (to fill) | (to fill) | (to fill) | (to fill) | slice 3 |
| `rt-water` | (to fill) | trace | (to fill) | (to fill) | (to fill) | (to fill) | (to fill) | slice 3 |
| | | 60 | (to fill) | (to fill) | (to fill) | (to fill) | (to fill) | slice 3 |
| | | 120 | (to fill) | (to fill) | (to fill) | (to fill) | (to fill) | slice 3 |
| `world` | (to fill) | trace | (to fill) | (to fill) | (to fill) | (to fill) | (to fill) | slice 3 |
| | | 60 | (to fill) | (to fill) | (to fill) | (to fill) | (to fill) | slice 3 |
| | | 120 | (to fill) | (to fill) | (to fill) | (to fill) | (to fill) | slice 3 |

**Checks run on this slice:** `tests/check-iqcases.sh`, `tests/check-imgq.sh`,
`tests/check-ci-map.sh`, `tests/check-runbook-index.sh` and `tests/check-doc-links.sh`. The full
gate, `scripts/test.sh`, is the parent's to run.
