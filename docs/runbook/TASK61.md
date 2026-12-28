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

### Slice 1: the dlight shadows in the resolve (merged, #852)

- **What.** `rm_rtg_stage` (`rm_rtgate.c`): the render stage only with `r_rt_stage` 1 or more, the
  gate's `RM_RTG_RENDER`, `r_rt_shadows_scale` 1 (divisor 1), no RT7 accumulation of the view and no
  `r_rt_shadows_show`; the compute dispatch otherwise, and always at the default. `RM_RTS_View` asks
  it after `rmb_rts_temporal` (whose answer is the accumulation), gives its answer to
  `rmb_rts_set_stage`, which takes the render stage only with the resolve's pipeline made, and says
  the path the back end took in one line when it changes (`rm_rtg_stage_taken`: a refusal is a
  compute line with the back end's reason, `RM_RTG_STAGE_WHY_PIPE` (`_WHY_REFUSED` since [FIX364](FIX364.md)), never the render-stage line). `rmb_rts_trace` then ends the raster and dispatches nothing; `rmb_rts_resolve` binds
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
  (`tests/metal/rm_rtstage_test.c`) with eight mutants in `tests/check-ref-metal.sh` (five of the
  rule, three of the back end's answer), each refused on its own line, each target once in
  `rm_rtgate.c`. The fragment's term loop is pinned line for line to `rm_rts_finish`'s, with two
  mutants of the fragment's copy, each refused on its own line.
- **Hold.** Build; `tests/check-ref-metal.sh` (its line holds "shadows' stage ... 8 mutants refused,
  1 fragment term pin with 2 mutants refused");
  every pin byte-identical to main at the default (37 outside RT-primary, 21 RT-primary); the two
  shadow scenarios recorded with `r_metalfx 0`, `r_rt_shadows_scale 1`, `r_rt_temporal 0`, once at
  `r_rt_stage 0` and once at `r_rt_stage 1`, the second's `engine.log` holding the render-stage line
  and neither a `no render-stage resolve` line nor a fallback reason,
  compared with `scripts/pins.sh compare --threshold 0.005`; a third record of the render stage under
  the Metal validation layer (`MTL_DEBUG_LAYER=1`) with no validation error in its log.
- **Choices left open by the design, and the reading taken.** A view on the render stage takes no
  counts and no GPU time (`r_rt_stats 2` prints no shadow line, the settings optimizer's cost hint
  gets none): a fragment shader's per-SIMD-group atomics are the next slice's question, not this
  one's. A frame whose scene cannot be bound in the resolve draws the stock resolve, as a compute
  trace that cannot bind it does.

### Slice 2: the AO in the resolve (reviewed; slice 3 builds on it)

- **What.** The AO's queries in the same resolve fragment at `r_rt_ao_scale` 1 (divisor 1), alone or
  with the shadows' (one resolve draws), the lightmap x AO product made in the fragment in place of
  `io->light`. A second rule beside the shadows', `rm_rtg_stage_ao` (`rm_rtgate.c`): the shadows'
  rule for the request, the device and the scale, then the AO's own conditions in this order: no AO
  denoiser (`rmb_rtao_denoises`), no RT7 accumulation of the AO, no `r_rt_ao_show`, no sun
  (`RM_RTSun_Active`: the sun's compute pass adds its term to the light the AO makes, so the product
  cannot move after it) and the shadows not on the compute path this view (`RM_RTS_Stage`, which
  `RM_RTS_View` sets before the AO's view: their compute resolve reads the AO's light texture). The
  last two are conditions the plan did not name; they are what keeps each frame the compute path's.
  `RM_RTAO_View` asks the rule, gives its answer to `rmb_rtao_set_stage`, which takes the render
  stage only with the pass open and the resolve's pipelines made, and says the path the back end
  took in one line when it changes (`ref_metal: rt ao: ...`, `rm_rtg_stage_ao_format`).
- **The fragment.** `rm_rtao_rs.metal`, a unit of its own: it takes `rm_rtshadow.metal` as
  `rm_rtshadow_rs.metal` does and `rm_rtao.metal`'s helpers without its kernels
  (`#ifndef RM_RTAO_RS_TU`, the stock unit's only change). `rm_rtao_rs_light` makes the AO's light
  as `rm_rtao_trace` writes it (its rays loop line for line, or `rm_rtao_rays` at `r_rt_ao_rays 1`
  as `rm_rtao_trace1`; the 8-bit AO; the factor; the RGBA16Unorm light texture's rounding). Its two
  callers: `rm_fragment_resolve_ao_rs`, the stock resolve with that light, drawn by the AO's new
  resolve row (`rmb_rtao_fx_resolve`) where the shadows' resolve draws none; and
  `rm_fragment_resolve_rts_ao_rs`, the shadows' render-stage resolve with that light under their
  term, drawn by the shadows' back end when the AO joins it (`rmb_rtao_rs_join`, which binds the
  AO's view, tile and material ids at buffers 12 to 15).
- **Slice 1's review, done here for both effects.** (a) The wiring lines (the scene's
  `rmb_*_set_stage` call and its `rm_rtg_stage_taken` of the answer, the back end's `rs_ready` call,
  the AO's rule inputs, the join) are pinned in `tests/check-ref-metal.sh`, each with a mutant
  refused on its own line. (b) A closed pass is its own answer (`RM_RTG_STAGE_READY_CLOSED`) and
  reason (`the pass is not open`), not the pipeline's; a host case holds it. (c) The hold counts the
  validation layer's errors.
- **Open choice.** The AO's denoiser and RT7 run on its whole image after its trace; a per-pixel
  fragment cannot run them. Smallest safe reading: the render stage takes the AO only where neither
  runs, the compute path otherwise, and the plan's later slice decides whether that is enough. As
  for the shadows, a render-stage view takes no counts and no GPU time (`r_rt_stats 2` prints no AO
  line for it).
- **Files.** `rm_rtao.metal` (a guard), `rm_rtao_rs.metal` (new), `rmb_rtao.m`, `rm_rtaoscene.c`,
  `header/rm_rtao.h`, `rmb_rtshadow.m`, `rm_rtshadowscene.c`, `header/rm_rtscene.h`,
  `header/rm_rtshadow.h`, `rmb_rt.m`, `header/rm_rt.h`, `rm_rtfx.c`, `rm_rtgate.c`,
  `header/rm_rtgate.h`, `Makefile`, `tests/metal/rm_rtstage_test.c`, `tests/metal/rm_rtgate_test.c`,
  `tests/metal/rm_rtfx_test.c`, `tests/metal/rm_rtfx_host.h`, `tests/check-ref-metal.sh`,
  `doc/040_cvarlist.md`.
- **Acceptance subset.** Criterion 1 for the AO (`rt-ao` at `r_rt_ao_scale 1`) and the two together;
  the AO's half of criterion 2 under A.
- **Hold.** As slice 1's, over `rt-ao` and a scenario with both effects; `tests/check-ref-metal.sh`'s
  line holds "shadows' and AO's stage ... 17 mutants refused, 3 fragment term pins and 17 AO line pins
  with 12 mutants refused, 11 wiring pins with 11 mutants refused".
- **Round 2.** The review's findings, each in its own commit:
  - Correctness I1 (39413716, red in 24197aa5): the fragment pins covered only the rays loop.
    `ao_lines_alike` now pins 17 more lines of `rm_rtao_rs_light` and `rm_rtao_rs_u16`, each once
    in its function on both sides: the world, depth and normal lines, the below1/above_half test and
    the `n`, `p` and `o` lines against `rm_rtao_trace`; the one ray against `rm_rtao_trace1`; the
    8-bit rounding against both kernels; the light from `mtl_rtao_factor` and each channel's
    RGBA16Unorm rounding against `rm_rtao_store`; the rounding itself against `rmb_rtao_prepare`'s
    RGBA16Unorm light texture; and `if (v.rays >= 2u)` against the back end's
    `(view.rays < 2) ? one_pipe : trace_pipe`. The review's six mutants (round8, u16, bias, rays,
    factor, below1) passed the old pins and are now refused, 12 of 12.
  - Correctness N2 and spec N1 (22f9a4fe): the eight wiring mutants replace the line their pin greps
    for, so the check now says those are presence pins only. Three pins have mutants that a wrong edit
    makes: the first line of the AO's `rm_rtg_stage_ao` call (`rmb_rtao_denoises(), acc,`, the
    denoiser's input made 0), and each back end's open test followed by its
    `RM_RTG_STAGE_READY_CLOSED` return (`rmb_rtao_set_stage`, `rmb_rts_set_stage`; CLOSED made NO).
  - Correctness N1 and spec N2 (9e64b6a7): the guard in `rmb_rtao_fx_trace` that dropped the render
    stage when `io->light != io->lightmap` is unreachable while the AO traces, so it is replaced by a
    comment with the proof (the smaller of the two fixes, with no change to the rule). The one row
    before the AO that replaces the light is RT-primary's direct light (the models run only under it).
    That row runs only under RT-primary (`rm_rtdir_on`), and RT-primary reads `r_rt_ao` as 0. A host
    case, `test_ao_light_unreplaced` in `tests/metal/rm_rtstage_test.c`, holds the second half.
  - Security N1 (70a93d67): `rmb_rtao_rs_join` takes the shadows' traced frame and returns nil, so
    the AO is not drawn, when the AO's view was traced for another frame. This is the check that
    `rmb_rt_bind_scene_fragment` makes for the standalone resolve.
  - Spec N3, a known gap and not fixed: when the shadows' view said render stage but their trace
    returns early (no output texture, a size mismatch), the AO, which took the render stage too, has
    no compute light. The frame is then lit without the AO. The same happens if the join returns nil
    with the AO's `rs_traced` set. Both are rare, no reachable path was found for the second, and a
    fallback to the AO's own resolve is left to slice 4's review of the failure paths.

### Slice 3: option E, a fragment pass at each effect's size (reviewed; slice 4 builds on it)

- **What.** Below scale 1 the resolve runs at the output size, so its pixels would be option C's
  cost; the queries go to a fragment pass of their own at the traced size (a full-screen triangle over
  a target of `mtl_rtup_size`), writing what the `_lo` kernels write, and the existing upsample
  (`rm_rts_up`, `rm_rtao_upsample`) builds the render-size outputs unchanged, which the stock resolves
  read as on the compute path.
- **The rule.** Below scale 1 the render stage is the stage's own pass at the effect size, not a
  refusal: `rm_rtg_stage` refuses for the scale only a divisor outside 1 to `MTL_RTAO_DIV_MAX` (3),
  which `mtl_rtup_div` and `rm_rtao_div` never return. `rm_rtg_stage_ao` keeps its sun and shadows
  conditions at divisor 1 alone: below it the AO's light texture is written by its upsample before the
  sun adds to it or the shadows' compute resolve reads it, as on the compute path. Its denoiser, RT7 and
  `r_rt_ao_show` keep the compute path at every divisor, as RT7 and `r_rt_shadows_show` do for the
  shadows (slice 4 decides RT7). The shadows' resolve below scale 1 is the compute path's
  (`rm_fragment_resolve_rts`, which reads the AO's light texture), so the AO's View now passes the
  rule "the shadows' compute resolve" unless the shadows are in the lighting resolve
  (`rm_rtg_stage_in_resolve`: the render stage at divisor 1, from `RM_RTS_Stage` and the new
  `RM_RTS_StageDiv`), and joins only such a resolve. The render line says where the queries ran
  (`... the queries in a fragment pass at the effect size` above divisor 1) and is said again when the
  render line's divisor goes above 1 or back (`rm_rtg_stage_key`, whose default key is the same at
  every divisor, so `r_rt_stage 0` still says nothing at start-up with `r_rt_ao_scale` at its default
  0.5). Host cases first (red: 25 of 4122 checks failed on the scaffolding, 8c1d22e1), then green;
  ten more mutants of the rule (scaleold, scalezero, sundiv, rtsdiv, passwhy, passline, inresdiv,
  inresstage, keydrop, keydiv), 27 in all, each refused on its own line.
- **The passes.** `rm_fragment_rts_lo_rs` (`rm_rtshadow_rs.metal`) returns the packed words
  `rm_rts_trace_lo` writes into an RG32Uint colour attachment over `t_out_lo`;
  `rm_fragment_rtao_lo_rs` (`rm_rtao_rs.metal`) returns the 8-bit AO `rm_rtao_trace_lo` writes into an
  R8Unorm one over `t_ao_lo`. Both textures gain render-target usage, which changes no value the compute
  path writes or reads. The back ends (`rmb_rts_trace_rs_lo`, `rmb_rtao_trace_rs_lo`) end the raster as
  the compute path does, draw the pass, then bind and dispatch the stock upsample as the compute path
  does. Each `set_stage` answers render below scale 1 only with its pass's pipeline made
  (`rmb_rts_rs_lo_ready`, `rmb_rtao_rs_lo_ready`, latched, said once on stderr) and
  `RM_RTG_STAGE_READY_PASS` otherwise, whose line reason is its own
  (`the render-stage pass at the effect size could not be made; the reason is on stderr`). Since
  [FIX364](FIX364.md) the pipelines, the latch and the text are one helper's for the four effects
  (`rmb_rt_stage_set`, `rmb_rt.m`), with one reason, and a pass that cannot be encoded leaves its frame to
  the compute dispatch. The stock units are untouched. `tests/check-ref-metal.sh` pins the fragments line by line to the `_lo` kernels
  (21 pass pins: every line with a counterpart, once in its function on both sides, and each back end's
  colour attachment's format against its texture's), each with a mutant refused by its own pin, and six
  more wiring pins (17 in all). Slice 2's fragment mutants are now made in their function alone, since
  the AO's pass holds two of their targets too.
- **Open choice, and the reading taken.** As in slices 1 and 2, a view on the render stage takes no
  counts and no GPU time: the slot's counts are zeroed for the upsample's fallbacks and not read, so
  `r_rt_stats 2` prints no line for that effect (slice 4).
- **Files.** `rm_rtshadow_rs.metal`, `rm_rtao_rs.metal`, `rmb_rtshadow.m`, `rmb_rtao.m`,
  `rm_rtshadowscene.c`, `rm_rtaoscene.c`, `header/rm_rtscene.h`, `rm_rtgate.c`, `header/rm_rtgate.h`,
  `tests/metal/rm_rtstage_test.c`, `tests/check-ref-metal.sh`, `doc/040_cvarlist.md`.
- **Acceptance subset.** Criterion 2 under E; `rt-shadows-half` and the AO at 1/2 on both paths within
  0.005 (beyond the card's scale-1 criterion, as a check that the pass feeds the same upsample).
- **Hold.** As slice 2's, with slice 2's two scale-1 pairs kept, and three pairs at E (`r_metalfx 0`,
  `r_rt_temporal 0`): `rt-shadows-half` (`r_rt_shadows_scale 0.5`), the AO at `r_rt_ao_scale 0.5`, and
  both effects at 1/2; each render-stage run's engine.log holds the fragment-pass line of each effect
  it traces and no fallback; `tests/check-ref-metal.sh`'s line holds "shadows' and AO's stage ... 27
  mutants refused, 3 fragment term pins and 17 AO line pins with 12 mutants refused, 21 pass pins with
  21 mutants refused, 17 wiring pins with 17 mutants refused".

### Slice 4: RT7, the counts and the default (this change)

- **RT7 on the render stage: the design's reading.** Section 4 of the design removes the shadows'
  history reprojection on the render stage, so there `r_rt_temporal` reads 0 for the shadows; slice 1's
  reading (the compute path whenever RT7 accumulates) is gone, and with it today's default
  `r_rt_temporal 0.9` reaches the render stage. `rm_rtg_stage` loses its RT7 input (the request, the
  device, the scale and `r_rt_shadows_show` remain); `rm_rtg_stage_hist` says whether the shadows keep
  RT7's history: only with `r_rt_temporal` above 0 and off the render stage. `RM_RTS_View` steps RT7's
  view for every effect as before (`RM_RTT_ViewFor`), asks the rule and the back end first, and then gives
  `rmb_rts_temporal` the view only where `rm_rtg_stage_hist` says so; on the render stage it gives none,
  which releases the shadows' histories, so a view that goes back to the compute path starts a fresh
  history. The back end's own check in `rmb_rts_trace` (no RT7 view on the render stage) stays. The line
  says so: `rm_rtg_stage_rt7_format` ends the render line with `; r_rt_temporal reads 0 for the shadows
  (no history on the render stage)` while `r_rt_temporal` is above 0, and `rm_rtg_stage_rt7_key` says the
  line again when that changes (512 more on the render line alone, so the default's key is the same and
  `r_rt_stage 0` still says nothing at start-up). The AO keeps slice 2's reading: the design removes the
  history reprojection for the shadows only, and the AO's denoiser runs on RT7's accumulation of its
  whole image, so with RT7 on the AO stays on the compute path (`RM_RTG_STAGE_WHY_TEMPORAL` is now the
  AO's reason alone).
- **Its tests.** Host cases first, red on the scaffolding (b1354123: 11 of 4386 checks failed, the
  stubs keeping the old reading), then green (4386 checks, 0 failed): `test_rt7` (the rule takes the
  render stage with RT7 on, the history kept only off it, the line's ending and its key) and `test_t1`.
  The old RT7 mutant (accdrop) goes with its target; five new ones, each refused on its own line:
  histdrop (the history kept on the render stage), histacc (kept without RT7), rt7note (the line's ending
  dropped), rt7key (its key dropped) and rt7keyall (the key given to every line, so the default would
  speak at start-up): 31 stage mutants in all. Two wiring pins of the scene with their mutants: the view
  given to the back end only where `rm_rtg_stage_hist` says so (rtshist) and the line's key with RT7 in it
  (rtsrt7key).
- **The counts and time of a render-stage view.** The shadows take their counts from the fragment stage
  with the compute path's own scheme, per-SIMD-group atomics (`rm_rts_rs_count`,
  `rm_rtshadow_rs_count.h`, included by both render-stage units after `rm_rtshadow.metal`): its four
  sums and four adds are `rm_rts_finish`'s and `rm_rts_lo_finish`'s with the kernels' `s.` dropped. A
  fragment's SIMD group can hold helper lanes (a quad's pixels past the target's edge, at an odd traced
  size such as 1/3's), whose device writes are dropped, so a helper lane counts 0 and the group's sums
  are added by its first lane that is not one (`simd_prefix_exclusive_sum`), not by `simd_is_first`. It
  is called where the kernel counts a pixel: in the world branch of `rm_fragment_resolve_rts_rs` and of
  `rm_fragment_resolve_rts_ao_rs` (buffer 16), and for every pixel of `rm_fragment_rts_lo_rs` (buffer 6,
  the kernel's index), before `rm_rts_up` adds its eye rays and fallbacks as on the compute path. The
  counts go into the frame's slot and are read through the same slot and frame-id path
  (`rmb_rts_slot_take`, `rmb_rts_slot_done`, `rmb_rts_read`): the in-resolve view zeroes its slot in
  `rmb_rts_trace_rs` and takes it when the resolve draws (`rmb_rts_resolve_rs`), whose handler goes on
  the command buffer that holds the resolve's draw (`rmb_frame_cmd`; round 2). So `r_rt_stats 2` prints the shadows' line for a render-stage view and the
  settings optimizer's hint gets its time where there is one.
- **The time.** Below scale 1 the pass's start (`startOfVertexSampleIndex`) and the upsample's end
  (`endOfEncoderSampleIndex`) take the slot's two samples, so the time brackets the pass and the
  upsample as the compute path's encoder brackets its trace and upsample. In the lighting resolve there
  is no time of the shadows' own: the resolve's encoder is the G-buffer back end's and draws the stock
  product (and any other effect's resolve row) too, and timestamps sample only at stage boundaries, so a
  sample cannot bracket the queries alone. The line then prints `-` for the time and the optimizer's hint
  takes none (`RM_OptCost_Add` skips a negative time); `tests/metal/rm_rtshadow_test.c` already holds the
  line at a time of -1. Slice 5's timing measures the whole frame on both paths, which is the comparison
  the card asks for.
- **Its pins.** `tests/check-ref-metal.sh` pins the fragment's sums and adds to both kernels' line for
  line (2 count pins), the helper-lane test, the lane's rank among the live lanes, the counts masked for
  a helper lane and the adding lane once in the helper, and the helper's call once in each of the three
  fragments (7 presence pins), with 10 mutants each refused on its own line (ctswap, ctprim, ctrange,
  ctlive, ctfirst, ctbefore, ctmask, ctcallrs, ctcalllo, ctcallao); and six more wiring pins of the back
  end (the counts bound for the resolve and the pass, each slot taken, the pass's first sample, the
  resolve's slot marked done by its draw's command buffer), 25 in all.
- **Open choice, and the reading taken.** The AO's render-stage views still take no counts and no time
  (`r_rt_stats 2` prints no AO line for them): the hold checks the shadows' line and its ray count, and
  the AO's counts (`rm_rtao_trace`'s, with its own slot and reader) are a follow-up of their own. The
  Spec N3 gap of slice 2 (an AO without its compute light when the shadows' trace returns early) is not
  touched here.
- **The default.** Unchanged: `r_rt_stage` stays 0, the compute path, on every device; see "Open
  decision: the default" below. The T1 line (`r_rt_stage 1: no render-stage ray tracing on this device`
  on apple7, apple8, or apple9 without `supportsRaytracingFromRender`) is held by `test_t1` for both
  effects, at every divisor and with RT7 on or off.
- **Files.** `rm_rtgate.c`, `header/rm_rtgate.h`, `rm_rtshadowscene.c`, `rmb_rtshadow.m`,
  `rm_rtshadow_rs.metal`, `rm_rtao_rs.metal`, `rm_rtshadow_rs_count.h` (new), `Makefile`,
  `tests/metal/rm_rtstage_test.c`, `tests/check-ref-metal.sh`, `doc/040_cvarlist.md`.
- **Acceptance subset.** Criterion 1 with the default settings' temporal reading (`r_rt_temporal 0.9`
  on both paths), the T1 line by its host test.
- **Hold.** Slice 3's, every pair kept, and two more on the branch: the shadows at the default
  `r_rt_temporal 0.9` (`r_metalfx 0`, `r_rt_shadows_scale 1`) on both paths, and an `r_rt_stats 2` run
  of the render stage. The render stage keeps no history for the shadows, so it is compared against the
  compute path at `r_rt_temporal 0` within 0.005, the bound of slice 1's pair: with only the shadows on
  and `r_metalfx 0`, nothing else in the frame reads `r_rt_temporal`, so the render stage at 0.9 draws
  what it draws at 0. The compute path at 0.9 is not within that bound of it in general: its history
  lags a moving dynamic light by the blend (0.9 of the last frames' visibilities), which is the history
  the design removes, so that pair is recorded as a note with no bound. The stats run requires each
  frame's shadow line, and its counts against the compute path's for the same frames: at 1/2 every
  count equal; in the lighting resolve (scale 1) the pixels equal and each of in range, traced,
  shadowed and rays within a fixed cap of 8 (no one-sided rule), for the reason in "Slice 4:
  results".
  `tests/check-ref-metal.sh`'s line holds "shadows' and AO's stage ... 31 mutants refused, 3 fragment
  term pins and 17 AO line pins with 12 mutants refused, 21 pass pins with 21 mutants refused, 5
  pixel-mapping pins with 5 mutants refused, 9 count pins with 10 mutants refused, 27 wiring pins with 27
  mutants refused".

### Slice 5: the timing, in TASK243 (#835) or beside it

- **What.** Criteria 3 to 6: for each effect alone and every effect on, in A and E, in the T2 host's
  cell (5120 x 2880 at 60 Hz), both paths' GPU time per presented frame at the 95th percentile (the
  first frames of a process excluded) and the `timedemo` rate with `r_vsync 1`, against the 16.7 ms
  frame and the 15.0 ms target, into `docs/audits/rt-performance.md` with the option and the internal,
  effect and output sizes, the compute path beside the render stage. Taken in the owner's quiet
  window by the [timing protocol](../../doc/100_renderpins.md#the-timing-protocol); no timing run is planned on this host before then.

## Slice 1: results

The hold ran on d3168db9 (the slice's head before review round 2), on main ecbb4ad0 as its base, with
no timing taken:

- **Builds and checks.** `make ref_metal` and `make` exit 0. `tests/check-ref-metal.sh` passed, its
  segment reading "shadows' stage 92 checks, 0 failed, 5 mutants refused"; `tests/check-ios.sh`,
  `tests/check-cvar-docs.sh`, `tests/check-runbook-index.sh` and `tests/check-doc-links.sh` passed.
- **The default.** All 58 records byte-identical to main's: 37 of 37 scenarios outside RT-primary
  (stock 20 of 20, the RT2 and Enhanced `rt-*` 15 of 15, Retro 2 of 2) and 21 of 21 RT-primary
  records. `r_rt_stage` 0 changes no frame.
- **The two paths.** `rt-shadows` and `rt-shadows-entities` at configuration C (`r_metalfx 0`,
  `r_rt_shadows_scale 1`, `r_rt_temporal 0`): the render stage against the compute dispatch,
  `frames=23 failed=0 worst=8e-06` for each, against the 0.005 threshold. Each `r_rt_stage 0` record
  was byte-identical to the branch's default record of its scenario.
- **The validation layer.** Each scenario's render stage recorded again under `MTL_DEBUG_LAYER=1`:
  the layer was on (its engine.log says "Metal API Validation Enabled"), the record completed with no
  validation error, and it compared at `worst=8e-06` again.

Review round 2 found that on d3168db9 the render-stage line came from the rule, not the back end, so
that run's render-stage line alone did not prove the fragment path ran (a refused pipeline would have
compared compute against compute). Its nonzero worst difference fits the render stage having run,
since the compute path's records repeat byte for byte. Round 2 makes the line say what the back end
took, pins the fragment's term to `rm_rts_finish`'s and adds the mutants above. The hold is re-run on
round 2's head, and that run also requires the render stage's engine.log to hold no
`no render-stage resolve` line and no fallback reason; it covers the new commits.

## Slice 2: results

The hold ran on 172271b9 (the slice's head), on main 123e5944 as its base, with no timing taken. An
earlier run of the same hold on b671e405 gave the same numbers:

- **Builds and checks.** `make ref_metal` and `make` exit 0, with 0 build warnings.
  `tests/check-ref-metal.sh` passed (13162 checks, 0 failed), its segment 10.15 reading "shadows' and
  AO's stage 1323 checks, 0 failed, 17 mutants refused, 3 fragment term pins and 17 AO line pins with
  12 mutants refused, 11 wiring pins with 11 mutants refused"; `tests/check-ios.sh`,
  `tests/check-cvar-docs.sh`, `tests/check-runbook-index.sh` and `tests/check-doc-links.sh` passed.
- **The default.** All 58 records byte-identical to main's: 37 of 37 scenarios outside RT-primary
  (stock 20 of 20, the RT2 and Enhanced `rt-*` 15 of 15, Retro 2 of 2) and 21 of 21 RT-primary
  records.
- **The two paths.** `rt-ao` (`r_metalfx 0`, `r_rt_ao_scale 1`, `r_rt_temporal 0`, so no AO
  denoiser): the run took the render stage (`ao`), and against the compute dispatch it compared at
  `frames=23 failed=0 worst=1e-06 worst_bad=1e-05 threshold=0.005 bad_threshold=0.005`. The scenario
  with both effects (`r_rt_shadows_scale 1` too): the run took the render stage (`ao shadows`),
  `frames=23 failed=0 worst=9e-06 worst_bad=1e-05 threshold=0.005 bad_threshold=0.005`. The compute
  runs' logs hold no render-stage line and one gate line, and each render-stage run holds neither a
  fallback reason nor a `no render-stage resolve` line.
- **The validation layer.** The render stage recorded again under `MTL_DEBUG_LAYER=1`: 0 validation
  errors in the log for each of the two scenarios, and each compared against compute at the same
  numbers as above (`worst=1e-06` for the AO, `worst=9e-06` for the AO with the shadows).
- **The copy's compute run.** It differs from the default `rt-ao` record. That is expected: the copy
  sets `r_rt_ao_scale 1` and `r_metalfx 0`, which the default record does not.

## Slice 3: results

The hold ran on d57bf960 (the slice's head), on main 4fd86ffe as its base, with no timing taken:

- **Builds and checks.** `make ref_metal` exit 0 with 0 build warnings; `make` exit 0.
  `tests/check-ref-metal.sh` passed (13162 checks, 0 failed), its segment 10.15 reading "shadows' and
  AO's stage 4138 checks, 0 failed, 27 mutants refused, 3 fragment term pins and 17 AO line pins with
  12 mutants refused, 21 pass pins with 21 mutants refused, 17 wiring pins with 17 mutants refused";
  `tests/check-ios.sh`, `tests/check-cvar-docs.sh`, `tests/check-runbook-index.sh` and
  `tests/check-doc-links.sh` passed.
- **The pins.** 37 of 37 scenarios outside RT-primary (stock 20 of 20, the RT2 and Enhanced `rt-*`
  15 of 15, Retro 2 of 2) and 21 of 21 RT-primary records are byte-identical to main's.
- **The stage pairs.** Five scenarios, each with the render stage taken and each within the 0.005
  threshold against the compute dispatch, 23 frames and 0 failed in each. At scale 1: the AO, worst
  1e-06; the AO with the shadows, worst 9e-06. At 1/2 (option E): the shadows, the AO and both,
  each worst exactly 0. The compute runs' logs hold no render-stage line.
- **The validation layer.** The render stage recorded again under `MTL_DEBUG_LAYER=1`: 0 validation
  errors in all five, each compared against compute at the same numbers.

Review round 2 changes only the check (a pin on each render-stage fragment's pixel mapping, with five
half-pixel mutants refused, and a plain variable in `lo_alike`), the rule's reason text (the scale
reason names its range from `MTL_RTAO_DIV_MAX`, with a host case) and the docs (`r_rt_stage`'s
entry on `r_rt_stats`, this section). No frame changes, so the hold's numbers stand. The check passed
again on the round's head, its segment 10.15 reading 4142 checks and "5 pixel-mapping pins with 5
mutants refused".

## Slice 4: results

The hold's last run is on c85ba250 (the slice's head after review round 2), with no timing taken, and
passed with 0 failed:

- **The pins.** 37 of 37 scenarios outside RT-primary and 21 of 21 RT-primary records byte-identical to
  main's.
- **Slice 3's five pairs.** All five (the AO, the AO with the shadows, and at 1/2 the shadows, the AO
  and both) within 0.005 of the compute path, with 0 validation errors.
- **RT7.** The render stage at `r_rt_temporal` 0.9 against the compute path at 0: worst 8e-06. The
  noted pair, against the compute path at 0.9 (no bound): worst 1.4e-05.
- **The counts at scale 1.** 329 frames in common, 143 with a count that differs, the largest
  difference 5, 0 past the bound the round-1 hold set (0.01 % of the frame's pixels, which round 3
  replaced by the cap below).
- **The counts at 1/2.** 329 frames in common, every count equal.
- **Validation.** 0 validation errors.

The first run, on 6055fe6a (the head before review round 2), failed three of its own checks:

- **RT7's pair found no frames.** Both compares read the candidate by `--run 2`, which names this
  checkout's id for the scenario file as it stood at compare time (the compute run at
  `r_rt_temporal 0`), not the render run's record. The hold script names the render run's record by
  `--cand-id` now; no committed file changes.
- **The counts at scale 1 differ by a few pixels.** 143 of 329 frames hold a count that differs from
  the compute path's, the first frame 103 (compute `307200 106765 94707 0 94707`, render
  `307200 106765 94705 0 94705`). Across the 143 frames the differences go both ways (read from the d hold's two engine logs, not from the hold's own output: render above the
  compute path in range in 48 frames and below it in 42, by up to 5; compute minus render, frames per
  value: -2 in 8, -1 in 40, 0 in 239, +1 in 32, +2 in 6, +3 in 2, +4 in 1, +5 in 1), and often in one count alone:
  at most 5 in range, 4 traced, 3 shadowed and 4 rays in a frame, never in the pixels. A missed group
  add lowers each count by that group's own sum (the one lane that adds a SIMD group's sums adds each of
  the four, and each is its own `simd_sum`), and any of the sums can be 0: a group with no shadowed
  pixel lowers no shadowed count. A discarded fragment lowers only that pixel's counts. Neither explains render counts above the compute
  path's, or one count moving alone, which leave a per-pixel difference: a pixel whose in-range, traced or shadowed outcome
  differs between the fragment's `rm_rts_shade` and the kernel's, both from the same G-buffer texels
  and the same pinned source. At 1/2 the fragment pass's and the kernel's copies agree in every count
  of every frame. Which value differs (the reconstructed position, a light's add at its threshold, or
  the surface the primary ray meets) is not decided from the code: the Metal source is the same text,
  and the AIR of the position's arithmetic is the same in the resolve's unit and in
  `rm_rtshadow_temporal.metal`'s, so the difference is made below the AIR, by the GPU compiler's code
  for each function. Naming the value needs a scratch per-pixel dump on a render-stage device, not committed.
  So the hold's scale-1 requirement is a fixed cap: the pixels equal and each count's difference at
  most 8 per frame at scale 1 (the hold's frame is 640 x 480; the cap does not scale with the frame, so
  a larger frame does not loosen it; the largest seen is 5). There is no one-sided rule: no lower-only
  limit sits above the noise and still catches a small lost group (a pixel leaving the range lowers only
  the counts that pixel held). At scale 1 the count check is a smoke check. Per-pixel float noise moves
  in range by up to 5 either way, so a lost add of 8 or fewer in a count is not detected there; the cap
  catches a systematic loss, or a lost group whose sum in any count is above 8. The 1/2 pass keeps
  exact equality of every count, and it counts through the same `rm_rts_rs_count` (the pass at the
  effect size calls it for every pixel, the resolve for every world pixel), so its equality of every
  count in 329 frames is the check that would catch a lost add in that shared counting code.
- **Round 2.** The review's two notes and the hold's failures, each in its own commit: the resolve's
  slot is marked done by the handler of the command buffer that holds its draw (`rmb_frame_cmd`, new in
  `rmb_encode.m`), with the wiring pin rtsrsdone and its mutant (Correctness N1, 169b3e82); the lane's
  rank and the helper-lane mask of `rm_rts_rs_count` pinned, with the mutants ctbefore and ctmask
  (Spec N2, 3d9d733a); and this section with the bound above. The hold is re-run on round 2's head.
- **Round 3.** The round 2 reviews were clean, with notes, each in its own commit: a negative wiring pin
  that `rmb_rts_trace_rs` calls `rmb_rts_slot_done(` 0 times (rtstracenone) and a pin on the resolve's
  `rmb_frame_cmd()` line (rtsrcmd), with a mutant each (27 wiring pins); the fixed cap above in place of
  the 0.01 % bound; and the lost-add wording. Round 4 drops the one-sided rule the round added (it
  cannot fire where a lost group held no shadowed pixel) and corrects the lost-add wording to the
  trace above. The cap applied to the hold's stats of c85ba250 (329 frames, scale 1): 0 frames with a
  pixel or a count past 8, the largest difference 5 (read from the engine logs). Frame 346, with
  every count lower by 1, is an example of that noise. The 1/2 pass: 0 frames that differ.

## Open decision: the default

The owner's call, filed as INFORM16 (#856). Slice 4 keeps the default.

- **The question.** Should `r_rt_stage` default to the gate's path on apple9 with
  `supportsRaytracingFromRender` (M3 and later), so the dlight shadows' and the AO's queries run on the
  render stage by default, or stay at 0 (the compute path on every device)?
- **The options.**
  1. Stay on the compute path (`r_rt_stage 0` on every device). Every pin stays byte-identical, and the
     render stage stays a development cvar.
  2. Default to the render stage on apple9 (`r_rt_stage` defaulting to 1 where the gate says
     `RM_RTG_RENDER`). This host's default frames change within 0.005, not byte for byte (slices 1 to 3
     measured 0 to 9e-06 against the compute path at `r_rt_temporal 0`). With slice 4's reading the
     shadows also lose RT7's history at the default `r_rt_temporal 0.9`, which changes their look while
     a dynamic light moves. Every apple9 pin would need new records, and T1 hosts (apple7, apple8) stay
     on the compute path.
  3. Default to the render stage on apple9 only for the cases slice 5 measures as faster, effect by
     effect or option by option.
- **The default kept.** Option 1: stay on the compute path until slice 5's timing says otherwise.
- **The reason.** The render stage's only purpose is speed (design section 4, RT9), and no timing has
  been taken on either path yet: slice 5 measures both paths' GPU time per presented frame in the T2
  host's cell, in the owner's quiet window. The project keeps the look and the pins unchanged unless
  there is a reason, and a change of every apple9 default frame, small as it is, needs that
  measurement first. Option 1 is reversible at any time by setting `r_rt_stage 1`, and changing the
  default later is one line in `rm_rtshadowscene.c` and `rm_rtaoscene.c` plus new pins.
- **Reversibility.** Fully reversible: no format, protocol or API changes either way.
