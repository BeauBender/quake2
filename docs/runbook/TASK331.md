# TASK331: texture upscaling shows its progress and can be cancelled

Reported by the owner: after "ML VideoToolbox" was chosen the game seemed to freeze, with no way out. It was
not stuck: `upscale_textures` did all of its 2,432 files inside one frame, so nothing was drawn and no key was
read until the last one was written. The card is done in three slices (#1269); this runbook has slice A.

## Slice A: the run across frames

- **One run, stepped once a drawn frame.** `upscale_textures` still parses its line and makes the same
  refusals, in the same order and with the same text, then lists the sources once, sorts them, and starts a
  run (`src/client/cl_upscale_run.c`). `CL_Frame` calls `CL_UpscaleTick()` just before `SCR_UpdateScreen()`:
  each frame scales files until about `UPSCALE_STEP_MS` (12 ms) has passed, one file at least, so a slow file
  (a 4x `vt` one) still moves the run. No thread: the backends' objects stay on the main thread as before.
- **Progress.** `SCR_DrawUpscale` (after `M_Draw`) shows "upscaling textures: N of M (P%)", the counts, the
  factor and backend and about how long is left (the time so far per file, times the files still to do).
- **Cancel and resume.** `upscale_cancel` ends the run after the file it is on. A file is written to a
  temporary name and renamed when it is whole (`CL_UpscaleWriteFile`, unchanged), and a run stops only between
  files, so no half file is left; the files written stay, and the same command without `force` skips them and
  goes on.
- **What ends a run.** Each step first compares the world with the one the run started in: the game
  directory (`FS_Gamedir()`), demo playback (`cl.attractloop`), a connection to a remote server, and
  `cls.state`, the local server's state (`Com_ServerState()`) and `cl_serverdata_count` (not `cl.servercount`,
  which a demo repeats). Any change ends the run with a line that says why and how far it got, then the
  summary line as before. `vid_restart` (at `RESTART_FULL` in `VID_CheckChanges`) and quitting (`CL_Shutdown`)
  end it the same way, before the renderer goes. A second `upscale_textures` during a run is refused with
  "a run is under way (N of M); upscale_cancel ends it", before any backend is begun.
- **`quit`.** `upscale_textures` takes an optional last word, `quit`: the engine quits when the run ends, or
  at once when the command refuses. `scripts/upscale-report/report.py` passes it instead of appending
  `+quit`, which would now quit before the first file; `tests/check-upscale-report.sh`'s fake engine requires
  the word and refuses a `+quit` after it.
- **A step cut short by an error.** A `Com_Error` longjmps out of a step. The run marks the file it is on
  (`stepping`), and the next step ends the run as `UPSCALE_END_ERROR` ("stopped by an error after N of M")
  instead of trying that file again every frame.
- **`force` is kept.** The run holds the command's `force`. After a forced run that stopped early, the end text
  says the files it did not reach keep their earlier copies and gives the command that writes them all again;
  after a plain run it says the command without `force` goes on from there.
- **Backends alike.** The run only names the backend; each file goes through `CL_UpscaleOne` as before, and
  the backend's `End` is called once, when the run ends, however it ends. The files written are the same.
- **Not changed.** No module API, savegame or protocol change; no new cvar (one new command, `upscale_cancel`,
  in `doc/050_commands.md`); the summary line's format, the refusals and the file write are as they were.

## Tests

- `tests/unit/test_upscale_run.c` (new), a stand-in with a clock the test moves: `upscale_run_progress_counts`,
  `upscale_run_one_file_minimum`, `upscale_run_cancel_next_texture`, `upscale_run_world_ends` (each leg changed
  alone), `upscale_run_second_start_refused`, `upscale_run_backends_alike`, `upscale_run_end_text` (now also the forced text), `upscale_run_error_ends` (a stand-in file that longjmps).
- `tests/unit/test_upscale_cmd.c`: `upc_run` now steps the run until it ends, so the FIX257 tests are
  unchanged; new `upscale_cmd_progress_spans_frames`, `upscale_cmd_cancel_keeps_finished` (no second PNG, no
  `*.tmp`), `upscale_cmd_resume_after_cancel` ("1 written, 1 skipped"), `upscale_cmd_second_run_refused`,
  `upscale_cmd_gamedir_change_ends`, `upscale_cmd_shutdown_ends`; added by the rework `upscale_cmd_refused_quits`,
  `upscale_cmd_refused_under_way_quits`, `upscale_cmd_usage_no_quit` and `upscale_cmd_cancel_force_text`.
- `tests/unit/test_cl_upscale.c`: `upscale_parse_args_quit`.

## Proof

Run on macOS, every `make` under `scripts/bench/bench.sh lock run build`. The gate (`scripts/test.sh`) is run
by the orchestrator.

- **Red first.** With the tests written and the command still doing its work in one call, `make test
  TEST_ARGS=upscale` ended `yq2test: 85 tests, 7 failed`: the six new `upscale_cmd_*` tests (for example
  `upscale_cmd_progress_spans_frames`: `upc_kind(UPC_OUT) == '-': got 102, want 45`, the file was written in
  the command's own frame) and `upscale_parse_args_quit` (`quit` refused as an extra word).
- **Green.** `make test`: `yq2test: 792 tests, 0 failed`; `make test TEST_ARGS=upscale`: `85 tests, 0 failed`.
- **Checks.** `tests/check-upscale-vt.sh` (9 passed), `check-upscale-metalfx.sh` (27 passed),
  `check-upscale-report.sh`, `check-cvar-docs.sh`, `check-create-path-callers.sh`, `check-doc-links.sh`,
  `check-runbook-index.sh`, `check-runbook-headings.sh`, `check-ios.sh` (200 objects for the simulator and a
  device) and `check-static-modules.sh`: all ok. `make ASAN=1 client` (with `ASAN_OPTIONS=symbolize=0`) builds
  with no new warning.
- **Mutants of `cl_upscale_run.c`, 17, each killed** by `make test TEST_ARGS=upscale_run`, with 1.2 s between
  writes because make compares modification times to the second: the cancel ignored (the step loop no longer
  stops on an ended run), each of the seven world legs dropped (game directory, demo, connected, state,
  local, server state, serverdata count; `upscale_run_world_ends`), the one-file minimum dropped
  (`upscale_run_one_file_minimum`), the budget ignored, the end guard dropped (End twice:
  `upscale_run_progress_counts`), the backend's end never called, a finished run never ended, a second start
  accepted (`upscale_run_second_start_refused` fails its first checks, then the stand-in crashes), the
  percentage wrong, the done end text given a reason line (`upscale_run_end_text`) and the count dropped.

- **Rework.** Five new tests: `upscale_cmd_refused_quits`, `upscale_cmd_refused_under_way_quits`,
  `upscale_cmd_usage_no_quit`, `upscale_cmd_cancel_force_text` and `upscale_run_error_ends`. Four mutants of the
  rework, A to D, each killed: `make test TEST_ARGS=upscale` ended `yq2test: 90 tests, 6 failed`. The full suite:
  `yq2test: 816 tests, 0 failed`.

## Chosen differently from the plan

- The run's functions are named `CL_UpscaleRun*` and take the run, so the tests drive their own; the command
  file keeps the one run of the client and exposes `CL_UpscaleTick`, `CL_UpscaleCancel_f`,
  `CL_UpscaleShutdown(how)` (quit and `vid_restart` both) and `CL_UpscaleProgress` for the overlay. The start
  is the command file's static `CL_UpscaleStart`, which holds the refusals.
- No "refused" way to end: a run is either refused before it starts, with the existing lines, or started.
- `upscale_cancel` ends the run at once. Commands run between frames, so no file is ever in progress then:
  that is "at the next texture".
