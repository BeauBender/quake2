# The image-quality program's water region, stability and event response (TASK246 slice 1)

TASK246 carries what TASK110's runs could not measure (the plan is in
[TASK110](TASK110.md), "Slice 3b" and "Slice 4: results"; the scores are in
[`docs/plans/metal-raytracing-design.md`](../plans/metal-raytracing-design.md), section 2). This slice is the card's
parts 2 and 3: the water region, and still-camera stability with event response. The disocclusion count, which changes
the renderer, is slice 2 and is not touched here.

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
