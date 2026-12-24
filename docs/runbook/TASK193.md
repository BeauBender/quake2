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
- The tuning page's row and the graphics presets ask the same rule: a
  preset whose look it refuses writes `r_presentation 0`. That is new on
  a GPU that traces rays and has no temporal scaler.
- The tuning page's row steps over a mode that does not apply, as its
  scaler does. Before, it put a refused mode back at once, so the keys
  never got from Enhanced past Retro to Ray traced; only a pointer did.
  On the video page Retro is shown with its reason and the next step goes
  on to Ray traced.
- `r_presentation 0` stays the default, and nothing changes at it.

## How it applies

As the other modes do since slice D of [TASK335](TASK335.md):

- `r_presentation 3` is written, and saved, as the item moves. The
  renderer reads it as it starts, so it restarts once, as the page is
  left. Until then the line under the item is "the renderer restarts when
  you leave"; after it, "traced light in place of the lightmap".
- Turned back before leaving, nothing restarts. Turned back later is a
  change like any other, with its one restart.
- When the renderer does not start with it, the old value is back with a
  second restart, and a box names "presentation".
- A value a server wrote is shown and stays the server's, unsaved, until
  the player moves the item. A choice over it is the player's; when the
  renderer does not start with that choice, the server's value is back as
  the server's. A server's line after the choice stands.

## What a server cannot say

The rule and the presets go by two answers of the renderer about the GPU,
`r_metalfx_modes` and `r_rt_available`. A server's line could write both, and
the renderer puts its own back only as it draws. A page left in between saved
a preset, or "presentation", for another GPU as the player's choice. Found by
the landing review.

- Both are player-only now (`cvar_playeronly` in `src/common/cvar.c`): a
  server's or a demo's text sets neither, by no way of writing a cvar.
- The renderer writes them through `Cvar_SetByRenderer`, which is its
  `Cvar_Set` (`VID_LoadRenderer`) and lets these two in whatever line runs.
  A plain entry in the table would have refused the renderer too. It writes
  them as it starts (`RM_FX_Init`, `RM_RTG_Init`), which is in no line, also
  after a server's `vid_restart`: the command only asks, and `CL_Frame`
  starts it. It puts them back as a frame or a view begins (`RM_RTG_Frame`,
  `RM_FX_Read`), and that can be inside a server's line: `precache` (a level
  loads), `loading`, `skins` and `timerefresh` draw. What it puts back there
  is over a value of the player's.
- Every other cvar that the renderer writes in a line is that line's, as
  before.
- Tests: `gfxleave_a_server_does_not_say_what_the_gpu_has` (each answer, a
  better and a worse one: the preset and "presentation"),
  `optimize_searches_with_the_renderers_answers` (the optimizer),
  `cmd_playeronly_kept_cvar_*` (each way to write a cvar, and the renderer
  in a server's line), and a row of `tests/check-call-sites.sh` for the
  pointer in `vid.c`. `test_tuning_scaler_keys` in
  `tests/menu/videomenu_test.c` presses the tuning page's row on a GPU that
  traces rays, with and without the temporal scaler. No server was run, and
  no renderer.

## The settings optimizer under Ray traced

Traced in `videomenu.c` (`OptMenu_Rules`), `optimize.c` and
`optsearch.c`, and by running the search alone; no benchmark was run.

- The page: the row "presentation" was greyed "awaiting review" while the
  look was Ray traced. It is live now, so its place in `optimize_rank`
  can be moved, with the note it has under Stock ("reported only: the
  optimizer never turns the presentation"). Without the temporal scaler,
  where the console can still set the mode, it is greyed with that reason.
- The run is the same as before this card. `Opt_Look` reads
  `r_presentation` itself and never asked the item, no candidate holds
  `r_presentation`, and `presentation` in the rank adds only the line
  "presentation: not turned (Ray traced; ...)" to the report.
- What it tries there, since [FIX449](FIX449.md), [FIX474](FIX474.md) and
  [FIX490](FIX490.md): `resolution`, `hdr`, and of `rt` the water's hits,
  and the gun shadow where the renderer reads it. The four effects are
  "set by the presentation". `upscale` and `denoise` are tried at full
  size only, because the mode decides the scaler of a smaller view. So no
  two trials differ in a scaler alone that did not run; an earlier text
  of this file said that they could.
- Without the temporal scaler the mode runs none, and `resolution`,
  `upscale` and `denoise` are not tried.
- The two places where the search worked out the scaler a GPU runs now
  ask `rm_fx_fallback` ([FIX439](FIX439.md)). Over 9216 searches (each
  presentation, scaler set, denoiser and player's scaler, with and without
  ray tracing, three ranks) the steps, the trials and the report are equal
  to those of the code before.

## Checks run (no engine, no window)

- `make test TEST_ARGS=vidrules`: the rule on every set of scalers from 0
  to 31, with and without ray tracing.
- `make test TEST_ARGS=vidapply_ray_traced`: the real video page and the
  real tuning page, for each line of "How it applies". Red on the tuning
  page before its row stepped over Retro.
- `tests/check-video-menu.sh`: the names, the reasons and the one restart,
  on the desktop and the iOS build of the menu.

The menu was not seen in the running game.

## Pins

Recorded on 2026-12-23 on the line of waiting lanes that this lands with: a
build of the commit before (`2c2f4769b`) and one of this change
(`5f83fd856`), two local commits of a rehearsal that are on no branch of the
server, 640x480, `PINS_SEED=1`, threshold 0, the Metal validation layer on.

- 68 of the 76 scenarios are equal, 23 frames each (`rtprimary-dlights` 89
  frames of `demo2.dm2`): 18 of the 19 `rtprimary-*`, both `retro*`, and 48
  at `r_presentation 0`. `cinematic` is equal too (3 frames of `idlog.cin`,
  10 of `eou1_.cin`).
- `iq-b` says nothing: one build does not repeat it either, by the same
  amount (at most 0.000106).
- The six `*md5*` scenarios, `rtprimary-models-md5` among them, were not
  recorded: this Mac has no MD5 files of the re-release.
