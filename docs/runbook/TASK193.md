# TASK193: Ray traced can be chosen in the menu

Card: #540, row PM11 of [the plan](../plans/presentation-modes.md). The
owner accepted the look on 2026-12-19, seen live on the M6. This is the
menu half; the pins are recorded apart (below).

## What was built

- One rule, `VidRules_PresentationMode` in `src/client/menu/vidrules.c`,
  now also given the scalers the GPU has (`r_metalfx_modes`):

  | Device | "Ray traced" in Video options |
  |---|---|
  | traces rays, has the temporal scaler | can be chosen |
  | traces rays, no temporal scaler | greyed, "needs the MetalFX temporal scaler" |
  | no ray tracing | greyed, "needs ray tracing" |
  | the scalers not published yet (`r_metalfx_modes` empty or no mask) | the scaler greys nothing |

  Retro stays greyed "awaiting review" (#533). The tuning screen's
  presentation row asks the same rule, so it can choose Ray traced too.
- The graphics presets ask it as well (`VidRules_GfxValue`): where it
  refuses the presentation of a preset's cell the preset writes
  `r_presentation 0`. That was so without ray tracing; it is new on a GPU
  that traces rays and has no temporal scaler, where Balanced and Quality
  set Ray traced before.
- `r_presentation 0` stays the default, and nothing changes at it: no
  renderer file is touched.

## The settings optimizer under Ray traced

Traced in `videomenu.c` (`OptMenu_Rules`), `optimize.c` and
`optsearch.c`; no run was made.

- The page: the row "presentation" was greyed "awaiting review" while the
  player's look was Ray traced, so its place in `optimize_rank` could not
  be moved. It is live now, with the note it has under Stock and Enhanced
  ("reported only: the optimizer never turns the presentation"), and
  greyed with the item's reason where the item is.
- The run: the same as before. `Opt_Inputs` reads `r_presentation` itself
  and never asked the item, a preset or the console could already set 3,
  no candidate holds `r_presentation` (it is no row of the search), and
  `presentation` in the rank adds only the report's line "presentation:
  not turned (Ray traced; ...)".
- What such a run tries, as before: of `rt`, only the water's hit shading
  and the gun shadow (`BuildRT` leaves shadows, sun, AO and water to the
  mode and says so); of `resolution`, every step; of `upscale` and
  `denoise`, every step.
- Found, not changed: while the view is drawn below its output's size the
  mode reads `r_metalfx` as 2 whatever the candidate sets (`rm_pres_fx`),
  so trials that differ only in `r_metalfx` there time the same picture,
  and a result can name a scaler the mode does not run. "fit to this
  Mac" ranks `resolution` alone and is not affected.

## Checks run (no engine, no window)

- `make test TEST_ARGS=vidrules`: red first (`vidrules_presentation_modes`
  and `vidrules_gfx_presentation_is_one_the_item_offers`: 2 of 64
  failed), then 64 tests, 0 failed. Both sweep every mask from 0 to 31;
  the second holds every preset's `r_presentation` to the item's rule
  with and without ray tracing.
- `tests/check-video-menu.sh`: red first (the item's name, the apply, the
  missing scaler, the mask not published, the tuning row), then ok.

## Open

- The pins of the `rtprimary-*` scenarios, provisional until the look was
  accepted: they open a window, so they are recorded by hand, one
  `PINS_SEED=1 scripts/pins.sh record metal <scenario>` each.
