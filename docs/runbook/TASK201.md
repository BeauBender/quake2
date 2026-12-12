# The Retro pass under the plan's cost (TASK201)

Card #609, the cost half of TASK197 (#557). Plan anchor: `docs/plans/presentation-modes.md`, section 5.3 (an
estimate of under 0.5 ms at 5120 x 2880). TASK184 measured the pass at 0.5 to 0.8 ms at 1080p, 1.4 to 2.1 ms at
5K and 3.9 to 4.6 ms at 5K with `r_retro_filter 1`. Base: `origin/main` at `0736745d`.

## The trace

Traced in the source of `0736745d`, before any change:

- Two call sites run the pass, never both in one frame:
  - `rmb_gbuf.m`, the view's end: `if (retro_on && rmb_retro_pass_view(t_rcolor, (int)src->x, (int)src->y,
    (int)src->w, (int)src->h, retro_filter, retro_curve))`. This runs on the view's render-size target, when the
    view is scaled, before the stretch to the output.
  - `rm_main.c`, `R_RetroFinish` (called from `RI_RenderFrame` under `RM_PRES_RETRO`): `rmb_retro_pass((int)vp.x,
    (int)vp.y, (int)vp.w, (int)vp.h, r_retro_filter->value != 0, ...)`. It returns at once when
    `rmb_gbuf_retro_done()` says the view's end ran the pass. So it runs on the frame's colour target when the
    view is not scaled: a target of 480 lines or fewer, or the forward path.
- `rmb_encode.m`: both call `rmb_retro_pass_on`, which ends in `return rmb_post_pass(tgt, scratch, rmb_retro_pipe,
  x, y, w, h, p, sizeof(p));`. In `rmb_post_pass` the open pass ends (`rmb_end_encoder`). A blit encoder runs
  `[blit copyFromTexture:tgt ... toTexture:*scratch ...]` over the rectangle. Then a render pass on `tgt`
  (load, store) draws one triangle of `rm_fragment_retro` with the scratch copy as its texture.
- `rm_shaders.metal`: `rm_fragment_retro` calls `rm_retro_quant` once for its own pixel. With `p[4]` (the filter)
  set, it calls it three more times, for the right, lower and diagonal neighbours. So the filter quantizes four
  pixels (12 channels) for each pixel it writes.
- Since TASK185, Retro draws the 3D view at 480 lines (`RM_GB_Begin`, `mtl_retro_view_scale`). At 1920 x 1080 and
  at 5120 x 2880 the pass therefore runs at the view's end on an 853 x 480 target; each run's report line says
  `3D layer drawn at 853x480`. TASK184's numbers were taken before TASK185, over the whole 14.7-megapixel target.
  At the pins' 640 x 480 the view is not scaled, so the pass runs in `R_RetroFinish` on the frame target.

### What each GPU step costs

- `MTL_GPU_TIME` gives the frame's command buffer only. Under Retro the 3D view is drawn at 480 lines, so the
  frame's time against `world`'s no longer isolates the pass. At 5K, `retro`'s frame is cheaper than `world`'s.
- So this card adds a measuring aid, `MTL_RETRO_TIME` (`doc/040_cvarlist.md`). It prints one
  `ref_metal: retro_ms` line for each pass, from timestamps sampled at the encoders' stage boundaries
  (`MTLCounterSamplingPointAtStageBoundary`). Before the change, the span runs from the start of the copy's blit
  encoder to the end of the render pass's fragment stage. After it, the span runs from the start of the first
  render pass's vertex stage to the end of the last one's fragment stage.
- A span can overlap the end of the work before it. A render pass's vertex stage can start while the previous
  pass's fragments still run. The frame's time is the bottom line; the span is a bound on the pass.
- No GPU capture was taken.

## The change

- **The copy.** Removed for both paths.
  - Filter off, on an Apple GPU: one render pass on the target (load, store). `rm_fragment_retro_fetch` reads its
    own pixel through framebuffer fetch (`[[color(0)]]`). No blit, no scratch texture. This works because the
    output of a pixel depends on that pixel alone.
  - Filter on: two render passes, with no blit. `rm_fragment_retro_quant` reads the target and writes each pixel's
    quantized bytes (as `k / 255`) and its alpha into the scratch target. The scratch is loaded as don't-care,
    since nothing outside the rectangle is read. `rm_fragment_retro_box` then reads the four bytes from there into
    the target.
  - The same two passes, with the box off, also serve a device without framebuffer fetch: one outside the Apple
    GPU families, and the iOS simulator. The fetch pipeline is not tried there (`rmb_retro_pipe(RMB_RETRO_FETCH)`
    returns nil). A fetch pipeline that fails to build takes them too, with one line on stderr since
    [FIX362](FIX362.md).
- **The filter.** Each pixel is quantized once, in the first pass. The box reads quantized bytes, so the filter
  makes 3 channel quantizes a pixel, not 12.
- **Why not a tile or memoryless scheme.** The box needs the right and lower neighbours. At a tile's right and
  bottom edge those lie in the next tile, which a tile function cannot read. A memoryless scratch does not outlive
  its pass, and the box pass must read it. A compute pass writing the target in place would race its neighbours'
  reads.
- **Shared math.** `mtl_retro_byte` in `common/mtl_retro_math.h` reads a stored byte back (the nearest of
  `v * 255`, clamped). `tests/metal/rm_rtgate_test.c` has a new test, `test_retro_two_pass`. Every byte survives the
  scratch round trip, and the two passes give TASK184's one-pass bytes over a 29 x 17 rectangle of a test image
  (both 5 and 6 bits, edges clamped). It failed first because `mtl_retro_byte` did not exist.
- The tone map (TASK196) keeps `rmb_post_pass` and its copy, unchanged.

## Pins

All recorded seeded (`PINS_SEED=1`) on Metal at 640 x 480, `demo1.dm2`, 23 frames each. The base build is this
branch's first commit, a test-only commit whose `src/` equals `origin/main` at `0736745d`. The branch build is
`deebd5b8`. Both went into scratch stores in a local folder outside every repository. Compared by the hash of the
frames' hashes (SHA-256, first 12 digits).

| Scenario | Base | Branch | Result |
| --- | --- | --- | --- |
| `retro` | `0534a957ccbe` (2 runs) | `0534a957ccbe` | identical, 23 of 23 frames |
| `retro-filter` | `ffbd65e5764c` (2 runs) | `ffbd65e5764c` | identical, 23 of 23 frames |

- The base was recorded twice; both runs gave the same hash. FIX155 had already fixed the frame 12 flip.
- To prove the fallback path, a local build forced the two passes with the filter off (the fetch pipeline not
  tried; not committed). It also gave `retro` `0534a957ccbe`.

Stock scenarios: the 42 committed scenarios that play `demo1.dm2` at `r_presentation 0`, which is every one but
`cinematic`, `rt-sun`, `rt-sun-half`, the Retro two and the RT-primary ones.

- 41 are identical, base against branch: 943 frames.
- `iq-b` (`r_metalfx 3`, MetalFX's denoised scaler) differs: 19 of 23 frames. The branch alone recorded it three
  times and got three hashes (`cbbd484f35e8`, `c7518edebb75`, `04d349805a38`). So it changes from run to run on
  one build, and no Retro code runs under stock.
- The base also varies (rework round 1). Seeded `iq-b` on the base, three runs, gave three hashes: `bcae92a13f47`,
  `4ed8fa930b44` and `0d5e0bc5433e`. The base build was `git archive` of `0736745d` (`origin/main`, whose `src/`
  is the branch's first commit's), built outside the repository and recorded at 640 x 480 as above.

| Scenarios | Result |
| --- | --- |
| `dlights`, `dlights-lmcubic`, `hdr`, `hdr-metalfx2`, `hud2d`, `hud2d-sharp`, `hud2d-scale8`, `models`, `particles`, `particles-cap` | identical |
| `iq-a`, `iq-a-half`, `iq-c`, `iq-e`, `iq-h`, `iq-mask-depth`, `iq-mask-mat`, `iq-mask-region`, `iq-ref` | identical |
| `rt-all-e`, `rt-all-h`, `rt-all-metalfx2`, `rt-ao`, `rt-ao-entities`, `rt-shadows`, `rt-shadows-entities`, `rt-shadows-half` | identical |
| `rt-water`, `rt-water-entities`, `rt-water-entities-half`, `rt-water-half`, `rt-water-ss-third`, `skywater` | identical |
| `world`, `world-fullbright`, `world-lmcubic`, `world-metalfx-interp`, `world-metalfx1`, `world-metalfx2`, `world-metalfx3`, `world-scale8` | identical |
| `iq-b` | differs between runs of one build (above) |

No pin was looked at and no stored reference was replaced.

## Cost

Decision 0014: these timings are information only, not an acceptance target. The host was shared, the screen state
was not controlled, and the one-minute load was 2.5 to 7.8. **The authoritative numbers belong to the owner's
quiet window (#835).**

- Method, as TASK184's: `MTL_GPU_TIME=1` and `MTL_RETRO_TIME=1`, one `pins.sh record` a run, no trace, into a
  scratch store.
- Each figure is the median over the run: the frame figure over 707 `gpu_ms ... frame` lines, the pass figure over
  689 `retro_ms` lines.
- 5K is 2560 x 1440 with `PINS_HIDPI=1`, captured every 300 frames to keep the disk use small. 1080p and 640 x 480
  were captured every 30 frames.
- One warm-up record before each size.
- The load is `uptime`'s one-minute figure at the start of each record.

### Before (`b21a29f0`, the aid on the base code)

| Output (pass size) | Run | `world` frame | `retro` frame | `retro` pass | `retro-filter` frame | `retro-filter` pass | Load |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 1920 x 1080 (853 x 480) | 1 | 0.171 | 0.271 | 0.078 | 0.360 | 0.166 | 3.00, 2.69, 2.87 |
| 1920 x 1080 (853 x 480) | 2 | 0.171 | 0.272 | 0.078 | 0.360 | 0.166 | 3.04, 3.10, 3.02 |
| 5120 x 2880 (853 x 480) | 1 | 0.880 | 0.817 | 0.079 | 0.905 | 0.167 | 7.49, 7.45, 7.84 |
| 5120 x 2880 (853 x 480) | 2 | 0.880 | 0.817 | 0.079 | 0.905 | 0.167 | 6.80, 6.74, 6.55 |
| 640 x 480 (640 x 480, the frame target) | 1 | | 0.163 | 0.060 | 0.230 | 0.127 | 6.94, 6.86 |
| 640 x 480 (640 x 480, the frame target) | 2 | | 0.162 | 0.060 | 0.230 | 0.127 | 7.18, 6.76 |

A further 5K run had the same medians (`retro` pass 0.079 ms, `retro-filter` pass 0.167 ms), but its load was not
recorded.

### After (`deebd5b8`)

| Output (pass size) | Run | `world` frame | `retro` frame | `retro` pass | `retro-filter` frame | `retro-filter` pass | Load |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 1920 x 1080 (853 x 480) | 1 | 0.171 | 0.240 | 0.096 | 0.267 | 0.122 | 2.78, 2.73, 2.59 |
| 1920 x 1080 (853 x 480) | 2 | 0.171 | 0.242 | 0.096 | 0.268 | 0.122 | 2.55, 3.32, 3.29 |
| 5120 x 2880 (853 x 480) | 1 | 0.880 | 0.789 | 0.096 | 0.815 | 0.123 | 3.48, 3.78, 3.63 |
| 5120 x 2880 (853 x 480) | 2 | 0.883 | 0.788 | 0.096 | 0.816 | 0.123 | 3.70, 4.12, 4.19 |
| 640 x 480 (640 x 480, the frame target) | 1 | 0.083 | 0.142 | 0.075 | 0.163 | 0.096 | 4.65, 4.61, 4.40 |
| 640 x 480 (640 x 480, the frame target) | 2 | 0.083 | 0.141 | 0.075 | 0.164 | 0.096 | 4.13, 4.11, 3.86 |

All times are in ms. The load column gives the load at each scenario's record, in the table's order.

### Reading

- **The frame.** The Retro frame is cheaper at every size.
  - Without the filter, by about 0.03 ms at 1080p and at 5K, and 0.02 ms at 640 x 480.
  - With the filter, by about 0.09 ms at 1080p and at 5K, and 0.07 ms at 640 x 480.
- **The pass's span.** With the filter it drops by about a quarter (0.166 to 0.122 ms at 853 x 480).
  - Without the filter it grows (0.078 to 0.096 ms), while the frame shrinks.
  - The single fetch pass starts its vertex stage as soon as the view's pass ends, so its span takes in the
    target's tile loads. Before the change, the blit's start was the first sample.
  - The frame times are the measure of the saving; the spans bound the pass.
- **The card's first box.** Without the filter, the pass at 5120 x 2880 now runs on the 853 x 480 view. Its span
  is 0.096 ms (0.079 ms before), under 0.5 ms either way.
  - That was already true on `main`, because of TASK185's 480-line view.
  - TASK184's 1.4 to 2.1 ms were for a pass over the whole 14.7-megapixel target, which no longer runs at that
    size.
  - The full-target pass runs only at a target of 480 lines or fewer, or on the forward path.
- **The floor without the filter** is one load and one store of the rectangle through tile memory: one read and
  one write of 4 bytes a pixel. It cannot go lower while the pass is a separate render pass after the view's. The
  only way below it is to fold the quantize into the view's last pass (its resolve or the stretch's fragment),
  which this card does not do.

## What is left

- The owner's quiet-window run (#835) of the tables above. Use the same commands, with `MTL_RETRO_TIME=1` for the
  pass's span.
- `scripts/test.sh` (the card's third box) runs on the commit that is merged, in the merge queue. The lane ran the
  checks below.

## Checks

`make test`, the host test `tests/metal/rm_rtgate_test.c` (through `tests/check-ref-metal.sh`), and
`scripts/gate-checks.sh` with `tests/check-ref-metal.sh`, `tests/check-doc-links.sh`,
`tests/check-runbook-headings.sh`, `tests/check-runbook-index.sh` and `tests/check-cvar-docs.sh`, all with
`BENCH_LOCK=0`.

## Rework round 1

- **The round-trip test.** `test_retro_two_pass` passed only the exact float `k / 255`, so truncating in
  `mtl_retro_byte` (`s * 255.0f` without the `+ 0.5f`) still passed. A GPU's unorm8 read is not promised to give
  that float. The loop now also passes `nextafterf` of it down and up, and it minus and plus `0.4 / 255` (the
  last two for `k > 0` and `k < 255`); each must give `k`. In a scratch copy, the truncating mutant fails:
  `FAIL ...rm_rtgate_test.c:870: bytes`, `1315 checks, 1 failed`. The committed code passes, `1315 checks, 0 failed`.
- **`MTL_RETRO_TIME`.** `rmb_retro_ticks_ms` starts `cpu` and `gpu` at 0. If `rmb_device` is nil by the time the
  handler runs, both stay 0 and it returns a negative value, and no `retro_ms` line prints for that pass.
- **The shared `retro_src` slot.** The two-pass path reuses the slot only if its usage holds RenderTarget and
  ShaderRead as well as the size and format; otherwise it makes the texture again. The tone map makes it with
  ShaderRead only, so this was unreachable, and is now safe.
- **Pins.** No new `retro` or `retro-filter` run is needed. The test change is host-only, the timing change
  prints nothing a frame shows, and the slot's reuse test changes no drawn pixel (the usage test is false only
  when the tone map's texture is reused, which no scenario does).

## After the merge with `main` (2026-12-12)

The branch was merged with `main` at afeaa055a without a conflict. `main` had gained the MD5 models, the
render-stage passes and the presentations' HDR path since the runs above, so the pins were taken again:
afeaa055a against the merged tree (a51cd9a70), `demo1.dm2`, `PINS_SEED=1`, 23 frames a record, on the same host.
Every pair of records is byte-identical:

| Scenario | 640 x 480 (the frame target) | 1280 x 960 (the view is scaled) |
| --- | --- | --- |
| `retro` | 23 of 23 | 23 of 23 |
| `retro-filter` | 23 of 23 | 23 of 23 |
| `world` | 23 of 23 | 23 of 23 |
| `hdr` | 23 of 23 | 23 of 23 |

`tests/check-ref-metal.sh` passes on the merged tree. No time was taken: the screen was locked.
