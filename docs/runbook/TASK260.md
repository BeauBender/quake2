# TASK260: the menu and ref_metal read r_rt_denoiser as one, and the menu shows what the denoiser overrides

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
  the denoised scaler, with an effect wanted (one of the four effects in force, as `VidRules_RTEffective` has
  them) and no effect's debug view, the scaler reads 3 and its item is greyed "set by the denoiser: denoised".
  Retro keeps its own rule first. `videomenu.c`'s `MetalFXDecided` calls it, so the main menu's scaler item and the
  tuning screen's `r_metalfx` row both follow.
- `VidRules_DenoiserAccumOverridden`: on Metal, any denoiser but 1 reads the accumulation as 0. The tuning
  screen's `r_rt_temporal` row is greyed "off: the denoiser is off" or "off: the denoiser is MetalFX" (Retro's
  "set by the presentation" wins where it applies).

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
