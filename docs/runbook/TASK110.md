# Image quality of options A, E and the hybrids on ray-traced frames (TASK110, RT12)
<!-- index: RT12, image quality of options A, E and the hybrids on ray-traced frames: the slice plan; slice 1, `scripts/pins/imgq.c` (PSNR, SSIM and stability per region mask) host-tested with 23 mutants; slice 2, `tests/refrecord/iqcases.c` (each case's frames from a trace, at 60 and 120 Hz) host-tested with 33 mutants; slice 4, the scores per option, case and region and the proposed floor, from one driver run with candidate C (`iq-c`) added -->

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
  `imgq` and `framediff` on them. It writes to the output directory (a folder outside the repository). The mask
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
    iqcases thresholds still-from=30 turn-deg-per-60th=5 flash-units=64 style-held-ms=1000 disocclusion-reject-pct=10
    then per rate (trace, 60, 120); for 60 and 120 first
    iqcases rate=<R> replay-frames=<n> turn-deg-per-frame=<deg>
    and one line per case (still, moving, turn, flash, lightstyle, disocclusion)
    iqcases rate=<rate> case=<case> count=<n> frames=<a,b..c,...|empty>
    exit 0; 1 on a refused trace, with one line on stderr; 2 on usage
```

**The replay models.** Replay frame k at rate R lies k / R s after the first demo frame. The one
path in the tree that feeds the refdef at `cl.time` steps of 1/R s is the client playing the demo
(`RefRec_ReplayNextFrame` plays each recorded frame once and takes no rate). That client gives two
models:

- **The view** (fast turns, the still camera). The client interpolates the view between two demo
  frames: `CL_CalcViewValues` in `src/client/cl_entities.c` lerps the origin and takes
  `LerpAngle` on the view angles, both by `cl.lerpfrac`, which `CL_AddEntities` sets from
  `cl.time` (in a demo `pm_type` is `PM_FREEZE`, `src/client/cl_parse.c`). A step from demo frame
  i - 1 to i is therefore seen in every replay frame strictly after i - 1's time up to and
  including i's. The still case takes one replay frame, the first at or after the still demo
  frame's time; at a demo frame a whole number of replay steps in, that one shows the demo frame
  itself.
- **The events** (muzzle flashes, lightstyle changes). A parsed muzzle flash and a 100 ms style
  step appear at the first replay frame at or after their demo frame's time. A demo frame whose
  time no replay frame reaches before the next demo frame's, two demo frames inside one step, is
  seen by no replay frame. An event is listed once at a rate, not for the span it stays on screen:
  slice 3 captures a flash once.

At 100 ms a demo frame, demo frame i's time is replay frame 6 i at 60 Hz and 12 i at 120 Hz. A
replay ends at its last whole step, the last replay frame at or before the last demo frame's time,
so an event on the last demo frame whose time falls between two replay frames is in no replay
frame: it is dropped at that rate. The arithmetic is in integer milliseconds times the rate, so a
boundary is exact.

**The readings.** The rules of "Slice 2: the cases, picked from the traces" above leave these open; each is the smallest one that names the
frames the rule describes.

- **Still camera.** The view change is the origin's distance plus the three angles' changes, each
  taken across 180 / -180. The still frame is the first demo frame from 30 (frames 0 to 29 are the
  first 30) whose change is the smallest; at a rate, its first replay frame, repeated.
- **Moving camera.** Every frame: demo frames 0 to n - 1, replay frames 0 to the last.
- **Fast turns.** A step of the demo of dt ms is fast when its yaw change, across 180 / -180, is
  more than 5 x 60 x dt / 1000 degrees, that is more than 5 degrees a 1/60 s; exactly 5 is not
  fast. At a rate, every replay frame inside the fast step, as the view model above has it; the
  step per replay frame is then more than 5 x 60 / R degrees, printed as `turn-deg-per-frame`
  (5.000 at 60 Hz, 2.500 at 120 Hz).
- **Muzzle flashes.** A dlight within 64 units of the view origin, 64 included, that the frame
  before did not have. A dlight is the same one only at the same origin in the same colour at the
  same radius: the refdef carries no kind or id. A muzzle flash keeps its radius for the two
  frames it lasts, and the next shot from the same place takes a new random one. A light that
  moves, or whose radius changes (an explosion's light fading), is therefore new in each frame it
  does. The radius is 200 plus a random 0 to 31 (`CL_AddMuzzleFlash`), so two shots from a still
  view draw the same radius 1 time in 32, and are then read as one.
- **Lightstyle changes.** One of the 256 lightstyles' red, green, blue or white differs from the
  frame before after the style held one value for at least 1000 ms of demo time, from the first
  demo frame that showed the value to the one that changes it, printed as `style-held-ms=1000`: a
  switched light, not an animated style (flicker, pulse), which changes on nearly every server
  frame. The hold is counted in time, not in demo frames, so two demo frames closer than a server
  frame apart do not shorten it. A trace with no such change has an empty case.
- **Disocclusion.** Printed as `count=pending frames=slice3`: slice 3 takes the frames from the
  reference run's `r_rt_stats 1` lines.

Lists are ascending, adjacent frames folded into `a..b`. A case with no frame is
`count=0 frames=empty`, never padded. A trace is refused when it cannot be read, has a bad header
or layout (an unfinished trace), has `REFREC_FLAG_TRUNCATED` set, holds a record the format's
reader refuses, holds a view, time, dlight or lightstyle that is not finite, a time outside 0 ..
`REFREC_REPLAY_MAX_TIME`, or has a demo frame whose time is before the one's before it.

**The host test.** `tests/refrecord/iqcases-test.c` writes its traces through the real recorder:
two console frames, then demo frames 100 ms apart from 1000 ms. Its cases, each at the trace's
rate and at 60 and 120 Hz:

- `still-frame30`: frames 29, 30 and 31 do not move the view; the still frame is 30 (180, 360).
- `still-origin`: a frame that moves the view without turning is not still.
- `moving`: 35 frames over 3400 ms are 205 replay frames at 60 Hz and 409 at 120 Hz.
- `turn-boundary`: yaw 0, 30, 61, 31, 0: steps of exactly 30 degrees in 100 ms are not fast, the
  steps of 31 and -31 are (replay frames 7 to 12 and 19 to 24 at 60 Hz, 13 to 24 and 37 to 48
  at 120 Hz).
- `turn-wrap`: 170 to -160 and back are 30 degrees, 170 to -159 is 31.
- `flash-boundary`: a new light exactly 64 units away is a flash, at 65 or 100 (above) it is
  not; the same light in the next frame is not new, the same light in another colour is, and so
  is a light at the last one's origin and colour with another radius.
- `lightstyle`: after a hold, a change of one style's red alone, of another's white alone, of the
  last style's blue alone and of another's green alone.
- `lightstyle-held`: a style held 900 ms then changed is no change, one held 1000 ms is; a style
  that changes on every frame never counts, and one that holds 1000 ms after such a run does.
- `lightstyle-held-ms`: twelve demo frames inside 999 ms are no hold, 1000 ms is one, and so is
  a single demo frame 1000 ms long.
- `replay-held`: a flash in a demo frame no replay frame holds is in no replay frame, and a
  demo frame 66.12 replay frames in is first held by replay frame 67.
- `replay-last`: a flash on the last demo frame, 24.3 replay frames in at 60 Hz, is in no
  replay frame: the replay ends at 24, which still holds the demo frame before.
- `empty-case`, `thresholds`, `empty-trace` (a finished trace with no demo frame: every case
  empty), and the refusals: `refuse-truncated`, `refuse-junk`, `refuse-half`,
  `refuse-backwards`, `refuse-nonfinite` (the view origin), `refuse-nonfinite-angle`,
  `refuse-nonfinite-dlight-origin`, `refuse-nonfinite-dlight-colour`, `refuse-negative-time`,
  `refuse-late-time`, `refuse-nonfinite-style` (a white), `refuse-nonfinite-style-rgb` (a green,
  the white finite), `refuse-absent`.

**The check.** `tests/check-iqcases.sh` builds the reader and the test with `cc` alone, runs the
27 cases and 3 command-line cases (`cli-ok`, `cli-refused`, `cli-usage`), then builds 50 mutants
of `iqcases.c`, each target found exactly once, each refused by the case on its own line: the
still frame's start, its first-such rule, its origin term and its replay frame; the turn's
threshold, absolute value, yaw, both sides of the wrap, its case flag, its replay frames and its
step per replay frame; the rate, the first frame's time, the last replay frame, the held rule, its
rounding up and its end at the last replay frame, the demo frames; the
flash's distance, its z term, its view origin, the absent rule, its colour, origin and radius
identity and its replay frame; the lightstyle's channels, green alone, its white, its last style,
its hold (at 1000 ms, not 999, not always; from the value's first frame, not the frame before),
its start and its reset; the empty word; and the guards: the truncation, the layout, the backward
clock, the finite view origin and angles, the finite dlight origin and colour, both ends of the
time range, the finite lightstyle white and rgb, each alone, and the argument count. A
mutant counts as refused only when its own case prints FAIL; one whose test crashes or reaches
the bound first fails the check, and on the tree's own source such a test prints `STOPPED
<status>`, which fails it too. Every program runs under the process supervisor with a 60 s bound.
It runs in the invariants job's fast group.

**The hold.** A local run with the game data and no timing lock: for `rt-shadows`, `rt-sun`,
`rt-ao`, `rt-water` (on `water.dm2`) and `world`, `scripts/pins.sh record metal <scenario>` with
`PINS_SEED=1` writes the trace, and `iqcases` reads it. Only the frame numbers and counts below
come from it.

**Round 2.** The review of the first round and the first real-trace hold led to these commits:

- `2cea157e`: a lightstyle that is not finite is refused (correctness I1), case
  `refuse-nonfinite-style`.
- `44d4d30b`: each guard that had no test gets a case and a mutant: the view angle, the dlight's
  origin and colour, a time before 0 and after `REFREC_REPLAY_MAX_TIME`; the lightstyle case
  changes green alone (correctness I2, security N1).
- `a7c82d53`: the lightstyle rule. "Any `lightstyles[]` value changes" named 688 of 689 demo
  frames on demo1 and 94 of 95 on `water.dm2`, because the animated styles change on nearly every
  server frame. A change now counts after a hold of 10 demo frames. On the traces, the animated
  styles hold at most 8 demo frames before a change, in both demos, and the switched styles of
  `water.dm2` hold 21 to 55, so 10 separates them.
- `8c75675c`: the muzzle flash's identity takes the radius. The flash case was empty in
  `rt-sun`, `rt-ao`, `world` and `rt-water` because those scenarios set `cl_lights 0`: no frame
  of their traces holds a dlight. Only `rt-shadows` sets `cl_lights 1`. Its trace shows demo1's own
  muzzle flashes (yellow, radius 200 to 231) 22 to 61 units from the view, median 34, so the
  64-unit bound holds. But a weapon that fires every server frame from a view that stands still
  puts each next flash at the origin and colour of the one before, and the rule matched it as
  present. With the radius, `rt-shadows` has 162 flash frames, not 131; 3 of them (625 to 627)
  are one fading light, not yellow, 43 to 63 units away, whose radius shrinks from 175 to 131.
- `a7b2f3ef`: the turn case took the first replay frame that holds the turned demo frame
  (correctness N1, spec N2), on the premise that the replayer holds frames. Round 3 undoes it.
- `ea199947`: a mutant counts as refused only by its own case's FAIL (correctness N4, spec N3).

**Round 3.** The review of round 2 led to these commits:

- `a9563e60`: the view cases follow the interpolating client (correctness I1). The replayer
  holds no frame: `RefRec_ReplayNextFrame` plays each recorded frame once and takes no rate. The
  turn case at a rate is again every replay frame inside a fast step, and `turn-deg-per-frame` is
  printed again; the two replay models are stated above.
- `b70607cf`: the lightstyle's rgb guard gets its own case, `refuse-nonfinite-style-rgb`, and its
  own mutant, `style-rgb-finite`; `style-white-finite` removes only the white half (correctness
  I2).
- `a388c350`: the lightstyle hold is counted in demo time, 1000 ms, not in demo frames, with the
  case `lightstyle-held-ms` (correctness N2). Re-measured on the five traces, every lightstyle case
  is unchanged.
- `21b1c233`: an event on the last demo frame between two replay frames is dropped at that rate,
  as "The replay models" above now says, with the case `replay-last` (correctness N3).
  `rt-water`'s lightstyle change at demo frame 94 is one: listed at the trace's rate, at neither
  replay rate.
- `3cffacdf`: the radius line under "Muzzle flashes" (correctness N1) and the table below.

### The cases' frames

Filled from a re-run of the round-3 reader on the hold's traces. `n` is the count, then the
frames. The four demo1 scenarios play the same demo, so they share every case but the flash;
`rt-shadows`' last demo frame lies 2 ms later, so its 120 Hz replay has one frame more. From round
2, only the fast turns at 60 and 120 Hz changed (the view model); every other cell is the same.

| Scenario | Demo frames | Rate | Still | Moving | Fast turns | Muzzle flashes | Lightstyle changes | Disocclusion |
|---|---|---|---|---|---|---|---|---|
| `rt-shadows` | 689 | trace | 1: 34 | 689: 0..688 | 17: 134,148..150,193,201,254,327,329,401..402,463..464,519,521,545,645 | 162, listed below | 0: empty | slice 3 |
| | | 60 | 1: 204 | 4123: 0..4122 | 102: 799..804,883..900,1153..1158,1201..1206,1519..1524,1957..1962,1969..1974,2401..2412,2773..2784,3109..3114,3121..3126,3265..3270,3865..3870 | 162, listed below | 0: empty | slice 3 |
| | | 120 | 1: 408 | 8246: 0..8245 | 204: 1597..1608,1765..1800,2305..2316,2401..2412,3037..3048,3913..3924,3937..3948,4801..4824,5545..5568,6217..6228,6241..6252,6529..6540,7729..7740 | 162, listed below | 0: empty | slice 3 |
| `rt-sun` | 689 | trace | 1: 34 | 689: 0..688 | 17: 134,148..150,193,201,254,327,329,401..402,463..464,519,521,545,645 | 0: empty | 0: empty | slice 3 |
| | | 60 | 1: 204 | 4123: 0..4122 | 102: 799..804,883..900,1153..1158,1201..1206,1519..1524,1957..1962,1969..1974,2401..2412,2773..2784,3109..3114,3121..3126,3265..3270,3865..3870 | 0: empty | 0: empty | slice 3 |
| | | 120 | 1: 408 | 8245: 0..8244 | 204: 1597..1608,1765..1800,2305..2316,2401..2412,3037..3048,3913..3924,3937..3948,4801..4824,5545..5568,6217..6228,6241..6252,6529..6540,7729..7740 | 0: empty | 0: empty | slice 3 |
| `rt-ao` | 689 | trace | 1: 34 | 689: 0..688 | 17: 134,148..150,193,201,254,327,329,401..402,463..464,519,521,545,645 | 0: empty | 0: empty | slice 3 |
| | | 60 | 1: 204 | 4123: 0..4122 | 102: 799..804,883..900,1153..1158,1201..1206,1519..1524,1957..1962,1969..1974,2401..2412,2773..2784,3109..3114,3121..3126,3265..3270,3865..3870 | 0: empty | 0: empty | slice 3 |
| | | 120 | 1: 408 | 8245: 0..8244 | 204: 1597..1608,1765..1800,2305..2316,2401..2412,3037..3048,3913..3924,3937..3948,4801..4824,5545..5568,6217..6228,6241..6252,6529..6540,7729..7740 | 0: empty | 0: empty | slice 3 |
| `rt-water` | 95 | trace | 1: 30 | 95: 0..94 | 0: empty | 0: empty | 10: 22,28,32,37,40,45,71,84,86,94 | slice 3 |
| | | 60 | 1: 180 | 559: 0..558 | 0: empty | 0: empty | 9: 132,168,192,222,240,270,426,504,516 | slice 3 |
| | | 120 | 1: 360 | 1118: 0..1117 | 0: empty | 0: empty | 9: 264,336,384,444,480,540,852,1008,1032 | slice 3 |
| `world` | 689 | trace | 1: 34 | 689: 0..688 | 17: 134,148..150,193,201,254,327,329,401..402,463..464,519,521,545,645 | 0: empty | 0: empty | slice 3 |
| | | 60 | 1: 204 | 4123: 0..4122 | 102: 799..804,883..900,1153..1158,1201..1206,1519..1524,1957..1962,1969..1974,2401..2412,2773..2784,3109..3114,3121..3126,3265..3270,3865..3870 | 0: empty | 0: empty | slice 3 |
| | | 120 | 1: 408 | 8245: 0..8244 | 204: 1597..1608,1765..1800,2305..2316,2401..2412,3037..3048,3913..3924,3937..3948,4801..4824,5545..5568,6217..6228,6241..6252,6529..6540,7729..7740 | 0: empty | 0: empty | slice 3 |

`rt-shadows`' muzzle flashes, 162 at each rate:

```
rate=trace case=flash count=162 frames=20,32,47,61,73,85..86,94,101,109..110,113,127,132,157,169,175,182,193..194,197,218,232,244,263,275,292,297..299,304,317,332,358,370,415..425,427..440,477..505,531..543,558..597,599,625..642,644
rate=60 case=flash count=162 frames=120,192,282,366,438,510,516,564,606,654,660,678,762,792,942,1014,1050,1092,1158,1164,1182,1308,1392,1464,1578,1650,1752,1782,1788,1794,1824,1902,1992,2148,2220,2490,2496,2502,2508,2514,2520,2526,2532,2538,2544,2550,2562,2568,2574,2580,2586,2592,2598,2604,2610,2616,2622,2628,2634,2640,2862,2868,2874,2880,2886,2892,2898,2904,2910,2916,2922,2928,2934,2940,2946,2952,2958,2964,2970,2976,2982,2988,2994,3000,3006,3012,3018,3024,3030,3186,3192,3198,3204,3210,3216,3222,3228,3234,3240,3246,3252,3258,3348,3354,3360,3366,3372,3378,3384,3390,3396,3402,3408,3414,3420,3426,3432,3438,3444,3450,3456,3462,3468,3474,3480,3486,3492,3498,3504,3510,3516,3522,3528,3534,3540,3546,3552,3558,3564,3570,3576,3582,3594,3750,3756,3762,3768,3774,3780,3786,3792,3798,3804,3810,3816,3822,3828,3834,3840,3846,3852,3864
rate=120 case=flash count=162 frames=240,384,564,732,876,1020,1032,1128,1212,1308,1320,1356,1524,1584,1884,2028,2100,2184,2316,2328,2364,2616,2784,2928,3156,3300,3504,3564,3576,3588,3648,3804,3984,4296,4440,4980,4992,5004,5016,5028,5040,5052,5064,5076,5088,5100,5124,5136,5148,5160,5172,5184,5196,5208,5220,5232,5244,5256,5268,5280,5724,5736,5748,5760,5772,5784,5796,5808,5820,5832,5844,5856,5868,5880,5892,5904,5916,5928,5940,5952,5964,5976,5988,6000,6012,6024,6036,6048,6060,6372,6384,6396,6408,6420,6432,6444,6456,6468,6480,6492,6504,6516,6696,6708,6720,6732,6744,6756,6768,6780,6792,6804,6816,6828,6840,6852,6864,6876,6888,6900,6912,6924,6936,6948,6960,6972,6984,6996,7008,7020,7032,7044,7056,7068,7080,7092,7104,7116,7128,7140,7152,7164,7188,7500,7512,7524,7536,7548,7560,7572,7584,7596,7608,7620,7632,7644,7656,7668,7680,7692,7704,7728
```

**Checks run on this slice:** `tests/check-iqcases.sh`, `tests/check-ci-map.sh`,
`tests/check-ci-parity.sh`, `tests/check-runbook-index.sh` and `tests/check-doc-links.sh`. The full
gate, `scripts/test.sh`, is the parent's to run.

## Slice 3a: the renderer outputs

Three development outputs of `ref_metal`, each off by default, so that with all three off every frame
is the one main draws. Each decision, which value or level a pixel gets, is a function the host test
calls: `src/client/refresh/metal/common/mtl_iq_math.h` (shared with `rm_gbuf.metal`),
`rm_gbuf.c` and `rm_rttemporal.c`. The cvars are in `doc/040_cvarlist.md`.

**The region view, `r_rt_gbuffer_show 7`.** Each pixel is grey at its region's level, the region's
number times 40, the step of the material view (`3`), so `imgq --matmask` reads either capture:

| Level | Region | Written by |
|---|---|---|
| 0 | nothing drawn | the clear |
| 40 | the world | the raster's material id 1 |
| 80 | a model | the raster's material id 2 |
| 120 | water | the raster's material id 3 (an opaque warped surface), or a translucent warped surface of the forward pass |
| 160 | the sky | the raster's material id 4 |
| 200 | particles, sprites, beams | every other draw of the forward pass: flash blobs, particles, beams, sprites, translucent models and the translucent surfaces that are not warped |
| 240 | the view weapon | the `RF_WEAPONMODEL` entity, which takes the forward pass (`rm_gb_entity_split`) |

The forward pass marks its pixels in the stencil's high four bits (`MTL_IQ_FWD_*`): in this view
each forward draw takes a depth-stencil state with the stock depth test and writes and a stencil
replace of its code, so a fragment the depth test or the alpha test drops marks nothing. The low four
bits stay gl1's stencil shadows' (their test reads bit 1 and their increment stays below 4), and a
shadow or the screen blend marks nothing, so a shadowed surface keeps its region. The scene sets the
code before each forward entity (`rm_gb_fwd_entity`), the flash blobs and particles, and each
translucent surface (`rm_gb_fwd_surface`; in this view each is drawn on its own, so its batch has one
code). At the view's end the forward pass's stencil is stored and read with the material id
(`mtl_iq_region`). The stencil is made readable only in this view. Textured surfaces are then levels
40 and 80 less the silhouettes, as slice 1's table says.

**The linear depth view, `r_rt_gbuffer_show 8`.** Each pixel's distance in front of the eye, from the
depth attachment through the view's projection depth row (m[10], m[14]), in sixteenths of a unit, as
a 24-bit code whose high byte is red, middle byte green and low byte blue:
distance = (R x 65536 + G x 256 + B) / 16. `255, 255, 255` is no distance (nothing drawn, or none
known); `255, 255, 254` is beyond the code's range, about a million units. The capture is 8 bits a
channel, so the code survives it losslessly. The view weapon's pixels are drawn with a depth range of
their own and do not give its true distance; the region view separates them.

In the region view, where forward draws overlap, the last forward draw to pass the depth test sets the
level. Particles and translucent entities write no depth, so translucent water drawn after a particle
in front of it reads 120, not 200.

The depth code comes from the float32 depth attachment. The rounding is exact below 2^23 sixteenths
(524,288 units), beyond any far plane the views use. The GPU divides with Metal's default fast math, so
at a rounding boundary the code can differ by one from the host function.

Both views are exact only at the output size and without a curve on the readback (`r_metalfx 0`,
`r_rt_gbuffer_scale 1`, `r_hdr 0`): scaling resamples the levels and the bytes.

**The converged reference, `r_rt_temporal_reference 1`.** Where `r_rt_temporal` accumulates (above
`0`), RT7's weight is 1 (`RM_RTT_ALPHA_REF`), which the blend's cap of n / (n + 1) makes the plain
running mean of a history's samples, up to 255 (`MTL_RTT_COUNT_MAX`); and no denoiser runs (the AO's
and the sun's 5 x 5 filter, RT-primary's, the water reflections' blur), through one switch of the back
end set at each world view. Every rejection and reset still applies, so 3b's driver feeds the same
refdef again for each frame it converges. `r_rt_temporal 0` keeps its meaning: no history is made.
The water reflections keep no history, so with the reference on the water is a single frame's trace, not
converged. The reference does not change `r_metalfx`: runs that use it set `r_metalfx 0`.

**The host test.** `tests/metal/rm_iqout_test.c`, each failed check printing `FAIL <case>` first:
`region-material`, `region-low-bits`, `region-forward`, `region-weapon`, `region-water`,
`region-level`, `region-ref` and its `-show`, `-path`, `-pass`, `-shadow` and `-code` cases,
`fwd-entity`, `fwd-surface`, `show`, `depth-linear` (with exact rounding cases), `depth-ratio`,
`depth-none`, `depth-max`, `depth-bytes`, `depth-decode`, `ref-on`, `ref-alpha`, `ref-view`,
`ref-denoise` and `ref-mean` (64 samples blended at the reference's weight are their mean; at 0.98
they are not). On the stubs it printed `rm_iqout_test: 109 checks, 61 failed`.

**The check.** `tests/check-ref-metal.sh` part (k) builds the test over a copy of the tree, then 31
mutants of `common/mtl_iq_math.h`, `rm_gbuf.c`, `header/rm_gbuf.h`, `rm_rttemporal.c` and
`header/rm_rttemporal.h`, each target found exactly once in its file, each of which must build and be
refused by its own case's `FAIL` line; then 30 wiring pins: the 3D draw's depth-stencil state through
`rmb_gbuf_region_ds`, its rule, the readable stencil, the reference's view, the denoisers' switch and
its four gates, and the scene's codes (the reset of the reference after a marked draw, the forward bracket
around the flash blobs, particles and alpha surfaces, the flush before a surface's code, the view's region
and its stored stencil, and the show calls), and the check asserts the pin total.

**The hold.** Not run here. The builds; `check-ref-metal`, `check-ios`, `check-cvar-docs`,
`check-runbook-index`, `check-runbook-headings` and `check-doc-links`; every default pin
byte-identical to main (37 outside RT-primary, 21 RT-primary); and one record of each output at the
output size with the 2D layer off, read by a small host program, never by eye: the region view on
`rt-shadows` (with the weapon, entities and particles) and on `rt-water`, only the documented levels;
the depth view on `world`, only the no-distance code or a distance from 4 to 8192 units; the
reference on `rt-ao` completes.

**Checks run on this slice:** `tests/check-ref-metal.sh`, the host tests, `tests/check-cvar-docs.sh`,
`tests/check-runbook-index.sh`, `tests/check-runbook-headings.sh` and `tests/check-doc-links.sh`. The
full gate, `scripts/test.sh`, is the parent's to run.

## Slice 3a: results

Filled from the hold run on commit e5cc5e01; the stencil reference's reset came after it, and the next hold covers it.

- **Default pins.** 37 of 37 records outside RT-primary and 21 of 21 RT-primary records byte-identical to main.
- **Region view.** `rt-shadows`: 23 frames, 7,065,600 pixels, level 0: 1, 40: 6,070,790, 80: 98,532, 120: 24,529, 160: 58,303, 200: 129,011, 240: 684,434, pixels outside the levels: 0. The water record (`rt-water`) failed on the hold's own command line (too many arguments, `argc > MAX_NUM_ARGVS`), so it was re-run on 563d8db11a55, on `rt-shadows`'s settings over `water.dm2`: 4 frames (the demo's full length, as every `water.dm2` record has), 1,228,800 pixels, `l0=0 l40=676920 l80=0 l120=462246 l160=0 l200=0 l240=89634 bad=0` (level 120, the water, is present; no pixel outside the levels), and 0 engine-log errors.
- **Linear depth view.** `world`: 23 frames, 7,065,600 pixels, 1 with no distance, 7,065,599 coded, nearest 19.0000 units, farthest 2350.8125 units, pixels outside the range: 0.
- **Converged reference.** `rt-ao`: 23 frames complete with no engine errors; they differ from the 23 frames of `r_rt_temporal 0.9` alone.

## Slice 3b: the candidate runs

The runs of the program: each candidate and the reference replay the same demo, and `imgq` and `framediff` score
the candidates' frames against the reference's, by case and by region. Nothing here runs an engine in the checks;
the run is the hold's. The files: `scripts/pins/scenarios/iq-*.cfg` (nine scenarios, ten with slice 4's `iq-c`), `scripts/pins/iqplan.sh`
(the decisions), `tests/check-iqplan.sh` (its check) and `scripts/iqdrive.sh` (the driver).

**The scenarios.** Each is a `.cfg` that `tests/check-cvar-docs.sh` and the scenario checks accept. Each draws the
player's scene (the view weapon, the entities, the particles and the dynamic lights; `rt-all-*` draw none of them,
so the particle and weapon regions would be empty) and sets the 2D layer apart (`r_hudscale 0`,
`scr_centertime 0`, `con_notifytime -1`, `crosshair 0`). The lines that restate a default are left out: a record's command
line may hold 128 words, and each of these scenarios has 26 `set` lines at most (the most any record holds is
126 words, `rt-all-h`). The effects are `r_rt_shadows`, `r_rt_ao` (`r_rt_ao_seed 1`), `r_rt_sun` and
`r_rt_water`, each at 1, and `r_rt_temporal 0.9`, so the candidates run RT7 as a player has it. Every
candidate and the reference set `metal_stats 1`, so the run records what ran.

**What the first real-data run found (round 3).** Two defects, both settled by data. (1) Every material
capture held 8 white pixels, `(255,255,255)`, at 320,237-238, 317-318,240, 322-323,240 and 320,242-243 of
the 640x480 frame: the crosshair plus at the view centre, drawn over the G-buffer view. The scenarios left
`crosshair` to the config of the run (an archived cvar whose default is 0), so `imgq --matmask` counted
`unknown=8` and failed closed on every water frame. All nine scenarios now set `crosshair 0` and `s-2d`
of `tests/check-iqplan.sh` requires it; a record of `iq-mask-mat` on `demo1.dm2` at every frame then holds
no pixel that is no material id in any of its 689 frames. (2) Every record on `demo1.dm2` at `PINS_EVERY=1`
was refused by `check_trace_text`: the demo draws its own text in frames 146 to 177, 400 to 436, 513 to
542 and 604 to 633, and only the every-30th table was declared. The counts are the demo's, not the
wall clock's: two records gave the same 129-line table, and it agrees with the every-30th table at its
frames (150: 11 characters, 420, 540 and 630: 7). It is declared in
`scripts/pins/text/demo1.dm2-every1.txt`; the check is unchanged.

| Scenario | Configuration | `r_metalfx` | `r_metalfx_scale` | Effect scales | Other |
|---|---|---|---|---|---|
| `iq-ref` | the reference | 0 | 1 (native, no scaler) | 1 | `r_rt_temporal_reference 1`: RT7's history the running mean, no denoiser |
| `iq-a` | A | 2 | 0 | 1 | |
| `iq-a-half` | A at 0.5 | 2 | 0.5 | 1 | H's internal size, so it and `iq-h` differ only in the effect scales |
| `iq-c` | C (slice 4) | 0 | 1 (native, no scaler) | 1 | the floor's configuration: `iq-e`'s scene at every effect scale 1, with RT7 as a player has it (`r_rt_temporal 0.9`) |
| `iq-e` | E | 0 | 1 (native, no scaler) | 0.5 | |
| `iq-h` | H | 2 | 0.5 | 0.5 | |
| `iq-b` | B | 3 | 0 | 1 | only where `r_metalfx_modes` has 8 |
| `iq-mask-mat` | masks | 0 | 1 | | `r_rt_gbuffer 1`, `r_rt_gbuffer_scale 1`, `r_hdr 0`, `r_rt_gbuffer_show 3`; every effect off. The mask scenarios and `iq-ref` state `r_metalfx_scale 1` (native), as `iq-e` does |
| `iq-mask-region` | masks | 0 | 1 | | as `iq-mask-mat`, `r_rt_gbuffer_show 7` |
| `iq-mask-depth` | masks | 0 | 1 | | as `iq-mask-mat`, `r_rt_gbuffer_show 8` |

D is not a scenario: `r_metalfx_interp 1` is set back to `0` on every GPU (doc/040), so the run records D as
absent (`iqplan.sh candidates` prints `absent d`). B is `r_metalfx 3` alone, at A's scale. With an effect on
`rm_fx_run` runs the denoised scaler, otherwise it falls back to `2`; whether it replaces RT7, as option B is
defined, is TASK113's (#267, open), so the run records what ran from the `metal_stats` line, not what B
should be. The masks are taken at the output size with `r_metalfx 0`: an upscaled id capture would resample the
id edges into values that are no multiple of 40.

**The decisions, `iqplan.sh`.** Three, each a function of its input alone, so the check holds them without an
engine:

- `frames <rate> <cap> [<step-ms>]`: from `iqcases`'s output, the frames each case captures at 60 or 120. A case
  lists the frames `iqcases` names for the rate. A case longer than the cap (`IQ_CAP`, default 8) is thinned to the
  cap, evenly spaced along its list with the first and the last kept: the moving camera lists every replay frame
  (4,123 at 60, 8,246 at 120) and is not captured whole. An empty or pending case holds none (disocclusion, below).
  The engine has no replay rate: `RefRec_ReplayNextFrame` plays each frame once and a timedemo renders one frame for
  each demo frame. A replay frame is therefore captured as the demo frame it lies up to, the first at or after its
  time: i = ceil(k x 1000 / (rate x step)). The step is 100 ms by default; the driver reads each set's first and last
  times and frame count from `cases/<set>.txt`, takes their mean step (rounded) and passes it as `<step-ms>`, so a
  demo that is not 100 ms apart is mapped by its own step (a step outside 1 to 1000 ms fails the set; it is recorded
  in `run.txt`). Several replay frames of a case that name
  one demo frame are captured once. So a rate selects demo frames; it does not interpolate a view between two of
  them, and an event frame (a flash, a style change) is the demo frame itself at either rate.
- `candidates <modes>`: from `r_metalfx_modes` (1 off, 2 `r_metalfx 1`, 4 `r_metalfx 2`, 8 `r_metalfx 3`, 16 the
  interpolator), E on every GPU, A, A at 0.5 and H where it holds 4, B where it holds 8. A and H are gated on 4
  as well, not only B on 8: a mode the GPU lacks reads as a lower one, so the frames would be another
  candidate's under the name.
- `mask <name>`: the settings a mask capture forces: `r_metalfx 0`, `r_rt_gbuffer 1`, `r_rt_gbuffer_scale 1`,
  `r_hdr 0` and the view (3, 7 or 8). The three mask scenarios set exactly these, which the check compares.

**A demo frame past the last (round 5).** The driver passes the demo's step as the rounded mean, 99 ms for the `water`
trace (95 demo frames, 4300..13609 ms), and at 120 Hz replay frame 1117 then mapped to ceil(1117 * 1000 / (120 * 99)) =
95, a frame that does not exist (0..94): the driver failed on every scenario and score of that frame. The fix clamps:
`iqplan.sh frames` reads the first line of `iqcases` on stdin (`<N> demo frames, ...`) and names no demo frame at or
past N; a replay frame after the last demo frame is captured as the last, which is the frame the engine shows at that
time, and the dedupe keeps one capture. Clamping was chosen over deriving the mapping from the first and last times
because the planner and the driver then keep one rule (the rounded step) and no other plan changes: the `demo` plans
and the 60 Hz `water` plan are byte-identical before and after. Input without that line (the check's short samples)
is not bounded. Case `f-last-demo` and the mutant `last-demo` hold it.

**The check.** `tests/check-iqplan.sh`: 37 cases (18 of the frames, 7 of the candidates, 4 of the masks, 4 of the
scenarios, 4 of the mask step) and 38 mutants (33 of `iqplan.sh`, 5 of `iqmask.sh`), each target found exactly once, each refused by its own case. It was
written first and run against a stand-in that prints nothing: every case of the decisions failed and the
scenario cases that need no output passed. It needs the toolchain alone and runs in the invariants job's fast group
(`tests/ci-checks.txt`, `tests/ci-map.txt`).

**The driver, `scripts/iqdrive.sh <output directory>`.** For two sets of cases, the demo (`rt-shadows`' trace on
`demo1.dm2`: every case but the water's) and the water (`rt-water`'s trace on `water.dm2`):

1. Records the set's probe scenario through `scripts/pins.sh` and reads its trace with `iqcases`, and the GPU's
   modes from its `engine.log`.
2. Takes the frames of each case at 60 and 120 and the candidates that run, from `iqplan.sh`.
3. Records the reference, each candidate that runs and the three masks through `scripts/pins.sh`, seeded
   (`PINS_SEED`, 1), with every frame captured (`PINS_EVERY=1`), keeps only the planned frames and removes the
   rest of each record. The captured frame k is demo frame k (the engine's capture index); a record that
   captured another number of frames than the trace has demo frames is a failure.
4. Makes the regions from the masks (`scripts/pins/iqmask.sh`, which fails closed: an `imgq` call that exits
   non-zero, or is killed by its bound, fails the run and names the set, the frame and the region, and so does a
   planned frame with no mask source frame; `imgq` exits 2 when a pixel is no id): `imgq --matmask` on the material capture (textured surfaces, ids 1 and 2
   less the silhouettes; water, 3; sky, 4), `imgq --edge` (silhouettes) and `imgq --matmask` on the region capture
   (particles, sprites and beams, 5, that is level 200; the view weapon, 6, level 240). Then `imgq` and
   `framediff` of each candidate's frame against the reference's at each case's frames.
5. Records what ran: the counted `metal_stats` lines of each configuration's `engine.log`.

A set whose frame plan is empty fails before any record. Every record's directory is checked to lie under
`<output>/store/` before any `rm`, a record that fails has its incomplete directory removed, and a candidate under a
scaler (A, A at 0.5, H, B) whose `engine.log` has no `metal_stats: metalfx` line fails (E and the reference run no
scaler and print none).

Everything goes under the output directory, outside this repository. The only other write is the process
supervisor's build in the tool cache, as every bounded script of the repo has. The driver does not make
`release/baseq2/demos/water.dm2`: when it is missing the driver refuses and prints the command to make it,
`scripts/pins.sh make-demo water`, which writes beside the binary (the hold runs it first). Every wait has a bound (a record at
`IQ_TIMEOUT` + 300 s, 1,800 s + 300 s by default; `imgq`, `framediff` and the readers 120 s), every path built from a variable
is guarded with `${VAR:?}`, and the scratch directory is removed by an EXIT trap.

**What this slice does not do.**

- The converged reference needs the same refdef fed again for each frame it converges. The engine has no path
  that feeds a frame again (a client's pause does, `V_RenderView`, and no pin scenario pauses), so the reference
  record is `r_rt_temporal_reference 1` along the demo: a running mean over the frames RT7 does not reject,
  not the 64 frames a reference frame is defined to take. Its results state that. Convergence on a still
  camera is a finding for the slice that adds the path.
- The disocclusion case needs RT7's rejected share from an `r_rt_stats 1` line. `r_rt_stats` prints no per-frame
  RT7 rejection count (it prints resets and the upsample's fallbacks), so the case cannot be named yet. That is the
  stated gap; the driver writes `disocclusion.txt` saying how many `engine.log` lines name a rejection (none are
  expected).
- The silhouettes' depth-step half needs a tool that reads the linear depth view (`r_rt_gbuffer_show 8`);
  `imgq` has none. The driver captures the depth view and keeps it; the silhouettes are the material-id half.
- The still camera's stability needs consecutive frames of one candidate (`imgq`'s `mad`); the still case is one
  frame, so slice 4 reads the stability from the moving case's consecutive captures where they are.

**The size of the run.** A frame is a 640 x 480 24-bit TGA, 921,618 bytes. At the default cap of 8, a set captures at
most 49 demo frames (the still frame once, the moving camera 16, the fast turns 16, the flashes 16, no lightstyle
change on `rt-shadows`) and the water at most 33 (the still frame, the moving camera 16, the lightstyle changes
16). That is 82 frames of each of 9 configurations, 738 frames, 680 MB; the region masks add at most 6 a frame,
492 files, 453 MB. The output is at most 1.13 GB. A record holds every frame while it runs (689 frames, 635 MB for
the demo), which is removed after its planned frames are kept. So the run needs at most 1.8 GB.

**The hold.** The T2 host with the owner's game data, a free GPU and no timing lock. The builds and the new check; every default pin byte-identical to main
(37 outside RT-primary, 21 RT-primary; the nine `iq-*` scenarios are new and are not default pins); and one full
driver run of every case into an output directory in the artifacts folder. The hold makes
`release/baseq2/demos/water.dm2` with `scripts/pins.sh make-demo water` when it is missing (the driver refuses
without it), and refuses to start with less than twice the run's size free (the hold's own step; the driver has
no such check).

**Checks run on this slice:** `tests/check-iqplan.sh`, `tests/check-cvar-docs.sh`, `tests/check-scenario-parsers.sh`,
`tests/check-runbook-index.sh`, `tests/check-runbook-headings.sh` and `tests/check-doc-links.sh`. The full gate,
`scripts/test.sh`, is the parent's to run.

## Slice 3b: results

Filled from the hold runs on commits bc1ccea (default pins, against main 37310db) and 6bfc2b3 (the driver run). The
second is the first plus only a merge of main (TASK113 slice 1).

- **Default pins.** 37 of 37 records outside RT-primary and 21 of 21 RT-primary records byte-identical to main.
- **Candidates run.** `r_metalfx_modes` 31; run: `iq-e`, `iq-a`, `iq-a-half`, `iq-h` and `iq-b`; skipped: D, because
  `r_metalfx_interp 1` reads 0; D absent. The three mask scenarios and `iq-ref` ran as the reference and the masks.
- **What ran.** `iq-a`, `iq-a-half`, `iq-h` and `iq-b` each printed `metal_stats: metalfx temporal` (input 640x480 for
  `iq-a` and `iq-b`, 320x240 for `iq-a-half` and `iq-h`, output 640x480, a first-frame reset, then no reset, the scaler
  at 0.15 to 0.28 ms). `iq-e`, `iq-ref` and the mask scenarios printed no MetalFX line. `iq-b` (`r_metalfx 3`) ran as
  the temporal scaler in this build: the denoised scaler is TASK113 slice 2, not yet on main, so its stats line says
  `metalfx temporal` and its numbers are the temporal scaler's at that configuration.
- **Frames.** 378 frames kept, 0 failures: 26 for the demo set and 16 for the water set in each of the 9
  configurations, every one the number planned. `demo iq-b` now records whole: round 4 found a split timedemo line,
  which FIX227 fixed. The water set plans 16 frames per configuration, after round 5's clamp folds frame 1117 into demo
  frame 94. The mask scenarios hold 156 mask files for the demo set and 96 for the water set.
- **Scores.** 20 score files, one per candidate, set and rate: 200 lines each for the demo set and 128 each for the
  water set. Each holds one `framediff` and one `imgq` line per planned frame, none missing. The tables are slice 4's.
- **Disocclusion.** The case cannot be named: `r_rt_stats` prints no per-frame RT7 rejection count (the gap above); `disocclusion.txt` holds the lines of `engine.log` that name a rejection.

## Slice 4: results

The scores and the quality floor, from one driver run on commit 3f64fc9fa7e6 (origin/main at affeeccec, which has TASK113 slice 2,
the denoised scaler, plus this slice's `iq-c`). The slice adds candidate C
(`scripts/pins/scenarios/iq-c.cfg`: `r_metalfx 0`, every effect scale at 1, the other settings of `iq-e`); `iqplan.sh candidates`
prints `run iq-c` first on every GPU, the driver records and scores it like the others, and `tests/check-iqplan.sh` holds it with
case `c-c0` and the mutant `c-always` (38 cases, 39 mutants). C is the configuration the floor is defined from.

- **Run.** `r_metalfx_modes` 31; candidates run: `iq-c`, `iq-e`, `iq-a`, `iq-a-half`, `iq-h`, `iq-b`; D absent. Frames kept
  420, failures 0: 26 for the demo set and 16 for the water set in each of the 10 configurations (the reference, the six
  candidates and the three masks). `run.txt` ends `frames kept 420, failures 0`.
- **What ran.** `iq-b` printed `metalfx temporal denoised` (12 lines for the demo set and 2 for the water set, input
  640x480, output 640x480, a first-frame reset, then no reset, the scaler 1.8 to 7.0 ms in the demo set and 4.15 ms in the water
  set): B ran as the denoised scaler, not the temporal one it ran as in slice 3b. `iq-a`, `iq-a-half` and `iq-h` printed
  `metalfx temporal` as before (scaler 0.23 to 0.50 ms in the demo set). `iq-c` printed no MetalFX line in either set
  (C, E and the reference run no scaler), and the driver does not require one of it.
- **Disocclusion.** As in slice 3b: `disocclusion.txt` names no frame (no engine log line names a rejection), so
  that case has no score.
- **The aggregator.** An awk script kept outside the repository, which reads the run's `scores/`, `plan/` and `cases/` and
  prints Markdown. For each set, rate, candidate, case and region it takes the `imgq` lines of the case's planned
  frames and reports the median (the mean of the two middle values for an even count) and the minimum of PSNR and of
  SSIM, a region with no pixel or no window centre having none; `inf` PSNR is above every number. `framediff`'s score
  and bad fraction are per frame, not per region, and are reported as the median and the maximum. The floor is, per region,
  the 5th percentile (nearest rank) of C's SSIM over the frames at 60 Hz of both sets, less 0.01; an option is below it in
  a cell when the cell's median SSIM is below the floor, and the frames below it are counted beside. Still-camera stability
  and event response are not measured: no two captured frames of one candidate are consecutive (the still case is one frame,
  the moving case's are 14 to 99 demo frames apart, the flash frames 23 or more and the lightstyle frames 4 or more
  apart), and a `mad` or an error between distant frames is not those quantities. A run that keeps the consecutive frames
  around an event is a later slice's.
- **Findings.** The water region has no pixel in either set, so no water score or floor exists (no pixel carries material id 3
  in any planned frame of either set; the cause is not examined here). The 60 and 120 Hz plans
  differ in one demo frame of the moving case, so the two rates' tables are identical but for it.
- **Where the numbers are.** The tables, the proposed floor and the options below it are in
  `docs/plans/metal-raytracing-design.md`, section 2, "Image-quality scores per option, case and region (TASK110)". The
  floor is a proposal: the owner may change it on INFORM12. A default that should change is a finding for RT10 (TASK62), a
  comment there, not a change here.
