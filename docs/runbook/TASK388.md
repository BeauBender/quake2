# TASK388: "ray tracing...", its page and its amounts

Slice 5 of the settings menus' new order, [`docs/menus/STRUCTURE.md`](../menus/STRUCTURE.md). Slice 4, what a graphics
preset sets, is in [TASK385](TASK385.md); slice 6 in [TASK387](TASK387.md).

## One row for ray tracing

"ray tracing..." stands on Video where "presentation" stood. Its value switches; its name opens the page.

| value | writes | applies |
|---|---|---|
| off | `r_presentation 0`, the five switches 0 | in the next frame, unless "all light" or Retro is what runs: the way back restarts too, as the page is left |
| effects | `r_presentation 0`; shadows, sun, ambient occlusion and water reflections 1, gun shadow 0 | as off |
| all light | `r_presentation 3`; the switches are as the player had them, also where the way to it wrote those of "effects" | the renderer restarts once, as the page is left or another is opened from it |
| some effects | `r_presentation 0` and the player's own mix again; in the list while that is set, and from then on until the game ends or "reset ray tracing", whatever sets the switches after it | as off |
| Retro | nothing: in the list only while it is what is set | - |

- `VidRules_Light` (`vidrules.c`) reads the value from `r_presentation` and the switches; `tests/metal/rm_pres_parity_test.c`
  holds it to what the renderer runs.
- The way from "some effects" to "all light" goes over "effects", which writes its switches at once. So `LightChanged` notes the
  switches that the row did not write itself (`s_light_own`; a server's number is not the player's). "all light" writes them
  back: they are what `config.cfg` has under it, and a renderer that does not start with "all light" leaves them as they were
  before, as it does `r_presentation`. A mix is noted as well (`s_light_mix`), and "some effects" brings it back. No question is
  asked: nothing is lost while the game runs, but the mix of a player who leaves at "off" or "effects" and quits is gone.
- While a run of `upscale_textures` is on, the row that waits says "leaving restarts and ends the run", as "brightness" does,
  and a row that opens a page and applies what waits, "ray tracing..." itself, "amounts..." and "tuning...", says "this restarts and
  ends the run". The three pages are drawn by `RowsDraw` ([TASK387](TASK387.md)), and `test_every_row_that_ends_a_run` walks them.
- An old `r_presentation 1` reads "effects". The first switch that is moved then writes the switches that it had on, and `0`
  (`LightOwn`); the renderer, which still runs the old mode, restarts as the page is left.
- "all light" is marked `(n/a)` on a GPU without the temporal scaler. A Vision Pro never has that scaler, so there it is not
  in the list; set at the console it is shown by its name.
- Under a library of the player's own the row is grey and shut. On a device that traces no rays it is grey, and its page opens.

- `mir_cap` of `tests/check-ref-metal.sh` stays 29: `VidRules_WaterOn` is gone, and `VidRules_DecidedText`, which takes the
  mode as a float and picks a text, mirrors no reader.

## The page and the amounts

"Ray tracing": the five switches, denoiser, AO rays, AO size, reflection source, accumulate, "amounts...", "tuning...",
"optimizer...", "reset ray tracing". Its title says what is on. "Ray tracing: amounts": eight sliders; "sun height" and
"sun direction" are the two numbers of `r_rt_sun_angles`.

"reset ray tracing" asks first. The second select writes the default of every row of both pages, those too that "all light"
decides: the question says "every row here and the amounts". The cursor off the row, or the page closed, takes it back, and
`M_SetArmed` keeps a finger that was down before from answering it.

## What wins

The last thing touched. The table is in the plan; `vidapply_what_wins_when_two_settings_disagree`
(`tests/unit/test_gfx_saved.c`) has a case for each row, by the menu, the console and a server's line.
`gfxback_ray_tracing_says_what_is_on`: the row under each preset, a step of it, and "go back to".

Red before, for the way over "effects", with each of the 32 sets of the five switches: in
`vidapply_some_effects_are_not_lost_on_the_way` the row had no step "some effects" to go back to, and "all light" had the
switches of "effects"; in `vidapply_all_light_that_does_not_start_leaves_the_switches`, by leaving the page and by opening the
one behind the row, those were there too after the old setting was said to be back.

### The player's own mix

One rule: what the row says is noted each time that the row is made (`LightNote`, from `LightShow`), so before anything can
write over it. What the row wrote itself (`s_light_wrote`) is no mix of the player's, and counts as the row's only until
something else sets a switch: a hand on the page, a preset, the console or "reset ray tracing", also to the same values. So:

- "some effects" stays when a preset, picked or written, "go back to" or the console comes after it, and when the page is
  opened anew, though the player never stepped the row: `vidapply_a_mix_that_the_row_said_stays`. Red before: the list had no
  such step, but where "go back to" had just brought a mix back, which is then the one that is kept.
- Under an older build's `r_presentation 1` with the gun shadow, the mix is that and the four effects, as the row says it:
  `vidapply_the_mix_of_an_older_build_is_what_the_row_said`. Red before: the gun shadow alone came back.
- "reset ray tracing" forgets it wherever the row stands: `vidapply_the_reset_forgets_the_mix_in_every_state`. Red before with the
  row at "off": "all light" brought the switches back.
- Switches that were set to where the row had left them are kept by "all light":
  `vidapply_switches_set_to_where_the_row_left_them`. Red before: it had those of before the row.
- The same holds for the switches that "go back to" brings back, which keeps the page open:
  `vidapply_switches_brought_back_are_not_the_rows`. Red before: "all light" had those of the preset before the row.
- A preset that waits changes none of this. Each mix, with each preset, the row stepped before the preset is picked, after it or not
  at all: `vidapply_a_kept_mix_and_a_preset_that_waits`.
- A switch moved on the page makes a mix as well, so the last one that the title said is the one that is kept.
- When the list grows or shrinks under the cursor, the row is set to what is in force again:
  `vidapply_the_row_names_what_is_in_force_as_its_list_grows`.

A server's line can write each of these cvars. No number of it is saved as the player's:

- The player's own switches are the ones that the row keeps, and their mix is a step of it while a server's are in force:
  `vidapply_a_servers_switches_are_never_saved`, each of the 32 sets under six looks of a server's. Red before: no such step.
- Where a server's line comes between the choice and leaving Video, leaving makes the choice the player's again, also when the
  page was built anew or the renderer restarted in between, and over a preset that waits: `vidapply_what_the_row_says_is_saved`.
  Red before: `config.cfg` had no line for the cvar, so that the next start had its default. A server's `r_presentation` over
  "all light" stays, so that a server's line alone never restarts the renderer. Where the player's "all light" still waits and a
  server writes another mode over it, leaving the page restarts the renderer once, and it starts in the server's mode, which is
  not saved.
- A row of the page or its amounts steps from the number that it shows, a server's too, and saves that one row:
  `vidapply_a_row_of_ray_tracing_saves_only_itself`. "sun height" and "sun direction" are one cvar, the only such pair: a step
  of one saved the server's other one, and saves the player's now. A switch moved under a server's `r_presentation 1` saved all
  four effects as on, and saves itself now.

## The tables, and what a saved set holds

`rt_controls` and `rt_tune` are also the list of what `rt_preset save` writes and `rt_ab` compares. So a row keeps its place
in them, and its field `at` says on which page the menu shows it: `VIDAT_RT`, `VIDAT_AMOUNTS` or `VIDAT_ADVANCED` and its number
there, or `VIDAT_ELSEWHERE` for `r_metalfx`, `r_metalfx_scale`, `r_hdr` and `r_hdr_peak`, whose rows are on other pages.
`r_presentation` was never in a set and has left the table. A set has the same 21 names in the same order as before
(`rtpreset_of_an_earlier_build`), so an earlier build reads one that this build wrote. That was read in its code, not run.

`r_rt_denoiser` is in no set, as before.

## One setting, one row

`tests/check-menu-audit.sh` fails on a cvar that two rows of [`AUDIT.md`](../menus/AUDIT.md) name. Its function `tworows` is
the list of exceptions, a reason for each; one that no row needs fails too. Rule 6 of the plan names the kinds.

## No setting is lost

The end of [`AUDIT.md`](../menus/AUDIT.md) lists the 125 settings that the pages could change before this slice, and
`tests/check-menu-audit.sh` fails when no row changes one of them any more. Nothing is gone. The list is there and not here because a
file that a check reads may not change on `main` unseen (`tests/check-allowed-drift.sh`), as a runbook may.

What moved: "denoiser", "AO rays", "AO trace size" ("AO size") and "water reflections" ("reflection source") from Render options, and
"accumulate" from Tuning, to Ray tracing; the sun's two numbers from Tuning, and the six sliders of Ray tracing, to its
amounts. Tuning's rows "scaler", "MetalFX scale", "HDR" and "HDR peak" are gone, for Render options has them, and "presentation" of
Video and of Tuning is "ray tracing...". Each has the range and the steps that it had.
`vidapply_the_manual_names_the_rows_of_ray_tracing` finds every row, page and choice of the slice, as the menu draws it, in quotes in
`doc/040_cvarlist.md`, and the entry of each setting with its own row and page and no row or page that is gone;
`doc/030_configuration.md` has them too, which nothing holds.

## Where the plan and the code differ

- "some effects" can be chosen where the player had some: the plan has it shown only. Without it a step past it would lose them.

- "tuning..." and "optimizer..." stand on the page until slice 9 gives them a place under Advanced. Tuning has kept flat light,
  debug view, the A/B side and the sets.
- Under "all light" "reflection source" and "accumulate" are live: the renderer reads both there.
- The optimizer's result says "reflection" for "reflection source", which does not fit its line of 40 letters.
- No star is on what a preset chose yet: slice 7.
