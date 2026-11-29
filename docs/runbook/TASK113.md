The denoiser selection for the ray-traced effects in `ref_metal` (TASK113)

`r_rt_denoiser` chooses what cleans the ray-traced effects: nothing, RT7's accumulation with the
5 x 5 bilateral denoiser, or the MetalFX denoised scaler
([design](../plans/metal-raytracing-design.md), section 2). This slice is the code and the
M6 rows. The M1-family row and the quiet-window GPU-time row of the card's acceptance are not
done here and stay unchecked: a child card holds them.

## What it does

- `r_rt_denoiser` is archived, `1` by default. It is read as the video menu reads it: below `1`
  off, from `1` bilateral, from `2` MetalFX, a value that is not finite `0`
  (`rm_dn_of`, `rm_metalfx.c`). It is read through `RM_Effect`, so the A/B harness's B side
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

## What it does not do yet

The denoised scaler object is not built. `r_metalfx 3` has run as the temporal scaler since
TASK111 (`rm_fx_run` with no ray-traced effect counted, `rmb_fx_make` makes spatial and temporal
only), and nothing feeds a G-buffer's normals, roughness and albedo to an
`MTLFXTemporalDenoisedScaler`. So in this build value 2 differs from 1 by the accumulation and
the bilateral pass being off and the temporal scaler running, and the stats line says so
(`the scaler runs as temporal`). The mapping is `rm_fx_view_mode`, which counts no ray-traced effect (its comment: none exists
before RT3), so `r_metalfx 3` prints `runs without a ray-traced effect as 2 (temporal)` even with
an effect on. This card left it: with an effect counted the view would ask the back end for mode
3, which `rmb_fx_prepare` frees and refuses (only spatial and temporal are made), and the view
would draw unscaled, worse than the temporal scaler. The card that builds the scaler makes
`rm_fx_view_mode` take `rm_rtfx_wanted()` and `rmb_fx_make` make mode 3 together. A card that builds the scaler's inputs (design section 2,
option B) makes 2 what its name says; this card's selection, overlay, fallback and stats line
need no change for it. The video menu's denoiser item stays greyed with "not built yet"
(`vidrules.c`, held by `tests/unit/test_vidrules.c`): enabling it is that card's, with the
unit tests it moves.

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
