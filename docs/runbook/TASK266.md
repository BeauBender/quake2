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
  (`rm_rtshadow.c:623`, `rm_rtao.c:126`, `rm_rtsun.c:512`, `rm_rtwater.c:71`, `rm_rtdir.c:48`) take a finite
  value above 0 and truncate it to a view number, so a view is asked only from 1 up (0.5 is view 0, the picture). Each `_Wanted` is `rm_rt_wanted(RM_Effect(<switch>), device)` (`rm_rt.c:67`: on a device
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

- The menu counts a view at a negative or non-finite value, or one below 1. The renderer does not.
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

## The change

- `src/client/menu/vidrules.c`:
  - `EffectValue` (static) reads a switch as `RM_Effect` does: the B side of `r_rt_ab`, then the row of the
    presentation in force. These are `VidRules_AOOn`'s steps for any switch name.
  - `VidRules_RTWantedAB` (tagged `mirror: rm_rt_wanted`) is `VidRules_RTWanted` with the B side.
    `VidRules_RTWanted` is now `VidRules_RTWantedAB` with no B side.
  - `VidRules_EffectsWanted` is `rm_rtfx_wanted` over the four switches. Its `*over` is the accumulation row's
    "the presentation reads them off".
  - `VidRules_ViewCvar` and `VidRules_ViewSwitch` list the five views the effect table has (shadows, sun, AO,
    water and direct).
  - `VidRules_ShowRead` (tagged `mirror: rm_rts_show`) is the views' reader: a finite value from 1 up.
  - `VidRules_ViewAsked` is an effect's `_ShowAsked`: the view read as asked, and its effect wanted through
    `EffectValue`. The direct light's view counts only under Ray traced in force.
  - `VidRules_MetalFXDecidedDn` takes `show_asked`, a flag, in place of the debug view's number. The denoised
    scaler applies only without a view asked, and Ray traced's rule takes the same flag
    (`MetalFXDecidedAsked`, static).
  - `VidRules_MetalFXDecided` keeps its signature and its rule (the tuning screen's view, its switch on).
    `rm_pres_menu_test.c` holds it against `rm_pres_fx`.
- `src/client/menu/videomenu.c`:
  - `MetalFXDecided` asks `ViewAsked` and `EffectsWanted`, over `r_rt_ab` and the five views' cvars, in place of
    `DebugViewChosen` and the A-side loop.
  - `TuneMenu_Rules`' accumulation row takes `on` and `over` from `EffectsWanted`.
  - `DebugViewChosen` still sets the debug view row's shown value.
- `doc/040_cvarlist.md` (`r_rt_denoiser`) covers three points:
  - the B side;
  - the sun's sky, which the menu cannot see;
  - a debug view counts only while its effect is on.
- `tests/check-ref-metal.sh` 10.27: `VidRules_EffectsWanted` and `VidRules_ViewAsked` are on `mirror_exempt`.
  They copy functions that read cvars and link the scenes, and the TASK266 block holds them.

## Tests

- `tests/metal/rm_reader_parity_test.c`, the TASK266 block. It links `rm_rtsun.c`, `rm_rtdir.c` and
  `rm_rttemporal.c` beside the earlier files, and checks:
  - `VidRules_ViewAsked` against `renderer_view_asked`, the five `_ShowAsked` built from `rm_rt_wanted`,
    `rm_rtsun_wanted` (sky taken as present), the views' readers and `effect_value` (`RM_Effect`'s path for any
    switch). The sweep is 5 views x 6 switch values x 10 `_show` values (0, 1, 2, 0.5, 9, -1, 1e30, plus and minus
    infinity, NaN) x 4 presentations x ray tracing 0 and 1 x 5 `r_rt_ab` strings;
  - each view's reader against `VidRules_ShowRead`;
  - `VidRules_EffectsWanted` and `VidRules_RTWantedAB` against `rm_rtfx_wanted`'s switches, over 5 B sides;
  - the denoised scaler with and without a view asked;
  - the card's named cases.

  The sweep found the first draft's `VidRules_ShowRead` wrong: it took `> 0`, while the readers truncate, so 0.5
  is no view (`r_rt_shadows_show 0.5: renderer 0, menu 1`).
- `tests/unit/test_vidrules.c`:
  - `vidrules_a_debug_view_counts_only_while_its_effect_is_wanted`: the card's case, the views' reader, the direct
    light's view under Ray traced only, and the scaler with it.
  - `vidrules_the_ab_side_decides_the_effects_as_the_renderer_reads_them`: both sides of `x|r_rt_shadows=0;` over a
    user's 1 and of `x|r_rt_ao=1;` over a user's 0, for the scaler and the accumulation's `on`. Also a B value of
    `inf` or `nan`, the presentation after the B side, a view by the B side, and switches at `inf`, `nan` and
    `-inf` reading off.
  - `vidrules_without_ab_and_views_the_effects_read_as_before`: with no `r_rt_ab` and no view,
    `VidRules_EffectsWanted` gives the accumulation's `on` and `over` exactly as the loop before did
    (`VidRules_RTEffective` on a device with ray tracing). The scaler's wanted equals `VidRules_RTWanted`'s OR, and
    no view is asked. This covers 6 presentations x 6 values x 4 switches.

## Guards in tests/check-ref-metal.sh

- Segment 10.26: 13 to 18 mutants.
  - `mviewwant`: the menu counts a view by its cvar alone.
  - `mviewdirect`: the direct light's view is counted under every mode.
  - `mviewab`: `EffectValue` without the A/B step.
  - `viewpin`: text pins of the five `_ShowAsked` and `_Wanted` lines, `RM_Effect`'s denoised-scaler line, the
    effect table's set of `_ShowAsked` rows, and the models' rows returning 0. Two mutants are refused:
    `rshowasked` (the AO's view without `RM_RTAO_Wanted()`) and `rdirmode` (the direct light without its mode
    test).
- Segment 10.2: `mshow` follows the view test's new place in `VidRules_MetalFXDecided`.
- Segment 10.27: `VidRules_EffectsWanted` and `VidRules_ViewAsked` exempt, with the reason.
  `VidRules_RTWantedAB` (`rm_rt_wanted`) and `VidRules_ShowRead` (`rm_rts_show`) are tagged and compared on one
  `CHECK(` line.
- Segment 10.29, `menu_exempt`:
  - `(by-name) videomenu.c` goes from 17 to 18 (`VidRules_ViewSwitch` and `VidRules_ViewCvar` in, the two loops'
    `->cvar` reads replaced by one); the `getname` and `byname` mutants expect 18.
  - `r_rt_ab videomenu.c` goes from 2 to 4.

## Runs (this host, a VM; Apple clang)

- Red first, each against a scratch copy of the new `vidrules.c` stubbed to the menu before this card. In that
  copy a view counts by its cvar `!= 0`, the direct light's view never counts, and there is no A/B step.
  - `make test`: `yq2test: 651 tests, 2 failed`. Among the failures:
    - `vidrules_a_debug_view_counts_only_while_its_effect_is_wanted` at `!views_asked(1, 0.0f, "", sw, ao_show)`
      and `... == 3: got -1, want 3`;
    - `vidrules_the_ab_side_...`: `x|r_rt_shadows=0;` gave 3 where it should give -1, and `x|r_rt_ao=1;`, `inf` and
      `nan` were all wrong.
  - Parity test: `19638 checks, 8103 failed`. Among them:
    - `view r_rt_ao_show, r_rt_ao 0, show 1, presentation 0, ...: renderer 0, menu 1`;
    - `view r_rt_direct_show, r_rt_direct 0, show 1, presentation 3, ...: renderer 1, menu 0`;
    - `switches 1 0 0 0, presentation 0, ray tracing 1, r_rt_ab "x|r_rt_shadows=0;": renderer 0, menu 1`;
    - the three named cases.
  - The test that pins today's answers passes on the stub as well, as it should.
- Green:
  - `make test` and `make ASAN=1 UBSAN=1 test` (bench lock): `yq2test: 651 tests, 0 failed`.
  - The parity test: `19638 checks, 0 failed`.
  - `tests/check-ref-metal.sh`: `ok`, with segment 10.26 `menu and renderer value readers 19638 checks, 0 failed,
    18 one-sided mutants refused`, 10.27 `6 mutants refused`, and 10.29 `115 reads ..., all on menu_exempt's 33
    lines, 14 mutants refused, 2 controls passed`.
  - The first run, before the counts and `mshow` were updated, failed exactly there:
    - `the menu-parity mutant (mshow) changed nothing`;
    - `reads (by-name) 18 times ..., 17 exempt`;
    - `reads r_rt_ab 4 times ..., 2 exempt`.
  - `tests/check-video-menu.sh`: `videomenu_test: 3823 checks, 0 failed`, ok.
  - `make client ref_metal`: built, with no new warning in `vidrules.c` or the changed lines of `videomenu.c`.
  - `tests/check-cvar-docs.sh`, `tests/check-doc-links.sh` and `tests/check-runbook-index.sh`: ok.
- The renderer is unchanged: no file under `src/client/refresh/` was edited, so no pin can move.
- `scripts/test.sh`: left to the orchestrator.

## Review round 1

- Three doc fixes in the text TASK266 added to `doc/040_cvarlist.md`, each checked against the code first:
  - the sun counts as on at 2 % of the map's face area (`rm_rtsun_sky_enough`), not of its faces;
  - a debug view counts at a finite value of 1 or more (`VidRules_ShowRead` and the renderer's `rm_*_show` ignore non-finite values);
  - with `r_rt_sun_show` set on a map without enough sky the renderer does not count the view (`RM_RTSun_ShowAsked` needs `RM_RTSun_Wanted`, which needs `RM_RTSun_SkyOk`), but the menu cannot see the sky and counts it, so it may show the scaler as drawn unscaled while the renderer keeps the denoised scaler.
- Criterion 3's wanted test was met by the base (FIX247, `dc201625`), and the accumulation row by this card.
