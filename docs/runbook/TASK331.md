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
- **Backends alike.** The run only names the backend; each file goes through `CL_UpscaleOne` as before, and
  the backend's `End` is called once, when the run ends, however it ends. The files written are the same.
- **Not changed.** No module API, savegame or protocol change; no new cvar (one new command, `upscale_cancel`,
  in `doc/050_commands.md`); the summary line's format, the refusals and the file write are as they were.

## Tests

- `tests/unit/test_upscale_run.c` (new), a stand-in with a clock the test moves: `upscale_run_progress_counts`,
  `upscale_run_one_file_minimum`, `upscale_run_cancel_next_texture`, `upscale_run_world_ends` (each leg changed
  alone), `upscale_run_second_start_refused`, `upscale_run_backends_alike`, `upscale_run_end_text`.
- `tests/unit/test_upscale_cmd.c`: `upc_run` now steps the run until it ends, so the FIX257 tests are
  unchanged; new `upscale_cmd_progress_spans_frames`, `upscale_cmd_cancel_keeps_finished` (no second PNG, no
  `*.tmp`), `upscale_cmd_resume_after_cancel` ("1 written, 1 skipped"), `upscale_cmd_second_run_refused`,
  `upscale_cmd_gamedir_change_ends`, `upscale_cmd_shutdown_ends`.
- `tests/unit/test_cl_upscale.c`: `upscale_parse_args_quit`.

## Proof

PROOF_PLACEHOLDER
