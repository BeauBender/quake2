# `optimize run` follow-ups (TASK207, TASK255)

Cards: TASK207 (#718), TASK255 (#890). Plan: [the settings optimizer](../plans/settings-optimizer.md). Parent: [TASK203](TASK203.md).
Decision: [0014, no feature is gated on performance](../decisions/0014-no-performance-gating.md): no frame rate here
is an acceptance criterion.

## What changed

- **An error inside the play call** (`Optimize_TickAt`): a tick that still sees `opt_in_play` set fails the run with
  "an error inside the play (the console has it), so no demo started", B, the A/B state and `timedemo` put back.
- **The old game's frames** (`Optimize_FrameAt(us, serverdata)`, `Optimize_Frame(cl_serverdata_count)`):
  `cl_serverdata_count` counts the `svc_serverdata` messages `cl_parse.c` has parsed. `Opt_PlayQueued` keeps it at the
  play, and a frame that still has that value is left out, so a probe or a trial is made only of frames drawn after
  its own demo's serverdata. The count of frames starts again at each later serverdata.
- **The loading plaque** (`cls.disable_serverdata`, was `disable_servercount`): the plaque ends at the first frame
  after another serverdata message, not after another `cl.servercount`. A demo carries the servercount it was recorded
  with, so the same demo played again never ended it and nothing was drawn until the demo's end or the plaque's 120 s.
- **The loading plaque, for every player**: it ends at the first frame after another `svc_serverdata`, where it used to
  wait for another servercount. So a demo played again right after itself, with or without the optimizer, now shows,
  where it used to stay behind the plaque ("Who uses the plaque" below).
- **The tuning screen's `r_metalfx_scale` row** is labelled `MetalFX scale`, as on the video page (it was `scale`, under
  `scaler`).
- **A cut-short demo** (`Optimize_DemoEnd`): the probe (TASK255) and a trial count only when `SV_DemoEnd()` says `DEMOEND_MARKER`;
  `DEMOEND_CUT` fails with "the demo file ended before its end marker", `DEMOEND_NONE` (a player `disconnect`, the
  demo's own text) with "a disconnect came before the demo's end". `SV_DemoEndReset()` (new, `sv_send.c`) runs before
  each play so an earlier trial's marker is not read. The 90 % band stays as a backstop.
- **Found by the real run, fixed**: a trial that finished the demo in less than `optimize_warmup` (run 1, trial 4:
  689 frames in 1.0 s against 2 s) failed the run with "no frame was left after the warm-up". The warm-up now leaves
  out at most the first half of the trial. The review found the cap reached the frame statistics only: the present
  rate still waited for the full, uncapped warm-up, so a trial shorter than `optimize_warmup` reported `presented 0.0
  fps` (run 2, trial 2: 689 frames in 0.1 s) and one between 1x and 2x measured it over a later window than the frame
  times. Now `metal_presented` is kept with each counted frame and the present rate runs from the frame before the
  first one the statistics keep, to the last: one warm-up for both.
- The probe prints `optimize: the probe's cost hints: <metal_rt_cost>` (or "gave no cost hints").
- `doc/050_commands.md` says a local multiplayer game fails the run at once.

## Traces

- **ERR_DROP out of `Opt_PlayQueued`**: `Opt_PlayQueued` sets `opt_in_play = 1`, then calls `Opt_EnginePlay`, which
  calls `SV_Map`. `Com_Error(ERR_DROP)` (`src/common/clientserver.c`) runs `SV_Shutdown`, `CL_Drop` (so
  `CL_Disconnect` and `Optimize_DemoEnd`, which returns at once because `opt_in_play` is set) and then
  `YQ2_LONGJMP(abortframe)`. Before the rework that return also needed `opt_nframes` to be 0, which it is not when the
  plaque drew a frame of the old game first: that frame was then taken as the whole probe. The line `opt_in_play = 0` after the call never runs, so the flag stays set. The next
  `Optimize_Tick` (in `CL_Frame`, which never runs inside the play call) is the first code to see it.
- **Where frames are counted**: `V_RenderView` (`cl_view.c`) calls `Optimize_Frame` in the `cl_timedemo` block, once
  `cls.state == ca_active` and `cl.refresh_prepped`. A frame of the game the run began in passes both while the demo
  loads when `SCR_BeginLoadingPlaque` returns early (console open or `developer` set), so it is counted before the
  demo's serverdata. `cl.servercount` is not the signal: a demo carries the serverdata it was recorded with (`SV_New_f`
  sends the demo file, and `cl_parse.c` reads `cl.servercount` from it), so it is not bumped by `SV_SpawnServer` and
  can equal the old game's, as when the run starts during the attract loop's `demo1.dm2`, the default
  `optimize_demo`. `cl_serverdata_count` (new, `cl_parse.c`) goes up at every `svc_serverdata` parsed, so the demo's
  own first frame always differs from the old game's. A demo recorded across a level change holds more than one
  serverdata: the count starts again at each, and the probe and every trial time only the last segment, the same for
  all of them.
- **A start from the menu during the attract loop**: `OptRun` queues `optimize run` and closes the menu, so
  `key_dest` is `key_game`. `SV_Map` calls `SCR_BeginLoadingPlaque`, whose `SCR_UpdateScreen` draws one frame of the old
  game inside the play call, then sets `disable_screen`. `CL_Changing_f` calls it again when the client reads
  "changing": ending the plaque right after `SV_Map` would only let that second call raise it again (with the old
  game still active), which is why the plaque's own test was changed and `Opt_EnginePlay` was not.
- **Who uses the plaque.** It is raised by `SV_Map`, `SV_InitGame`, `CL_Changing_f`, the cinematic player and the
  `loading` command, and ended by `CL_ParseFrame`, `CL_Drop`, the console, the menu, the cinematic player and
  `Qcommon_Startup`. Two read what the plaque remembered: `CL_ParseFrame`, and `CL_Drop`, which leaves the plaque of
  the initial game start up. The menu's `StartGame` marks that start by setting `cl.servercount` to -1 before it
  queues the new game, and the plaque keeps the mark in a field of its own, `cls.disable_initial`. Apart from that
  and a disconnect, which zeroes it, `cl.servercount` is set only where `cl_serverdata_count` goes up, so every plaque
  that ended at another servercount still ends at the same frame. (A server that sends frames after a `connect` and
  never a serverdata now leaves the plaque up until its 120 s limit; it could always do that with `loading`.) `disable_screen` is also read by the screen update, the mouse grab,
  Escape and the sound mixer, and `vid.c` sets it for a renderer change.
- **A demo that ended and one cut short**: `SV_SendClientMessages` calls `SV_DemoCompleted(DEMOEND_MARKER)` on the
  end marker and `DEMOEND_CUT` on a file that ends early; it sets `sv_demoend` before `SV_Nextserver`, hence before the
  client's `CL_Disconnect`. A player `disconnect` or the demo's text goes through `CL_Disconnect` alone and leaves it
  `DEMOEND_NONE`. Nothing reset it between demos, hence `SV_DemoEndReset`.
- **A local multiplayer game**: `Opt_EnginePlay` calls `SV_Map` directly (not `SV_Map_f`, which sets `ss_dead`), so
  `SV_InitGame` and its `CL_Drop` do not run for a live server. `optimize run` sets `timedemo 1` and plays inline from
  the console; the same frame's `CL_FixCvarCheats` runs after `Cbuf_Execute`, before the demo's serverdata arrives, and
  the old configstrings still say `maxclients` above 1, so it resets `timedemo` and `Optimize_Tick` fails the run.

## Checks

- `make test TEST_ARGS=optimize`: `optimize_error_in_play_fails_at_next_tick` (an error by `longjmp` out of the play
  hook), `optimize_old_game_frames_not_counted`, `optimize_cut_short_demo_fails`, `optimize_trial_shorter_than_warmup`.
  Each failed first: the three of the card on the unchanged behaviour (still running, no reason; probe of 120 frames
  made the 100-frame trial "a disconnect"), the fourth with "no frame was left". `test_optimize.c` was already linked.
- The rework's, red before its fix: `optimize_probe_of_old_frames_only`, `optimize_error_in_play_after_a_frame`,
  `optimize_stop_in_probe_or_trial_restores`, `optimize_play_resets_the_servers_demo_end` (the server's own
  `SV_DemoEnd`) and `cl_plaque_ends_after_serverdata_of_the_same_servercount`.
  `cl_serverdata_count_goes_up_by_one` and `optimize_menu_start_counts_the_demos_last_segment` were green on it and
  hold the parts that were right. Fourteen mutants, each with its objects and the test binary built again, all fail the
  suite: the reset of the demo's end (its call and its body), the count of serverdatas, each line of the frame count,
  the two sides of the end check, the in-play return and the plaque's three.
- The second review's, red before its fix: `cl_drop_leaves_the_plaque_of_the_initial_game_start` and
  `optimize_refuses_cost_hints_out_of_range`. `cl_plaque_ends_after_the_initial_game_start` refuses the shorter fix,
  -1 kept in `disable_serverdata` itself: that plaque would end at a late frame of the old game.
- `make test`: `yq2test: 699 tests, 0 failed`.

## A real run

Bare metal Mac, Metal with ray tracing, `r_vsync 0`, `demo1.dm2`, 697 x 436 window, bounded to 600 s by the repo's
bounded-run primitive and stopped when the run ended. Logs are in a local folder outside every repository.

Run 1 (`optimize_target 200`, default ranks): ended with "no frame was left after the warm-up" on trial 4 (the
warm-up case above), after trials of r_metalfx 2 and 0 (no RT effect: it is given up last). Fixed, then run 2:

```
optimize: the probe's cost hints: shadows=2.380 sun=1.916 ao=4.058 water=0.682
target: p95 <= 5.0 ms; 4 rounds, 300 s
trial 1: the first candidate: stat 9.6 ms, mean 7.2 ms, p95 9.6 ms, presented 64.1 fps: misses
trial 2: r_rt_shadows 0, r_rt_sun 0, r_rt_ao 0, r_rt_water 0, r_rt_gunshadow 0, r_rt_ao_rays 1, r_rt_ao_scale 0.33, r_rt_water_hits 0: stat 0.3 ms, mean 0.2 ms, p95 0.3 ms, presented 0.0 fps: meets
trial 3: r_rt_ao_rays 1, r_rt_ao_scale 0.33, r_rt_water_hits 0: stat 8.9 ms, mean 6.6 ms, p95 8.9 ms, presented 65.3 fps: misses
trial 4: r_rt_shadows 0, r_rt_ao 0, r_rt_ao_rays 1, r_rt_ao_scale 0.33, r_rt_water_hits 0: stat 4.1 ms, mean 3.0 ms, p95 4.1 ms, presented 151.3 fps: meets
the round cap ended the search
result: trial 4, 4.1 ms meets 5.0 ms: r_rt_shadows 0, r_rt_ao 0, r_rt_ao_rays 1, r_rt_ao_scale 0.33, r_rt_water_hits 0
r_rt_water_hits 0: rt gave up step 1 of 9 to meet 5.0 ms
...
optimize: B is preset optimized; rt_ab flips; rt_preset load optimized keeps it
```

Run 2 used `optimize_rank rt` and `optimize_rounds 4`. What it shows: `metal_rt_cost` was written by the renderer in
the probe and read (hints order the switches dearest first: ao, shadows, sun, water); trial 1 is RT at its top;
trials 2 to 4 turn RT effects. The hint cost of a switch matches the trials: AO and shadows off took 8.9 ms to 4.1 ms.

Trial 2 (every RT switch off) drew its 689 frames in 0.1 s and reported 0.0 presented fps. The 0.0 is the warm-up cap
above, fixed. The 0.1 s is the next section.

## The 0.1 s trial and the menu start, traced (TASK255, the rework)

Two runs of the unfixed code with trace lines added in a scratch copy, through the menu's own `OptRun`, on bare metal
with the screen locked: `optimize_rank rt`, `optimize_target 200`, `optimize_rounds 2`, `r_vsync 0`, drawable 2048x1280,
bounded to 130 s or less.

**The 0.1 s is a real render.** Every RT switch off is the stock forward path. Trial 2 beside the engine's own
`timedemo` line, and the renderer's counts over the trial (the differences between two trials' ends, 706 frames with
the few around the demo):

```
689 frames, 0.1 seconds: 6821.8 fps
trial 2: r_rt_shadows 0, r_rt_sun 0, r_rt_ao 0, r_rt_water 0, ...: stat 0.2 ms, mean 0.1 ms, p95 0.2 ms, presented 118.7 fps: meets
```

| Trial | Frames ended | Command buffers completed | Skipped | Without a drawable | Draws | GPU time |
|---|---|---|---|---|---|---|
| 1, RT at its top | 706 | 704 | 0 | 328 | 57,837 | 9.56 s |
| 2, every RT switch off | 706 | 708 | 0 | 692 | 55,868 | 0.082 s |

Both clocks agree, no frame was skipped, and trial 2 made about as many draws a frame as trial 1 (79 against 82), each
frame's command buffer completing on the GPU in about 0.12 ms. (The GPU time is the sum of the command buffers' spans;
with several frames in flight they overlap, so trial 1's is longer than the trial.) [TASK161](TASK161.md) recorded the same order for
`ref_metal` without ray tracing (6,890 fps in the timedemo's 0.1 s at 1920x1080). So there is no fault in the
optimizer's clock and nothing to fix here. With display sync off a frame that finds no drawable ready is drawn and not
presented (FIX51), so most of these frames are never on the screen: `presented` is the rate a player sees.

**The locked screen** stopped nothing that was counted: the window got drawables, frames were drawn and presented, and
the trials ran to the demo's end marker. The same run with the screen unlocked was not made, so no difference in the
rates is claimed.

**The menu start during `demo1`, before the fix:**

```
TRACE plaque begin: up 0 state 4 key_dest 0 cl.servercount 67012
TRACE optimizer's first frame of serverdata 2, in_play 1
TRACE changing
TRACE plaque begin: up 1 state 4 key_dest 0 cl.servercount 67012
TRACE serverdata 3: cl.servercount 67012
TRACE first frame: plaque up 1, disable_servercount 67012, cl.servercount 67012, prepped 1
0 frames, 7.8 seconds: 0.0 fps
TRACE optimizer demo end: state 2 in_play 0 frames 1 ...
optimize: the probe gave no cost hints
```

The old game's one frame was the whole probe, the demo's serverdata repeated the servercount 67012, so the plaque
stayed up and the demo drew nothing, and the run went on to its trials. The other run began in the cinematic before
`demo1`, whose servercount differs: the plaque ended and the probe had its 689 frames.

**The same start after the fix** (the fixed code with the same trace lines, started in `demo1`, screen locked):

```
TRACE plaque begin: up 0 state 4 key_dest 0 cl.servercount 67012
TRACE a frame of the old game left out, in_play 1
TRACE changing
TRACE plaque begin: up 1 state 4 key_dest 0 cl.servercount 67012
TRACE serverdata 3: cl.servercount 67012
TRACE first frame: plaque up 1, disable_serverdata 2, cl_serverdata_count 3, cl.servercount 67012, prepped 1
TRACE plaque end: up 1
TRACE optimizer's first frame of serverdata 3, in_play 0
689 frames, 4.2 seconds: 164.6 fps
TRACE optimizer demo end: state 2 in_play 0 frames 689 span 4.184 s end 1 ...
optimize: the probe's cost hints: shadows=2.300 sun=1.637 ao=3.743 water=0.577
```

The old frame is left out, the plaque ends on the same servercount, and the probe and both trials have the demo's 689
frames. An earlier third run proves nothing about this: its scratch build had kept an object of the unfixed
`cl_screen.c`, and it started in the cinematic.
