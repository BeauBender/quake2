# TASK380: three fixes can no longer be removed with every check green

AR-2 of [`docs/reviews/2026-12-25-window-56c8bca9.md`](../reviews/2026-12-25-window-56c8bca9.md)
found three lines that apply a fix and that nothing held. On commit 082c6537f
each was undone, one at a time: the unit suite (1735 tests) and
`tests/check-call-sites.sh` stayed green for all three.

## What holds each line now

| Line | Fix | Undone as | Held by |
| --- | --- | --- | --- |
| `G_BoundView` in `ClientEndServerFrame` (`src/game/player/view.c`) | FIX472 | the call taken out | `game_view_that_is_sent_is_in_range` in `tests/unit/test_savegame.c` |
| the refusal in `CL_PrepRefresh` (`src/client/cl_view.c`) | FIX463 | `CL_MapName` still called, its result not looked at | `bad_map_name_never_reaches_the_renderer` in `tests/unit/test_soft_border.c` |
| `ri.Cvar_SetValue = Cvar_SetValueByRenderer;` in `VID_LoadRenderer` (`src/client/vid/vid.c`) | TASK193 | the line taken out | the row of TASK193 in `tests/check-call-sites.sh`, which ended one line before it |

- The first test plays frames of the game module that ships, with a kick of
  1e10 and 3e38 both ways, and looks at the player's `kick_angles`, the ones the
  server sends. A kick of -2 stays as it is.
- The second gives the real `CL_PrepRefresh` five names that name no map. Each
  ends with a dropped connection, before the renderer is given a map. A good
  name gets there.
- The third is a row and not a test of behaviour, because the suite does not
  link `vid.c`.

So the sentences in [`FIX472.md`](FIX472.md) ("The test sends no frames") and
[`FIX463.md`](FIX463.md) ("has no test") are of their time.

## The red lines

With the line undone and the additions in place, the first red line of each:

```text
game_view_that_is_sent_is_in_range (tests/unit/test_savegame.c:1593): check failed: fabs(client->ps.kick_angles[j]) <= (1 << 20)
bad_map_name_never_reaches_the_renderer (tests/unit/test_soft_border.c:809): expected Com_Error(ERR_DROP) from CL_PrepRefresh()
check-call-sites: TASK193: src/client/vid/vid.c: VID_LoadRenderer: the body no longer holds: ri.Cvar_Get = Cvar_Get; ri.Cvar_Set = Cvar_SetByRenderer; ri.Cvar_SetValue = Cvar_SetValueByRenderer;
```

## Not shown

- The other numbers that `G_BoundView` bounds (the view's own angles, the gun's,
  the blend and `fov`): the test looks at the kick alone, so it holds the call
  and not what the function does with each.
- That a number the renderer writes is nobody's line's in a running game: the
  row reads the source.
