# TASK410: the search for settings is gone, "measure speed" stays

Card #1780. The owner decided on 2026-12-30 to remove the search that the plan
[the settings optimizer](../plans/settings-optimizer.md) describes. It often did not finish. A player who wants a frame rate takes a
graphics preset, and "measure speed" fits the presets to the GPU.

## What is gone

- The menu: "optimizer..." on "Video: advanced", its page and its result page, "fit 3D resolution" on "MetalFX".
- The commands `optimize run`, `optimize report`, `optimize undo`, and `optimize _play`, which only a run gave to itself.
- The settings `optimize_rank`, `optimize_target`, `optimize_stat`, `optimize_rounds`, `optimize_seconds`, `optimize_warmup`.
- `metal_rt_cost`, the renderer's times of single effects. Only the search read it.
- The files `src/client/menu/optsearch.c`, `optdisplay.c` and `header/optsearch.h`.

## What stays, and where

| What | Where | Why |
| --- | --- | --- |
| `optimize speed`, `optimize cancel` | `src/client/menu/optimize.c`, declared in `header/optimize.h` | "measure speed" |
| `optimize_demo` | the same | the recording that it plays |
| `optimize_state` (`3` or `0`) | the same | the renderer counts for it only while it is not `0`, and `V_IsStill` draws each frame then |
| `metal_gpu_busy`, `metal_presented` | the renderer | the time of a frame, and the sign that the renderer started again |
| `rt_preset`, `rt_ab`, `r_rt_ab` | `src/client/menu/rtpreset.c` | the saved sets and the comparison; the measurement holds its look on side B |
| "go back to", `vid_preset_saved` | `src/client/menu/videomenu.c` | it is the graphics presets' own; the search never wrote it |

No command and no setting was renamed. `optimize_state` keeps the value `3`, which the renderer compares with.

`optimize` with another word than `speed` or `cancel` prints one line, plays nothing and changes nothing:

    usage: optimize speed | cancel (the search for settings is gone: use vid_preset)

## A player who updates

Three tests of `tests/unit/test_gfx_saved.c` hold this. They were written before the search was cut, and passed on that code too.

- `update_a_config_of_the_search_loses_nothing_else`: a `config.cfg` with the removed settings loads, and each other line that is saved
  after it is the one that is saved without them. `every_old_setting_does_no_harm` starts the engine with the removed settings in
  `config.cfg`: they are in no later `config.cfg` and in no line of the console. The first of these two tests also has a kept result in its
  `config.cfg` (the 3D resolution at 34 %, the effects that it chose) and starts the engine twice with it: each of those values is in
  force and saved after both starts.
- `update_a_set_of_the_search_loads_and_compares`: the sets `fitted` and `before-optimize`, as a search wrote them, load, and are
  side B of `rt_ab`. `rtpreset_and_result_of_the_build_before_the_new_menus` does it for `optimized`.
- `update_a_result_in_force_stays_and_goes_back`: settings that came from a search stay as they are when the renderer starts again and
  when the page is opened and left, and "go back to" has the values from before the first graphics preset, also where a search came
  after it.

"optimize undo" put back which side was shown before the last run. It changed no setting, and what it put back never outlived the game,
so an update takes nothing away there. Settings from before a kept result come back with the set `before-optimize`, as before.

## One text of "measure speed" is new

While it measured, the line on the screen was the search's: how many trials there would be, and that Esc and then "cancel the run" stops
it. That was wrong for a measurement, which has no trials and which Esc ends at once. It is now
`measuring speed: Esc or menu stops it` on a Mac and `measuring speed: a tap or menu stops it` elsewhere, where there may be no key; the
help line of the row makes the same difference. This was found by reading the code, not by looking at a screen.

The rest is as it was: the answers, the refusals, the texts at the end and what is saved. The tests named `optimize_speed_*` that were
there before are unchanged but for what named the search: in `_refusals` the run that is on already is another measurement, in
`_stopped_changes_nothing` a question for the menu's search is gone, and so is `metal_rt_cost` in the list of settings that the measured
look leaves alone. `_leaves_the_players_connection` asks for more than before: its demo ends before a frame of it is drawn, so no speed is
saved and the reason is "too few frames in the time".

The tests of the row "measure speed" stay too. Two of them ask for more than before:

- `vidapply_a_measurement_waits_for_the_restart` (`tests/unit/test_gfx_saved.c`) got two lines from the removed test of a run of the
  search: where an item restarted the renderer first, its count of frames falls at the next frame. The measurement goes on, since no
  frame of the demo was drawn yet.
- `test_menu_key_in_a_measurement` (`tests/menu/menukey_test.c`), named `test_optimizer_over_main` before: the menu key stops the
  measurement and opens no page. New is that the next press opens the main menu.

## The removed tests, and where their case is now

Tests of what the search did, with nothing left to test:

- `tests/unit/test_optsearch.c`, all 31, with its pins, and `tests/menu/optsearch_pres_test.c`: the order of the steps, the caps, the pass
  rule, the capabilities, the presentation's table as the search read it. That the menu and the renderer read one table is held by
  `tests/metal/rm_pres_parity_test.c`, `rm_pres_menu_test.c` and `rm_reader_parity_test.c`, as before.
- `tests/unit/test_vidrules.c`, 20 named `vidrules_optimize_*`: the rows and the result's texts of the two pages.
- `tests/menu/videomenu_test.c`: `test_optimizer_screen`, `test_optimizer_result_screen`, `test_optimizer_result_lists_every_change`, and
  the cases of "fit 3D resolution".
- `tests/unit/test_optimize.c`: the trials, the report, the result page and "keep" (`optimize_run_writes_no_tuning_cvar`,
  `_failure_reports_best_so_far`, `_short_trial_reports_presented`, `_present_window_matches_stats`, `_trial_shorter_than_warmup`,
  `_demo_removed_between_trials`, `_frame_count_tolerance`, `_reads_cost_hints`, `_refuses_cost_hints_out_of_range`,
  `_menu_run_shows_its_result`, `_menu_run_failed_or_cancelled_shows_why`, `_menu_running_is_the_menus_run`, `_ray_traced_keeps_your_scaler`,
  `_a_fit_leaves_the_rank_alone`, `_reads_what_decides_the_weapon_and_the_scaler`, `_back_once_with_the_same_name_on_b`, the five
  `_keep_*`, `_save_the_result_after_its_page`, the four `_searches_*`, `_rows_before_read_as_b_reads_them`,
  `_failed_run_names_the_saved_preset`, the two `_your_settings_*` and `_times_your_settings_after_the_probe`,
  `_time_cap_counts_your_settings`); and `gfx_fit_leaves_the_rank_alone` in `test_gfx_saved.c`.
- `tests/metal/rm_rt_test.c`: `test_cost_format`, the text of `metal_rt_cost` (`rm_rt_cost_format`, gone with it).

Tests of something that "measure speed", the sets or a menu field also does:

| Removed | What it covered | Where that is now |
| --- | --- | --- |
| `optimize_cancel_restores_b_side`, `_failed_trial_restores_b_side`, `_stop_in_probe_or_trial_restores` | side B, the side shown and `timedemo` come back | `optimize_speed_stopped_changes_nothing` |
| `optimize_demo_without_frames_fails`, `_cut_short_demo_fails`, `_time_cap_without_frames` | no frame, a short demo, the clock | `optimize_speed_leaves_the_players_connection` (a demo that ends before a frame of it), `optimize_speed_stopped_changes_nothing`, `optimize_speed_is_bounded_by_the_clock` |
| `optimize_error_in_play_fails_at_next_tick`, `_after_a_frame` | an error as the demo starts | `optimize_speed_error_in_play_ends_it` |
| `optimize_old_game_frames_not_counted`, `_probe_of_old_frames_only` | frames of the old game | `optimize_speed_old_game_frames_not_counted` |
| `optimize_menu_start_counts_the_demos_last_segment` | a demo over a level change | `optimize_speed_ends_with_the_demos_first_level` (the measurement takes the first level, the search took the last) |
| `optimize_play_resets_the_servers_demo_end` | how the demo before it ended | `optimize_speed_resets_the_servers_demo_end` |
| `optimize_timedemo_line_is_answered`, `_timedemo_reset_fails`, `_timedemo_put_back_keeps_its_owner` | `timedemo`, lent | `optimize_speed_timedemo_line_is_answered`, `optimize_config_is_the_players` (a reset), `optimize_speed_timedemo_put_back_keeps_its_owner` |
| `optimize_vid_restart_fails`, `_restart_before_the_first_frame` | the renderer starts again | `optimize_speed_vid_restart_ends_it` |
| `optimize_refuses` | bad demo names, another renderer, `optimize_state` | `optimize_speed_demo_names`, `optimize_speed_asks_the_renderer_that_runs`, `optimize_speed_refusals` |
| `optimize_run_with_a_demos_text` | a demo whose text names the command or ends the connection | `optimize_speed_with_a_demos_text` |
| `optimize_config_lines_in_a_run` | lines typed in it, and `config.cfg` | `optimize_config_lines_in_a_measurement`; `optimize_config_is_the_players` and `_never_a_servers_value` keep their names |
| `optimize_undo_brings_back_the_own_value_under_a_servers` | the own value under a server's in `before-optimize` | `rtpreset_a_set_keeps_the_own_value_under_a_servers` |
| `rtpreset_publish_set_writes_no_tuning_cvar`, `rtpreset_save_set` | side B writes no setting and comes back; a bad name is refused | `rtpreset_the_b_side_comes_back`, `dotdir_presets_take_no_directory` |
| `vidpage_a_set_and_a_result_and_a_servers_line` | "load set", then a server's line | `vidpage_a_set_and_a_servers_line` |
| `vidapply_an_optimizer_run_outlives_the_restart` | the restart as the page closes | `vidapply_a_measurement_waits_for_the_restart` |
| `menu_the_optimizers_target_keeps_its_owner` | a text field left alone while a server, or the player, writes its setting | `menu_a_field_left_alone_keeps_its_owner`, on the address book |
| `test_optimizer_over_main` (`menukey_test.c`) | the menu key while a demo is timed | `test_menu_key_in_a_measurement` |

`optimize_refused_from_a_server`, `_from_a_servers_alias_key_and_value`, `optimize_runs_from_the_player` and `optimize_config_*` have
their old cases with a measurement in place of the search. New are `optimize_the_words_of_the_search_are_gone` and
`optimize_speed_says_how_to_stop_it`.

## The risk is H: four checks have shorter lists

The card said M. It is H by its size (about 4,300 lines of `src` and 6,800 of `tests` go) and because rules of four checks went with
the search. Each of them had only the search as its subject:

- `tests/check-video-menu.sh`: the rule of FIX389 refused a second comparison of a measured time with the search's target
  (`target_ms`) outside `optsearch.c`. No file in `src` has a `target_ms` any more. The five runs of `optsearch_pres_test` ran the search
  against the renderer's rules, with five tables of what a presentation decides; there are no candidates left to compare.
- `tests/check-ref-metal.sh`: the check of the settings that the menu's code reads raw needs at least 90 such reads now, not 100. It is
  there so that a pattern that stops matching is noticed. By the check's own list there were 116 before and there are 97 now; the 19 were
  the search's and its pages'. The exact number for each file and setting is held as before, so a new raw read is refused as before.
- `tests/check-menu-audit.sh`: the rows for `optimize_rank` and `optimize_target`, the retired words that the texts of the search and of
  "fit 3D resolution" could use, and the reading of the page "Optimizer" and its two helpers. Neither the page nor the helpers exist any
  more. A helper that adds a row is refused now, whatever its name.
- `tests/check-include-edges.sh`: the permissions for `optsearch.c` and `optdisplay.c`. The files are gone. Three other rows name
  `header/optimize.h` in place of `header/optsearch.h`, for the same calls.

## Looked at in the game

A build of 2026-12-31, whose game code is the one that landed, with `-DYQ2_INPUT_PROBE`, windows of 1280x720 and 640x480, `base1`,
Metal, keys by `in_probe`, on a virtual Mac without ray tracing and with the spatial scaler alone:

- "MetalFX" has "scaler", "3D resolution" and the line with the sizes, and "Video: advanced" goes from "performance info" to "set as B".
  Where "fit 3D resolution" and "optimizer..." were there is no gap, and no text is cut off or lies over another.
- 640x480, started with a `config.cfg` that holds the six settings of the search and a 3D resolution of 0.75, with a set `fitted` in
  `presets/`: "fitted" typed at "set name" and "load set" chosen made the 3D resolution 0.34, and "MetalFX" showed 436x327 of 1280x960. The
  picture beside the page followed. `optimize run` and `optimize undo` printed the usage line. After `quit` the six settings were out of
  `config.cfg`. Of the other lines that it had, only that of the 3D resolution was another one.
- The effects in that set were not to be seen: a Mac without ray tracing puts them back to 0, as before this card.

## Limits

- "measure speed" was not run for this card. It needs a GPU that traces rays, and the Mac that this was written on has none. What it does
  is held by the unit tests, which stand in for the demo and the GPU's times. The line on the screen while it measures is to be looked
  at with #1762 (an iPhone or an iPad) and #1763 (a Mac that traces rays).
- Whoever starts a version from before this one again finds the search there with its default ranking and target: the own ones are no
  longer in `config.cfg`.
- A player can no longer rank what to give up first, nor aim at a rate that no preset has, 90 for example. The sliders and lists of the
  menu do that by hand.

## The texts that still name it

Decision records keep their words. [0014](../decisions/0014-no-performance-gating.md) tells that the optimizer was asked for with that
decision, and names its starting point in an answer about default settings. [0021](../decisions/0021-who-owns-a-line-and-a-setting.md) names

- `optimize_rank`, in the list of faults, in the table of the slices and in the text of slice 3;
- the run of "fit 3D resolution" and its function `Optimize_FitFromMenu`, in the text of slice 3 and in the present tense;
- `RTP_SaveRows`, which is a part of `RTPreset_Save` now, twice, and the set `before-optimize`, which nothing writes any more and
  which still loads;
- "the optimizer sets `timedemo`", in the table of what `tests/check-setting-owners.sh` finds. The case is there still, with the
  measurement (`Opt_Speed`) in the search's place.

Both decisions stand without the search. Older runbooks and reviews are as they were.
