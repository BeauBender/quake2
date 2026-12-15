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

PROOF_PLACEHOLDER
