# TASK260: the menu and ref_metal read r_rt_denoiser as one, and the menu shows what the denoiser overrides
<!-- index: `r_rt_denoiser` read by one header-only reader in the menu and in `ref_metal` (`+inf` was MetalFX in the menu and off in the renderer), a host test that sweeps every value reader the menu mirrors against the renderer's, and the menu greying the MetalFX scaler and the accumulation rows the denoiser overrides; red then green, pins unchanged -->

Finding AR-16 of the architecture review of the 62 merges after e7ee957e. The video menu
(`VidRules_DenoiserIndex`, `src/client/menu/vidrules.c`) and ref_metal (`rm_dn_of`,
`src/client/refresh/metal/rm_metalfx.c`) each had their own copy of the reader of `r_rt_denoiser`, and the copies
disagreed on `+inf`: the menu read MetalFX, the renderer read off. `rm_metalfx.h` and `docs/runbook/TASK113.md`
said they agreed. The menu also modelled only Retro's overrides, so under the denoiser the MetalFX scaler row and
the accumulation row stayed settable and showed the user's value while `RM_Effect` (`rm_main.c`) read other ones.

## The parity test, red first

`tests/metal/rm_reader_parity_test.c`, run by `tests/check-ref-metal.sh` (segment 10.26), links `vidrules.c` with
`rm_metalfx.c`, `rm_rtwater.c`, `rm_rtao.c` and `rm_pure.c` and sweeps 0, 1, 1.5, 2, 7, 1e30, +inf, -inf, NaN,
-1, 0.5 and 3 over the six readers the menu mirrors ("as rm_..." in `vidrules.c`, and the denoiser):

| Menu | Renderer |
| --- | --- |
| `VidRules_DenoiserIndex` | `rm_dn_of` |
| `VidRules_WaterOn` | `rm_rtw_on` (on a device with ray tracing and water) |
| `VidRules_WaterHitsIndex` | `rm_rtw_hits` |
| `VidRules_AOScaleIndex` | `rm_rtao_div` (the divisor is the row plus 1) |
| `VidRules_AORaysIndex` | `rm_rtao_rays` (the rays are the row plus 1) |
| `VidRules_HdrInForce` (Stock) | `rm_hdr_mode` |

Red, before the shared reader (commit `TASK260: a parity test ...`):

```
FAIL tests/metal/rm_reader_parity_test.c:56: r_rt_denoiser inf: renderer 0, menu 2
rm_reader_parity_test: 72 checks, 1 failed
```

Only the denoiser differed; the other five readers agree over the whole sweep, so for them the sweep is the
guard and no shared header was needed.

## One reader

`src/client/refresh/metal/common/rm_dn_reader.h` holds `rm_dn_read`, header-only and `static inline`, beside
`rm_pres_table.h`: below 1 and not finite off, from 1 bilateral, from 2 MetalFX. `rm_dn_of` and
`VidRules_DenoiserIndex` return it, each compiled into its own module, so no symbol crosses a module and no
module API changes. Green:

```
rm_reader_parity_test: 72 checks, 0 failed
```

`tests/unit/test_vidrules.c` also pins `+inf` and `-inf` to 0.

## What the menu greys

`RM_Effect` reads `r_metalfx` as 3 at `r_rt_denoiser 2` while an effect is wanted and no development view is
drawn, and `r_rt_temporal` as 0 at denoiser 0 and 2. The menu now says so, never hiding a row:

- `VidRules_MetalFXDecidedDn` is `VidRules_MetalFXDecided` with the denoiser on top: at denoiser 2, on a GPU with
  the denoised scaler, with an effect wanted (one of the four effects wanted as the renderer has it,
  `VidRules_RTWanted` since review round 1) and no effect's debug view, the scaler reads 3 and its item is greyed
  "set by the denoiser: denoised". Retro keeps its own rule first. `videomenu.c`'s `MetalFXDecided` calls it, so
  the main menu's scaler item and the tuning screen's `r_metalfx` row both follow.
- `VidRules_DenoiserAccumOverridden`: on Metal, the denoiser that runs reads the accumulation as 0 unless it is
  bilateral: at 0, and at 2 on a GPU with the denoised scaler (round 1 had every value but 1; see below). The
  tuning screen's `r_rt_temporal` row is greyed "off: the denoiser is off" or "off: the denoiser is MetalFX" (a
  row already greyed for its own reason keeps it).

`tests/unit/test_vidrules.c` (`vidrules_denoiser_overrides_the_scaler_and_the_accumulation`) covers both: the
denoised value and its reason, the cases that leave the user's value (denoiser 1, 0 and `+inf`, no effect wanted,
no denoised scaler, a debug view), Retro, gl1, and the accumulation at 0, 1, 2 and `+inf`.
`doc/040_cvarlist.md` says it under `r_rt_denoiser`.

## Pins

The renderer is unchanged (`rm_dn_of` returns the value it did, and nothing else in ref_metal was edited), so
every pin is unchanged by construction; recorded anyway, the branch against a `git archive` of `origin/main`,
both built with `make client ref_metal game`, `world` and `rt-all-metalfx2`, 23 frames each:

- `world`: 0 of 23 frames differ.
- `rt-all-metalfx2`: unseeded, the scenario is not deterministic (main against main: 22 of 23 frames differ).
  With `PINS_SEED=12345`, main against main is 0 of 23 differing and the branch against main is 0 of 23.

## Review round 1

The correctness pass found the menu's two new rules drifting from the renderer in the same way the card exists to
stop, plus two notes taken.

- **B1, the accumulation without the denoised scaler.** `rm_dn_run` (`rm_metalfx.c`) runs `r_rt_denoiser 2` as
  bilateral where the device lacks the denoised scaler, and `rm_dn_temporal` then runs the accumulation, but
  `VidRules_DenoiserAccumOverridden` greyed the row at 2 on every Metal device. It now takes the mode mask and
  greys at 0, and at 2 only with `VIDMFX_DENOISED`, the condition `VidRules_MetalFXDecidedDn` uses for the
  scaler row. The unit test that built the old rule in now passes the mask, with the reviewer's case (denoiser 2,
  mask 7: not overridden, `why` NULL).
- **I1, an effect wanted.** The menu counted `r_rt_shadows inf` or `nan`, and any non-zero switch on a device
  without ray tracing, as an effect wanted, so at denoiser 2 it greyed the scaler as denoised while the renderer
  used the player's. `rm_rt_wanted` (`rm_rt.c`) returns 0 when `!device_raytracing || !isfinite(v)`. The menu's
  test is now `VidRules_RTEffectWanted(v, available)`, the same rule, and `VidRules_RTWanted(i, ...)` applies it
  to switch i's value as the renderer runs it (the mode's where it decides it); `MetalFXDecided` uses it.
- **N1.** Segment 10.26 of `tests/check-ref-metal.sh` builds the parity test over changed copies, one side of a
  pair at a time, and requires it to fail on each: `mhits` and `rhits` (the menu's and the renderer's water hits
  without the finite test), `maccum` (the menu's accumulation rule without the denoised scaler), `mwanted` and
  `rwanted` (the menu's and the renderer's wanted test without the finite test).
- **N2.** `TuneMenu_Rules` takes the row's own rule first (the presentation, no ray tracing, its effects off) and
  puts the denoiser's reason only on a row that rule leaves live.

The parity sweep adds, for every value of the sweep: the accumulation rule against
`rm_dn_temporal(rm_dn_run(v, has), 1) == 0` and the denoised scaler against `rm_dn_metalfx(rm_dn_run(v, has),
wanted, 0)`, each with mode masks 7 (no denoised scaler), 15 and 0, wanted 0 and 1; and `VidRules_RTEffectWanted`
and `VidRules_RTWanted` of each of the four switches (under Stock) against `rm_rt_wanted(v, rt)`, with ray tracing
0 and 1. It also checks that the menu's `VIDMFX_` bits are the renderer's `RM_FX_HAS` ones.

Red, the tests over bb0a1cf's rules (commit `TASK260: tests for the review's accumulation and wanted rules, red
at bb0a1cf`, which only names them and adds the mask parameter, unused):

```
FAIL tests/metal/rm_reader_parity_test.c:89: r_rt_denoiser 2, modes 7: renderer accumulation the user's, menu greyed
FAIL tests/metal/rm_reader_parity_test.c:89: r_rt_denoiser 2, modes 0: renderer accumulation the user's, menu greyed
FAIL tests/metal/rm_reader_parity_test.c:112: r_rt_shadows inf, ray tracing 1: renderer wanted 0, menu 1
FAIL tests/metal/rm_reader_parity_test.c:112: r_rt_shadows nan, ray tracing 1: renderer wanted 0, menu 1
...
rm_reader_parity_test: 301 checks, 78 failed

FAIL vidrules_denoiser_overrides_the_scaler_and_the_accumulation (tests/unit/test_vidrules.c:236): check failed: !VidRules_DenoiserAccumOverridden("metal", 7, 2.0f, &w) && w == NULL
FAIL vidrules_an_effect_is_wanted_as_the_renderer_has_it (tests/unit/test_vidrules.c:250): check failed: !VidRules_RTEffectWanted(INFINITY, 1)
...
yq2test: 37 tests, 2 failed
```

The denoised-scaler checks agreed already; only the accumulation (at 2, 7, 1e30 and 3 without the denoised
scaler) and the wanted test (the values that are not finite, and every non-zero value without ray tracing)
differed. Green, on the fix:

```
rm_reader_parity_test: 301 checks, 0 failed
yq2test: 37 tests, 0 failed
```

and `tests/check-ref-metal.sh` reports `menu and renderer value readers 301 checks, 0 failed, 5 one-sided mutants
refused`.

Pins, the renderer still unchanged: recorded with `PINS_SEED=12345` into the same store as round 1, the branch
against the `git archive` of `origin/main`, both built with `make client ref_metal game`: `world` 0 of 23 frames
differ, `rt-all-metalfx2` 0 of 23 (and 0 of 23 against round 1's branch).
