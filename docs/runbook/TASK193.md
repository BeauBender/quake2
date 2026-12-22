# TASK193: Ray traced can be chosen in the menu

Card: #540, row PM11 of [the plan](../plans/presentation-modes.md). The
owner accepted the look on 2026-12-19, seen live on the M6.

## What was built

- One rule, `VidRules_PresentationMode` in `src/client/menu/vidrules.c`,
  now also given the scalers the GPU has (`r_metalfx_modes`). "Ray
  traced" can be chosen where the device traces rays and has the temporal
  scaler; else it is greyed "needs ray tracing" or "needs the MetalFX
  temporal scaler". Scalers not published yet (the cvar empty or no mask)
  grey nothing. Retro stays "awaiting review" (#533).
- The tuning screen's row and the graphics presets ask the same rule: a
  preset whose look it refuses writes `r_presentation 0`. That is new on
  a GPU that traces rays and has no temporal scaler.
- `r_presentation 0` stays the default, and nothing changes at it.

## The settings optimizer under Ray traced

Traced in `videomenu.c` (`OptMenu_Rules`), `optimize.c` and
`optsearch.c`; no run was made.

- The page: the row "presentation" was greyed "awaiting review" while the
  look was Ray traced. It is live now, so its place in `optimize_rank`
  can be moved, with the note it has under Stock ("reported only: the
  optimizer never turns the presentation").
- The run is the same as before. `Opt_Inputs` reads `r_presentation`
  itself and never asked the item, no candidate holds `r_presentation`,
  and `presentation` in the rank adds only a line to the report. Under
  Ray traced it tries, as before, the water's hit shading and the gun
  shadow of `rt`, and every step of `resolution`, `upscale` and `denoise`.
- Found, not changed: while the view is drawn below its output's size the
  mode reads `r_metalfx` as 2 whatever a candidate sets (`rm_pres_fx`),
  so trials that differ only in it time the same picture, and a result
  can name a scaler that did not run. "fit to this Mac" ranks
  `resolution` alone and is not affected.

## Checks run (no engine, no window)

`make test TEST_ARGS=vidrules` (every set of scalers from 0 to 31, with
and without ray tracing) and `tests/check-video-menu.sh`: red first, then
green.

## Open

The pins of the `rtprimary-*` scenarios, provisional until the look was
accepted. They open a window, so they are recorded by hand.
