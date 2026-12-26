# TASK338: "before" on the optimizer's result screen is the player's own settings

TASK332's result screen showed the first timed trial, every ranked setting at its top, as "start". The
optimizer never timed the settings the player had. This card times them once per run, after the probe and
before the first trial, and the screen compares against that. The design is in the plan's sections 3.1, 5.2
(step 4) and 5.4 ([settings-optimizer.md](../plans/settings-optimizer.md)). The readings of the card's three
open words are INFORM30 (#1305).

## The trace

- `Opt_Run` (`optimize.c`) plays the probe at once (`Opt_Begin(OPT_STATE_PROBE, ..., 1)`). Each later play is
  queued as `optimize _play` and starts in `Opt_PlayQueued`.
- `Optimize_DemoEnd` (`CL_Disconnect`, `cl_network.c`) ends each play. Before this card, the probe branch
  initialised the search with the probe's hints and duration (`probe_seconds`) and queued trial 1. A trial
  branch measured the frames (the 90% frame check against the probe, the warm-up, `OptSearch_Stats`, the
  presented rate) and handed them to `OptSearch_Record`.
- The search's own time cap (`Measure` in `optsearch.c`) adds `probe_seconds` and each trial's `seconds`. The
  wall-clock cap (`Opt_Check`) counts from the command and covers every play.
- `Opt_Publish` with an empty candidate calls `RTPreset_PublishSet` with no row. That puts every row's value
  on B as A has it, or the row's default where a preset may not hold the value. This is the A that
  `Opt_KeepRows` reads for the list's "before" column.

## What was done

- **The play of the player's settings** (`optimize.c`). It comes after the probe. Side A is put on B with no
  candidate, and `optimize_state` stays `1`, so the renderer and the cvar's meaning do not change. A flag,
  `opt_yours`, marks the play.
  - It is measured by `Opt_Measure`, the trial measure moved into one function that both kinds of play use.
  - Its seconds are added to `probe_seconds` before `OptSearch_Init`, so the search's time cap counts them.
  - It is not recorded as a trial, so `optimize_rounds` still counts trials only.
  - A failure in it goes through `Opt_Fail` with no trial measured, the path of a failed probe: no report, and
    B and the A/B state put back.
  - The console prints `optimize: your settings: stat ...: meets` (or `misses`), and `optimize report` starts
    with that line.
- **The screen** (`vidrules.c`):
  - "before: X ms (Y fps), your settings" replaces the "start" line.
  - When the player's settings meet the target by the search's rule (`start_ms <= target_ms`, with `start_ms`
    above 0), the line ends ": they meet the target". The fourth line then reads "no change is recommended;
    in use: ...". The text stays at 4 lines, so the screen is still at most 19 rows.
  - `VidRules_OptimizeCursor` puts the cursor on "go back" in that case, and on the first live item otherwise.
    `M_Menu_OptimizeResult_f` uses it. Keep stays live.
- **While it runs.** The running text names the probe, then the player's settings ("your settings (timed),
  then at most N trials"), then each trial. The text has two lines in each play, as in a trial, so that play
  pays the same for the in-run line.
- **Before the start.** The run item reads "ends the game; one more play, as long as a trial, times your
  settings". Its warning (`VIDOPT_ARMED`, 75 characters) reads "ENDS the game; one more play, as long as a
  trial: select run again to start". The console line at the start says the same. Both texts of the menu are shorter
  since [TASK384](TASK384.md): a help line has 40 letters.
- **Docs.** The plan (3.1, 3.3, 5.2 step 4, 5.4, 10), `doc/030_configuration.md`, `doc/040_cvarlist.md`
  (`optimize_state` 1) and `doc/050_commands.md` (`run` and `report`).

## Existing tests given the extra play

In `tests/unit/test_optimize.c`, the second play of a run is now the player's settings, not trial 1. Where a
test meant a trial, a `Demo(100)` for the player's settings was added after the probe, so that it still tests a
trial:

- `optimize_failed_trial_restores_b_side`: the disconnect and the renderer change.
- `optimize_demo_without_frames_fails`: a trial that draws no frame, with the best so far.
- `optimize_old_game_frames_not_counted`
- `optimize_short_trial_reports_presented`. Its check now reads trial 1's own line, because the player's
  settings' line comes first and has no present count in this test.
- `optimize_present_window_matches_stats`
- `optimize_cut_short_demo_fails`: both cases.
- `optimize_trial_shorter_than_warmup`
- `optimize_failure_reports_best_so_far`
- `optimize_timedemo_reset_fails`: the case in trial 2.
- `optimize_vid_restart_fails`
- `optimize_menu_run_shows_its_result`: trial 1 is on the screen after the player's settings.
- `optimize_failed_run_names_the_saved_preset`

Two other tests were changed in other ways:

- `optimize_stop_in_probe_or_trial_restores` runs four stopped plays instead of three: the probe, the player's
  settings, the first trial and a later one.
- `optimize_run_writes_no_tuning_cvar` allows one more play: the probe, the player's settings and at most six
  trials.

These tests are unchanged and still hold, since the second play is checked the same way:

- `optimize_menu_start_counts_the_demos_last_segment`
- `optimize_play_resets_the_servers_demo_end`
- `optimize_frame_count_tolerance`
- `optimize_demo_removed_between_trials`

## Proof

The tests were written first and committed red (7783c35b8):

- `make test TEST_ARGS="optimize vidrules_optimize"` gave `yq2test: 55 tests, 7 failed`.
- `tests/check-video-menu.sh` at that commit failed on the warning, the cursor and the "no change is
  recommended" line at every screen size.

After the change:

- `make test TEST_ARGS="optimize vidrules_optimize"`: `55 tests, 0 failed`.
- `make test`: `yq2test: 804 tests, 0 failed`. The `FAIL runner_expect_exit_signalled` line is the runner's own
  self-test.
- `tests/check-video-menu.sh`: ok. With the player's settings meeting the target, the result screen is still
  15 lines and 4 items at 320x240, 640x240, 640x480, 640x360 and 1280x960.
- `tests/check-cvar-docs.sh`, `check-doc-links.sh`, `check-runbook-index.sh` and `check-runbook-headings.sh`:
  ok.
- `make client ref_metal`: built.

## What is not done

- No run on a Mac with game data was made in this lane.
- The added play's time is stated as "one more play, as long as a trial", not in seconds (INFORM30).

## Owner's steps, on a Mac with ray tracing

1. Ray tracing > optimizer...: the run item's status bar names the added play. Select run once, and the
   warning says it again.
2. Start the run. The line at the top left shows the probe, then "your settings (timed)", then the trials.
3. At the end, "before" is your settings' frame time. Set a low target (say 30) and run again. The screen says
   your settings meet it and recommends no change, the cursor is on "go back", and keep still works.
4. `optimize report` starts with the `your settings:` line.
