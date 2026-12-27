# TASK381: the settings in which the renderer reports are declared once, and six fixes are held

Card: TASK381 (#1653), from AR-2 and AR-4 of [the review of 2026-12-26](../reviews/2026-12-26-window-c3f8870f.md).
The settings behave as before.

## The renderer's reports

`src/common/header/cvar_reports.h` declares the nine cvars in which the renderer reports. Each row answers two
questions: may a server's line write it (`server`), and does the view behind a menu stand still when it changes
(`still`). The answers differ, and were kept as they were: a new `r_hdr_headroom` draws the view anew on purpose
([FIX533](FIX533.md)), and the four `metal_*` were never refused to a server.

- `V_SettingsSum` (`cl_view.c`) reads the table, and names no report itself.
- `Cvar_IsPlayerOnly` (`cvar.c`) reads it too, after its own table `cvar_playeronly`, which names no report any more.
- `menu_view_and_what_the_renderer_reports` (`tests/unit/test_menu_hold.c`) has the renderer report in each of the nine and a
  server's line write it, and says what must come of both.
- `tests/check-player-only-commands.sh` counts the rows with `server` 1 as part of the list that its baseline holds.
- `tests/check-call-sites.sh` refuses a cvar that the Metal renderer writes by its name and that is neither declared nor
  one of the six settings that it corrects, and a declared one that it does not write. So a new report cannot make the
  menus slow unseen: its row has to say `still`.

## The six places, each undone alone

All six still exist. The first red line of each:

| Place | Held by | Red line |
| --- | --- | --- |
| `Char_Event`, `cl_keyboard.c` | `key_notes_the_time_of_the_last_input` (`tests/unit/test_cbuf_lines.c`) | `test_cbuf_lines.c:570): cls.input_time == 5000: got 0, want 5000` |
| `Key_Event`, the same file | the same test | `test_cbuf_lines.c:573): cls.input_time == 6000: got 5000, want 6000` |
| `IN_TouchEvent`, `sdl3.c` | a row of `check-call-sites` | `FIX533: src/client/input/sdl3.c: IN_TouchEvent: the body no longer holds: int w, h; cls.input_time = cls.realtime;` ... |
| HDR off while the device is measured, `optimize.c` | `optimize_speed_measures_the_known_look` (`tests/unit/test_optimize.c`), which starts with HDR on now | `test_optimize.c:2506): Cvar_VariableString("r_hdr") == "0": got "1", want "0"` |
| `RM_FX_Still(1)`, `R_HoldBegin` in `rm_main.c` | a row of `check-call-sites` | `FIX533: src/client/refresh/metal/rm_main.c: R_HoldBegin: the body no longer holds: if (what == RM_HOLD_SHOW) { rmb_keep_show(); RM_FX_Still(1); }` |
| the nine writes in `glimp_sdl3.c` | a rule of `check-call-sites`: no call that writes a cvar but the renderer's two, and the limit of `vid_displayindex`, which is nobody's write ([TASK379](TASK379.md)) | `FIX508: src/client/vid/glimp_sdl3.c: line 643: Cvar_SetValue: a plain write counts as the running line's` ..., and so for each of the nine alone |
| `Cvar_RendererRead(true)`, `VID_CheckChanges` in `vid.c` | a row of `check-call-sites` | `FIX508: src/client/vid/vid.c: VID_CheckChanges: the body no longer holds: cls.disable_screen = false; Cvar_RendererRead(true); VID_MenuRestarted();` |

**HDR is off twice.** The red line above is with the 0 in `Opt_SpeedCvar` made a 1. With "whatever the player has"
(`VIDGFX_HDR_ANY`) there, the test stays green, and rightly: `r_hdr` is a cvar of the ray tracing presets too, so the
same function gives it again with its default, 0. With both taken out the test is red with the same line, and so is
`optimize_speed_holds_all_that_the_frame_costs`: `r_hdr is not held`.

## The other red lines

```text
r_gpu left out of the table:
  test_menu_hold.c:324): r_gpu: a server's line wrote it: 7
  test_menu_hold.c:328): ARRLEN(want) == ARRLEN(cvar_reports): got 9, want 8
metal_view_size left out of the table:
  test_menu_hold.c:315): metal_view_size: the renderer reported in it, and the view behind the menu was drawn 1 times, not 0
  test_menu_hold.c:328): ARRLEN(want) == ARRLEN(cvar_reports): got 9, want 8
metal_rt_cost taken out of the table:
  check-call-sites: TASK381: metal_rt_cost: the renderer writes it, and it is not declared in src/common/header/cvar_reports.h
RM_HOLD_SETTLE 31, or RM_FX_JITTER_PHASES 64 (the build of ref_metal):
  rm_main.c:1673:16: error: static assertion failed due to requirement '31 == 32': a still view waits for one round of the scaler's jitter
```

## Not shown

- The rows and rules of `check-call-sites` read the source: no test runs `sdl3.c`, `rm_main.c`, `glimp_sdl3.c` or `vid.c`.
- A report that is written by a name that is no string in the call is not seen. Today only the ray tracing switches are
  written so, and those are settings.
- No run of the game.
