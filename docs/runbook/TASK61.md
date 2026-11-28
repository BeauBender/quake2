# Render-stage ray queries on M3 or later, the compute path kept for older families (TASK61)

TASK61 is RT9 of `docs/plans/metal-raytracing-design.md` (section 6), on the design's section 4
(render-stage intersection on apple9 with `supportsRaytracingFromRender`) and section 2 (the options,
the target matrix and "Configurations a test names"). The configurations, as TASK126's file reads them
since TASK109 removed `r_rt_scale` (`r_metalfx_scale` is the internal scale on every path):

| Configuration | `r_metalfx` | `r_metalfx_scale` | Effect scales |
|---|---|---|---|
| A | 2 | 0 (the family default) | 1 |
| E | 0 | – | 1/2 |
| C | 0 | – | 1 |

The card is too big for one change. It lands in the slices below, each under about 1,000 changed lines,
each mergeable alone with every existing pin byte-identical where it does not mean a change. The
default frame changes in none of slices 1 to 4: the render stage runs only with the development cvar
`r_rt_stage 1` until the owner decides otherwise (slice 4).

## What main has

- **The gate.** `rm_rtg_decide` (`rm_rtgate.c`, TASK60) already returns `RM_RTG_RENDER` for apple9 with
  both flags; before this card nothing read it, and its start-up line said "not yet built".
- **The shadows.** `rm_rts_trace` is a compute dispatch between the G-buffer raster and the resolve
  (`rmb_rts_trace`); it writes the packed visibilities and light indices (RG32Uint) and the term
  (RGBA16Float), which `rm_fragment_resolve_rts` adds to a world pixel's light. Below
  `r_rt_shadows_scale 1` the `_lo` kernels trace at the effect size and `rm_rts_up` upsamples (TASK126
  slice 4); with `r_rt_temporal` above 0 `rm_rts_temporal` blends a history (RT7). The temporal and
  reduced-size kernels are compiled in units of their own, with a copy of the trace's body
  (`rm_rts_shade`), because a second caller of the stock unit's helpers changed its frames (TASK59
  slice 1b).
- **The AO.** `rm_rtao_trace` dispatches at `r_rt_ao_scale` (default 1/2), its upsample and RT7 after
  it, and its result replaces the light the resolve reads (lightmap x AO).

## The slices

### Slice 1: the dlight shadows in the resolve (this change)

- **What.** `rm_rtg_stage` (`rm_rtgate.c`): the render stage only with `r_rt_stage` 1 or more, the
  gate's `RM_RTG_RENDER`, `r_rt_shadows_scale` 1 (divisor 1), no RT7 accumulation of the view and no
  `r_rt_shadows_show`; the compute dispatch otherwise, and always at the default. `RM_RTS_View` asks
  it after `rmb_rts_temporal` (whose answer is the accumulation) and says the path in one line when
  it changes. `rmb_rts_trace` then ends the raster and dispatches nothing; `rmb_rts_resolve` binds
  `rm_fragment_resolve_rts_rs` (`rm_rtshadow_rs.metal`, a unit of its own: `rm_rts_shade` in the
  fragment, the term made as `rm_rts_finish` makes it and rounded to half precision as the compute
  path's RGBA16Float term is) with the frame's scene bound for the fragment stage
  (`rmb_rt_bind_scene_fragment`). The stock units are untouched but for one `#ifndef RM_RTS_RS_TU`
  around the temporal and reduced-size kernels.
- **Options covered.** C, and A too: the resolve runs at the render size, which is the scaler's input
  (the internal size) under A, so the queries run at the internal size there without code of their
  own. The pins compare at C.
- **Files.** `rm_rtgate.c`, `header/rm_rtgate.h`, `rm_rtshadow_rs.metal` (new), `rm_rtshadow.metal`,
  `rmb_rtshadow.m`, `rmb_rt.m`, `header/rm_rt.h`, `header/rm_rtshadow.h`, `rm_rtshadowscene.c`,
  `Makefile`, `tests/metal/rm_rtstage_test.c` (new), `tests/metal/rm_rtgate_test.c`,
  `tests/check-ref-metal.sh`, `doc/040_cvarlist.md`.
- **Acceptance subset.** Criterion 1 for the dlight shadows (`rt-shadows`, `rt-shadows-entities`, both
  `r_rt_temporal 0`) at scale 1; the shadows' half of criterion 2 under A. The rule is host-tested
  (`tests/metal/rm_rtstage_test.c`) with five mutants in `tests/check-ref-metal.sh`, each refused on
  its own line, each target once in `rm_rtgate.c`.
- **Hold.** Build; `tests/check-ref-metal.sh` (its line holds "shadows' stage ... 5 mutants refused");
  every pin byte-identical to main at the default (37 outside RT-primary, 21 RT-primary); the two
  shadow scenarios recorded with `r_metalfx 0`, `r_rt_shadows_scale 1`, `r_rt_temporal 0`, once at
  `r_rt_stage 0` and once at `r_rt_stage 1`, the second's `engine.log` holding the render-stage line,
  compared with `scripts/pins.sh compare --threshold 0.005`; a third record of the render stage under
  the Metal validation layer (`MTL_DEBUG_LAYER=1`) with no validation error in its log.
- **Choices left open by the design, and the reading taken.** A view on the render stage takes no
  counts and no GPU time (`r_rt_stats 2` prints no shadow line, the settings optimizer's cost hint
  gets none): a fragment shader's per-SIMD-group atomics are the next slice's question, not this
  one's. A frame whose scene cannot be bound in the resolve draws the stock resolve, as a compute
  trace that cannot bind it does.

### Slice 2: the AO in the resolve

- **What.** The AO's queries in the same resolve fragment at `r_rt_ao_scale` 1 (divisor 1), alone or
  with the shadows' (one resolve draws; the shadows' unit gains the AO's rays, or a combined unit
  includes both copies), the lightmap x AO product made in the fragment in place of `io->light`.
  `rm_rtg_stage` gains an effect argument, or a second rule beside it, with its own mutants.
- **Open choice.** The AO's denoiser and RT7 run on its whole image after its trace; a per-pixel
  fragment cannot run them. Smallest safe reading: the render stage takes the AO only where neither
  runs, the compute path otherwise, and the plan's later slice decides whether that is enough.
- **Files.** `rm_rtao.metal` (a guard), a new `rm_rtao_rs.metal` or the shadows' unit,
  `rmb_rtao.m`, `rm_rtaoscene.c`, `rm_rtgate.c`, the tests and the check.
- **Acceptance subset.** Criterion 1 for the AO (`rt-ao` at `r_rt_ao_scale 1`) and the two together;
  the AO's half of criterion 2 under A.
- **Hold.** As slice 1's, over the AO's scenarios and one with both effects.

### Slice 3: option E, a fragment pass at each effect's size

- **What.** Below scale 1 the resolve runs at the output size, so its pixels would be option C's
  cost; the queries go to a fragment pass of their own at the traced size (a full-screen triangle over
  a target of `mtl_rtup_size`), writing the packed words the `_lo` kernels write (RG32Uint colour
  attachment, or a texture written from the fragment), and the existing upsample (`rm_rts_up`, the
  AO's) builds the render-size outputs unchanged. The rule's scale condition becomes "the render
  stage's pass at the effect size".
- **Files.** `rm_rtshadow_rs.metal`, `rmb_rtshadow.m`, the AO's counterparts, `rm_rtgate.c`, the tests.
- **Acceptance subset.** Criterion 2 under E; `rt-shadows-half` and the AO at 1/2 on both paths within
  0.005 (beyond the card's scale-1 criterion, as a check that the pass feeds the same upsample).
- **Hold.** As slice 1's, at E.

### Slice 4: RT7, the counts and the default

- **What.** The design removes the shadows' history reprojection on the render stage: whether
  `r_rt_temporal` reads 0 for the shadows there (the design's reading) or the view falls back to the
  compute path (slice 1's) is decided here, with its pins. The counts and time of a render-stage view
  (`r_rt_stats 2`, the settings optimizer's hint) from the fragment stage. And whether the render
  stage becomes the default on apple9 (`r_rt_stage` defaulting to the gate's path): that changes this
  host's default frames within 0.005, not byte for byte, so it is the owner's call, filed as an
  INFORM with the default "stay on the compute path" until the timing in slice 5 says otherwise.
- **Also.** A T1 host (apple7 or apple8) confirms the compute path is chosen there (the line says
  `r_rt_stage 1: no render-stage ray tracing on this device`); the host test holds the rule.
- **Acceptance subset.** Criterion 1 with the default settings' temporal reading, the T1 line.

### Slice 5: the timing, in TASK243 (#835) or beside it

- **What.** Criteria 3 to 6: for each effect alone and every effect on, in A and E, in the T2 host's
  cell (5120 x 2880 at 60 Hz), both paths' GPU time per presented frame at the 95th percentile (the
  first frames of a process excluded) and the `timedemo` rate with `r_vsync 1`, against the 16.7 ms
  frame and the 15.0 ms target, into `docs/audits/rt-performance.md` with the option and the internal,
  effect and output sizes, the compute path beside the render stage. Taken in the owner's quiet
  window by the timing protocol; no timing run is planned on this host before then.

## Slice 1: results

The hold's results are recorded here when it has run.
