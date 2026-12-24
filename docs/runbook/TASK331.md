# TASK331: texture upscaling shows its progress and can be cancelled

Reported by the owner: after "ML VideoToolbox" was chosen the game seemed to freeze, with no way out. It was
not stuck: `upscale_textures` did all of its 2,432 files inside one frame, so nothing was drawn and no key was
read until the last one was written. The card is done in three slices (#1269); this runbook has slices A, B and C,
and the comparison of the files written before and after them on a Mac where `vt` runs (TASK346).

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
  at once when the command refuses (since TASK345 not when a run is under way: [TASK345](TASK345.md), slice B).
  `scripts/upscale-report/report.py` passes it instead of appending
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
  `upscale_cmd_refused_under_way_goes_on` (TASK345; `..._quits` until then), `upscale_cmd_usage_no_quit` and
  `upscale_cmd_cancel_force_text`.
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

## Slice B: the menu

- **Confirm page.** The upscale page's backend items (scale2x, MetalFX, and VideoToolbox once its model is
  there; a press that fetches the model is unchanged) open a confirm page. It shows `CL_UpscalePlan`
  (`cl_upscale_cmd.c`): the sources a run would write (the run's own listing, `CL_UpscaleSources`, shared with
  the start; a source counts unless `CL_UpscaleAction` of its output says skip, so present files only with
  force), the most space they need (FIX391 made this an upper bound, from each source's header: the size of an
  uncompressed RGBA8 PNG at the factor, 4 bytes a pixel and one a row, 1/256 more and 1024 bytes a file, in
  whole disk blocks; before
  it, each source's file size times the factor squared, which a PNG that does not compress exceeds; see
  [FIX391](FIX391.md)), the free space of `FS_Gamedir()`'s file system
  (`statvfs`, "not known" when it fails) and that it can take minutes. `start` is greyed with both sizes when
  the estimate is larger than the free space; `back` returns.
- **Progress page.** `start` queues the same command line the item queued before and opens a progress page in
  place of the console. While the run goes it shows `CL_UpscaleRunProgress`'s lines below the overlay that
  `SCR_DrawUpscale` still draws; Escape or `cancel` calls `CL_UpscaleCancel_f` (the run ends after the texture
  it is on, slice A's cancel) and the page stays. Then it shows `CL_UpscaleLast`: the end text, with
  "with r_retexturing 1 they show after a vid_restart" when a file was written, then the backend's fallback
  line (`CL_UpscaleChooseBackend` swapped it for scale2x) and the reason line of the first file the console
  was told about (`CL_UpscaleStepSay`; the later ones are only counted), both appended after the whole end
  text so a cut falls in them; or the line's refusal (the refusals keep their text; each is printed as before
  and also kept). Escape or `back` returns.
- **Greyed during a run.** While a run is under way, one from the console included, the three backend items
  are greyed with "a run is under way". A run started from the console opens no page.
- **Not changed.** No new cvar or command; the refusals, the summary line and the file write are as they were.

### Slice B tests

- `tests/unit/test_upscale_cmd.c`: `upscale_cmd_cancel_five_resume` (two frames of five, cancel: two PNGs, no
  `*.tmp`, cancelled and not under way; the same command again writes three and skips two), `upscale_cmd_last_text`
  (a refusal, then a run's end text with the hint, then the refusal of a second line during a run),
  `upscale_cmd_plan` (count and bytes with and without force, at 2x and 4x; no file written, no run started;
  free space not known for a missing directory), `upscale_cmd_long_gamedir_refusal_whole` (a write directory
  over 1000 bytes: the git-tree refusal kept for the page ends with its own end, as the refusal is formatted
  into a buffer the size of the kept text and not through `va`'s 1024 bytes), `upscale_cmd_last_first_failure`
  (two files whose directory is not writable: the kept text starts with the end text, `2 failed`, and holds
  the first file's "cannot be written" line and not the second's), `upscale_cmd_last_fallback` (`metalfx`
  with its stub unsupported: the kept text holds the fallback line after the end text).
- `tests/menu/menukey_test.c` (`tests/check-video-menu.sh`): `test_upscale_pages`, with the run's calls
  defined in the test: the confirm text, Start greyed with its reason when short of space (and Enter on it does
  nothing), Start's command and the progress page, Enter on `cancel` and Escape during a run each cancel
  once and stay, Escape after it goes
  back, the three items greyed with the reason during a run and ungreyed after. `Draw_CharScaled` keeps the
  letters drawn and the test sets `CL_UpscaleLast`'s text, so the page's own text is checked: "starting..."
  before the line has run, the end text after a cancel, and a refusal when the line ran and started no run
  (the page's line-count condition replaced by `if (1)` fails two checks).

### Slice B proof

Run on macOS, every `make` under `scripts/bench/bench.sh lock run build`. The gate (`scripts/test.sh`) is run
by the orchestrator.

- **Red first.** With the tests written and `CL_UpscalePlan` and `CL_UpscaleLast` stub bodies (empty plan,
  0 and ""), `make test TEST_ARGS=upscale_cmd` ended `yq2test: 22 tests, 2 failed`: `upscale_cmd_plan`
  (`plan.files == 2: got 0, want 2`, `plan.freeknown == 1: got 0, want 1`, ...) and `upscale_cmd_last_text`
  (`CL_UpscaleLast(text, sizeof(text)) == t0 + 1: got 0, want 1`, ...). `upscale_cmd_cancel_five_resume`
  passed at once: the cancel and the resume are slice A's (`upscale_cancel`), and the test pins them for five
  files; the mutants below show what it catches.
  The two kept-line tests, written before the page kept the lines, ended `make test TEST_ARGS=upscale_cmd_last`
  with `yq2test: 3 tests, 2 failed` (`strstr(text, first) != NULL`, `strstr(text, line) != NULL`).
- **Green.** `make test`: `yq2test: 839 tests, 0 failed` (the `runner_expect_exit_signalled` line is the
  runner's own self-test). `make client` builds with no new warning.
- **Checks.** `tests/check-video-menu.sh` (`menukey_test: 188 checks, 0 failed`), `check-upscale-vt.sh`
  (9 passed), `check-upscale-metalfx.sh` (27 passed), `check-upscale-report.sh`, `check-static-modules.sh`,
  `check-ios.sh` (201 objects for the simulator and a device), `check-cvar-docs.sh`,
  `check-create-path-callers.sh`, `check-doc-links.sh`, `check-runbook-index.sh`, `check-runbook-headings.sh`:
  all ok.
- **The files written are the same.** `scripts/upscale-report.sh run --factor 2 --runs 1 --backends scale2x`
  over the stock data (release `quake2` and `ref_soft`): `2432 written, 0 skipped, 2 refused, 0 failed,
  50227150 bytes, 2x`, the first card's figure to the byte.
- **Mutants, each killed.** Of `cl_upscale_cmd.c`, by `make test TEST_ARGS=upscale_cmd`, 1.2 s between
  writes: the cancel ignored (`CL_UpscaleCancel_f` ends nothing: `upscale_cmd_cancel_five_resume`, how 0 not
  1, and slice A's cancel tests), the cancel removing the finished files (the end call removes the outputs of
  the sources it reached: `a.png` gone, then 5 written instead of 3), the plan counting present files without
  force (`plan.files == 1: got 2`), the plan's bytes times the factor once (`got 416, want 832`), the end text
  not kept and a refusal not kept (`upscale_cmd_last_text`). Of `menu.c`, by `tests/check-video-menu.sh`:
  Start not greyed when short of space (3 checks fail, Enter on it queues the command), the start items not
  greyed during a run (4 fail), and Escape on the progress page not cancelling (3 fail).

## Slice C: the model's download has its own message

- **The message.** While the VideoToolbox model downloads (the fetch only the menu item starts, decision
  0013, unchanged), the upscale page draws its own line below the items: "macOS is downloading
  VideoToolbox's super-resolution model, once", followed by ": N%" when macOS reports how much is there.
  `CL_UpscaleVTFetchText` (`cl_upscale.c`) makes it from `CL_UpscaleVTFetchState` and
  `CL_UpscaleVTFetchPercent`; with no fetch running it gives no line, and with no percentage the line has
  no number.
- **The percentage.** `CL_UpscaleVTFetchPercent` (`cl_upscale_vt.m`) reads the configuration's
  percentage once a call, and only from the configuration the running fetch holds (`vt_fetch_config`,
  taken on the fetch queue while the state is running), so it starts nothing and makes no object; a value
  under 0.01 (0 before any report, or one that would show 0%) or above 1 reads as none (-1), through
  `CL_UpscaleVTPercentOf` (`upscale_vt.h`). Elsewhere, iOS included, the stub in
  `cl_upscale_cmd.c` gives -1. `tests/check-upscale-vt.sh`'s status guard, which before allowed the
  percentage nowhere under `src`, now allows it exactly once, inside `CL_UpscaleVTFetchPercent` in
  `cl_upscale_vt.m`, and refuses a read in another function, in `menu.c`, or none.
- **The progress drawn once.** Slice B's progress page drew the run's progress, and `SCR_DrawUpscale`
  drew it again over the page. `M_UpscalePageShown` (`menu.c`) is true while the menu is shown and the
  progress page is its page; `SCR_DrawUpscale` draws nothing then. Over any other page, or with no menu,
  the overlay is as before.
- **Not changed.** When and whether the model is fetched; the refusals, the summary line and the file
  write; no new cvar or command; no module API.

### Slice C tests

- `tests/unit/test_cl_upscale.c`: `upscale_vt_fetch_text` (42, 0 and 100 with the number; -1 and 101
  without; idle, done and failed give no line; a short buffer and none).
- `tests/unit/test_upscale_cmd.c`: `upscale_cmd_overlay_once` runs `SCR_UpdateScreen` with no run, with a
  run under way and the page not shown (more strings drawn), and with the page shown (as many as with no
  run). The stubs count `DrawStringScaled` and give `M_UpscalePageShown` from `stub_upscale_page`.
- `tests/menu/menukey_test.c` (`test_upscale_pages`): `M_UpscalePageShown()` is true on the progress page
  and false after Escape goes back.
- `tests/metal/upscale_vt_test.m`: with no fetch started, `CL_UpscaleVTFetchPercent()` is -1.

### Slice C proof

Run on macOS (a virtual machine), every `make` under `scripts/bench/bench.sh lock run build`. The gate
(`scripts/test.sh`) is run by the orchestrator.

- **Red first.** With the tests written and stub bodies (`CL_UpscaleVTFetchText` giving 0 and "",
  `M_UpscalePageShown` false, `SCR_DrawUpscale` unchanged), `make test TEST_ARGS="upscale_vt_fetch_text
  upscale_cmd_overlay_once"` ended `yq2test: 2 tests, 2 failed` (`upscale_cmd_overlay_once`:
  `upc_screen_strings(1) == idle: got 3, want 0`), and `tests/check-video-menu.sh` failed
  `M_UpscalePageShown()` (`menukey_test: 190 checks, 1 failed`). `tests/check-upscale-vt.sh` refused the
  new read (`the model status is read`) until its guard was changed.
- **Green.** `make test`: `yq2test: 841 tests, 0 failed`; `make test TEST_ARGS=upscale`: `98 tests, 0
  failed`; `check-video-menu.sh`: `menukey_test: 190 checks, 0 failed`; `check-upscale-vt.sh`: `OK (10
  passed, 0 failed)`, its status guard refusing the new mutants (`client percentage`, `menu percentage`,
  `no progress read`). `make client` builds with no new warning.

- **The files written are the same.** `scripts/upscale-report.sh run --factor 2 --runs 1 --backends <b>`
  over the stock data (release `quake2` and `ref_soft`), this branch and `origin/main` (34a24f9c4) built
  side by side: `scale2x` wrote `2432 written, 0 skipped, 2 refused, 0 failed, 50227150 bytes, 2x` (the
  first card's figure to the byte) and `metalfx` `2432 written, 0 skipped, 2 refused, 0 failed, 163007343
  bytes, 2x with metalfx`, on both; the SHA-256 of every PNG, by name, is the same in both trees for
  both backends. `vt` was not run: this host is a virtual machine, where its session cannot start
  (`kern.hv_vmm_present` 1), and its status read can make macOS fetch the model (FIX261). The last section
  has a run on another Mac, `vt` included.

### Slice C review round 1

- **The percentage has a test that can fail.** The mapping from macOS's fraction to the number shown is
  `CL_UpscaleVTPercentOf`, a `static inline` in `upscale_vt.h` rather than a function in `cl_upscale.c`:
  `tests/check-upscale-vt.sh` builds `cl_upscale_vt.m` with its host test alone, and a call into
  `cl_upscale.c` would not link there. `CL_UpscaleVTFetchPercent` calls it on the value it reads; the one
  read stays where the status guard pins it. `upscale_vt_percent_of` (`test_cl_upscale.c`) wants 0, 0.005,
  1.5, -0.1 and NaN to give -1, 0.01 to give 1, 0.42 to give 42 and 1.0 to give 100.
- **Settled: a fraction under 0.01 gives none (-1).** It truncated to 0 and showed ": 0%", while 0 already
  meant "no number"; now the number shown is 1 to 100 or absent. Red against the old mapping:
  `CL_UpscaleVTPercentOf(0.005f) == -1: got 0, want -1`. The mutants `f >= 0.0f`, `f > 0.01f`, `(int)f` and
  no upper bound each fail it.
- **The page's line has a test that can fail.** `tests/menu/menukey_stubs.c` no longer stubs
  `CL_UpscaleVTFetchState`, `CL_UpscaleVTFetchPercent` and `CL_UpscaleVTFetchText` to give 0;
  `menukey_test.c` fakes them, and `test_upscale_fetch_line` draws the upscale page with a fetch running at
  42% and requires the line, every letter below the last item, above the status bar and on no item, and
  no line once the fetch is idle. Red: with the draw block removed from `Upscale_MenuDraw`,
  `menukey_test: 193 checks, 2 failed`; with the line drawn at `m->y + 40` (over the items) or on the
  status bar, `1 failed`.

## The files before and after the three slices (TASK346)

Measured on 2026-12-23 on one Mac (M6), not a virtual machine, with VideoToolbox's model present and the stock
game data: `scripts/upscale-report.sh run --runs 1 --backends scale2x,metalfx,vt` at 7beaf922a (the commit before
slice A) and at eb37582fe (slice C), once with `--factor 2` and once with `--factor 4`. Then the lists of the
SHA-256 of every PNG were diffed.

| Factor | Backend asked for   | Files before | Files after | Files that differ | Bytes, before and after |
|--------|---------------------|-------------:|------------:|------------------:|------------------------:|
| 2x     | scale2x             | 2432         | 2432        | 0                 | 50227150                |
| 2x     | metalfx             | 2432         | 2432        | 0                 | 163007343               |
| 2x     | vt (ran as scale2x) | 2432         | 2432        | 0                 | 50227150                |
| 4x     | scale2x             | 2432         | 2432        | 0                 | 99604894                |
| 4x     | metalfx             | 2432         | 2432        | 0                 | 547438118               |
| 4x     | vt                  | 2432         | 2432        | 0                 | 516772162               |

Each run refused 2 sources and failed on none.

- At 2x the comparison says nothing about `vt`: it has no 2x there, the log says "using scale2x", and its files are
  scale2x's. At 4x the summary line says "4x with vt", and 2430 of its 2432 files differ from scale2x's.
- Not shown: the model's download with its percentage, since this Mac had the model already. A `vt` run started,
  stopped and gone on with from the menu came later: the next section.

## A `vt` run from the menu, stopped and gone on with (TASK346)

Run on 2026-12-23 on one Mac (M6, not a virtual machine, macOS 27.3.1) at 6249993e6, a build with
`CFLAGS="-O2 -Wall -pipe -DYQ2_INPUT_PROBE"`, in a window of 1280x720 with `ref_metal`, on a copy of the stock paks
with no upscaled texture. The model was on the Mac already. One start of the engine; it ended with status 0.

An `in_probe script` loaded `q2dm1` with `deathmatch 1`, so that the menu does not pause the game, and then sent keys
alone: the options page, "upscale textures", 4x, "VideoToolbox ML", start. `upscale_textures` was never typed.

| | the page said | the console said at the end |
|---|---|---|
| before the first run | `2434 files to make, 4x with vt` | |
| first run, five samples | 25, 46, 67, 88, 109 of 2434, none skipped | `cancelled after 118 of 2434`, `118 written, 0 skipped, 0 refused, 0 failed` |
| before the second run | `2316 files to make, 4x with vt` | |
| second run, three samples | 143, 166, 187 of 2434, 118 skipped | `cancelled after 196 of 2434`, `76 written, 118 skipped, 2 refused, 0 failed` |

- **The game went on drawing.** Each sample is a new `screenshot` of the engine, and the weapon in the view behind the
  menu stands differently from one to the next. `host_speeds` printed main loop frames of 31 to 100 ms in the samples:
  one texture or more is made in each.
- **Escape** ended each run with 118 and then 194 PNG files there and no `*.tmp`. All 194 decode in full (every chunk's
  CRC, `IEND` last, image data of the right length).
- **The second run went on**: the 118 files of the first have the same SHA-256 after it.
- **Not run:** a run to its end, going on after the engine was started again, and the message of the model's download,
  which needs a Mac without the model.
- **Found:** after going on, the page's time left starts far too low (`about 25s left` at 143 of 2434, where the first
  run said 5 minutes at 25 files): FIX527 (#1624).

## The model's download, not seen on a virtual machine either (TASK346)

Run on 2026-12-24 on a virtual machine (macOS 27.3.1) at a089c7532, a build with
`CFLAGS="-O2 -Wall -pipe -DYQ2_INPUT_PROBE"`, in a window of 1280x720 with `ref_metal` and the stock paks. The message
"macOS is downloading VideoToolbox's super-resolution model, once" was **not** shown: the model was on this machine
already. No model file was removed to try again.

- **Since when.** The folder of the asset `com.apple.videoeffect.ISR`, with `isrnet_4x.mlmodelc` in it, was made on
  2026-11-30 at 20:49:08 and last changed at 20:49:18: the fetch that [FIX261](FIX261.md) describes.
- **The one press.** Two starts of the engine came before it: one moved to "VideoToolbox ML" at 4x without a press (no
  line of the system log named the asset), one ran `scale2x` from the menu. In the third, "VideoToolbox ML" was pressed
  at 10:35:49.2, and at 10:35:49.5 `menu_probe state` gave the confirm page, `screen 'start'`. A `screenshot` of it reads
  `2434 files to make, 4x with vt`. The console has no line about a download. The system log has the engine's
  `LOCK_CONTENT` for the asset at 10:35:49.291 and the daemon's answer, `matched on downloaded`.
- **How it ended.** Start was pressed all the same. No file could be scaled, as FIX261 found on a virtual machine;
  Escape ended the run with `cancelled after 435 of 2434`, `0 written, 0 skipped, 2 refused, 433 failed`, and the engine
  ended with status 0.
- **For the next try**, on a Mac that has never asked for the model:
  - `/System/Library/AssetsV2/com_apple_MobileAsset_VideoEffect` can be listed first. That asks macOS for nothing.
  - The press of "VideoToolbox ML" on the upscale page starts the download, not "start" on the page after it. The
    message is drawn on the upscale page alone, so an Escape there hides it.
  - The page reads the percentage anew each frame. The console says once that the download begins and never prints a
    percentage, so only pictures of the page can show it rise.
