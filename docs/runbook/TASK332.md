# TASK332: the settings optimizer ends on a result screen

Reported by the owner: a run "dumps to a console with no feedback on what it changed". The plan's section 5.4
([settings-optimizer.md](../plans/settings-optimizer.md)) is the design; this is what was done and shown.

## The trace

- The menu's "run" queues `optimize run <name>` and closes the menu (`OptRun`, `videomenu.c`). The probe plays
  at once inside the command (`Opt_Begin(..., 1)`); each trial is queued as `optimize _play`.
- A demo's end reaches `CL_Disconnect` (`cl_network.c`), which calls `Optimize_DemoEnd` and right after it
  `M_ForceMenuOff`. A screen pushed in `Opt_Finish` would be closed in the same call, and the client is then
  `ca_disconnected`, so the console fills the screen: that is what the owner saw.
- `CL_Frame` (`cl_main.c`) runs `Cbuf_Execute` and then `Optimize_Tick` on every client frame, in every
  connection state. The screen is opened there, on the first tick after the run ended (`opt_show_due`).
- A key during the demo is Esc (`cl.attractloop`, `cl_keyboard.c`), and Esc in the game opens the main menu
  (`M_Menu_Main_f`); while the menu's run is on, the result screen in its running state is pushed over it. Not
  during a console run: `CL_Disconnect` at its end calls `M_ForceMenuOff` right after `Optimize_DemoEnd`, and
  the screen's close hook would take that run's result off B.
- `r_rt_ab` is created without `CVAR_ARCHIVE` and `RTPreset_Init` empties it at every start, so the B side never
  outlives the process; the tuning cvars are written only by `RTPreset_Load`.

## What was done

- **Texts, pure** (`vidrules.c`): `VidRules_OptimizeText` (running, met, not met, nothing to change, kept,
  failed with the reason wrapped at a space, cancelled, none), `VidRules_OptimizeChanges` (a preset row's menu
  label, the player's value and the result's as the menu names them, compared as numbers where both are) and
  `VidRules_OptimizeChoice` (the four items' greying and reasons).
- **The run's end** (`optimize.c`): `Optimize_FromMenu` marks the next run; `Opt_End` records how a run ended,
  a refusal of the menu's run included; `Optimize_View` gives the screen its input and the rows taken when the
  result was published; `Optimize_Choose` is open (the result on B again, and the rows taken again), keep
  (`RTPreset_LoadSet`: the result's own rows as B shows them, every other row left as it is now; then B as
  before the run), flip (`RTPreset_AB`) and back (B and A/B as before the run), each only while the result is
  on B. The console lines are unchanged: `Opt_Inputs` returns its reason and `Opt_Refuse` prints the same line.
- **The screen** (`videomenu.c`, `M_Menu_OptimizeResult_f`): its lines, every changed setting (at most
  `OPT_NCV`, eleven), then keep, flip, cancel the run and go back, below the banner and above the status bar. Its close hook, which `M_PopMenu` and `M_ForceMenuOff`
  run for every way out, chooses back. "review" on the optimizer's page opens it once a run has ended.
- **During a run**: one line at the top left of the 3D view (`SCR_DrawOptimize`, `cl_screen.c`), the running
  text, drawn in the probe and every trial alike; not under a menu.
- **Not persisted.** What the screen flips and puts back lives only in the process; after a restart
  `rt_preset load <name>` still accepts the saved result.

## What is not done

- "before" is the first timed trial, every ranked setting at its top, not the player's own settings: the
  optimizer never times those. Timing them needs one more play of the demo per run (TASK338, #1282).
- The in-run line is drawn over the timed frames; it costs every trial the same.

## The review's findings

Fixed after the review, each with a failing test first:

- **Keep after a later review.** Keep loaded the whole result file (`RTPreset_Load`), so a row the player
  changed after the run and the optimizer does not turn (`r_rt_temporal`) went back to its value at the run's
  end, though flip had shown the new one and the list never named it. Keep now writes only the result's own
  rows as B shows them (`RTPreset_LoadSet`), and OPEN takes the rows again, so the list compares with the
  settings as they are (`optimize_keep_after_review_leaves_a_later_change`; red: "got 0.9, want 0.5", and AO
  listed though it was off on both sides).
- **The rows before** are read as `RTPreset_PublishSet` reads them (`RTPreset_RowValue`, since
  [FIX454](FIX454.md)): a value a preset may not hold, or that a server wrote, is the default, so the list cannot name a row keep would not change
  (`optimize_rows_before_read_as_b_reads_them`).
- **A console run with the menu open at its end** lost its result on B: Esc had pushed the screen over the
  main menu during any run, and `M_ForceMenuOff` in `CL_Disconnect` ran its close hook. Only the menu's run
  pushes it now (`Optimize_MenuRunning`; `optimize_menu_running_is_the_menus_run`, and `menukey_test` in
  `tests/check-video-menu.sh`).
- **A full menu stack** refused the screen, which was marked open all the same, so review did nothing until a
  restart. It is marked open only when it is the active menu (`M_GetActiveMenu`, no longer static), and a
  refused push takes the result off B again (`videomenu_test`).
- **A huge value** (a server may set `1e30`) was converted to `int` before any range check, which is
  undefined. The choice index is computed only within the row's steps (`vidrules_optimize_result_huge_value`;
  red under `-fsanitize=undefined`: "1e+30 is outside the range of representable values of type 'int'"; a
  plain build saturates and passes).
- **A failed run that had trials** saved its closest result as a preset without saying so on the screen: one
  line now names it, "the closest result is saved as preset NAME" (`vidrules_optimize_result_text_failed_saved`,
  `optimize_failed_run_names_the_saved_preset`).
- **The Video options names**: the MetalFX scaler reads "MetalFX scaler", off to temporal denoised, and the
  scale auto to full (a value off the steps as its number), from `VidRules_ScaleName` and
  `VidRules_ScalerName` in `vidrules.c`, which the Video options menu now takes its own names from
  (`vidrules_optimize_result_video_menu_names`). The other rows keep their tuning screen's names, the only
  menu that shows them.
- **Every change listed** (the spec review): the list stopped at six with "and N more", though criterion 3,
  `doc/030_configuration.md` and section 5.4 say each. A result sets at most `OPT_NCV` (eleven) settings and B
  differs from A only there, so the screen's line array holds its text and `OPT_NCV` more (a static assert),
  every change is listed and "and N more" is gone. The screen is placed below the banner and above the status
  bar, without the blank row before the items where it would not fit: at a virtual height of 240 the longest
  list and the items are 19 rows, 190 units, the room there (`test_optimizer_result_lists_every_change` in
  `videomenu_test`, eleven changes at five screens; red: five not listed, "and 5 more", the first line at 40,
  over the banner, which ends at 42).

Mutants of these fixes, each applied, built a second after the edit and run (`TEST_ARGS="vidrules_optimize
optimize"`, `tests/check-video-menu.sh`, or for the conversion a `-fsanitize=undefined` build of `vidrules.c`
with the test's input); all 21 killed: `Optimize_MenuRunning` without the menu's mark; the rows before without
`RTPreset_ValueOk`; OPEN not taking the rows again; keep loading the whole file; the saved name not recorded,
and not cleared by the next run; `RTPreset_ValueOk` accepting anything; `RTPreset_LoadSet` writing nothing;
no saved line; no range check before the conversion, its high bound short by one, its low bound past the
minimum; the scale, the scaler's values and its label by the tuning names; `M_Menu_Main_f` over a console run;
a refused push leaving the result on B, or marked open; the scale's "custom", the scaler's names and the
scale's names not taken from `vidrules.c`.

## Proof

Red, 3a77c3123 (the tests against stubs), `make test TEST_ARGS="vidrules_optimize_result optimize_menu_run"`:
`yq2test: 9 tests, 9 failed`. Green from d3c7efc09 on; the whole suite and the checks are pasted in the pull
request from its last commit.

45 mutants, each applied to the tree, built (with a second between the edit and the build, so make sees it) and
run with `TEST_ARGS="vidrules_optimize optimize"`; all killed:

- `VidRules_OptimizeText`: the probe line for a trial, the running second line, mean and `pN`, met and not met,
  the start line at 0, the kept line, nothing to change, the plural, the side, the failure's reason, the
  cancelled line; the wrap at a non-space, with no limit, without skipping the space.
- `VidRules_OptimizeChanges` and its helpers: a number with text after it, compared as text only, as numbers
  only, a line written past `max`; the AO scale as a plain choice, on and off swapped, the format ignored, a
  step past the last.
- `VidRules_OptimizeChoice` and its label: the first label, cancel, back during a run and after a result,
  keep and flip live while running, with no result, once kept and with nothing to change, an item it has not.
- `optimize.c`: never shown, a console run shown, the menu's mark kept for a later run, a refusal not shown,
  a cancel told as a failure, met not told, back that does not restore or repeats, keep that loads nothing,
  open over a keep, a choice with the result off B, the trial number off by one, the side without B.

A first pass wrote the next mutant in the same second as the build and reported three survivors from stale
objects; the rerun with the pause killed all three, and two tests were added for what they showed
(`optimize_back_once_with_the_same_name_on_b`, `vidrules_optimize_result_change_past_the_steps`).

## Shown on macOS

The build host (Metal on `apple5`: no ray tracing, MetalFX spatial only), the game data as
`doc/020_installation.md` gives it, a client built with `-DYQ2_INPUT_PROBE` and an `in_probe script` that
presses the keys, `optimize_rounds 2`, `optimize_warmup 0`, a window of 640x480. Screenshots were looked at
and deleted; none is kept.

- From the menu (Video options > ray tracing... > optimizer... > run, twice): the probe and two trials played;
  the line at the top left read "optimizer: the probe (untimed), then at most 2 trials". `menu_main` during
  the run put the screen over the main menu with "cancel the run" live (the run paused under the menu, as
  the main menu already pauses a demo).
- At the end the screen opened by itself (`key_dest 3, depth 1, cursor 0 'keep the result'`): "target 60 fps
  (16.7 ms, p95): met", start and result 1.1 ms, "it changes 2 settings; in use: the result (after)",
  "scaler: none -> spatial", "MetalFX scale: 0.00 -> 1.00" (since the review these read "MetalFX scaler:
  off -> spatial" and "MetalFX scale: auto -> full"). Flip gave `rt_ab: A: your settings` and "in use:
  your settings (before)"; Esc left `r_rt_ab` empty, as before the run.
- A console run opened nothing. "review" on the optimizer's page opened the screen and put the result on B
  again; keep printed `rt_preset: loaded optimized, 2 changed`, left `r_rt_ab` empty, and the screen said
  "kept; the preset before-optimize undoes it"; `rt_preset load before-optimize` put both back.

Not shown: a run that failed, the rows of the ray-traced effects (this GPU has none), "not met", the screen on
iOS (built by `tests/check-ios.sh`, not run), and a quit with the screen open (argued from `r_rt_ab` and
`RTPreset_Init` above). Over the console of a disconnected client the screen's text is legible but busy.

## Owner's steps, on a Mac with ray tracing

1. Video options > ray tracing... > optimizer..., set a target your Mac cannot reach with every effect, run.
2. Watch the line at the top left; press Esc once: the screen with "cancel the run"; Esc again to go on.
3. At the end: the screen shows not met or met, the changes by name. Flip a few times and watch the view.
4. Go back: every setting as before. Review: the same result; keep: the result is your settings.
5. Run again and cancel it: the screen says it was cancelled and nothing changed.
