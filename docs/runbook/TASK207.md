# `optimize run` follow-ups (TASK207)

Card: TASK207 (#718). Plan: [the settings optimizer](../plans/settings-optimizer.md). Parent: [TASK203](TASK203.md).
Decision: [0014, no feature is gated on performance](../decisions/0014-no-performance-gating.md): no frame rate here
is an acceptance criterion.

## What changed

- **An error inside the play call** (`Optimize_TickAt`): a tick that still sees `opt_in_play` set fails the run with
  "an error inside the play (the console has it), so no demo started", B, the A/B state and `timedemo` put back.
- **The old game's frames** (`Optimize_FrameAt(us, serverdata_count)`, `Optimize_Frame(cl_serverdata_count)`): the
  count starts again when `cl_serverdata_count` changes (it counts the `svc_serverdata` messages `cl_parse.c` has
  parsed), so frames drawn before the demo's own serverdata are dropped.
- **A cut-short demo** (`Optimize_DemoEnd`): a trial counts only when `SV_DemoEnd()` says `DEMOEND_MARKER`;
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
  `CL_Disconnect` and `Optimize_DemoEnd`, which returns at once: `opt_nframes` is 0 and `opt_in_play` is set) and then
  `YQ2_LONGJMP(abortframe)`. The line `opt_in_play = 0` after the call never runs, so the flag stays set. The next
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

Trial 2 (every RT switch off) drew its 689 frames in 0.1 s and reported 0.0 presented fps. That is the warm-up cap
above, now fixed: the present rate waited for the full 2 s warm-up and the trial was over before it. The run's output
is as it was before the fix (no new engine run was made); a trial that short now reports a rate over the frames the
statistics keep.
