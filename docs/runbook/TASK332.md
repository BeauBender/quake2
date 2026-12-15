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
  (`M_Menu_Main_f`); while a run is on, the result screen in its running state is pushed over it.
- `r_rt_ab` is created without `CVAR_ARCHIVE` and `RTPreset_Init` empties it at every start, so the B side never
  outlives the process; the tuning cvars are written only by `RTPreset_Load`.

## What was done

- **Texts, pure** (`vidrules.c`): `VidRules_OptimizeText` (running, met, not met, nothing to change, kept,
  failed with the reason wrapped at a space, cancelled, none), `VidRules_OptimizeChanges` (a preset row's menu
  label, the player's value and the result's as the menu names them, compared as numbers where both are) and
  `VidRules_OptimizeChoice` (the four items' greying and reasons).
- **The run's end** (`optimize.c`): `Optimize_FromMenu` marks the next run; `Opt_End` records how a run ended,
  a refusal of the menu's run included; `Optimize_View` gives the screen its input and the rows taken when the
  result was published; `Optimize_Choose` is open (the result on B again), keep (`RTPreset_Load`, then B as
  before the run), flip (`RTPreset_AB`) and back (B and A/B as before the run), each only while the result is
  on B. The console lines are unchanged: `Opt_Inputs` returns its reason and `Opt_Refuse` prints the same line.
- **The screen** (`videomenu.c`, `M_Menu_OptimizeResult_f`): its lines, at most six changed settings and "and
  N more", then keep, flip, cancel the run and go back. Its close hook, which `M_PopMenu` and `M_ForceMenuOff`
  run for every way out, chooses back. "review" on the optimizer's page opens it once a run has ended.
- **During a run**: one line at the top left of the 3D view (`SCR_DrawOptimize`, `cl_screen.c`), the running
  text, drawn in the probe and every trial alike; not under a menu.
- **Not persisted.** What the screen flips and puts back lives only in the process; after a restart
  `rt_preset load <name>` still accepts the saved result.

## What is not done

- "before" is the first timed trial, every ranked setting at its top, not the player's own settings: the
  optimizer never times those. Timing them needs one more play of the demo per run (a new card).
- The in-run line is drawn over the timed frames; it costs every trial the same.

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
  "scaler: none -> spatial", "MetalFX scale: 0.00 -> 1.00". Flip gave `rt_ab: A: your settings` and "in use:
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
