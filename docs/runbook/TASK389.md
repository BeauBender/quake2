# TASK389: the video page, with HDR and MetalFX behind it

Slice 7 of the settings menus' new order, [`docs/menus/STRUCTURE.md`](../menus/STRUCTURE.md). What a graphics preset sets is in
[TASK385](TASK385.md), the ray tracing pages in [TASK388](TASK388.md), "fine textures..." in [TASK387](TASK387.md). The live
picture behind the page is slice 8.

## The page

"graphics preset", "go back to" and "measure speed" stand first. Then the four big features, each on one row that says what is
on, switches it there, and opens its page by its name:

| row | values | its page |
|---|---|---|
| ray tracing... | off, effects, all light | [TASK388](TASK388.md) |
| HDR... | off, on | "HDR": HDR peak, color space |
| MetalFX... | off, on with the size it draws at | "MetalFX": scaler, 3D resolution, the size line, fit 3D resolution |
| fine textures... | off, on | [TASK387](TASK387.md) |

Below them: brightness, field of view, interface size; on the Mac resolution, fullscreen, apply and vertical sync; "advanced..."
with performance info, color intensity, overbrights, minimum light and color light.

What a device lacks is grey with its reason, and what a platform never has is not there (`VidRules_Has`). An Apple TV and a
Vision Pro have no "HDR...", so their "color space" is on "Video: advanced".

"preset actions..." and "renderer options..." are gone, and with them the row "frame generation": nothing in the game
generates frames. `docs/menus/AUDIT.md` has the row of each setting.

## The stars

A `*` before a value marks what the preset chose (`QMF_STAR`, `StarsShow`).

| state | "graphics preset" | stars | "go back to" |
|---|---|---|---|
| none | Custom | none | grey: "no preset was chosen yet" |
| in force | its name | each of the four that it sets | your own settings |
| changed by hand | Custom; "Quality but for: HDR" | the ones not changed | Quality |

**Only the preset that the player applied last is named.** Before, where all the values were those of another preset, the page
named that one (`GfxInForce`, from FIX534). HDR alone sets Quality apart where both have one look, so HDR off by hand made
Quality "Balanced" or "Performance". Now it is "Custom", with "Quality but for: HDR". A save with no preset's word in it, an
older build's or none, still goes by the values alone.

"Custom" is a state and no choice: it is in the list only while no preset is in force. HDR has no star under Quality where the
display has no HDR: Quality chose nothing there, waiting or in force.

## What a step shows, and when it is written

A step of "graphics preset" writes nothing. The four rows show the preset's values at once, because they read `Shown(cvar)`:
the value of the preset that waits, else the cvar. Leaving Video writes the preset (`GfxLeave`), and so does opening a page
behind it (`GfxForPage`), since that page shows the cvars. A step back to the preset that was there before leaves everything as
it was. "go back to" keeps the page open, so that the rows show what came back.

The line of a preset that waits says what leaving does: "on leaving", or where the renderer has to start again "60 fps;
leaving restarts the renderer" ("60 fps, as Performance; leaving restarts" where it is another one's look).

"apply" is grey, "nothing to apply", where no row waits for it, no restart does, and no value of the preset in force is there
for it to take back from a server (`ApplyWaits`). Pressed then, it does nothing, and the page stays.

A choice on one of the four rows after the preset's is the player's (`s_gfx_own`), and leaving does not write over it.

A preset whose look was chosen for another size, or before the speed was measured, says "aims at 60 fps; Enter fits it again".
One press on its row picks it again for now; the rows show that, and leaving writes it. On a phone the line says "tap name", on
a Vision Pro "pinch name".

## A server's line

The rows show the value in force, a server's too. A step starts from it and writes the player's own choice. A row that nobody
moved writes nothing. Where the line comes between a choice and leaving, the choice is written again (`MineLeave`), also when
the page was built anew in between, by "interface size" or by a restart. Before, that held for the rows of the light alone
(`LightLeave`); now it holds for every row of these pages that writes a setting
(`MineNote`), "texture filter", the sliders of "amounts..." and "tuning...", "debug view" and the ranks of the optimizer too,
and for what "go back to" brought back. "graphics preset" is none of them: it writes as the page is left, and "apply" takes its
values back from a server. "all light" is not written again (TASK388). A choice that the renderer refused, so that a server's
value came back, is no choice any more (`MineForget`, [TASK379](TASK379.md)).

## A run that makes textures

A restart ends a run of `upscale_textures`. One function says so for every row, `RowsDraw`: "leaving restarts and ends the run"
on the row that waits, "this restarts and ends the run" on one that asks for the restart itself. "measure speed" and "fit 3D
resolution" leave every page, so they say it whenever a row waits, and their question names the run too: "ENDS the game and the
run: select again". Opening "ray tracing..." restarts for its own row alone; brightness waits until Video is left.

"measure speed" and "fit 3D resolution" start with one line for the console. Where its buffer has no room for the whole line
nothing starts and nothing is written: "not started: try again in a moment".

## Tests

| what | test |
|---|---|
| three states, each with its stars, on a Mac and a phone | `vidpage_three_states_and_their_stars` (`tests/unit/test_gfx_saved.c`) |
| a step changes the four rows and writes nothing; leaving, stepping back, "go back to" | `vidpage_a_step_shows_before_it_is_written`: from each preset and from none to each, on four devices |
| a server's line before leaving, for 18 rows | `vidpage_a_servers_line_before_leaving` |
| the same for every row, which the test finds itself, on each of the four platforms, with and without a restart in between; the rows left out stand in it with the reason | `vidpage_every_row_keeps_the_players_choice` |
| the same with every row moved in one visit | `vidpage_every_row_in_one_visit` |
| the two numbers of the sun, which are one setting | `vidpage_the_suns_pair_and_a_servers_line` |
| "go back to", and a server's line after it | `vidpage_go_back_to_and_a_servers_line` |
| the switches of the page "Ray tracing" have their stars, and each loses its own as it is moved | `vidpage_the_switches_of_ray_tracing_have_stars` |
| no preset is named that was not chosen | `vidpage_a_change_by_hand_names_no_other_preset`: each preset moved by hand to each other one, at six sizes on three GPUs |
| a waiting preset says that it restarts, and does | `vidpage_a_waiting_preset_says_that_it_restarts` |
| "apply" grey, and what makes it free | `vidpage_apply_is_grey_where_nothing_waits` |
| the manual names each row and page | `vidpage_the_manual_names_its_rows`, of `doc/040_cvarlist.md`; `doc/030_configuration.md` may change without a gate, so no test reads it: its names of rows and pages were read by hand |
| the manual names no page or row that is gone | `vidpage_the_manual_names_no_page_that_is_gone`, of `doc/040_cvarlist.md` and `doc/050_commands.md` |
| a stale preset is fitted by one press, by each way to press it | `test_row_stale_preset` (`tests/menu/menurows.h`) |
| each row that ends a run says so, on each platform | `test_every_row_that_ends_a_run` |
| a full buffer | `tests/menu/videomenu_test.c`, after "fit in a full buffer" |
| the pages on the four platforms | `tests/menu/menuwalk.h` |
| no setting without a row | `tests/check-menu-audit.sh` |

Red while the slice was built, and repaired: with a preset waiting and a run on, the run's line covered the question of
"measure speed"; with brightness waiting, "measure speed" restarted and did not say so; opening "ray tracing..." restarted for
brightness and did not say so; HDR had a star under a waiting Quality on a display without HDR, and lost it once applied.

Red after the review, and repaired: a server's line took the player's choice of "texture filter", "accumulate", "debug view",
"flat light", each of the eight amounts, the optimizer's ranks, and all that "go back to" had brought back.

Not mended: a server's line in the very frame of the player's step, before the picture is drawn, is taken for the renderer's
refusal of the step (`NowCheck`). The old value comes back as the player's, with "The renderer does not take this."

Not shown: nothing here ran on a device, and the Mac of these tests traces no rays.
