# TASK345: one rule for the game data of an iOS device or simulator

Card #1317. Slice A is AR-11 of [the architecture review of 2026-12-15](../reviews/2026-12-15-window-0b0b6d03.md):
`scripts/ios-device.sh` restated `scripts/ios-sim.sh`'s rule for which game data goes onto a device or simulator,
and two copies drift. Slice B, below, is AR-13 and AR-14, both of `upscale_textures`.

## Slice A

### The two rules as found

Both applied the same rule, each in its own text:

- the files `baseq2/*.pak` (a lower case `.pak` name, a regular file), then the folders `baseq2/players`,
  `baseq2/video` and `baseq2/music` where they exist, and nothing else of the data folder: not `config.cfg`, not a
  game library, not a stray or upper case pak, not `maps/` or other folders, not a pak outside `baseq2/`;
- a data folder with no `baseq2/*.pak` is refused before anything is built or copied.

Differences, kept as they were: `ios-sim.sh` copies with `cp` into the container's `Documents/baseq2`; `ios-device.sh`
copies with `devicectl device copy to` and leaves a pak out that is on the device with the same size. The two refuse
a data folder with no pak in their own words. Neither refuses an entry by name, it only never copies it.

### The change

`scripts/lib/ios-data.sh` defines the rule (`ios_data_dirs`, `ios_data_list`, `ios_data_has_pak`,
`ios_data_refusal`, which gives the reason a name is not copied). Both scripts source it from their own directory's
`scripts/lib` and call it in place of their globs. `tests/ci-map.txt` lists it under the mutants of `check-bounded-run`
and `check-ios`.

### Red then green

Each self-test has a `data-rule` case: a data folder with `pak0.pak`, `pak1.pak`, `players/`, `video/`, `music/`,
`maps/`, `config.cfg`, `game.dylib` and `PAK2.PAK`; it must list exactly `pak0.pak pak1.pak players video music`, and
refuse `config.cfg`, `game.dylib`, `PAK2.PAK`, `maps` and `other`.

Red (before the library), ios-device: `FAIL data-rule: copies "scripts/ios-device.sh: line 861: ios_data_list:
command not found "`, `1 of 114 cases failed`. Green: `ios-device: selftest: ok (114 cases)`. The ios-sim case, run alone
in a scratch copy without the library call: `FAIL data-rule: copies "scripts/ios-sim.sh: line 1137: ios_data_list:
command not found "`.

Mutants, each run on a scratch copy and each killed by the `data-rule` case of both self-tests:

- the library's list without `music`: `FAIL data-rule: copies "pak0.pak pak1.pak players video ", refuses music`
  (ios-device's `deploy-ok` fails too);
- the library accepting `config.cfg`: `FAIL data-rule: , accepts config.cfg`;
- a script not sourcing the library: `FAIL data-rule: copies "scripts/ios-sim.sh: line 1137: ios_data_list:
  command not found "` (and the same for ios-device).

### Review round 1

Two findings of the correctness review, each fixed with a case that is red on `99c7f5b` (the new cases on the old
code, in a scratch copy) and green after:

- A pak that is a link: the library's loop ran `cp -R` on every name, and `cp -R` copies a linked pak as the link,
  which dangles in the app container. `ios-sim.sh` copies a pak with `cp` again (the link followed) and a folder with
  `cp -R`, links inside it kept, as `origin/main` did. The `run-data` case links `pak2.pak` to a file outside
  `baseq2/` and checks that `Documents/baseq2/pak2.pak` is a file, not a link, with that file's bytes. Red:
  `FAIL run-data: pak2.pak, a link to a pak, is not a file with its bytes in Documents/baseq2`. `ios-device.sh`
  needs no case: it passes `devicectl` the same `--source` path as before the library, `$data/baseq2/<name>`.
- A name with a line break: `ios_data_list` prints a name a line, so a pak named `pak0.pak`, `..`, `pak1.pak` on
  three lines read as three entries, one of them `..`. `ios_data_refusal` now refuses a name with a line break,
  `ios_data_list` leaves such a pak out and prints `ios-data: <name> is not copied: a name with a line break in it is
  not copied` on stderr, and `ios_data_has_pak` counts only a pak that is copied. Red, both `data-rule` cases:
  `FAIL data-rule: , accepts pak0.pak` (the name continues on the next lines). Red, ios-device
  `deploy-data-newline`: `FAIL deploy-data-newline: its calls are not the expected ones`, its output
  `copied pak0.pak`, `copied pak0.pak`, `copied ..`, `copied pak1.pak` (a `devicectl` copy with the source
  `<data>/baseq2/..`). Red, ios-sim `run-data-newline`: `FAIL run-data-newline: the smoke failed (1)`, after
  `cp: <container>/Documents/baseq2/..: File exists` and `ios-sim: cannot copy .. into <container>/Documents/baseq2`
  (macOS `cp` refused to copy the data folder over `Documents`, so the run failed instead).

## Slice B: the quit word and the temporary file of upscale_textures

### AR-13: a start refused because a run is under way does not quit

`CL_UpscaleTextures_f` queued `quit` on every refusal, so `upscale_textures ... quit` during a run ended that run and
the game. `CL_UpscaleStart` now returns -1 for "a run is under way" and 0 for each other refusal, and only 0 queues
`quit`. The others are a server or a demo (one begun during a run too: the next step ends that run), a git work tree,
no palette, `vt` without its model, and a build that is not Apple's (it has no PNG encoder).

What a repeated line does now:

- **A script's or the player's.** Refused with "a run is under way (N of M)" each time; nothing is queued and the
  run is not touched, its `quit` included. A run started with `quit` quits once, at its own end; one started without
  it leaves the game open, whatever the later lines asked. So a script that starts a run without `quit` and then
  repeats the line with `quit` no longer ends the game: `quit` belongs on the line that starts the run.
- **A server's or a demo's.** Refused by `Cmd_ExecuteString` before the command reads it, as before
  (`upscale_cmd_server_line_refused`).

`upscale_cmd_refused_under_way_goes_on` replaces `upscale_cmd_refused_under_way_quits`, which held the old behaviour.
Red on the old code, once for each of its two runs: `cmd_text.cursize == quits ? 5 : 0: got 5, want 0`,
`yq2test: 34 tests, 1 failed` (`TEST_ARGS=upscale_cmd`). `upscale_cmd_each_other_refusal_quits` is new and was green
before too; with `upscale_cmd_refused_quits` (no palette) it reaches each other refusal a macOS build has. Five
mutants, each killed by one of those two tests: each of the four other refusals returning -1, and the call site
asking `CL_UpscaleRunning()` in place of the -1.

### AR-14: no error leaves between the open and the rename

The file is opened, written and renamed in one function, `CL_UpscaleWriteFile` (`src/client/cl_upscale.c`). Its calls:

| Line | Call | How it can leave |
| --- | --- | --- |
| 1215 | `CL_UpscaleTempPath` (`snprintf`), `getpid` | before the open: returns 0, no file |
| 1221 | `open` with `O_CREAT`, `O_EXCL` | on failure returns 0: this call made no file |
| 1230 | `write`, in a loop | `EINTR` goes on; another error or 0 bytes breaks to 1246 |
| 1246 | `fsync` | a failure clears `ok` |
| 1248 | `close` | always reached; a failure clears `ok` |
| 1253 | `rename` | a failure clears `ok` |
| 1260 | `unlink(tmp)` when `ok` is 0 | then the one `return`, at 1263 |

From the open on all are system calls, none the engine's own, so none reaches `Com_Error`. The relocations of the compiled
function name the same calls and nothing else but `__error` (`errno`) and the compiler's stack checks. Once the file is
open, the one `return` is at 1263. A file's other steps (`CL_UpscaleWriteOut`: the entry, the directory, the git check,
loading and scaling at 1313) have returned before `steps->write` (1321) opens the file, and its message (1324) comes
after, so a `Com_Error` in any of them (a fatal one ends the game, any other the run, with `UPSCALE_END_ERROR`)
finds no temporary file.

The stops of the game:

- `quit`, a change of `game` and `vid_restart` (`VID_CheckChanges`, `cl_main.c:1059`) run on the same thread as
  `CL_UpscaleTick` (`cl_main.c:1070`), at another point of the frame, never inside a write.
- `SIGINT` and `SIGTERM` only set `quitnextframe` (`signalhandler.c:122`), which the next frame reads.
- A crash, a kill or a power cut in the middle of a write leaves `<path>.<process id>.tmp`. So does an `unlink` that
  fails: its answer is not read.

The next run does not remove a left-over. It is no source (those end in `.wal` or `.pcx`), and the next run writes the
texture under its own process id. Only a process that gets the same id again finds the name taken: `O_EXCL` refuses it
and that texture is counted as failed (`upscale_write_file_never_through_a_link` holds that the file stays). A second
run in the same game session has the same process id, so a left-over of a failed `unlink` makes that texture fail until
the game is started again. Removing
it would delete a file the run did not make, so nothing is changed.

It was also run. `upscale_cmd_error_leaves_no_tmp` (`tests/unit/test_upscale_cmd.c`) writes the first of two files,
then has the encode stand-in raise `Com_Error(ERR_DROP)` in the second, with the real `CL_UpscaleWriteFile`: no
`*.tmp` is in the output directory after the error or after the next step, which ends the run as `UPSCALE_END_ERROR`.
The test can fail: a scratch change to `CL_UpscaleWriteOut` that made `<path>.0.tmp` before the encode step
(`steps->make`) and removed it after turned it red at both `upc_tmp_left() == 0` lines (`got 1, want 0`,
`yq2test: 35 tests, 1 failed`, `TEST_ARGS=upscale_cmd`). The test raises the error at the encode step only, and does
not kill the game in a write.

For the card: AR-14's second half is met. It asks to remove a stale `.tmp` file that an error end leaves, and no error
end leaves one, because no `Com_Error` can leave between the open of the temporary file and its rename.
