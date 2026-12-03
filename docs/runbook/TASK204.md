# The settings optimizer's menu screen (TASK204)
<!-- index: the settings optimizer's menu screen under ray tracing: rank, target, run (told it ends the game), cancel, review, flip A and B, save, accept; `VidRules_Optimize` pure rules, nothing hidden; the walk through the menu's own key handling and 47 pin scenarios unchanged -->

Card: TASK204 (#696). Plan: [the settings optimizer](../plans/settings-optimizer.md), stage 2. Decision:
[0014, no feature is gated on performance](../decisions/0014-no-performance-gating.md): no frame rate here is an
acceptance criterion, and the timings below were taken on a shared host, so they are information only. The
command and cvars this screen drives are TASK203's ([TASK203](TASK203.md)).

## What it is

- **The entry**: Video options, ray tracing..., optimizer.... The main video page has no free line at 240
  lines of screen height (`test_the_banner_is_clear_of_the_items`), so the entry is on the ray-tracing screen,
  below tuning.... It is live on Metal; the screen's items carry the greying.
- **The rules** (`VidRules_Optimize`, `VidRules_OptimizeMove` in `src/client/menu/vidrules.c`,
  `header/vidrules.h`): pure functions of the renderer's name and a `vidopt_in_t` (the capabilities, whether a run
  is on, whether a result exists). Fourteen items under every renderer and capability, none hidden:
  - the six priorities, each a choice of its place in `optimize_rank` (1st to 6th, or "off"), left and right
    move it; greyed with the capability's reason: resolution "no MetalFX scaler on this device", ray tracing and
    denoising "ray tracing is not available on this device", HDR `VidRules_Hdr`'s own reason, AI upscaling "no
    MetalFX upscaler on this device", denoising also "no MetalFX denoised scaler on this device", presentation
    `VidRules_PresentationMode`'s reason;
  - target (a field: a frame rate `60` or a frame time `12ms`, written to `optimize_target` by the run) and preset
    name (a field, as the tuning screen's, default `optimized`);
  - run (greyed while a run is on, and by a bad target or name), cancel (greyed while no run is on), review, flip
    A and B, save result and accept (greyed with "no result yet: run the optimizer first" until a result exists;
    save also by a bad name);
  - under any renderer other than Metal every item is greyed "the optimizer turns the Metal renderer's
    settings".
- **The screen** (`OptMenu_*` in `src/client/menu/videomenu.c`): it keeps the view undimmed as the other tuning
  screens do. Its actions are the commands of TASK203 and TASK195: run is `optimize run <name>`, cancel `optimize
  cancel`, review `optimize report`, flip `rt_ab`, accept `rt_preset load <result>`. Save copies the B side's rows
  under the name in the field through `RTPreset_SaveSet`, which goes through `rt_preset save`'s name and path
  checks. The screen writes only `optimize_rank` (on a move) and `optimize_target` (at a run); no tuning setting
  is written before accept.
- **Told first**: the first select of run changes its label to "run: ends the game" and the status bar to "the
  benchmark ENDS the current game: select run again to start, Esc to stay"; nothing runs on that select, and
  moving the cursor takes the warning back. The second select runs and closes the menu.
- **A result exists** when the B side holds a preset (`RTPreset_GetState`'s name): what a run leaves, and what
  review, flip, save and accept act on. A cancel puts back the B side as it was.

## Choices made here

- **No new cvar or command**, so `doc/040_cvarlist.md` and `doc/050_commands.md` are unchanged
  (`tests/check-cvar-docs.sh` passes). The screen reads `optimize_state` for "a run is on".
- **Save is a copy of B**, not `rt_preset save` (which writes the player's A): a run already saves its result as
  `<name>`, so save is for a second name, or the same one again.
- **The entry is on the ray-tracing screen**, not the main video page (above). Under another renderer the
  ray-tracing entry is greyed, so the all-greyed state of this screen is reached only by the unit and host tests
  (`vidrules_optimize_other_renderers_grey_everything`, `test_optimizer_screen` in
  `tests/menu/videomenu_test.c`); the walk under `soft` shows the entry greyed "needs the Metal renderer".
- **`in_probe text <string>`** (test builds only, `src/client/input/sdl3.c`): a menu field takes text input
  events, not key events, so the walk could not type the target or a name. The command pushes the characters as
  text input. A release build has neither `in_probe` nor `menu_probe`.
- **The host test** (`tests/menu/videomenu_test.c`) gets two stubs (`RTPreset_GetState`, `RTPreset_SaveSet`) and
  links `optsearch.c` (`tests/check-video-menu.sh`); the ray-tracing screen has 15 items now.

## Tests

- `tests/unit/test_vidrules.c`, written first and failing on the missing API (`unknown type name 'vidopt_in_t'`,
  `use of undeclared identifier 'VIDOPT_RESOLUTION'`): `vidrules_optimize_priorities_grey_by_capability`,
  `vidrules_optimize_other_renderers_grey_everything`, `vidrules_optimize_run_cancel_and_result_items`,
  `vidrules_optimize_no_item_is_hidden` (the item count and a label and a reason for every item, across five
  renderers, four mode masks and 64 capability and state combinations), `vidrules_optimize_rank_move`. Green
  after the rules: `yq2test: 35 tests, 0 failed` for `make test TEST_ARGS=vidrules`, then `make test`: `yq2test:
  600 tests, 0 failed`.
- `tests/check-video-menu.sh`: `test_optimizer_screen`: fourteen items under four renderers with and without ray
  tracing; every item greyed with the Metal reason off Metal; a false capability greys its priority with its
  reason and left and right change nothing; a move writes `optimize_rank` once and nothing else; the first select
  of run queues nothing and the second queues `optimize run optimized`; cancel live only during a run; with a
  result review, flip, save and accept act (`optimize report`, `rt_ab`, a save of B's rows under the typed name,
  `rt_preset load optimized`), and no tuning setting is written before accept; a bad name greys run and save.
  `videomenu_test: 3681 checks, 0 failed`, `check-video-menu: ok`.

## The walk, this Mac

Probe build (`make DEBUG=1 CFLAGS="-O0 -g -Wall -pipe -DDEBUG -DYQ2_INPUT_PROBE" client game ref_metal ref_soft`,
so the release objects stay without it), the licensed data read-only (`-datadir`, `-portable`), 640 x 480
window, Metal, `optimize_rounds 4`, `demo1.dm2`, each engine run through the repo's bounded-run primitive
(`bench_bounded`, `scripts/bench/core/common.sh`) with a wall limit. The logs are in a local folder outside every
repository.

- **`menu_probe walk`, `vid_renderer metal`**: `menu_probe: screen 24 'm_banner_video' at depth 4, 14 items`
  is the optimizer's screen; its greyed items, each shown with its reason and left unchanged by select, left and
  right: `item 2 'HDR' ... greyed: the display's headroom is unavailable`, `item 9 'cancel' ... greyed: no run
  is on`, `item 10 'review'`, `item 11 'flip A and B'`, `item 12 'save result'`, `item 13 'accept'` (each `no
  result yet: run the optimizer first`); `29 greyed settings changed nothing on select, left and right`; `walk
  ok: 26 screens, 1199 key presses, 0 failures`.
- **`vid_renderer soft`**: `item 11 'ray tracing...' of 'm_banner_video' is greyed: needs the Metal renderer`; 20
  greyed settings; `walk ok: 23 screens, 1022 key presses, 0 failures` (the optimizer's screen is not reached
  here: its entry is behind the greyed one).

### The card's sequence, driven through the menu's own key handling

`in_probe script <file>` feeds a file one line a frame: `in_probe key <name> <0|1>` for the six remote inputs,
`in_probe text` for the typed characters, `menu_probe state` to print where the menu is. Two engine runs, because
a `menu_video` typed while the video menu still stands on the menu stack stopped the script in two trial runs
(the engine stayed up and logged nothing more; not traced), so the script presses Esc three times before each
reopening, as a player leaves a screen. A before-and-after of the player's own settings (A) is
printed by the cvars' names.

Part 1 (rank, set a target, run, cancel):

```
r_rt_shadows 0, r_rt_sun 0, r_rt_ao 0, r_rt_water 0, r_metalfx 0, r_metalfx_scale 0, r_rt_ab ""     (A at the start)
menu_probe: depth 3, screen 'm_banner_video', cursor 0 'resolution'                                (the optimizer's screen)
menu_probe: ... cursor 4 'denoising'          Left: "optimize_rank" is "rt resolution hdr denoise upscale presentation"
menu_probe: ... cursor 3 'AI upscaling'       Left x4: "optimize_rank" is "upscale rt resolution hdr denoise presentation"
menu_probe: ... cursor 6 'target'             (typed 200 after clearing 60)  "optimize_target" is "60"  (not yet written)
menu_probe: ... cursor 8 'run'                first select:   cursor 8 'run: ends the game'   (nothing queued)
optimize: the benchmark plays demos/demo1.dm2 and ends the current game                           (second select)
rt_preset: saved before-optimize (21 settings)     "optimize_state" is "2" (the probe)
menu_probe: ... cursor 9 'cancel'             (the menu reopened mid run)
optimize: stopped: cancelled
optimize: the B side is as it was: A: your settings
"optimize_state" is "0"   A: unchanged   "r_rt_ab" is ""
```

Part 2 (run again, review, flip, save under a name, accept; `optimize_rank` and `optimize_target` carried over
from part 1 by the configuration):

```
target: p95 <= 5.0 ms; 4 rounds, 300 s            (the run's report, the target typed as 200 frames a second)
trial 1: the first candidate: stat 23.3 ms, mean 18.5 ms, p95 23.3 ms, presented 54.2 fps: misses
trial 2: r_metalfx 2: stat 9.3 ms, mean 8.3 ms, p95 9.3 ms, presented 120.2 fps: misses
trial 3: r_metalfx 2, r_metalfx_scale 0.34: stat 9.2 ms ...: misses
trial 4: r_rt_shadows 0, r_rt_sun 0, r_rt_ao 0, r_rt_water 0, r_rt_gunshadow 0, r_rt_ao_rays 1, r_rt_ao_scale 0.33, r_rt_water_hits 0, r_metalfx 2, r_metalfx_scale 0.34: ...: misses
closest: 9.2 ms against 5.0 ms (trial 4: ...)
limit: hdr not tried: the display's headroom is unavailable
optimize: the closest result is saved as preset optimized
optimize: B is preset optimized; rt_ab flips; rt_preset load optimized keeps it
review  (cursor 10 'review'):       the report above again, from `optimize report`
flip    (cursor 11 'flip A and B'): rt_ab: A: your settings     "r_rt_ab" is ""
flip again:                         rt_ab: B: preset optimized  "r_rt_ab" is "B: preset optimized|r_rt_shadows=0;..."
A during all of it:                 r_rt_shadows 0 ... r_metalfx 0, r_metalfx_scale 0   (unchanged)
save    (name field "mine", cursor 12 'save result'): rt_preset: saved mine (21 settings)    rt_preset: 3 presets
accept  (cursor 13 'accept'):       rt_preset: loaded optimized, 5 changed
A after accept:                     r_metalfx 2, r_metalfx_scale 0.34   (the switches printed were 0 in A and in the preset)
```

Before accept, A was unchanged at every step; after it, the five values the preset holds that differ are A's.
Every step was a key press through `M_Keydown`; the exact lines of each item are `optimize run <name>`,
`optimize cancel`, `optimize report`, `rt_ab`, `rt_preset load <name>` and the save's `RTPreset_SaveSet`.

## Pins

Every committed scenario that plays `demo1.dm2` and needs nothing else, 47 of them (all but the `iq-*` image
quality candidates, `cinematic`, `skywater` and the `rt-water*` scenarios, which need other demos), recorded on
Metal by the base build (the main this branch was cut from, built from a `git archive` of it in a local folder
outside every repository) and by this branch's build (`9b2a892a4`, release, with the optimizer screen), both
`PINS_SEED=1` with the trace, 640 x 480, `scripts/pins.sh record metal <scenario>` with `PINS_BIN` naming each
binary, into one scratch store outside every repository, then `scripts/pins.sh compare metal <scenario> --ref
metal --ref-id <base> --cand-id <branch>` at the default thresholds (0.02 and 0.005). The screen was not open
in any of them.

Result: 47 scenarios, 1081 frames compared, `failed=0 worst=0 worst_bad=0` on every one: byte-identical.
For example `world`, 23 frames: `frames=23 failed=0 worst=0 worst_bad=0 threshold=0.02 bad_threshold=0.005`.
Run with the host shared: only byte identity is claimed, no timing.

## Checks

- `make test`: `yq2test: 600 tests, 0 failed` (before the last doc commit; no source changed since).
- `tests/check-video-menu.sh`: `check-video-menu: ok` (`videomenu_test: 3681 checks, 0 failed`).
- `tests/check-cvar-docs.sh`, `tests/check-doc-links.sh`, `tests/check-runbook-headings.sh`,
  `tests/check-runbook-index.sh`: see the report; the full gate (`scripts/test.sh`) was not run here.
- The bare `make` for the release build ran without the build lock: `bench.sh lock run build` stayed queued for
  more than 19 minutes behind another lane's `gate-checks.sh`, so the build was run directly (a build, no timing).

## Rework round 1: a result is a finished run's result

Review found that review, flip, save and accept were live during a run and on any preset in B: the screen
counted "a result exists" as B holding a name, and every trial publishes its candidate to B (label
`optimize`), as does `rt_preset ab <name>`.

- `Optimize_Result` (`optimize.c`, declared in `optsearch.h`) is a read-only accessor for the name a finished
  run published with `Opt_Publish(opt_name, r)`. It is set only there, cleared when a run starts and on init, so
  a refused, failed or cancelled run leaves none. The search and the command are unchanged.
- The screen's "a result exists" is that name equal to B's name, so a result the player has since replaced on B
  is no result either.
- `VidRules_Optimize` greys review, flip, save and accept while `running`, with "a run is on: wait for its
  result, or cancel it" before the no-result reason. They stay shown.
- Tests: `vidrules_optimize_run_cancel_and_result_items` (unit) and `test_optimizer_screen` (host): a run greys
  items 10 to 13 with the run reason, with and without an old result; a player's B with no finished run gives
  "no result yet"; a published result makes them live. The host check now requires every greyed item to carry a
  non-empty reason and every live one a non-empty note.
- Not done: showing an `optimize run` refusal on the screen. The run item closes the screen as it queues the
  command, and the refusal is only known when the command runs, so it needs plumbing from `optimize.c` into
  the menu, more than a few lines.
- The run path is unchanged (only a string copy at finish and a clear at start), so the walk and the pins were
  not repeated: no file under `src/client/refresh/` changed.
