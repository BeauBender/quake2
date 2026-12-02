# TASK266: the video menu greys the scaler and the accumulation as ref_metal reads them, debug views and the A/B side included

Card #920. Three readers in the video menu's MetalFX and accumulation greying still differed from ref_metal after
TASK260; in each case the renderer is right and only the menu's greying is wrong. Stacked on FIX270 (which made
the AO lists read `r_rt_ao` through the A/B side and the presentation, `VidRules_AOOn`).

## Trace (read-only, at FIX270's head `35e20da5`)

### 1. Debug views

Renderer:

- `RM_Effect` (`src/client/refresh/metal/rm_main.c:199`) reads `r_metalfx` as
  `rm_dn_metalfx(RM_FX_Denoiser(), rm_rtfx_wanted() && !rm_rtfx_show_asked(), rm_pres_fx(..., rm_rtfx_show_asked(), ...))`
  (`rm_main.c:212`): the denoised scaler only while no development view is asked, and Ray traced's temporal scaler
  (`rm_pres_fx`, `rm_rtgate.c:627`) off while one is.
- `rm_rtfx_show_asked` (`rm_rtfx.c:395`) is true when any row of the effect table's `show_asked` is:
  `RM_RTS_ShowAsked` (`rm_rtshadowscene.c:392`), `RM_RTAO_ShowAsked` (`rm_rtaoscene.c:282`),
  `RM_RTSun_ShowAsked` (`rm_rtsunscene.c:325`), `RM_RTW_ShowAsked` (`rm_rtwaterscene.c:320`),
  `RM_RTDir_ShowAsked` (`rm_rtdirscene.c:609`), and `RM_RTModel_ShowAsked` (always 0).
- Each is `<effect>_Wanted() && <view cvar> && rm_<x>_show(<view cvar>->value)`. The `rm_*_show` readers
  (`rm_rtshadow.c:623`, `rm_rtao.c:126`, `rm_rtsun.c:512`, `rm_rtwater.c:71`, `rm_rtdir.c:48`) count only a
  finite value above 0. Each `_Wanted` is `rm_rt_wanted(RM_Effect(<switch>), device)` (`rm_rt.c:67`: on a device
  that traces rays, a finite value other than 0). The sun's also needs `RM_RTSun_SkyOk()` (`rm_rtsunscene.c:222`).
  The direct light's also needs the mode in force to be Ray traced (`rm_rtdirscene.c:497`).

Menu:

- `videomenu.c:353` `DebugViewChosen` returns the first of the tuning screen's views (shadows, sun, AO, water,
  G-buffer) whose cvar is not 0. `r_rt_direct_show` is not on that list. The test is `!= 0`, so a negative or
  non-finite value counts.
- `videomenu.c:383` `MetalFXDecided` hands that index to `VidRules_MetalFXDecidedDn` (`vidrules.c:946`).
  Its denoised branch requires `DebugViewEffect(debugview) < 0` (`vidrules.c:951`): any effect's view suppresses
  the denoised scaler, whether or not that effect is wanted.
- Ray traced's rule (`VidRules_MetalFXDecided`, `vidrules.c:911` and `:918`) counts the chosen view only when
  `VidRules_RTEffective(e, ..., 1.0f)` holds, which ignores the user's switch and the A/B side. It also looks
  only at the first view set.

Verdict: the card's claim is **true**, with two more differences:

- The menu counts a view at a negative or non-finite value. The renderer does not.
- The menu sees only the first view set.

Settings where they differ:

| Setting | Renderer | Menu before this card |
| --- | --- | --- |
| Stock, `r_rt_shadows 1`, `r_rt_ao 0`, `r_rt_ao_show 1`, `r_rt_denoiser 2`, a GPU with the denoised scaler | AO not wanted, so no view is asked: `r_metalfx` reads 3 | the AO view suppresses the denoised scaler: the player's, not greyed |
| Ray traced, `r_rt_direct_show 1`, `r_rt_denoiser 2`, denoised scaler | the direct light's view is asked: the denoised scaler is not applied, and `rm_pres_fx` reads 0 | no view seen: 3, greyed "set by the denoiser" |
| Ray traced, `r_rt_direct_show 1`, `r_rt_denoiser 1`, temporal scaler, scale 0 | 0 (development view unscaled) | 2, "set by the presentation: temporal" |
| Stock, `r_rt_ao 1`, `r_rt_ao_show -1`, `r_rt_denoiser 2`, denoised scaler | `rm_rtao_show(-1)` is 0: 3 | a view is chosen: the player's |

### 2. The `r_rt_ab` B side

Renderer: every `_Wanted` reads its switch through `RM_Effect` (`rm_main.c:199`). That takes the B value
when `r_rt_ab` names the cvar (`rm_ab_value`), then the presentation's row (`rm_pres_value`).

Menu:

- `MetalFXDecided` (`videomenu.c:392`) reads the user's value, with only the presentation over it.
- `TuneMenu_Rules`' accumulation loop (`videomenu.c:1050`) does the same: `VidRules_RTWanted` and
  `VidRules_RTEffective`, `PresDecides` only.

Verdict: **true**. Example: Stock, `r_rt_shadows 1` and the other three switches 0, `r_rt_ab "x|r_rt_shadows=0;"`,
`r_rt_denoiser 2`, denoised scaler. The renderer wants no effect and uses the player's scaler. The menu greys the
scaler at 3, and leaves the accumulation row live where the renderer's effects are all off. The reverse,
`"x|r_rt_ao=1;"` over a user's 0 and nothing else on: the renderer applies the denoised scaler, the menu does not.

The card's aside, that `r_rt_denoiser` is read on the A side by both, holds for a B side the harness writes,
since `r_rt_denoiser` is no preset row. The renderer itself reads the denoiser through `RM_Effect`
(`RM_FX_Denoiser`, `rm_fxscene.c:126`). So a hand-typed `r_rt_ab` that names `r_rt_denoiser` would change the
renderer and not the menu. This card leaves that as it is (the card scopes the denoiser out).

### 3. The accumulation row's "an effect is on" test

Menu: `TuneMenu_Rules` (`videomenu.c:1050`) uses `VidRules_RTEffective(k, ..., user)`.

Verdict: **false at this base.** FIX247 (`dc201625`, `vidrules.c:797`) already reads the four effect switches
through `VidRules_RTEffectWanted(user, 1)`, so `inf` and `nan` are off there. The parity test holds it:
`rm_rt_wanted(v, 1) == VidRules_RTEffective(k, ...)` over the sweep.

What still differs from the wanted test `VidRules_RTWanted`:

- The ray-tracing flag: `RTEffective` passes 1, not `r_rt_available`. This is not visible, because
  `VidRules_TuneItem` greys a row on a device without ray tracing first.
- The A/B side (point 2).

So no test of an `inf` or `nan` switch alone can be red on the base. The red-first test for this row is the
A/B one: `"x|r_rt_shadows=inf;"` over a user's 1.

### The sun's sky

`RM_RTSun_Wanted` (`rm_rtsunscene.c:222`) also needs `RM_RTSun_SkyOk()`, at least 2 % sky faces, a property of
the map the menu cannot see. The menu counts the sun as the renderer would on a map with sky.
`doc/040_cvarlist.md` says so.
