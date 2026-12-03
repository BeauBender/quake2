# The image-quality program's water region, stability, event response and disocclusion (TASK246)
<!-- index: the image-quality program's water region (the mask made from the region view: the game's water is translucent and has no material id 3), and runs of consecutive frames in the plan (`iqplan.sh runs`) for still-camera stability and event response, with the water row and floor recomputed -->

TASK246 carries what TASK110's runs could not measure (the plan is in
[TASK110](TASK110.md), "Slice 3b" and "Slice 4: results"; the scores are in
[`docs/plans/metal-raytracing-design.md`](../plans/metal-raytracing-design.md), section 2). Slice 1 is the card's
parts 2 and 3: the water region, and still-camera stability with event response. Slice 2 is part 1, the disocclusion
case from a per-frame RT7 rejection count, which changes the renderer (a side channel that writes no pixel); its
sections are at the end.

## The water region: the diagnosis

TASK110 slice 4 recorded the water set on `water.dm2` and found no pixel of any planned frame in the water region.
The chain, link by link, read as counts of pixels per grey level (a small reader kept outside the repository):

- **The frames hold water.** In frames 0, 14, 31, 54 and 94 of the water set, the region capture
  (`iq-mask-region`, `r_rt_gbuffer_show 7`) has level 120 (the water) on 106,896 to 123,051 of its 307,200 pixels
  (35 to 40 %), level 40 on 162,824 to 177,191 and level 240 (the weapon) on 21,042 to 23,299, and no other level.
  The mask pass writes the water level for warped surfaces.
- **The material capture does not.** The same frames of `iq-mask-mat` (`r_rt_gbuffer_show 3`) have level 40 (material
  id 1, the world) on all 307,200 pixels. No pixel is id 3.
- **Why.** The material view draws the raster's material id; only an opaque warped surface gets id 3. The game's water
  (the pool of `base1`) is translucent: a forward draw, whose region the forward pass marks in the stencil (`MTL_IQ_FWD_WATER`)
  and which only the region view reads. So in the material view the surface behind the water shows.
- **The wrong link** was `scripts/pins/iqmask.sh`, which made the water mask with `imgq --matmask <material frame> 3`.
  `imgq --matmask` itself is right (region 3 of the region frame marked 107,661 pixels of frame 14; id 3 of the material
  frame, 0), and so is the mask pass. The renderer is not touched.

## The water region: the fix

`iqmask.sh` makes the water mask from the region frame, `--matmask <region frame> 3` (the water of both the raster and
the forward pass). The sky stays the material view's id 4, the particles and the weapon the region view's 5 and 6.
`tests/check-iqplan.sh` holds it with case `q-sources` (the call's source for the water, sky, particles and weapon,
read from a stand-in `imgq`'s log) and the mutants `water-source`, `sky-source` and `weapon-source`, each refused by it.

The water region overlaps the textured region (the world behind translucent water is still a textured pixel), as the
silhouettes and the textured region overlap the others; the regions are masks, not a partition.

## Consecutive frames: the plan

`scripts/pins/iqplan.sh runs <rate> <k> [<step-ms>]` prints, from the same iqcases output as `frames`:

- `still-run`: the K demo frames from the still case's frame on;
- `flash-run` and `lightstyle-run`: for the first event of the case (its first listed frame whose demo frame is 1 or
  later), the demo frame before it through the K frames after it, K + 2 frames, the event the second.

K is 6 (`IQ_RUN`, 2 to 16): at most 6 + 8 + 8 = 22 frames a rate. A run is consecutive demo frames: the engine renders
one frame for each demo frame, 100 ms apart, so consecutive replay frames at 60 or 120 Hz name the same demo frame and
the run is in the engine's own steps. A frame after the last demo frame is dropped. `scripts/iqdrive.sh` appends the
runs to each rate's plan, captures their frames with the others and scores them in `scores/` under the case names above.
`tests/check-iqplan.sh` holds the plan with 11 more cases (49 in all) and 17 more mutants (56 in all: the 14 below and the 3 of the mask sources), each refused by its own case: `run-spacing` (`r-120`), `run-before`, `run-after`, `run-still` and `run-rate`
(`r-60`), `run-own` and `run-first` (`r-event`), `run-cut` (`r-cut`), `run-empty` (`r-empty`), `run-len-low`,
`run-len-high`, `run-rate-refuse`, `run-list` and `run-step-refuse` (the refusal cases).

## The run

One driver run of `scripts/iqdrive.sh` on commit d1cb1c639a7d (the planner and mask change above), `r_metalfx_modes` 31, seed 1,
cap 8, run 6, all six candidates and the three masks: 39 demo frames and 26 water frames captured, `frames kept 650, failures 0`.
The frames stay in the owner's artifacts folder.

## The method

Kept outside the repository, extending slice 4's aggregator:

- **Stability.** `imgq`'s `mad` between consecutive frames of one configuration (the reference and each candidate), with
  the region masks of the earlier frame, over the still runs' pairs of both sets; the table gives each option's mean and its ratio to
  the reference's own.
- **Event response.** From the scores of the runs (`imgq`'s `mad` of each frame against the reference's, per region): the
  error on the frame before the event is the level; the response is the number of frames after the event (0 the event's own)
  until the error is at most 1.1 times the level, ">K" if it is not in the K frames after; the peak is the run's largest
  error over the level. The 10 % is this card's reading of "returns to its level". A region with no pixel in the frame before has none.
- **The floor.** Slice 4's aggregator over the plan's original cases only (the runs excluded), so the water row joins the
  floor without the runs' frames changing the pools.

## The run: results

The tables, the water row, the new water floor (0.9656, from 18 frames of C: the 17 of the water set and one flash frame of
`demo`) and the options below it are in `docs/plans/metal-raytracing-design.md`, section 2, "Image-quality scores per option, case and region
(TASK110)" and "Still-camera stability and event response (TASK246)". The other regions' floors equal slice 4's. The water set's
lightstyle plan differs from slice 4's (the probe's trace is not identical between records), so the pools are 42 frames, not 41.

**Checks run on this slice:** `tests/check-iqplan.sh`, `tests/check-doc-links.sh`, `tests/check-runbook-headings.sh` and
`tests/check-runbook-index.sh`. The full gate, `scripts/test.sh`, is the parent's to run.

## Slice 2: the count

The disocclusion case is the frames whose RT7 rejection share is above 10 % ([TASK110](TASK110.md), slice 2's rule).
`r_rt_stats 2` now prints that share, counted on the GPU:

- **Where.** In each pass that keeps an RT7 history, beside the reject rule's call: the shadows' `rm_rts_temporal` and
  `rm_rts_temporal_lo` (`rm_rtshadow.metal`), the AO's `rm_rtao_temporal` (`rm_rtao.metal`) and RT-primary's world
  light, `rm_rtp_temporal` (`rm_rtptemporal.metal`): a pixel whose `mtl_rtt_reject` or `mtl_rtp_reject` reason is not 0
  is counted, one atomic per SIMD group, into a word after the pass's other counts (`RMB_RTS_COUNTS` 6,
  `RMB_RTAO_COUNTS` 9, `RMB_RTDIR_COUNTS` 18). RT-primary's model pass already counts the model pixels that kept their
  history, so its rejected pixels are the accumulated model pixels less those, and it adds no GPU work. The sun keeps a
  history too but is not counted (the card names the shadows, the AO and RT-primary); the water reflections keep none.
- **Only at `r_rt_stats 2`.** `rm_rtt_count` is 1 for a finite value of 2 or more; each world view sets the back end's
  switch from it (`RM_RTT_BeginView`, `rmb_rtt_set_count`), and each pass binds it to its kernel as a constant (buffer
  11 of the AO's, 14 of the shadows', 3 of RT-primary's, beside its counts at 6, 6 and 2). Below 2 the kernels take the
  branch that adds nothing, and no slot reads a count.
- **Read back** as `rm_rtao_stats_t` reads its counters: per frame-in-flight slot, zeroed when the frame is encoded,
  read once its command buffer completed, with the slot's flag that the view was counted.
- **The line.** The field is the line's last, after every other field (and after `, traced at WxH, F upsample
  fallbacks` below a scale of 1), so a parser of the old fields still reads them: `, rejected N of M (S %)`, N the
  pixels rejected, M those the accumulation judged (the shadows' pixels, their traced size below a scale of 1; the AO's pixels,
  always the render size, since its temporal kernel runs over the drawn size after the upsample; the world
  pixels for `rt direct temporal`, the model pixels for `rt models`), S N's share of M to three places, none when M
  is 0. A view that accumulated nothing prints no field. `doc/040_cvarlist.md` documents it under `r_rt_stats`.
- **No pixel changes.** The count is a side channel: no output texture is written differently. The hold below holds
  every default pin and every RT-primary pin byte-identical to main's.
- **The parsers.** `scripts/bench/adapters/quake2.sh` counted the shadows' and the AO's lines by their exact number of
  fields, so a line with the new field would have lost its time; it now takes the field (`fits`), and
  `tests/check-bench-quake2.sh` holds it with the synthetic log's lines and one mutant more.
- **Host tests** (`tests/metal/`, built by `tests/check-ref-metal.sh`): `rm_rtao_test.c`, `rm_rtshadow_test.c`,
  `rm_rtdir_test.c` (the `rt direct temporal` line, now `rm_rtdir_temporal_format`) and `rm_rtmodel_test.c` hold the
  format, a zero count, a share of exactly 10 % (`10.000 %`) and one above it, no share when nothing was judged, the
  field after the traced size, no field when not counted, and a suffix that does not fit refusing the line;
  `rm_rttemporal_test.c` holds `rm_rtt_count` (0, 1, 1.99, a negative, NaN and infinity count nothing; 2 and 3 count).

## Slice 2: the case

`scripts/pins/iqplan.sh disocclusion <rate> <effect> [<step-ms>]` names the case from the reference's log, after
iqcases's lines on its stdin:

- **The rule's one place.** The 10 % is `IQC_DISOCC_PCT` in `tests/refrecord/iqcases.c`, which prints it on its
  thresholds line (`disocclusion-reject-pct=10`); the planner reads it from there and refuses input without it. A frame
  is in the case when M > 0 and N x 100 > M x 10: exactly 10 % is not above it.
- **The frame.** A pass line names the renderer's frame. The reference (`iq-ref`, now with `r_rt_stats 2`; `metal_stats 1`
  as before) prints a `metal_stats` line at each capture, with the frames the renderer had ended (N) and its readbacks
  (K): the K-th readback is captured frame K - 1, which is demo frame K - 1 at `PINS_EVERY=1`, drawn as renderer
  frame N + 1. A line repeated for one K (the summary at the shutdown) names the first. A pass line of a frame with no
  capture is counted but not mapped.
- **The plan.** It prints the case as iqcases prints one, at the rate, `iqcases rate=R case=disocclusion count=A
  frames=<replay frames>` (demo frame i as replay frame floor(i x R x step / 1000), refused where that does not map
  back to i), and `scripts/pins/iqplan.sh frames` plans, caps (`IQ_CAP`) and dedupes it like every other case.
- **The driver.** `scripts/iqdrive.sh` now records the reference first, with every frame captured, writes its
  `r_rt_stats` and `metal_stats` lines to `logs/ref-<set>-stats.log`, asks the planner for the case at 60 and 120 in
  the effect the set's probe scenario traces (`rt-shadows`: the shadows, on `demo`; `rt-water`: the water reflections,
  on `water`) and appends it to the frames plan; the reference's planned frames are kept from that record. The case is
  captured and scored like the others. `disocclusion.txt` holds, per set, the planner's lines at both rates and, for
  comparison only, the AO's and the shadows' at 60.
- **The check.** `tests/check-iqplan.sh` holds the planner with 11 more cases (60 in all) and 15 more mutants (71 in
  all), each refused by its own case: `dis-above`, `dis-map`, `dis-index`, `dis-first`, `dis-unmapped` and `dis-zero`
  (`d-60`), `dis-rate` (`d-120`), `dis-pct` (`d-pct`), `dis-effect` (`d-effect`), `dis-empty` (`d-none`), and
  `dis-refuse-pct`, `dis-rate-refuse`, `dis-effect-refuse`, `dis-step-refuse` and `dis-fold` (the refusal cases); case
  `d-plan` holds the case through `frames` with a cap of 2, and `s-ref` that the reference sets `r_rt_stats 2` and
  `metal_stats 1`.

## Slice 2: results

- **Builds.** `scripts/bench/bench.sh lock run build -- make client game ref_metal` (`BENCH_LOCK=0`) exits 0, with no
  warning from the shaders or the touched files.
- **Pins**, by FIX222's hold method: each record by main's build (origin/main 239a72aa3610, built from its archive in
  scratch) and by this branch's, seeded, from one water demo (the same file on both sides), each record's frames reduced
  to one hash of every frame's sha256. **37 of 37 scenarios outside `rtprimary-*` (and outside the image-quality
  program's `iq-*`, which are not default pins) are byte-identical to main's, 726 frames; RT-primary: 21 of 21 records,
  577 frames, byte-identical.** The hold's first RT-primary pass stopped on a fault of the hold script (an empty
  argument array under `set -u`, so no branch record ran); the RT-primary half was run again on its own, and that is
  the result above.
- **The run.** One driver run of `scripts/iqdrive.sh` on commit 83b2a18308a9, `r_metalfx_modes` 31, seed 1, cap 8,
  run 6, all six candidates and the three masks: 43 demo frames and 29 water frames captured, `frames kept 720,
  failures 0`. The frames stay in the owner's artifacts folder.
- **The frames named.** Every count line was mapped to its captured frame (`captured` equals `lines`). On `demo` the
  shadows have 329 lines (the pass runs only with a dynamic light in range), 209 above 10 %, of which the cap keeps
  demo frames 20, 141, 240, 314, 430, 504, 589 and 644, at 60 and at 120 Hz. On `water` the water reflections carry
  no count (they keep no history), so `disocclusion.txt` says the case names no frame there: `lines=0`. For
  comparison, the AO has 688 lines on `demo` (689 demo frames; the last frame's line is not printed before the
  engine stops), 254 above 10 %, and 94 on `water`, 2 above it; the reference on `water.dm2` ran no shadow pass. The
  scores of the case and the frames below the floor are in the design's section "The disocclusion case (TASK246)".

**Checks run on this slice:** `tests/check-iqplan.sh`, `tests/check-ref-metal.sh` (it builds and runs the host tests
in `tests/metal/`), `tests/check-bench-quake2.sh`, `tests/check-cvar-docs.sh`, `tests/check-scenario-parsers.sh`,
`tests/check-doc-links.sh`, `tests/check-runbook-headings.sh` and `tests/check-runbook-index.sh`. The full gate,
`scripts/test.sh`, is the parent's to run.
