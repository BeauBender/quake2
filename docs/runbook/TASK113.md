The denoiser selection for the ray-traced effects in `ref_metal` (TASK113)
<!-- index: `r_rt_denoiser` (off, bilateral, MetalFX): an overlay on `r_rt_temporal` and `r_metalfx` that writes no cvar, the fallback line, the `metal_stats` denoiser line, host-tested with four mutants; the four effect scenarios at each value on the M6 with the validation layer; the M1 and timing rows left to a child card -->

`r_rt_denoiser` chooses what cleans the ray-traced effects: nothing, RT7's accumulation with the
5 x 5 bilateral denoiser, or the MetalFX denoised scaler
([design](../plans/metal-raytracing-design.md), section 2). This slice is the code and the
M6 rows. The M1-family row and the quiet-window GPU-time row of the card's acceptance are not
done here and stay unchecked: a child card holds them.

## What it does

- `r_rt_denoiser` is archived, `1` by default. It is read as the video menu reads it: below `1`
  off, from `1` bilateral, from `2` MetalFX, a value that is not finite `0`
  (`rm_dn_of`, `rm_metalfx.c`). Until TASK260 this was a claim with two copies behind it, and they
  disagreed on `+inf` (the menu read MetalFX, the renderer off); both now call the one reader,
  `common/rm_dn_reader.h` (`docs/runbook/TASK260.md`). It is read through `RM_Effect`, so the A/B harness's B side
  carries it, and it is classified a setting in `rm_rtgate.c` (it traces no ray).
- **Value 2 overlays and writes nothing** (plan call P2). `RM_Effect` (`rm_main.c`) reads
  `r_metalfx` as `3` while an effect is wanted and no development view is on, and
  `r_rt_temporal` as `0`. No cvar is written, so leaving 2 restores both values by itself, with
  nothing to remember. The alternative, writing `r_metalfx` and putting it back, needs a saved
  copy that a `vid_restart`, a config write or a user edit in between would corrupt. The overlay
  needs no state, and the A/B and presentation layers already work the same way
  (`rm_dn_metalfx`, `rm_dn_temporal`).
- **Value 0** reads `r_rt_temporal` as `0`: no history is made, written or read and no bilateral
  pass runs, so each effect's raw traced term is drawn (RT7's own off state).
- **Value 1** reads `r_rt_temporal` as it is: the code path of before. The effect pins did not
  change (below).
- **Without the denoised scaler** (`r_metalfx_modes` bit 8 clear) 2 reads as 1 and one line says
  so: `ref_metal: r_rt_denoiser 2 (MetalFX) is not supported on this device, it reads 1
  (bilateral)`, once for each change of the value. The M6 has the scaler, so this path is held
  by the unit test only (`rm_dn_run`, `rm_dn_fallback_format`).
- **`metal_stats`**: while an effect is wanted, a line names the denoiser that ran, at the
  scaler's cadence (every 60th view and on a change, every view at `metal_stats 2`):
  `ref_metal: metal_stats: denoiser bilateral (r_rt_denoiser 1)`.

## What slice 1 did not do

Slice 1 left the denoised scaler object unbuilt: `r_metalfx 3` ran as the temporal scaler and
`r_rt_denoiser 2` differed from 1 by the accumulation being off. Slice 2 (below) builds it.

## Tests

`tests/metal/rm_fx_test.c` (`test_denoiser`): the reading at the edges and for values that are
not finite, the fallback by `has`, the two overlays, the names and both report lines with their
buffer limits. `tests/check-ref-metal.sh` builds the test against four scratch mutants of
`rm_metalfx.c`, each of which it must fail: the finite test dropped (a NaN reads MetalFX), the
fallback never taken, the accumulation left on under MetalFX, the scaler read as 3 with no
effect wanted (7 of 7 MetalFX mutants refused with the three older ones).
`tests/metal/rm_rttab_test.c` stubs `RM_FX_Denoiser` as bilateral, so the real text of
`RM_Effect` it copies reads as before and its three mutants still hold.

## Real data on the M6

The four effect scenarios are `rt-shadows`, `rt-ao`, `rt-sun` and `rt-water`
(`scripts/pins/scenarios/`). Each run was a scratch copy of the scenario with `r_rt_temporal`
at the default 0.9 (the committed scenarios set 0, where no denoiser has anything to do), `set
r_rt_denoiser N` and `set metal_stats 2`, recorded with `scripts/pins.sh record metal`,
`PINS_SEED=1`, `MTL_DEBUG_LAYER=1`, `BENCH_LOCK=0`, one engine at a time, into a scratch pin
store. A run is clean when its `engine.log` holds `Metal API Validation Enabled` and no other
validation line, and `teardown: 0 live objects`.

| Scenario | Value | Frames | Validation | Stats line (first) |
|---|---|---|---|---|
| `rt-shadows` | 0 | 23 of 23 | clean | `denoiser off (r_rt_denoiser 0)` |
| `rt-shadows` | 1 | 23 of 23 | clean | `denoiser bilateral (r_rt_denoiser 1)` |
| `rt-shadows` | 2 | 23 of 23 | clean | `denoiser MetalFX (r_rt_denoiser 2), ... the scaler runs as temporal` |
| `rt-ao` | 0 | 23 of 23 | clean | `denoiser off (r_rt_denoiser 0)` |
| `rt-ao` | 1 | 23 of 23 | clean | `denoiser bilateral (r_rt_denoiser 1)` |
| `rt-ao` | 2 | 23 of 23 | clean | `denoiser MetalFX (r_rt_denoiser 2), ... the scaler runs as temporal` |
| `rt-sun` | 0 | 23 of 23 | clean | `denoiser off (r_rt_denoiser 0)` |
| `rt-sun` | 1 | 23 of 23 | clean | `denoiser bilateral (r_rt_denoiser 1)` |
| `rt-sun` | 2 | 23 of 23 | clean | `denoiser MetalFX (r_rt_denoiser 2), ... the scaler runs as temporal` |
| `rt-water` | 0 | 23 of 23 | clean | `denoiser off (r_rt_denoiser 0)` |
| `rt-water` | 1 | 23 of 23 | clean | `denoiser bilateral (r_rt_denoiser 1)` |
| `rt-water` | 2 | 23 of 23 | clean | `denoiser MetalFX (r_rt_denoiser 2), ... the scaler runs as temporal` |

Each run printed one stats line per view (688 or 689 of them). At values 0 and 2 the teardown counts
2 to 5 fewer ray-tracing objects than at 1 (`rt` 78, 78, 73 and 87 against 83, 82, 77 and 89:
the accumulation's histories and pipelines are not made), and at 2 the `metalfx` count is 2/2
(the scaler and its output), at 0 and 1 it is 0/0.

**Value 1 against the base** (the engine of `0b6da8183`, built from a `git archive` copy and run
as `PINS_BIN`, the same scratch scenarios, `r_rt_temporal` 0.9, so the accumulation runs):
`rt-shadows`, `rt-ao`, `rt-sun` and `rt-water` each 23 of 23 frames byte-identical.

## Left to a child card

- The M1-family row: the four scenarios at each value with the validation layer, and the stats
  line, on an M1-family Mac. Not done.
- The GPU time of each value on each host in a quiet window. Not done: nothing was timed here.

## The pins at the default

`r_rt_denoiser 1` is the default, and every committed scenario but `cinematic` (it needs a
`.cin`) was recorded with the base engine and with this branch, `PINS_SEED=1`,
`MTL_DEBUG_LAYER=1`, `BENCH_LOCK=0`, one engine at a time, and each frame compared with `cmp`:
53 of 53 scenarios, 23 of 23 frames each, byte-identical (`rtprimary-bounce` differed once in a
first pass that picked its pin directories wrongly; recorded again, base against base and base
against the branch were each 23 of 23).


## Slice 2: `MTLFXTemporalDenoisedScaler`

`r_rt_denoiser 2` and `r_metalfx 3` now run the denoised scaler while a ray-traced effect is
wanted ([design](../plans/metal-raytracing-design.md), section 2, option B). It replaces RT7's
accumulation, the bilateral pass and the upscale, as the card says.

### The mode choice

- `rm_fx_view_mode(asked_v, has, rt_effect)` (`rm_metalfx.c`) takes whether an effect is wanted.
  With none, 3 runs as 2 (as before) and the line `runs without a ray-traced effect as 2
  (temporal)` is printed; with one, the view runs 3 and that line is not printed (the scene
  prints it only when the mode run differs from the supported one).
- The scene (`rm_fxscene.c`) counts an effect wanted as `rm_rtfx_wanted()` with no development
  view (`RM_FX_EffectOn`, the same test as `RM_Effect`'s overlay of `r_rt_denoiser 2`), and reads
  the mode again when that changes, not only when `r_metalfx` does: a user's `r_metalfx 3` with
  an effect switched on later changes the scaler without a cvar write.
- Each view then runs `rm_fx_run(fx_mode, rm_rtfx_active(), has)`. A view with no effect traced
  (a map under 2 % sky for the sun, a scene not ready) has no G-buffer normals and runs the
  temporal scaler for that view, and the scaler is made again when the mode flips. The stats
  line names the mode run.
- The `metal_stats` denoiser line, with the denoised scaler running:
  `ref_metal: metal_stats: denoiser MetalFX (r_rt_denoiser 2), in place of the accumulation and
  the bilateral pass, the scaler runs as temporal denoised`; the scaler's own line reads
  `metalfx temporal denoised: input ..., output ...`.

### The scaler's inputs and their sources

The scaler (`rmb_fx_make`, `rmb_metalfx.m`) is made only where `rmb_fx_support` found it
(`@available(macOS 26.0, iOS 26.0, tvOS 27.1)` and `supportsDevice:`), at the sizes
`rm_fx_sizes` gives, its ratio held to `supportedInputContentMaxScale` of the denoised
descriptor (`rmb_fx_max_ratio(RM_FX_DENOISED)`, which `RM_FX_Begin` passes to `rm_fx_scale`).
Auto exposure is off and the pre-exposure 1, as the temporal scaler's. It has no content size,
so every input is exactly the render size (`rmb_fx_exact`); a view whose inputs are not is
refused as unfit, as the other scalers' are.

| Input | Format | Source |
|---|---|---|
| colour | the view's (`BGRA8Unorm`, `RGBA16Float` under `r_hdr 1`) | the render-size colour target, as the temporal scaler |
| depth | `Depth32Float` | the G-buffer's depth attachment, not reversed |
| motion | `RG16Float` | the G-buffer's motion attachment (TASK109), pixels, previous minus current, scale 1 |
| normal | `RGBA16Float` | the G-buffer's normal attachment (`RGB10A2Unorm`, 0 to 1), decoded to a unit vector in -1 to 1 by `rm_fx_dn_inputs` (`rm_gbuf.metal`; `mtl_gb_unnormal`, host-tested); a pixel with no normal faces +z. World space. |
| diffuse albedo | `RGBA16Float` | the G-buffer's albedo attachment (the texel), alpha 1 |
| roughness | `R16Float` | constant 1: the world, the alias models and the water are diffuse surfaces |
| specular albedo | `RGBA16Float` | constant 0: no specular term |
| world to view | matrix | the view's modelview (`rm_view_matrix`) |
| view to clip | matrix | the unjittered projection, row 2 remapped to clip z in 0 to 1 as the depth attachment holds it (`mtl_gl_clip_z`) |
| jitter | pixels | `rm_fx_step`'s, as the temporal scaler |
| reset | flag | `rmb_fx_prepare`'s, as the temporal scaler (a new scaler resets) |

The four converted or constant inputs are written by one compute kernel (`rm_fx_dn_inputs`,
added to `rm_gbuf.metal` so the library's file list is unchanged) in the command buffer of the
scaler, before it, into private targets of the render size made with the scaler and counted in
the ledger as MetalFX objects (the teardown line's `metalfx` is 6 with the denoised scaler:
the scaler, its output and the four inputs). Nothing is written to the G-buffer itself, so no
other path changes. The forward pass's translucent draws (glass, particles, the view weapon's
translucent parts) do not write the G-buffer, so the scaler sees the opaque surface behind
them: a known limit of this slice, not tuned here (image quality is RT12's).

`rmb_fx_set_camera` (from `RM_GB_Begin`) and `rmb_fx_set_gbuffer` (from `rmb_gbuf_view_end`)
hand the back end the camera and the two attachments; the latter is cleared after the encode.
The normal's space (world) and the projection's depth convention are as Apple's header names
them, read, not measured: nothing here judged an image.

### The video menu

`VidRules_Item(VIDITEM_DENOISER, ...)` (`vidrules.c`) is on where the device traces rays and
`r_metalfx_modes` has the denoised bit, with "applies on apply"; greyed with "needs ray tracing"
without the first and "needs the MetalFX denoised scaler" without the second (disable, never
hide). The menu now writes `r_rt_denoiser` on apply (`videomenu.c`), as it does for
`r_rt_water_hits`; before, the item had no write. `tests/unit/test_vidrules.c`
(`vidrules_denoiser_follows_ray_tracing_and_the_denoised_scaler`) holds it for every renderer
and mode mask. The stale comment that no code creates `r_rt_denoiser` is gone.

### Tests

- `tests/metal/rm_fx_test.c` `test_view_mode`: `rm_fx_view_mode` at each `r_metalfx` value with
  an effect on and off, on a device with every mode, without the denoised scaler, and with none;
  the stats line naming the denoised scaler. `tests/metal/rm_fxgate_test.c` passes 0 (no effect).
- `tests/check-ref-metal.sh`: three new mutants of `rm_metalfx.c` that the cases refuse
  (`vmeffectdrop`: the effect flag dropped; `vmeffectinvert`: it inverted; `vmrunalways`: the
  denoised scaler downgraded even with an effect), 10 of 10 MetalFX mutants; the wiring pins (segment 10.15):
  27 text needles over `rm_fxscene.c`, `rmb_metalfx.m`, `rm_gbuf.metal`, `rmb_gbuf.m`,
  `rm_gbufscene.c`, `videomenu.c` and `vidrules.c`, each refused when replaced by a word that is
  not there. `tests/metal/rm_gbuf_test.c` `test_unnormal` holds the normal's decode.

### Real data on the M6

Same method as slice 1: scratch copies of the four effect scenarios (`rt-shadows`, `rt-ao`,
`rt-sun`, `rt-water`) with `r_rt_temporal` 0.9, `r_rt_denoiser 2` and `metal_stats 2`,
`scripts/pins.sh record metal`, `PINS_SEED=1`, `MTL_DEBUG_LAYER=1`, `BENCH_LOCK=0`, one engine at
a time.

| Scenario | Frames | Scaler lines | Validation | Teardown |
|---|---|---|---|---|
| `rt-shadows` | 23 of 23 | 689, all `temporal denoised` | only `Metal API Validation Enabled` | 0 live objects, metalfx 6/6 |
| `rt-ao` | 23 of 23 | 689, all `temporal denoised` | same | 0 live objects, metalfx 6/6 |
| `rt-sun` | 23 of 23 | 689, all `temporal denoised` | same | 0 live objects, metalfx 6/6 |
| `rt-water` | 23 of 23 | 689, all `temporal denoised` | same | 0 live objects, metalfx 6/6 |

Each run's first denoiser line was `denoiser MetalFX (r_rt_denoiser 2), in place of the
accumulation and the bilateral pass, the scaler runs as temporal denoised`. `world` with
`r_metalfx 3` and no effect: 23 of 23 frames, the scaler lines all `temporal`, the line
`r_metalfx 3 (temporal denoised) runs without a ray-traced effect as 2 (temporal)` printed once,
clean, 0 live objects, metalfx 2/2.

**Does the scaler change the image.** `rt-shadows`, value 2 against value 1 (both at
`r_rt_temporal` 0.9), `framediff --footprint` frame for frame, 640 x 480 (307,200 pixels):
with any change counted (delta 0) 34 to 92 % of the pixels differ (about 215,000 on average);
with the harness's 8-level delta the mean over the 23 frames is 0.60 % (about 1,830 pixels), at
most 2.0 % in one frame. The scaler changes the image; which is better is RT12's to judge. No
image was looked at.

**Value 1 against the base.** The engine of the base commit (a `git archive` of `origin/main`
built outside the worktree) and this branch, every committed scenario but `cinematic`:
53 of 53 scenarios, 23 of 23 frames each (1,219 frames), byte-identical with cmp, at the default r_rt_denoiser 1.

### Left to a child card

As in slice 1: the M1-family row and the quiet-window GPU time of each value. Not timed here.
