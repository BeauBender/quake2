# TASK354: three graphics presets in one menu item

Card: #1423. The code half: the item, its table, its actions and the docs.
The timing half (the card's first acceptance criterion) and the owner's look
at a frame of each preset come later, on the M6 with the screen unlocked
and the Mac quiet; this runbook gets their numbers then.

## What was built

- One table, `gfx_rows` in `src/client/menu/vidrules.c`, one row per cvar,
  one column per preset; a timing run changes numbers there and nothing
  else. Two cells are placeholders, each marked with a comment: Quality's
  `r_metalfx_scale` 0.75 and Performance's `r_anisotropic` 16.
- The rules, pure, in `vidrules.c` (`VidRules_GfxValue`, `VidRules_GfxMatch`,
  `VidRules_GfxPreset`, `VidRules_GfxSaveText`, `VidRules_GfxSavedValue`):
  without ray tracing (`r_rt_available 0`) Balanced and Quality write
  `r_presentation 0` and the item's status says "no ray tracing: stock
  light" (decision 0014: nothing greyed for speed). Off Metal the item is
  greyed with its reason.
- The menu (`src/client/menu/videomenu.c`): "graphics preset" is the first
  item of the video page, "preset actions..." the second. "apply" writes
  the chosen preset (`GfxApply`; until TASK368: now `GfxLeave`, as the page
  is left, and not over an item moved after it) after every item of its row,
  which since slice D of [TASK335](TASK335.md) write as they move, so its row
  stands. The renderer, the video mode and fullscreen, which are in no row,
  wait for "apply". The page's one `vid_restart` is asked for it only when
  the renderer does not run a restart value ([FIX444](FIX444.md)).
  The player's own values go to `vid_preset_saved` once, before the first
  preset is written (`GfxSave`); a player who never moves the item
  gets no write. `M_Init` registers `vid_preset_saved` archived, so the
  save is written again at every quit. A server's line may not set it
  (`cvar_playeronly`), and a table value a server wrote is left out of
  the save.
- "preset actions...": "restore my settings" (the table's cvars only,
  numbers only: a server cannot set the save, but the read-back stays
  strict all the same), "fit to this Mac" (`optimize_rank resolution`,
  then `optimize run fitted`, then the player's own `optimize_rank` set
  back once the run has read it, but not when a server wrote the rank;
  armed by a first select; the optimizer's result screen keeps the size
  only on "keep"), "upscale textures..." (opens the existing upscale
  page, the only place that may fetch VideoToolbox's model, decision
  0013), and "import MD5 models" with its "re-release pak0.pak" field
  (`import_md5 "<path>"`; a path with a quote or a control character
  runs nothing).

## Placement

At the smallest virtual height, 240, the iOS video page now has 19 rows.
On every platform, not only iOS, the first row starts at 34 and the gap
before "renderer options..." is one row, not two, so the first row is below the banner (42) and the last ends
above the status bar (232); `test_the_banner_is_clear_of_the_items`
checks the banner and the screen's bottom on both builds.

## Checks run (no engine, no window)

- `make test TEST_ARGS=vidrules_gfx`: red first (the eight functions
  undefined at link), then `yq2test: 4 tests, 0 failed`.
- `tests/check-video-menu.sh`: red first (`no menu item named "graphics
  preset"`), then ok on the desktop and iOS builds
  (`test_graphics_presets`).
- `tests/check-menu-audit.sh`, `tests/check-cvar-docs.sh`,
  `tests/check-include-edges.sh`: ok.

## Open

- The timing of the three presets and the owner's look at their frames.
- The video menu's presentation item still greys Ray traced "awaiting
  review"; a preset writes `r_presentation 3` regardless, as the card's
  table asks (the owner accepted the Ray traced look on #540). Changing
  that item is not this card's.
