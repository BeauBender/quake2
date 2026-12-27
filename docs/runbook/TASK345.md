# TASK345: one rule for the game data of an iOS device or simulator

Card #1317. Slice A is AR-11 of [the architecture review of 2026-12-15](../reviews/2026-12-15-window-0b0b6d03.md):
`scripts/ios-device.sh` restated `scripts/ios-sim.sh`'s rule for which game data goes onto a device or simulator,
and two copies drift. Slice B, below, is AR-13 and AR-14, both of `upscale_textures`; slice C is AR-08,
the job seam; slice D is AR-12 and AR-16, the device deploy in the agent text; slice E is AR-09, the pointer's
rules out of the renderers; slice F is AR-10, the key tables that the tests held copies of.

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

| Call, in this order | How it can leave |
| --- | --- |
| `CL_UpscaleTempPath` (`snprintf`), `getpid` | before the open: returns 0, no file |
| `open` with `O_CREAT`, `O_EXCL` | on failure returns 0: this call made no file |
| `write`, in a loop | `EINTR` goes on; another error or 0 bytes ends the loop |
| `fsync`, when all bytes are written | a failure clears `ok`, as a byte that is missing does |
| `close` | always reached; a failure clears `ok` |
| `rename`, when `ok` is 1 | a failure clears `ok` |
| `unlink(tmp)` when `ok` is 0 | then the last `return` |

From the open on all are system calls, none the engine's own, so none reaches `Com_Error`. The relocations of the
compiled function name the same calls and nothing else but `__error` (`errno`) and the compiler's stack checks. Once the
file is open, the last `return` is the only one. A file's other steps (`CL_UpscaleWriteOut`: the entry, the directory,
the git check, loading and scaling in `steps->make`) have returned before `steps->write` opens the file, and its message
comes after, so a `Com_Error` in any of them (a fatal one ends the game, any other the run, with `UPSCALE_END_ERROR`)
finds no temporary file.

The stops of the game:

- `quit`, a change of `game` and `vid_restart` (`VID_CheckChanges`) run on the same thread as `CL_UpscaleTick` (both
  from `CL_Frame` in `cl_main.c`, the second through the seam of slice C), at another point of the frame, never inside a
  write.
- `SIGINT` and `SIGTERM` only set `quitnextframe` (`terminate` in `signalhandler.c`), which the next frame reads.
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

## Slice C: one seam for the two jobs that run over many frames (AR-08)

### The seam

Two functions in `src/client/cl_main.c`, and nothing else; `CL_JobsEnd` and its reason are declared in `header/client.h`.

- `CL_JobsTick(draw)`, called twice by `CL_Frame`: with `false` it ticks the optimizer, with `true` the upscale run. Both
  points are where they were, since the order matters: the optimizer checks in every connection state and in frames that
  are not drawn, after the cheat check that may reset `timedemo`; a run scales files only in a drawn frame, after a restart.
- `CL_JobsEnd(why)`, called by `VID_CheckChanges` (`CL_JOBS_VID_RESTART`) and `CL_Shutdown` (`CL_JOBS_QUIT`): it tells the
  optimizer (`Optimize_Shutdown`), then the upscale run (`CL_UpscaleShutdown`), each in its own words. Nothing
  visible depends on the order of these two, and no test holds it.

There is no table and no new file: with two jobs that tick at different points a table has one row for each call it
replaces, and `cl_main.c` already includes both features' headers, so no include edge is added. `vid.c`'s edge to
`upscale.h` and its line in `tests/check-include-edges.sh` are gone. `Optimize_DemoEnd` and `Optimize_Frame` stay direct
calls: a demo's end and a timed frame are the optimizer's own events, not a job's.

A `vid_restart` ends the upscale run, as before. The optimizer is told and does nothing: it goes on until its next tick
sees `metal_presented` go back, which happens only when the old renderer had presented a frame (as before), and since
[TASK335](TASK335.md)'s slice D only once the run has counted its first frame. It starts no renderer itself; a trial
changes the B side only.

### A game that ends inside an optimizer run

The fault was real but narrow. A run writes `timedemo`, `r_rt_ab`, `optimize_state`, `metal_presented` and
`metal_rt_cost`, and no tuning cvar; the renderer writes `r_metalfx` back only where the B side does not cover it
(`rm_fx_writeback`). None of the five is registered with `CVAR_ARCHIVE`, so with the game's own flags nothing of a trial
is saved. But `set timedemo 0 a` gives `timedemo` that flag, and then `CL_Shutdown` wrote the run's `timedemo 1` into
`config.cfg`, so the next start would play every demo as a benchmark (read, not run).

| How the game ends or drops | Before | Now |
| --- | --- | --- |
| `quit`, `SIGTERM`: `CL_Disconnect` first | a trial that plays is ended by `Optimize_DemoEnd`, before the write; between two plays the run was still on in `CL_Shutdown`: saved as 1 | put back in `CL_Shutdown` |
| the window's close, a fatal error: `CL_Shutdown` alone | saved as 1 | put back |
| `ERR_DROP` while a trial plays | `CL_Drop`, `CL_Disconnect`, `Optimize_DemoEnd`: put back before that write | the same |
| `ERR_DROP` inside the play call | the next `Optimize_Tick` puts it back, after `CL_Disconnect` has written | the same; the write in `CL_Shutdown` corrects the file |

`Optimize_Shutdown` puts the B side and `timedemo` back and says and saves nothing, as these ends did. An upscale run
that a quit ends is as it was.

`config.cfg` is also written in the middle of a run that goes on: at the disconnect that ends each play, at a change
of `game`, and when an iOS app goes to the background or is terminated (`sdl3.c`). This slice left the run's
`timedemo` in those files. [FIX483](FIX483.md) closed that, for every write and every cvar of a run, and with it a
server's `timedemo` that a run made the player's.

### Tests and mutants

`make test TEST_ARGS=jobs` (`tests/unit/test_upscale_cmd.c`) runs both real jobs, in forked children, through the real
`CL_Frame` and `CL_Shutdown`. Red before the seam (`jobs_quit_before_config`): `Optimize_Running() == 0: got 1, want 0`
and no `set timedemo "0"` in `config.cfg`. `vid.c` needs SDL and is not in the suite: the restart test calls `CL_JobsEnd` as
`VID_CheckChanges` does, and nothing red follows from deleting that call.

| Mutant | Red |
| --- | --- |
| `CL_Frame` without either tick, or with the first one twice; both jobs at the first point; both at the draw, the upscale run first; a busy flag that an error leaves set | `jobs_frame_ticks_each_once` |
| `CL_Shutdown` without `CL_JobsEnd`; the optimizer not told; the B side not put back | `jobs_quit_before_config` |
| a `vid_restart` that ends the optimizer | `jobs_restart_ends_upscale_only` |
| the upscale run not told; its two reasons swapped | `jobs_quit_before_config` and `jobs_restart_ends_upscale_only` |

Two more were red here until FIX483 and leave this test green now, since `config.cfg` is right without them:
`CL_JobsEnd` after the write in `CL_Shutdown`, and `timedemo` not put back, which the `optimize_` tests hold.

The B side's mutant passed until the test read `r_rt_ab`. After a mutant, delete the test binary as well as the object:
`make` compares whole seconds and kept the previous mutant's binary.

The two jobs' own guards stay. `stepping` (the upscale run) could move into the seam, which sees an error jump out of a
tick; `opt_in_play` cannot, since a play is started by a command, outside any tick.

## Slice D: the device deploy in the skill and in `CLAUDE.md`

AR-12 and AR-16 of the same review.

### What was wrong

The `ios-deploy` skill told an agent on a shared Mac to run the whole of `scripts/ios-device.sh deploy` under the
build lock. The deploy waits for a person (a keychain prompt, a new profile) and copies data for minutes, and no other
agent could build in that time. `CLAUDE.md`'s Build block did not name the device path.

### What the skill says now

The lock is held for `make -j8 ios IOS_SDK=iphoneos` only, then `scripts/ios-device.sh deploy --skip build` runs
without it, after `&&`: after a failed build or lock wait it would sign an older app. On a Mac that no other agent
uses, the one command stays. No other tracked text gives the old advice: the other hits of
`git grep -n 'lock run build' -- '*.md' '*.sh'` run `make` under the lock, or record a past run or finding.

From the script: its build step is `make -C <checkout> -j<n> ios IOS_SDK=iphoneos IOS_BUNDLE_ID=<id>`, where `<id>`
is `--bundle-id`, else the environment, else `config.mk`. It signs `build/ios-iphoneos/release/Quake2.app`
(`--app` or `IOS_APP` for another) and refuses an app with another bundle identifier. So:

- `make` reads `config.mk`, and its value goes over the environment's: an identifier from `--bundle-id` always has to
  be on the `make` command line too, one from the environment only when `config.mk` sets another.
- With `DEBUG`, `ASAN`, `UBSAN` or `IOS_ROOT` set, `make` writes the app elsewhere, so the skill says to pass `--app`.
  The one-command deploy looked in the same release path. This slice left that gap; [FIX485](FIX485.md) closed it.
- In the one command, the script refuses a missing identifier, data folder, device or profile before it builds; in
  two, after. The skill says to check the identifier, the data folder and the device first.

`CLAUDE.md` names `make ios IOS_SDK=iphoneos` and `scripts/ios-device.sh deploy`, that the deploy is run only when the
person asks, and that on a shared host the `ios-deploy` skill applies.

### Checked and not run

Dry runs only (`make -n ios IOS_SDK=iphoneos`): with a scratch `CONFIG_FILE` that sets `IOS_BUNDLE_ID` and another
value in the environment, the plist takes the file's; with the value on the command line, that one; with `DEBUG=1`
the app is under `build/ios-iphoneos/debug/`. No device was used, nothing was built for a device, and neither
`deploy` command was run.

## Slice E: the pointer's rules are not in the renderers (AR-09)

FIX374 put `GLimp_GrabWanted`, `GLimp_PointerChanged`, `GLimp_LookMove` and `GLimp_ButtonChanged` into
`src/client/vid/glimp_hidpi.c`, which `ref_soft`, `ref_gl1` and `ref_metal` link.

### The experiment

Before any change of this slice: `scripts/bench/bench.sh lock run build -- make -j4 ref_soft`, then
`nm -m release/ref_soft.dylib` for the four names:

```
000000000002349c (__TEXT,__text) non-external (was a private external) _GLimp_ButtonChanged
0000000000023344 (__TEXT,__text) non-external (was a private external) _GLimp_GrabWanted
00000000000233dc (__TEXT,__text) non-external (was a private external) _GLimp_LookMove
000000000002338c (__TEXT,__text) non-external (was a private external) _GLimp_PointerChanged
```

So the code was in the library and was not exported (`nm -gU` lists `_GetRefAPI` alone): dead code in the
renderer, not a second interface.

### What moved

The four functions and their comments moved to `src/client/input/pointer.c`, byte for byte (a `diff` of the old
tail of `glimp_hidpi.c` with the new file's). The client and the unit suite link it. No renderer does, and the
iOS, tvOS, visionOS and static builds take the client's one list. The names are unchanged, and the declarations
and `glimp_look_t` stay in `vid/header/vid.h`, which `sdl3.c` includes through `header/client.h` and `glimp_sdl3.c`
through `header/ref.h`. `GLimp_RelativeMouseWanted` and `GLimp_RelativeMouseReport` stay in `glimp_hidpi.c`. The one
new include edge is `input/pointer.c` to `header/client.h`, as in `ingate.c` and `padmap.c`. The tests stay in
`tests/unit/test_hidpi.c`.

### Built and read

Built after the move: `client` and `ref_soft`. The same `nm` finds none of the four names in
`release/ref_soft.dylib`; `release/quake2` has all four. `ref_gl1` and `ref_metal` were not built: their object
lists in the `Makefile` were read, and neither names `pointer.o`. No game was started, so the mouse was not tried.

## Slice F: no unit test holds a copy of a key table (AR-10)

### The copies as found

| copy | of what | now |
|---|---|---|
| `test_keypreset.c`, `core[]` | the commands of `bindnames` (24) | the test is in `test_menu_saved.c`, which includes `menu.c` whole, and walks `bindnames` |
| `test_keypreset.c`, `wasd[]` and `classic[]`, and 14 single asserts | the two keyboard tables of `doc/020_installation.md` (18 and 26 rows) | the test reads the manual |
| `test_padmap.c`, `doc[]` | the controller table of the manual (15 rows) | the same reader, in `test_keypreset.c` |
| `test_keybind.c`, `kb_autobind_rows` | the same 15 rows | `PadMap_DefaultFor` |
| `test_keybind.c`, `kb_first_start_rows`; `test_padmap.c`, `want[]` | 12 of those rows, the touch overlay's | `PadMap_TouchKeys`; `test_padmap.c` keeps the 12 keys and their order, without the commands |
| `test_keypreset.c`, the plans over the stock bindings | most rows of each of the three tables | the preset's own rows that the player does not have, with the keys that are cleared and the number of changes written out |

No test held a copy of `multiplayer_key_bindnames`, `controller_bindnames` or `controller_alt_bindnames`; the manual
has no table of them, nor of `bindnames`. Nothing in `src/` changed, so a player has the same tables.

What stays are lists that say what a test expects of a case and are no copy of a table: the omissions of each preset,
the nine actions a controller must reach, the commands that a preset clears and those that it leaves, and the
keys and commands of five touch zones (8 rows, with the inventory closed or open).

### The comparison

`keypreset_tables_are_the_manuals` and `keypreset_pad_table_is_the_manuals` read `doc/020_installation.md` at run time
and compare row by row, in order: the key, the command and, for a controller, both printed names. Those come from
`PadMap_StyleName`, but for the four rows of the d-pad and for "RS (press)": these names stand in the test, as does how
the manual spells a key ("Page Down", "wheel up"), and it takes each of them in either column. So "RS (press)" in the
PlayStation column, where "R3" belongs, is not seen. A failure names the line of the manual. The column "action" is
compared with nothing, since the source has no such words; an empty one fails.

A change of the manual alone runs these tests, in the local gate and in the build job of a pull request:
`scripts/text-select.sh` does not take `doc/020_installation.md` for a text, so the change gets the full gate and not the
short check ([PERF16](PERF16.md)). `tests/check-text-only.sh` holds that with a case and a mutant.

What remains is the merge guard. `doc/020_installation.md` is still in `merge.allowedDrift`, which is the owner's list, so
a lane may land without a new gate when `main` changed only the manual (and other listed paths) since. When both changed
the same key table, the manual and the source can then differ on `main`. The push that lands such a lane runs the suite,
since no pull request tested that tree, and turns red.
`tests/check-allowed-drift.sh` names this pair in its exemptions. It did not see the reader before, since it took a
`#define` line of a C file for a comment; now such a line counts.

The manual and the source agreed in every row; no row of either changed.

### Red then green

Each is one replacement in the manual or the source, then `make test` with the three tests; all 24 are red, and the
tree without a change is green before and after:

- the manual: in the WASD table a command changed, a key changed, a row dropped, a row added; in the classic table a
  row changed, dropped, added; in the controller table a command, an Xbox name and a PlayStation name changed, a row
  dropped, a row added;
- `keypreset.c` and `padmap.c`: in each of the three tables a row changed, dropped, added;
- `bindnames`: an action added that no preset has a key for, a command changed, and a command dropped that the WASD
  preset leaves out. A dropped action that a preset does bind stays green here; `tests/check-menu-audit.sh` holds the
  labels of the page to `docs/menus/AUDIT.md`.

```
FAIL keypreset_tables_are_the_manuals: doc/020_installation.md:416: "`q`" has `weapprev`, the source `weaplast`
FAIL keypreset_pad_table_is_the_manuals: doc/020_installation.md:369: row 16, "LS", is not in the source
FAIL menu_presets_reach_every_action_of_the_keys_page: preset 0, "best weapon" (weapbest): no key
```

### After the review

- A change of `doc/020_installation.md` alone: the script as it was gave the 15 checks of the short check; now it says
  `text-select: no text-only change: path 1 is not in the list of texts`.
- `tests/check-allowed-drift.sh` with the old rule for a comment: `the search of check-define.c (#define MANUAL
  "doc/020_installation.md") gave '', expected named`. With the new rule and no exemption: `the list matches
  doc/020_installation.md, which tests/unit/test_keypreset.c names`. It names no other pair. `tests/text-readers.py`,
  which looks for the folders, has the same new rule, and finds nothing new.
- A plan with a row too few ends its test at the count (`required: kp_want(...) == 13`), before the rows are read.

Two follow-ups of slice A: the manual says that a pak with a line break in its name is not copied, and
`tests/check-ios.sh` refuses a second copy of the data rule in `scripts/ios-*.sh`: a glob for the paks of `baseq2`, or a
loop over `players video music`. It knows these two spellings and no other; two samples show that it refuses them.
