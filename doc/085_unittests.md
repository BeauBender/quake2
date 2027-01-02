# Unit Tests, Pins And Coverage

Portmanbeau Quake II has a small unit-test suite for the engine code that
reads untrusted data and drives the console: network messages, the
tokenizer and info strings, downloads, the filesystem and `.pak` files,
the collision BSP loader, cvars and the command buffer. It needs a C
compiler, make and SDL's headers for two of its test files (vendored on
macOS, from the system elsewhere): no SDL library, no game data, no
network, no window, and no test framework.

## Running the suite

```sh
make test
```

This builds `build/release/test/yq2test` (or `build/debug/test/` with
`DEBUG=1`) and runs it. The test binary links the objects that `TEST_OBJS` in
the `Makefile` lists: the same objects as the
dedicated server `q2ded`, built with the same flags (but for `cmdparser.c` and
`sv_save.c`, which are built as for the client, without `DEDICATED_ONLY`, so that
a line it does not know goes to the server, FIX456, and `load` asks what the end
of the connection changes, FIX482; and but for `clientserver.c`, whose `Com_Error` is the
client's and ends the connection in a test that sets `stub_error_ends_connection`, FIX518; and in `filesystem.c` a change of the game directory
saves the `config.cfg` of the one that is left, as in the client, FIX529), plus the client
files `cl_conback.c`, `cl_download.c`, `cl_parse.c`, `cl_network.c`, `cl_entities.c`, `cl_prediction.c` (FIX232, tested in `tests/unit/test_cl_prediction.c`), `cl_input.c` (FIX236, tested in `tests/unit/test_cl_input.c`),
`cl_screen.c`, the image loader `cl_image.c` (FIX562, for the `.tga` and `.pcx` skies of `tests/unit/test_upscale_cmd.c`), the texture upscaler's checks, decisions and file write `cl_upscale.c`, its run across frames `cl_upscale_run.c` (TASK331, tested in `tests/unit/test_upscale_run.c`), the re-release MD5 import `cl_md5import.c` (TASK269, tested in `tests/unit/test_md5import.c`), the cinematic still's size checks `cl_cinsize.c` (tested in `tests/unit/test_cl_cinsize.c`, which also includes `cl_cin.c` whole for the frame a cinematic draws, FIX432), the sound frontend `sound/sound.c`, the WAV header checks `sound/wave.c` and the window
code's SDL-free part `vid/glimp_hidpi.c`, the video menu's rules `menu/vidrules.c` (`tests/unit/test_vidrules.c` includes the Metal renderer's pure `rm_metalfx.c` whole, FIX439), the performance display's rule `perfdisplay.c` (TASK343, tested in `tests/unit/test_perfdisplay.c`), "measure speed" `menu/optimize.c` and the ray-tracing presets with their A/B side `menu/rtpreset.c` (tested in `tests/unit/test_optimize.c` and `tests/unit/test_rtpreset.c`), the input gate `input/ingate.c` (FIX48, tested in `tests/unit/test_ingate.c`), the touch controls `input/touch.c` (tested in `tests/unit/test_touch.c`), the controller's default mapping `input/padmap.c` (TASK333, tested in `tests/unit/test_padmap.c`), the keyboard presets `input/keypreset.c` (TASK337, tested in `tests/unit/test_keypreset.c`, which also reads the three key tables of `doc/020_installation.md` and compares them with both files, TASK345), the pointer's rules `input/pointer.c` (FIX374, tested in `tests/unit/test_hidpi.c`), the key bindings and who wrote them `keybind.c` (FIX156, tested in `tests/unit/test_keybind.c`), the effects `cl_effects.c`, `cl_lights.c`, `cl_particles.c` and `cl_tempentities.c` (FIX104, included whole in `tests/unit/test_cl_time.c`), `cl_console.c` and `cl_main.c` for `condump` and `record` (TASK301, included whole in `tests/unit/stub_client_cmds.c`, tested in `tests/unit/test_mkdir_nonfatal.c`) and the console's background (FIX432, tested in `tests/unit/test_cl_screen.c`) (see "Client stubs" below),
the shared renderer files `src/client/refresh/files/surf.c` and
`src/client/refresh/files/imgscale.c` (`scale2x`, `R_FloodFillSkin` and
`R_Convert8to32`, shared by the client and the renderer and tested in
`tests/unit/test_imgscale.c`), the PNG, JPEG and TGA decoder
`src/client/refresh/files/imgdecode.c` behind `cl_image.c` (with it the suite
links ImageIO on macOS; its own test is `tests/check-image-decoder.sh`), the MD5 model parser
`src/client/refresh/files/md5.c` (TASK268, which needs only the C library,
tested in `tests/unit/test_md5.c` on generated files), the Metal
renderer's pure part of the MD5 models `src/client/refresh/metal/rm_md5pure.c`
(TASK270, the C library and `md5.h` alone, tested in
`tests/unit/test_rm_md5.c`; its load, `rm_md5.c`, is included whole by
`tests/unit/test_rm_md5load.c`) and its cache of skinned frames
`src/client/refresh/metal/rm_md5cache.c` (the C library alone, tested in
`tests/unit/test_rm_md5cache.c`), the pure part of a wall's detail up close
`src/client/refresh/metal/rm_detail.c` (TASK432, the C library alone, tested in
`tests/unit/test_rm_detail.c`; its part of the scene, `rm_detailscene.c`, is included whole by
`tests/unit/test_rm_detailscene.c`, with a fake `ri` and back end), the worked shape of the other walls in its table
`src/client/refresh/metal/rm_relief.c` (TASK429, the C library alone, tested in
`tests/unit/test_rm_relief.c`, which `tests/check-ref-metal.sh` also builds alone for its mutants; what is baked for
each row is pinned by its bytes, whatever the number of cores, in `tests/unit/test_rm_bake.c`), the table of the game's screens
and the rule of their glass `src/client/refresh/metal/rm_screens.c` (TASK449, the C library alone, tested in
`tests/unit/test_rm_screens.c`, which `tests/check-ref-metal.sh` also builds alone for its mutants; its part of
the scene is in `rm_detailscene.c` and tested there), the larger picture of a screen's display
`src/client/refresh/metal/rm_displays.c` (TASK452, the C library alone, tested in
`tests/unit/test_rm_displays.c`, which `tests/check-ref-metal.sh` also builds alone for its mutants; its part of
the scene is in `rm_detailscene.c` and tested there), the classes by which a wall shines
`src/client/refresh/metal/rm_material.c` (TASK451, the C library alone, tested in
`tests/unit/test_rm_material.c`; what a draw is told of them is `rm_detailscene.c`'s), the scene's side of the
floors that answer the lamps `src/client/refresh/metal/rm_gloss.c` (TASK430, a map's table of its triangles
and damp places; included whole by `tests/unit/test_rm_detailscene.c` beside `rm_detailscene.c`; its
arithmetic is tested in `tests/metal/rm_gloss_test.c`), the light that a screen gives
`src/client/refresh/metal/rm_screenlight.c` (TASK455, the C library alone, tested in
`tests/unit/test_rm_screenlight.c`; its part of the scene, `rm_screenlightscene.c`, is included whole by
`tests/unit/test_rm_screenlightscene.c`, with a fake `ri` and renderer, and `tests/check-ref-metal.sh` builds
both alone for their mutants), the pure part of its shot marks
`src/client/refresh/metal/rm_marks.c` (TASK427, the C library alone, tested in
`tests/unit/test_rm_marks.c`) and the client's side of them `src/client/cl_marks.c`
(tested in `tests/unit/test_cl_marks.c` on a line through a map that the test
answers itself, and from each temp entity through the real `CL_ParseTEnt` in a small
map with a door); the marks in the scene, `rm_marksscene.c`, are included whole by
`tests/unit/test_rm_marksscene.c`, with a fake `ri` and back end; and
`tests/unit/test_imgsize.c` includes `src/client/refresh/files/pcx.c` and
`wal.c` whole, with a fake `ri`, and tests the pure checks in `imgsize.h`; only
`main()` is replaced by the
test runner. The test objects also define `YQ2_UNIT_TESTS`, which builds
the hooks only a test calls (`Sys_ForgetHomeDir`, which clears the cached
home directory, `sys_test_binary_dir`, with which the runner gives each
run a binary directory of its own, `<scratch>/bin/`, and `cbuf_test_usec`,
which a test adds to the clock of a loop of console text (FIX507), so that it
does not wait; no shipped binary holds them) and the macOS client's data folder code.
What a server's text may start is counted over a frame, and the runner begins one before
each test (`Cbuf_NewFrame`); a test that plays many frames of a server calls it for each.
Two runs may run at once and another program may hold UDP port 27910, so a test writes nothing beside the
real binary and does not depend on that port being free.
`tests/unit/test_bspgraph.c` includes the renderer's
BSP loader `src/client/refresh/files/models.c` whole. Each compile writes
down what it included (`-MMD -MP`), so a change of that file builds the
test object again; the `Makefile` names it as a prerequisite too, from the
time when macOS builds tracked no includes. In the same way
`tests/unit/test_rm_model.c` includes the Metal renderer's model loader
`rm_model.c`, with the renderer symbols it needs stubbed, `files/pvs.c`,
`rm_warp.c`, which cuts a warped face while the map loads, and `rm_light.c`
for the light point. `test_rm_image.c`
includes `rm_image.c`, with the call that sets the samplers noted (FIX444).
Both use the rules of `rm_pure.c`, which is linked in, not stubbed, and
`test_rm_model.c` the matrices of `mtl_matrix.c`. The last line says how many tests ran and how many failed; the
exit status is 1 when a test failed and 2 when no test ran at all (a
name filter that matches nothing, or a usage error), so a run that
proved nothing never passes. `make clean` removes the build. Run it
between builds with `ASAN=1`, `UBSAN=1` and `DEBUG=1`: they share the
directory `build/debug/`, and a change of flags alone compiles no object
again.

Options for the runner go into `TEST_ARGS`:

```sh
make test TEST_ARGS=--list            # list the tests
make test TEST_ARGS="--verbose msg_"  # run tests whose name contains msg_,
                                      # and print what the engine printed
```

`--list` only prints the test names and exits 0; it is not a test run.

The suite also runs as part of `scripts/test.sh`, the check every commit
must pass. The gate calls `make test UPDATE_PINS= TEST_ARGS=`, so
neither variable set in the environment reaches it: the gate always
runs every test and only ever compares against the pins, it never
rewrites them. `scripts/coverage.sh` does the same.

### The short check of a change of text

One kind of change gets a short check in place of the full gate (PERF16,
[runbook](../docs/runbook/PERF16.md)): when every path that differs from the
merge base with `origin/main`, committed or not, is a text that no build, unit
test or harness test reads, `scripts/test.sh` runs only the checks that read a
text. It leaves out every other check, the build of `q2ded` and the game
module, and this suite, and it says so in one line that names the checks it
runs. `scripts/text-select.sh` holds both lists: which files are such texts
(`README.md` and most of the Markdown under `doc/` and `docs/`) and which
checks read them. The gate runs the copy of that file at the merge base, so a
change cannot call itself a text.

Everything else gets the full gate: any other path beside the texts, a file
that is deleted or renamed, a link or an executable, no change at all, and
`GATE_ALL=1`. `CLAUDE.md`, `doc/020_installation.md`, `doc/040_cvarlist.md` and
`doc/050_commands.md` are no such texts, since this suite or a check compares
them with the source.

CI does the like for a pull request into `main` and for the push that lands it:
one macOS job runs those checks but two, no job builds anything or runs this
suite, and the required checks still report. The two are
`tests/check-no-local-identity.sh` and `tests/check-identity-env.sh`, which look
for the names of the host that commits and run in the local gate alone
(`tests/ci-local-only.txt`). A pull request into another branch gets the full
suite. So does a text that lands behind a commit whose push run did not pass,
unless that run was cancelled or still going on its first attempt and a pull
request tested the change. The nightly run always runs everything.

### When the graphics of the Mac have stopped

Before its first check the gate asks the graphics chip for one small result,
and again when a check that draws has failed or runs for long. With no answer
in 45 s it starts nothing more, ends with the status 3, and its last line says
what to do: push all work first, then restart the Mac in the normal way, before
its screen is woken. `gate_draws` in `scripts/test.sh` names the checks that draw
(TASK413, [runbook](../docs/runbook/TASK413.md)).

### Before a review and the gate

A lane runs `scripts/lane-checks.sh` first: the quick checks and the slow steps
that one of its path rules names for the change. It names what it left out, and
on a line of its own the checks among them that belong to a changed file.

### The gate's record

Every run of `scripts/test.sh` appends one JSON line to
`gate-times.jsonl` in the git common directory (`git rev-parse
--git-common-dir`; `.git/gate-times.jsonl` in the main checkout). Every
worktree of the checkout shares that file, and it is outside the tracked
tree (TASK312, [runbook](../docs/runbook/TASK312.md)). The line is written
on a pass, on a fail, and when a signal ends the run, once per run. A run
that ends before it starts its clock writes nothing: the lock refused, or
the lock shell was gone at the start. The record is written only when the
file is absent or is a regular file that is not a symbolic link and can be
written. Anything else (a FIFO, a link, a directory, a read-only file) gets
one warning line on standard error and no write. So does a clock that
cannot be read, or reads before the gate's start: the line would have no
time or no wall seconds, and the reader below takes no such line. A failed
write never changes the gate's exit status. No host or account name is
written.

The fields, in this order:

- `v`: the format, 1.
- `ts`: when the line was written, UTC, `YYYY-MM-DDTHH:MM:SSZ`.
- `head`, `tree`: the commit and its tree that the gate ran on (`null`
  outside a commit). Uncommitted changes are not in them.
- `outcome`: `pass`, `fail`, `signal`, or `short`, a pass of the short check
  above (a red one is a `fail`). `signal` means that a signal
  ended the run: TERM, INT or HUP through the gate's stop path (while the
  checks run), one at a moment with no trap of its own (the selection, the
  makes), or one that killed the scheduler or a make. A gate that ended
  because it could not source `scripts/lib/rt-device.sh` is recorded so too,
  though it exits 1. One without `scripts/lib/gate-env.sh` writes no line.
- `status`: the gate's exit status, or `null` when a signal with no trap of
  its own, or a missing `rt-device.sh`, ended the run. bash 3.2 then hands the gate the status of the
  command before the signal, not the signal's, so the gate cannot know it.
- `wall_s`: whole seconds from the gate's clock start (after the host lock
  is granted) to the line.
- `dirty`: `true` when the worktree held changes that were not committed, or
  untracked files that git does not ignore, as the line was written; `null`
  when git could not say. Lines from before PERF8 do not have it.
- `failed`: the checks that failed. When a fail names no check, the step
  that failed: `make server game`, `make test`, `checks` (the scheduler
  failed without naming a check, for example when it refused its
  arguments), `HDR GPU probe` (every check passed, but this Mac's GPU traces
  rays and the probe did not run whole: it did not run, or it ran without its
  render stage on a GPU that has one), `tests/metal/rt_device.m` (the GPU
  gave no answer to that question) or `mktemp` (there was no directory for
  the program that asks it). Empty on a pass. On a signal, the checks
  that had failed before it, if any.
- `selection`: the selection lines the gate printed (`every check runs:
  ...`, `harness checks left out ...`, `mutants not run ...`, or `the short
  check: ...` alone), and last, on
  every outcome, what became of `tests/metal/rmb_light_probe.m`: `test.sh:
  HDR GPU probe: ` and one of `ran: <n> checks, 0 failed`, `ran without its
  render stage: <n> checks, 0 failed`, `ran without its fallback cases: <n>
  checks, 0 failed`, `ran and failed (status <n>)`,
  `skipped: no Metal device with ray tracing`, `skipped: no
  ref_metal.metallib (<why>)`, `skipped: tests/metal/rmb_light_probe.m does
  not compile`, `skipped: tests/check-ref-metal.sh recorded nothing` or, for
  the short check, `not part of the short check`
  (docs/runbook/FIX438.md says when the others). The gate prints that line at its end,
  too; the record holds it even when standard output is closed. Where the
  graphics of the Mac have stopped, the line that says so follows it.
- `gate_jobs`, `bench_lock`: `GATE_JOBS` and `BENCH_LOCK` as the gate saw
  them, or `null` when unset.
- `load_start`, `load_end`: the 1, 5 and 15-minute load averages
  (`sysctl -n vm.loadavg`) at the clock start and at the line, or `null`.
- `merge_gate`: `yes` when the gate ran in the worktree that the dev-loop
  `merge-gate.sh` makes (a path ending in `/devloop-merge-gate.XXXXXX/wt`),
  otherwise `unknown`. merge-gate.sh sets no marker, so a direct run is
  never proven.
- `checks`: each check that the scheduler printed, with its wall seconds
  (`scripts/gate-checks.sh`, the seconds of its `gate: <check>: ok, N s`
  line). After a signal, only the checks that had ended.

Every string is escaped byte by byte, so every line parses as JSON:
a quote, a backslash, and any byte below 32 or above 126 become `\u00XX`.

```sh
scripts/gate-times.sh --since 2026-12-08            # or 2026-12-08T09:30:00Z
```

prints the number of runs, and the median and maximum wall seconds of each
outcome, for the lines at or after that time. Two lines say how many trees
were gated more than once in that time, how many runs came after the first and their wall
seconds, with a run after a green one (`pass` or `short`) apart from a run
after a red or stopped one. A run with uncommitted changes tested no tree, and
a line without `dirty` or `tree` cannot say: both are only counted. It then counts the lines it
skipped because they do not parse. A malformed time is refused (status 2).

## Pins

A pin is a committed expected output: the bytes a message writer
produces, the tokens the parser returns, the messages a loader prints
when it refuses a broken map. Pins are text files under
`tests/pins/unit/`, one per name, each starting with a header that says
which test produced it. A test compares what the engine does today with
the pin and fails on any difference, printing the first line that
differs.

When a change to the engine is meant to change such an output, update
the pins and review the diff:

```sh
make test UPDATE_PINS=1
git diff tests/pins/unit/
```

Only the exact value `1` turns this on; `UPDATE_PINS=0` or any other
value compares as usual.

Commit the changed pins together with the change that caused them and
say in the commit message why the output changed. A pin diff nobody
expected is a regression.

The test data (paks, maps, messages) is generated by the tests
themselves in a temporary directory; nothing is downloaded and no file
from the retail game is used. `data` in that directory is the home
directory of the engine under test, so what the engine writes, in
`baseq2` and in a mod, lands there too.

## Writing a test

Tests live in `tests/unit/test_*.c`. `tests/unit/test.h` is the whole
interface: `TEST(name) { ... }` defines and registers a test; `T_CHECK`,
`T_EQ_INT`, `T_EQ_STR`, `T_EQ_MEM` and `T_EQ_FLT` report a failure and
go on; `T_REQUIRE` ends the test. `T_EXPECT_DROP(statement)` expects the
statement to end in `Com_Error(ERR_DROP)`, the way the engine refuses
bad data, and `t_console()` returns what the engine printed, up to and
including the error's text; what the teardown prints after it is not
kept.
`t_expect_exit()` runs a function in a child process, for code that
ends in a fatal error; it returns the child's exit status, and a child
that runs longer than `t_child_timeout` seconds (10) is killed and
reported as `T_EXIT_TIMEOUT`, so a hang cannot stall the gate. A test
whose child walks through hundreds of cases sets it to 60 around its
children, since a busy machine can be slower than ten seconds. A check
that fails inside the child fails the test, and so does a child killed
by a signal (its output is printed; a sanitizer report is in it on a bare
`make ASAN=1 UBSAN=1 test`, and in a log file under
`tests/check-unit-sanitizers.sh`, which prints it). A child ends where it
fails: a `T_REQUIRE` or a `Com_Error(ERR_DROP)` that nothing in it catches
never goes back into the runner (FIX468). `t_alone()` runs the calling test in
a new process of the runner, for a state that no test before it may have
touched, as "no map loaded yet" (FIX576). `t_pin(name, text)` compares against a pin.
A new `test_*.c` file is picked up by the Makefile automatically.
`tests/unit/level_server.c` is a server for one client of `tests/unit/test_download_dirs.c`: the real functions of `sv_user.c` and `sv_send.c` and a real netchan over the loopback, with a level and two files of its own (FIX267).
`tests/unit/test_savegame.c` (FIX1, FIX450, FIX472, FIX488, FIX554) loads the game module that ships, as the
engine does, so `make test` builds that first.
`tests/unit/test_ipfilter.c` includes the game module's `src/game/g_svcmds.c` whole, with a fake `gi` and `filterban`, to test the IP filter; the `cmd_write_` tests of `tests/unit/test_cmd_playeronly.c` run its `ServerCommand` (FIX500).
`tests/unit/test_gamemap.c` includes `src/game/g_main.c` in the same way, with small stand-ins for the rest of the game, to test the end of a level.
Two more tests include product files whole (FIX437): `tests/unit/test_game_alloc.c` the game's `src/game/savegame/savegame.c`
(`maxentities` and `maxclients`), and `tests/unit/test_snd_driver.c` the sound backend
`src/client/sound/sdl.c` (the audio driver), with stand-ins for the SDL calls.
`test_snd_driver.c` reads SDL's headers (on
macOS the vendored ones); `test_game_alloc.c` does not. Neither links SDL. Such a test needs
no stub for what it does not call: the linker drops unused functions from the test
binary (`TEST_LDFLAGS` in the `Makefile`) and reports a missing symbol only when
something that is kept uses it. In the same way, a name that two test files define is
an error only when something that is kept uses it. A function that is only looked up by name at run
time (`dlsym`, a runtime's hook) is dropped too: add it to `TEST_ROOTS` in the
`Makefile`, with a comment that says who asks for it. A change of the link's
flags or roots links the binary again (`yq2test.link` beside it holds the line).
When another test includes the
same product file and the link then fails on names defined twice, `TEST_PRIVATE` in the
`Makefile` makes the names of one test's object its own.
`tests/unit/test_menu_hold.c` (FIX533) is one: it includes `cl_screen.c`, `cl_view.c` and the Metal
renderer's `rm_hold.c`, and counts the 3D scenes that are drawn behind an open menu.
`tests/unit/test_con_notify.c` (FIX558) prints through the real `Com_VPrintf` into the real console (`stub_console_prints`) and reads the rows that `Con_DrawNotify` draws over the game (`stub_drawn`). It also changes the console's width under a line that has no end yet (FIX559), and presses the real keys of `cl_keyboard.c` in the chat line to read where its cursor is drawn (FIX567).
`tests/unit/test_vid_start.c` (TASK382) takes `VID_CheckChanges` and `VID_NoRenderer` out of `vid.c` and ends the engine where Metal does not start; it runs the real `CL_Shutdown` of `cl_main.c` for what such an end leaves of the console's history.
`tests/unit/test_engine_writes.c` (TASK379) takes the functions that limit a setting out of files that need SDL (`sdl.c`, `glimp_sdl3.c`) or that the suite has no client part of (`frame.c`), with `OGG_RecoverState` of `ogg.c`, and runs each in no line, in the player's and in a server's: whose the value is, the player's own one under it, and what `config.cfg` holds.
`tests/unit/test_ogg.c` (TASK379) is another that includes a file whole, `ogg.c` with its decoder: it restarts the sound where the music's file does not open again, and plays short files of silence that it writes itself to their end, where another track follows and where none does. It also plays damaged files, which are passed over, and compares what music and films put into the queue of samples with the arithmetic of before (FIX540); that queue is the one of `sdl.c`, by way of `test_snd_driver.c`.

A test that crashes (a segfault, an abort) or a run that is
interrupted prints the name of the running test to stderr, and the
runner removes its temporary directory on every way out it can catch.

## Client stubs

The client files in the test binary run as shipped. What they call
outside the suite (the renderer, the SDL sound mixer, input, the menu,
the console, particles and temp entities, and the rest of `cl_main.c`)
is stubbed by two files: `tests/unit/stub_client.c` defines the client
state `cl_download.c` reads, and `tests/unit/stub_client_full.c` defines
empty functions and the cvar pointers for the rest. A few stubs count
what they were asked to draw (`V_AddLight`, `Draw_CharScaled`,
`Draw_PicScaled`, `Draw_TileClear`) so a test can see what the HUD, the
border or a light would have done, `Key_Event` and `Char_Event` record the keys and characters that reach them, and `CL_PinsRun` returns `stub_pins_run` (false unless a test sets it, as `test_ingate.c` does to stand in for a pin run), and `Key_KeynumToString` names a printable key by its character, for `keybind.c`'s config writer (`stub_client_full.c`); they are in `tests/unit/stub_client.h`, with `stub_client_cvars()`,
which a test calls first to give the cvars a value.
`tests/unit/stub_client_cmds.c` includes the real `cl_console.c` and
`cl_main.c`, under other names for the functions that
`stub_client_full.c` stubs, so the other tests still run against the
stubs; `stub_client_cmds()` adds the real `condump`, `record` and `stop`
commands, `stub_client_local()` all that `CL_InitLocal` registers (FIX454)
with an empty `snd_restart`, which a new game directory queues, and both are
called in a forked child; `stub_clear_state` set to
`stub_client_clear_state` makes `CL_ClearState` the real one. The suite starts
as the engine starts without a mod: the runner builds no game directory
(FIX454). The file also stubs what the
two call that nothing else in the suite defines; such a stub fails the
test that calls it, unless it set `stub_whole_client` to run the real
`CL_Frame` and `CL_Shutdown`, as the `jobs_` tests of
`tests/unit/test_upscale_cmd.c` do. With it `CL_Disconnect` writes the
real `config.cfg` too, for the `optimize_config_` tests of
`tests/unit/test_optimize.c`. Four may be called by any test:
`Draw_StretchPic`, which records its rectangle, `Key_WriteBindings`, which
calls the real one of `test_cbuf_lines.c` (with `stub_whole_client` it does
nothing), and `CL_ClearEffects` and `CL_ClearTEnts`, which the real `CL_ClearState` calls
and which do nothing.
`tests/unit/test_cbuf_lines.c` includes the real `cl_keyboard.c` in the same
way, for the console, the chat and the keys (FIX487).
`tests/unit/test_config_kept.c` holds which start is a first one (TASK394), runs the real `CL_WriteConfiguration` and
the real key code of these two files in a child with a home directory of
its own, so that `config.cfg` is written and loaded as in the game. It
defines `fopen`, `rename` and `fsync` for the whole suite, so that a test can
have the reads of one file fail, or one step of a write of `config.cfg`
(FIX555), and gives `CL_Disconnect` the real writer through
`stub_write_configuration` (FIX491).
`tests/unit/test_end_error.c` ends a connection with an error, and has the
player's config files, which the way back to their game directory loads, raise
another one (FIX518): the program goes on, with all of the files loaded, and
`game` is still a setting that is saved (FIX529).

`tests/unit/test_cbuf_runaway.c` runs text that starts itself again in a
child with a time limit and a limit of rounds (FIX507): a new way for text to
run text gets its row there. It also has a server's messages that name a game
directory (FIX516). A change of the game directory by a level start
is in `tests/unit/test_sv_levelname.c`, which has a game that starts levels, and the
autosave of the first level after it in `tests/unit/test_first_level.c` (FIX525). A test sets up
`cls`, `cl` and `net_message` itself and reaches static functions
through the public ones (`CL_ParseServerMessage`, `CL_ReadPackets`,
`SCR_UpdateScreen`, `SV_ExecuteUserCommand`). Run `make ASAN=1
UBSAN=1 test` after a change to this code: the bounds tests rely on the
sanitizers to report an out-of-bounds access. The test objects are built
with `-fno-sanitize-recover=undefined` in that build, so a report of
undefined behaviour ends the run with a failure; the shipped binaries
keep the default and only print it. On macOS a report names each frame by
the program and its offset, `(.../yq2test:arm64+0x100012345)`, and not by
its function: to find the names the sanitizer would start `atos` on the
running program, which waits for ever on a Mac with Developer mode off.
`atos -o <program> -arch arm64 0x100012345` prints the function and the
line from the file. `ASAN_OPTIONS=symbolize=1` asks for the names again. The gate and CI run that build on
every run, in a scratch copy of the tree, through
`tests/check-unit-sanitizers.sh`.

`tests/unit/test_gfx_saved.c` includes the real video menu, `videomenu.c`
and `qmenu.c` (FIX426), and `cl_keyboard.c` for Alt + Return (FIX444),
and stubs the few things they use from the rest of the client. Its
`vidapply_*` tests hold how each video setting applies (TASK335) and
compare that with `doc/040_cvarlist.md` and `docs/menus/AUDIT.md`, and
its `try_*` tests hold the question after "apply". A restart runs the
engine's own `VID_CheckChanges`, which the Makefile cuts out of `vid.c`,
over a stand-in for the loading of a renderer.
`tests/unit/test_padplug.c` (FIX331) runs what looks for a gamepad when one
comes or goes, which the Makefile cuts out of `input/sdl3.c`, over a list of
joysticks in SDL's place.
`tests/unit/test_menu_saved.c` includes the other menus, `menu.c`
(FIX443), and stubs the few things it uses from the rest of the client.
The Makefile cuts the speeds of `joy_sensitivity` out of `input/sdl3.c` for
its `joy_*` tests (FIX482), and `IN_Devices`, which says what is connected,
for `devices_are_what_sdl_and_in_touch_say` (TASK384).
Its tests set `stub_real_menus`, so that the video menu of
`tests/unit/test_gfx_saved.c` opens its pages in that file's stack too.
It reads `docs/menus/AUDIT.md`, so a new menu item that writes a cvar
needs its row there and a key of the test that reaches it.
`menu_every_item_twice_beside_a_servers_values` finds the items by
opening the pages from the main menu (TASK379). An item that writes no
saved setting needs a row with the reason in its table `tw_left`.
`tests/unit/test_key_layouts.c` (FIX580) includes what the Makefile cuts out of
`input/sdl3.c` for a key, for text and for a controller's axis, and sends it the
events of keyboards that are not US: what the key bindings page binds is what the
game gets. Its `stick_*` tests push the left stick in a menu.
`menu_press_every_action_of_every_page` (`tests/unit/test_menu_press.c`) binds,
clears, binds again, saves and plays every action of the four binding pages.
`tests/unit/test_menu_slots.c` opens that menu's pages of saved games over
two game directories on the disk (FIX517), and every page that has a
command as a server's line does (FIX523).
`tests/unit/test_save_whole.c` (FIX554, macOS only) lets each file of a save
fail as it is made, at its first and at its last write, and ends the program
in front of each step that changes the disk, lets each move of a file and
each listing of a folder fail, and forks a second program that saves in the
same folder. Its `remove`, `nanosleep`, `opendir`, `readdir` and `flock` stand
in front of the system's for the whole suite. The stand-ins
of `fopen` and `rename` (`test_config_kept.c`) and of `mkdir`
(`test_filesystem.c`) ask `t_fopen_hook`, `t_rename_hook` and `t_mkdir_hook`,
which this test sets, so that each system call has one stand-in for all tests.
No test fills a volume.
`tests/unit/test_vidrules.c` reads the table of the graphics presets in
`doc/040_cvarlist.md` and compares it with the code's.

## Coverage

```sh
scripts/coverage.sh
```

builds an instrumented copy of the suite in an emptied `build/coverage`
(so that every run starts from the same state), runs
it and prints the percentage of source lines it executed, per
directory, for three files and in total. It uses only the tools that come
with the compiler: `llvm-cov` and `llvm-profdata` (through `xcrun` on
macOS) for clang, `gcov` for gcc. It fails when one of them is missing or
fails.

The total must not fall below the floor recorded in
`scripts/coverage-floor`. A line `<tool> <directory> N` (for example
`llvm-cov src/common 80`) adds a floor for the top-level directory row of
that name, and `src/client/cl_download.c`, `src/client/cl_parse.c` and
`src/client/cl_tempentities.c`, which read a server's downloads, its
messages and the temporary entities in them, have a row and a floor of
their own. A row with no line is not checked, and a line naming a
directory or file the run did not measure fails, so a typo cannot disable
a floor.

The floors compare the covered lines, not the printed percent: 806 of
4243 lines print as 19.00% and are below a floor of 19. The floor to
write is the measured percent rounded down, or one less when the
measurement is fewer than ten lines above that (in a file of less than
2000 lines, less than half a percent): two runs of the same sources can
differ by a few lines. When it is higher than the floor in
`scripts/coverage-floor`, the script prints `RATCHET` and the line to
write there. At two points or more above a floor it also fails, and the
change that crosses the two points raises the floor, also when earlier
changes brought most of the gain. In a small file two points are few
lines: 15 of 750, 25 of 1250. To raise the floors, replace each line that
the output names and commit; the output holds the lines of every floor to
raise, so one run is enough. Only the `gcov` floor, which nobody has
measured yet, never fails for being too low.

Below a floor the script prints `below its floor of N%` and fails. If the
change lost tests, bring them back; if it adds code that no test runs,
add tests. A change that links another source file into the suite counts
all lines of that file and can fall below a floor with no test lost: only
then lower each floor that the output names, in the same change, to the
measured percent rounded down (or one less, by the rule above), worked out
from the lines the output names and not from its percent, which is rounded,
and say so in the commit message. CI runs this check (the step Coverage);
`scripts/test.sh` does not.

The script validates the whole floor file, for both tools, before the
instrumented build starts, so a malformed file fails at once. A row of
the report that does not have the shape the script prints fails too, with
the row in the message (`tests/check-coverage-floor.sh` tests all of
this without a build).

## Benchmarks and the host lock

`scripts/bench/bench.sh` is the one entry point of the bench harness: a
host-wide lock so that only one heavy job (a build, a gate, an engine
run) runs at a time, and a per-host store of measured baselines, so that
an unchanged build is measured once and reused. The design and the rules
are in `docs/plans/bench-harness.md`. It is `sh` and `awk` only, and
needs no engine for its own self-test, `tests/check-bench.sh` (in the
gate). `bench.sh cases` lists the cases, a line each. How the game is timed
is in [The timing protocol](100_renderpins.md#the-timing-protocol).

```sh
scripts/bench/bench.sh lock run build -- make -j8 ref_metal
scripts/bench/bench.sh lock status
scripts/bench/bench.sh host
scripts/bench/bench.sh cases
scripts/bench/bench.sh inputs --list HEAD null-sleep
scripts/bench/bench.sh baseline put null-sleep HEAD
scripts/bench/bench.sh baseline get null-sleep HEAD
scripts/bench/bench.sh baseline runs null-sleep HEAD
scripts/bench/bench.sh drift null-sleep HEAD
scripts/bench/bench.sh compare null-sleep --before HEAD~1 --after HEAD
```

- `lock run [--quiet] [--needs WORDS] <label> -- <command>` runs the
  command while holding the resources it names: `timing`, `display`,
  `simulator`, `cpu` and `exclusive`, a blank apart. No `--needs` asks for
  `cpu`, and `--quiet` adds `timing` (and writes the quiet marker);
  `timing` and `exclusive` exclude every other job. The lock is the grant,
  `scripts/lib/grant.c`, built on first use: it hands out the whole set at
  once or none of it, in arrival order, and holds it by file locks of its
  own process, so the kernel frees it however that process ends. There
  are `BENCH_LOCK_CPU` cpu units (default 1, so two `cpu` jobs do not run
  at once; every call on a state names the same count, else 78). A second caller waits in the foreground,
  saying once what it needs and who holds the lock, at most
  `BENCH_LOCK_WAIT` seconds (default 3600), then exits 75. Within the same
  bound it waits, saying which, while a process group still runs that an
  earlier hold recorded before its `lock run` or its lock shell was ended
  by KILL (FIX425; `lock status` shows that hold as `stale=<token> ...`,
  and the `lock run` that waits as `lock=held`, with its command not
  started). The one such group it does not wait for is the group it was
  itself called from, its own or an ancestor's: the command of a hold that
  was ended by KILL can still call `lock run`.
  `lock status`
  shows each holder (its label, pid, needs and since) and each waiter in
  the order they are served. While the bridge to an older tree's mkdir
  lock lasts (FIX324, record 0017), it also shows an older tree's holder
  of `<state>/lock` as `bridge=held ...` (then never `lock=free`, since
  every `lock run` waits for it; for a tree older than 3b-1 it names, as
  `untold=`, the recorded commands that may still run, and gives the
  `rm -rf` that frees `<state>/lock` only once none does; a dead older
  holder whose records are all proven gone, each naming a command that has
  ended or an empty `untold.<digits>`, is not shown, and the next `lock run`
  reclaims it, or, when the reclaim cannot finish (a reclaim guard
  `<state>/reclaim.<token>` left behind), gives up and names it, while
  `lock status` still prints `lock=free`), a grant whose
  lock shell still waits for `<state>/lock` as `lock=waiting ...` instead
  of `lock=held`, and `bridge-older=<UTC>`, the last time a lock run or
  lock shell met an older tree's holder (from `<state>/bridge.log`, read
  only while it is a regular file; no such line: never), one of the
  conditions for removing the bridge (meetings only, not every use: see
  record 0017). `<state>/lock.log` (`<state>` is
  `BENCH_STATE`) gets one line when a hold is granted (label, needs,
  seconds waited) and one when it is freed (label, seconds held), or, when
  that path is a link or no regular file, standard error gets them. The
  command runs in its own process group: on Ctrl-C, Ctrl-\, TERM or HUP
  (`lock run` then exits 143 for each; one that lands while the lock
  shell is being started may give that signal's own status, 130 for
  Ctrl-C), or when an adapter's run passes
  its wall time, the whole group gets TERM, then KILL after a grace
  (`BENCH_STOP_GRACE`, default 10 s; the lock gives its command twice
  that, and at least that plus 5 s), and only then is the lock free.
  What the command leaves running in its group when it exits is stopped
  the same way after 1 to 2 s. A group that could not be stopped is
  recorded in `<state>/held/<token>/`, and `lock run` keeps the lock
  until it is gone, or, when no group was named, until the record is
  removed by hand with the `rm` line it prints. A process of the lock
  shell's own group (its helpers, not the command) that not even a KILL
  ends keeps the lock too: `lock run` says so once (once more if only then
  the process table cannot be read), naming the group, and
  does not return, or act on a TERM, until that process is gone (what
  `lock status` and `lock.log` show meanwhile:
  [runbook](../docs/runbook/TASK372.md)). Where the process table cannot
  be read, only a `kill -9` of `lock run` ends that,
  and its line says so. A `kill -9` of
  `lock run` itself, or of its process group, frees the lock at once and
  ends the lock shell and its supervisor (the grant's watcher, which the
  lock shell waits for before it starts and which holds none of the
  lock, KILLs their group), while the command, in a group of its own, may
  still run. A TERM to that group ends the watcher first, so a `kill -9`
  after one does not reach a member that ignores TERM (the header of
  `scripts/lib/grant.c`). The lock reaches the process group only, not a process that moves
  itself into another group or session.
  Being in the background of the terminal, the command gets `/dev/null`
  as standard input when that is a terminal, and a command that uses the
  terminal (reads it, sets it with `stty`, or writes to it under
  `stty tostop`) is stopped by it. A command that stays stopped for 2 s,
  by the terminal or by a stop signal to it (STOP, TSTP, TTIN, TTOU), no
  longer holds the lock: `lock run` says so, stops the command's whole
  group as on a signal (TERM and CONT, then KILL), and exits 74 with the
  lock freed; one that is continued within the 2 s runs on (FIX239).
  Only the command's own process is looked at: a process that it started
  and that is stopped alone still holds the lock while the command waits
  for it. So run anything that prompts without the lock. A Ctrl-Z at the terminal
  does not stop the command: it stops `lock run` alone, the command runs
  on under the lock, and `fg` waits for it again. A command run under the
  lock gets `BENCH_LOCK_TOKEN`, so a `bench.sh` it starts runs straight
  through when it needs no more than its holder holds, and is refused at
  once (69) when it needs more, instead of waiting for itself.
  `lock run` exits with the command's own status, except: 75 the wait ran
  out; 74 the command stayed stopped; 125 the supervisor could not empty the command's group (the lock is
  kept while it has a member); 143 a stop by TERM, HUP, Ctrl-C or Ctrl-\
  (or that signal's own status, when it lands during the start; one that
  lands once the release of the lock has begun is dropped, and the status
  is the command's own; a signal
  that was ignored when `lock run` started does nothing); 137 a HUP, a
  Ctrl-C or a Ctrl-\ to a `lock run` that was started with TERM ignored
  (a TERM does nothing then): the grant KILLs the lock shell, which frees
  the lock (the header of `scripts/lib/grant.c`);
  and, from the grant, 69 a nested call that needs more than its holder
  holds, 70 the grant's state cannot be used (or `<state>/held` or the hold's
  directory in it is a link, or the lock state cannot take
  the record of the command's process group, or the hold lost `<state>/lock`
  before its command started: it is not started), 78 `BENCH_LOCK_CPU` differs
  from the count the state records, 127 the grant refused to run a command
  whose process group it cannot watch (it says so; 127 is also a command
  that cannot be run).
- `lock status` prints lines of these kinds alone, in this order, each when
  there is something to say (`t_lock_status_grammar` in
  `tests/check-bench.sh` holds it to them):
  1. `bridge=held ...`: an older tree's holder of `<state>/lock`;
  2. `lock=held ...` or `lock=waiting ...` for each grant, or `lock=free`
     when there is neither a grant nor an older tree's holder;
  3. `waiter=<n> ...` for each waiter, in the order they are served;
  4. `cpu=<count> held=<units>` while cpu units are held;
  5. `stale=<token> ...` for each hold that ended without its release and
     whose command may still run, or whose records a person has to remove;
  6. `bridge-older=<UTC>`.

  Right after a line of 1 or 2, `hand=<id> rm -f '<path>'` gives the removal
  of each record that is kept until a person removes it, and after a line of
  2 `unread=<id> ...` names each record that could not be read.
- `host` prints the host token (`h-` and 12 hex digits) and the class
  line (CPU, GPU, OS version, physical or VM). Both come from system facts
  only and hold no host name, user name or home path, so they may be
  quoted in public files. Results with different tokens are never
  compared.
- `inputs <commit> [<case>]` prints the build-inputs id (`i-` and 12 hex
  digits) of the git trees the build compiles, plus the case's build
  flags. The case's adapter names those paths (the `null` adapter: a
  make layout of `Makefile`, `src/`, `third_party/` and any top-level
  `*.make`); without a case the whole tree is hashed. `--list` shows what
  it hashed and with which tool (`shasum`, else `cksum`; a tool that fails
  is an error). With the adapter's paths, a documentation-only commit
  keeps the inputs, and so the baseline.
- `baseline put <case> <commit>` measures the case's runs through its
  adapter and stores them as one set, made live by a single rename, so a
  failed store leaves the old baseline as it was; `baseline get` prints
  them, and `baseline runs` the paths of their run files. `drift` measures
  one run and checks it against the stored ones; outside the tolerance it
  measures the baseline again, as the next set, and keeps the old set
  beside it.
  `compare` prints the median, p90, minimum and maximum of each side and,
  when the case states an acceptance, a `verdict=pass` or `verdict=fail`
  line (exit 1 on fail).

A case is `scripts/bench/cases/<name>.case`, plain `key=value` lines (the
keys are listed in `scripts/bench/core/case.sh`); its adapter,
`scripts/bench/adapters/<name>.sh`, knows how to build, run and read one
game. A case name is at most 58 characters, since `bench.<case>` is its
lock label. The `null-sleep` case and the `null` adapter measure nothing: they
exist for the self-test. The lock state lives in `BENCH_STATE` (default
`~/.cache/bench-state`) and the store in `BENCH_STORE` (default
`~/.cache/<repository>-bench`), both outside the repository.
