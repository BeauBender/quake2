# TASK284: the commands that refuse server text are one registry

`svc_stufftext` text enters the command buffer through `Cbuf_AddServerText`
(`src/client/cl_parse.c`), which marks its bytes as the server's;
`Cbuf_ExecutingServerText()` (`src/common/cmdparser.c`) is true while a line
holding any of them runs. Before this card the commands that refuse such a line
read that state inline, each in its own file. This card moves every refusal of a
whole command (or of one subcommand) to one registry, filled at registration and
enforced once in `Cmd_ExecuteLine` (run by `Cmd_ExecuteString`).

## The baseline: what refused server text before the change

Traced from `origin/main` at `4833118b`, from every reader of
`Cbuf_ExecutingServerText` in `src/` (`git grep -n Cbuf_ExecutingServerText -- src`)
and the files the card names (`cmdparser.c`, `cvar.c`, `cl_upscale.c`,
`keybind.c`, `input/sdl3.c`, `menu/rtpreset.c`).

| What | Where | How it refuses |
| --- | --- | --- |
| `upscale_textures` | `src/client/cl_upscale_cmd.c:485`, through `CL_UpscaleAllowed` (`src/client/cl_upscale.c:1151`) | with a line, after the argument check: `upscale_textures: refused from a server's or a demo's text, while a demo plays or while connected to a remote server` |
| `import_md5` | `src/client/cl_md5import.c:855`, through `CL_UpscaleAllowed` (`src/client/cl_upscale.c:1151`) | with a line, after the argument check: `import_md5: refused from a server's or a demo's text, while a demo plays or while connected to a remote server` |
| `in_probe script` (the `script` subcommand only) | `src/client/input/sdl3.c:3660` | with a line: `in_probe: a server may not start a script`; the other `in_probe` subcommands run |
| cvar `nextserver` | `src/common/cvar.c:412` (`Cvar_RefusedFromServer`, asked by `Cvar_SetVar:611`, `Cvar_Set2:730`, `Cvar_FullSet:764`) | every write of the value refused with a line: `nextserver may not be set by the server.` |
| cvar `nextdemo` | the same | `nextdemo may not be set by the server.` |

The two cvars are refused on every write while a server line runs (`set`,
`seta`, `sets`, `setu`, a bare `nextserver x`, and any `Cvar_Set` the line causes),
not at one command, so they stay in `cvar.c`; their list is a table there, outside
`cvar_t`, which crosses the game API.

### Readers that refuse nothing

These read the server-text state, or the per-cvar record of it, to mark what a
server line wrote, so that it runs as the server's later. They are not refusals
and stay where they are:

- `src/common/cmdparser.c:722` (`Cmd_Alias_f`): an alias a server line defines is the server's.
- `src/client/keybind.c:72` (`Key_SetBinding`): a key a server line binds is the server's.
- `src/common/cvar.c:539` (`Cvar_NoteCreated`) and `src/common/cvar.c:578` (`Cvar_NoteWriter`): the default and the value a server line wrote.
- `Cvar_ServerWrote` callers: `src/common/cmdparser.c:619` (`vstr`) and `:820` (`$` expansion) run a server-written value as server text; `src/common/cvar.c:1000` (`Cvar_WriteVariables`) and `src/client/menu/rtpreset.c:299` (`rt_preset save`) leave a server-written value out of the player's files. `rtpreset.c` reads no `Cbuf_ExecutingServerText` and refuses no command.

Since [FIX415](FIX415.md) the `reader` lines of `tests/baselines/player-only-commands.txt` are the list of the functions that call `Cbuf_ExecutingServerText()`, each with what it does. They are more than these, and some of them refuse or defer. Two of these are no longer among them ([FIX454](FIX454.md), [FIX455](FIX455.md)): `Cvar_NoteWriter` asks `Cvar_Writer` and `Cvar_WriterOwner`, which make the call, and `Cvar_NoteCreated` asks neither, but copies the owner from the mark, if any, that `Cvar_NoteWriter` has just put on the value.

## After: the registry

| Baseline line | Registered in | Refusal printed |
| --- | --- | --- |
| `command upscale_textures` | `src/client/cl_main.c`, `Cmd_AddPlayerCommand` | `UPSCALE_SERVER_REFUSAL` (`src/client/header/upscale.h`), the same text |
| `command import_md5` | `src/client/cl_main.c`, `Cmd_AddPlayerCommand` | `MD5IMPORT_SERVER_REFUSAL` (`src/client/header/md5import.h`), the same text |
| `command in_probe` (since [FIX455](FIX455.md); before, its `script` alone) | `src/client/input/sdl3.c` (`IN_Init`), `Cmd_AddPlayerCommand` | `in_probe: a server may not make up input` |
| `cvar nextdemo`, `cvar nextserver` | `cvar_playeronly[]` in `src/common/cvar.c` | unchanged (`Cvar_RefusedFromServer`) |

The messages differ per command, so the registry keeps one refusal line per
entry rather than one shared text. `CL_UpscaleAllowed` keeps the demo and
remote-server states, and both commands still print their line for those;
`in_probe` lost its inline branch. The cvar table is outside `cvar_t`.
`git diff --stat refs/remotes/origin/main -- src/game/header src/client/vid/header/ref.h src/common/header/shared.h`
prints nothing.

One output difference, no change in what is refused: `upscale_textures` and
`import_md5` checked their arguments before the server-text leg, so a server
line with bad arguments printed the usage line and ran nothing. The registry
refuses before the command runs, so that line now prints the refusal and still
runs nothing.

`tests/check-cvar-docs.sh` reads `Cmd_AddPlayerCommand("<name>", ...)` as a
command it creates, as it reads `Cmd_AddCommand`, so a player-only command is
held to `doc/050_commands.md` too (with `import_md5` renamed to an
undocumented name in `cl_main.c`, it fails with `new commands not documented
in doc/050_commands.md: zz_po_undoc`). `Cmd_AddPlayerCommand` links the command
through the same static `Cmd_AddFunction` as `Cmd_AddCommand`, so no
registration takes its name from a variable.

The unit probes that stood in for `upscale_textures` through
`CL_UpscaleAllowed` (`test_alias_source.c`, `test_cvar_source.c`,
`test_cbuf_defer.c`, `test_nextserver.c`) are registered player-only as it is.
A refused probe line counts as a run that the gate did not let through, so their
expected counts are unchanged.

## Red and green

- Red, the API declared with a stub that enforces nothing (`make test TEST_ARGS=cmd_playeronly`): `yq2test: 8 tests, 6 failed`.
- Green, the registry enforced in `Cmd_ExecuteLine` (`make test TEST_ARGS=cmd_`): `yq2test: 18 tests, 0 failed`; the whole suite `yq2test: 658 tests, 0 failed`.

## The equality proof

`cmd_playeronly_baseline_equals_before` (`tests/unit/test_cmd_playeronly.c`)
reads the baseline, requires every entry to be one of the five refusals traced
above, run from server text and refused with the line it printed before, and
every traced refusal in the baseline exactly once. `echo`, `set`, `alias`,
`vstr` and a plain command still run from server text. With the baseline as it
is: `yq2test: 1 tests, 0 failed`. With `command echo` added to it: `a baseline
entry with no traced line: command echo` and `entries == PO_BEFORE_N: got 6,
want 5`, `1 tests, 1 failed`. `tests/check-player-only-commands.sh` holds the
baseline equal to the registrations in `src/`, so before equals after.

## Resumed: main merged at `ef026dc2`

The lane was resumed two weeks after its base (`4833118b`) and `origin/main`
(`ef026dc2`) merged into it, a merge and not a rebase. Three files conflicted:

- `CLAUDE.md`: the branch's `svc_stufftext` sentence (naming
  `Cbuf_AddServerText` and the registry) is kept, followed by main's new
  sentence on `FS_CreatePathTry` and `FS_CreatePathChecked`.
- `src/client/cl_main.c`: main added `upscale_cancel`. It refused nothing from
  server text on main, so it stays a plain `Cmd_AddCommand` between the two
  player-only registrations.
- `src/client/cl_upscale_cmd.c`: main split the command into
  `CL_UpscaleTextures_f` and `CL_UpscaleStart` (TASK331), with every refusal
  printed through `CL_UpscaleRefuse`, which also records it for the menu. The
  merge keeps main's shape and its new run-under-way refusal, and prints
  `UPSCALE_SERVER_REFUSAL` (the same text main spelled inline) through
  `CL_UpscaleRefuse` for the demo and remote-server states.

### What main added that reads the server-text state

`git grep -n Cbuf_ExecutingServerText origin/main -- src`, against the
readers listed above, finds three new ones, all from the controller's default
mapping (TASK333, FIX383):

| Reader | What it does under server text |
| --- | --- |
| `Key_PadAutoBind` (`src/client/cl_keyboard.c`) | defers the fill: sets a pending flag and returns |
| `Key_PadAutoBindPending` (`src/client/cl_keyboard.c`) | waits: runs the pending fill only once no server line runs |
| `Key_PadDefaultsFill` (`src/client/keybind.c`) | does nothing |

None of them is a command or a subcommand: `IN_Update` reaches them when a
controller opens, which a server line's precache can cause. So none refuses a
line the registry could refuse; they keep a server's bindings out of the
player's, like `Key_SetBinding`. They join the baseline as `reader` lines.
Main added no refusal of a command: the other idioms the trace used
(`CL_UpscaleAllowed`, `a server may not`, `may not be set by the server`,
`refused from a server`) appear in main's diff only in `CL_UpscaleStart`'s
existing refusal above. The five refusals of the "before" table are main's
five, unchanged.

Two output differences come with main's new code, and no change in what is
refused. A server's `upscale_textures` line no longer counts in
`CL_UpscaleLast` nor replaces the menu's last result, since it never reaches
the command. And main's `quit` argument (`upscale_textures 2 quit`) queued
`quit` when the run did not start, a server's line included; refused by the
registry, that line queues nothing.

### Proofs at the merged head

- `make test`: `yq2test: 857 tests, 0 failed`.
- `tests/check-player-only-commands.sh`: `ok (5 registrations, 9 readers, 9 mutants)`;
  before the three readers joined the baseline it failed with
  `not in the baseline: reader src/client/cl_keyboard.c Key_PadAutoBind` (and
  the other two).
- `tests/check-cvar-docs.sh`: `ok`.
- The equality proof, `make test TEST_ARGS=cmd_playeronly_baseline_equals_before`:
  `yq2test: 1 tests, 0 failed`; with `command echo` added to the baseline,
  `a baseline entry with no traced line: command echo` and
  `entries == PO_BEFORE_N: got 6, want 5`, `1 tests, 1 failed`. The whole
  `cmd_playeronly` suite: `9 tests, 0 failed`.
- `git diff --stat origin/main...HEAD -- src/game/header src/client/vid/header/ref.h src/common/header/shared.h`
  prints nothing.

## Review round 1

The panel at `85b85f5` (correctness, spec and security) accepted with
findings. Each is answered here.

- **Correctness I1, spec N3: the check missed readers.** The check named a
  function only from a line starting `name(`, and never ended one, so a
  definition on one line was credited to the function above it, and it
  compared readers by function, so a second call inside a listed reader could
  not be seen. Now a column-0 line names the function by its first `name(`, a
  `}` at column 0 ends it, and every `reader` line of the baseline carries the
  number of calls (each is `1`). Two mutants were added first and failed the
  selftest before the fix (`mutant one-line-reader: want fail, got pass`,
  `mutant second-call: want fail, got pass`): `one-line-reader` is the
  reviewer's reproduction, `static qboolean Cvar_Leak(void) { return
  Cbuf_ExecutingServerText(); }` after `Cvar_RefusedFromServer`; `second-call`
  adds an inline refusal at the top of `Cmd_ExecuteLine`. After the fix both
  are refused and the check passes with 11 mutants.
- **Spec I1: documented behaviour.** A server's or a demo's line naming
  `upscale_textures` or `import_md5` is refused before the command reads it.
  `doc/050_commands.md` now says so in both entries: the line prints the
  refusal, copies or writes nothing, never quits whatever its arguments, and
  does not change the menu's last result. The `in_probe` entry does not
  describe the server case, so it is unchanged. What is refused is unchanged.
- **Spec I2: files outside the touch set.** Recorded in the spec report; each
  is a registration site, the refusal text, the check's wiring or this
  runbook. This round adds `doc/050_commands.md` and
  `tests/unit/test_upscale_cmd.c`, which the rework brief allows.
- **Spec N1, N2, N4, N5.** No change: size and the cvar table's place are
  explained above; N4 is answered in part by the test below, which runs the
  real `CL_UpscaleTextures_f` (the real `in_probe` stays held by the text
  check only, since `input/sdl3.c` is not in the suite).
- **Correctness N1: no test of the real command.** `upscale_cmd_server_line_refused`
  (`tests/unit/test_upscale_cmd.c`) registers the real `CL_UpscaleTextures_f`
  with `Cmd_AddPlayerCommand` and sends `upscale_textures 2 quit` as server
  text: the refusal prints, `cmd_text` stays empty after `Cbuf_Execute`, and
  `CL_UpscaleLast` is unchanged. With the registry's check disabled it fails
  three ways: no refusal, `CL_UpscaleLast(NULL, 0) == last: got 1, want 0`,
  and the run starts. The stale comment above
  `cmd_playeronly_baseline_equals_before` is corrected.
- **Correctness N2, security N2: a refused add.** `Cmd_AddFunction` now
  returns whether it linked the command, and `Cmd_AddPlayerCommand` adds the
  registry entry only then. Direction chosen: a refused add marks nothing and
  clears nothing. The command already under that name keeps its own function
  and its own entries, so a plain command stays as open as it was and a
  player-only one stays refused (a plain `Cmd_AddCommand` over it is refused
  too and leaves its entry). Why: the function the refused add named is never
  linked, so it never runs from any text, and nothing new is opened to a
  server; marking would have silently changed what another caller registered.
  The fail-closed part kept is that no add, refused or not, removes an entry.
  The real registrations do not reach this case: the check holds each to a
  literal name in the baseline, and each names a new command.
  `cmd_playeronly_refused_add_marks_nothing` covers both halves; it failed
  before the change (`plain_runs == 1: got 0, want 1`).
- **Security N1: removal drops the flag.** A comment at `Cmd_RemoveCommand`
  says that removing a command drops its player-only entries, so a command
  added again must be added with `Cmd_AddPlayerCommand` to stay refused.
- **Security N3, correctness N4.** No change needed.

### Proofs at the round-1 head

- `make test`: `yq2test: 859 tests, 0 failed` (the `runner_expect_exit_signalled`
  FAIL line is the runner's own expected output).
- `tests/check-player-only-commands.sh`: `ok (5 registrations, 9 readers, 11 mutants)`.
- `tests/check-cvar-docs.sh`: `ok`.

## Review round 2

- **Security N1: a refused add fails closed (option a).** Round 1's
  direction is reversed. `Cmd_AddPlayerCommand` calls `Cmd_AddFunction` and
  then marks the name whether or not the add linked, as
  `Cmd_AddPlayerSubcommand` always has. So a plain command that already holds
  the name keeps its own function (and the "already defined" line), but a
  server's line may no longer run it; the player's line still does.
  `Cmd_AddFunction` returns `void` again: nothing reads the result. It stays
  a static helper because `tests/check-cvar-docs.sh` refuses a
  `Cmd_AddCommand(cmd_name, ...)` call, whose name is a variable. The test is renamed
  `cmd_playeronly_refused_add_still_marks`: it asserts that the server line
  prints the refusal and runs nothing, and that the player line runs the plain
  function. With round 2's conditional it failed five ways, among them
  `Cmd_PlayerOnlyRefusal("t_plain", NULL) != NULL` and
  `plain_runs == 0: got 1, want 0`; with the fix it passes. It removes
  `t_plain` at the end, so the tests after it see a plain command again.
- **Correctness N4: the cvar-name exception.** The comment at
  `Cmd_RemoveCommand` and the test's comment now say it: a plain
  `Cmd_AddCommand` over a player-only command leaves it refused, except when
  the name is also a cvar. Then `Cmd_AddFunction` removes the command, and with
  it the entries, before it links the plain function. No code in `src/`
  adds those names again after `CL_InitLocal`, so it cannot be reached today.
- **Correctness N5: an assertion that cannot fail.** `T_EQ_INT(cmd_text.cursize, 0)`
  is dropped from `upscale_cmd_server_line_refused`: under the registry-off
  mutant it still held, because `quit` is queued only when a run ends. The
  comment now puts the "no quit" claim on the assertion that no run is
  `UPSCALE_RUN_RUNNING`.
- **Correctness N2: forms the scan did not count.** The check now reports
  every `Cbuf_ExecutingServerText` token, with or without a `(`, that is not
  a call with its `(` and `)` on one line, apart from its own declaration and
  definition (column 0, `(void)`). Two mutants were added first:
  `split-call` (the call over two lines) and `macro-call`
  (`#define T_SRV Cbuf_ExecutingServerText`, then `T_SRV()`). The round-2
  scan let both through (`mutant split-call: want fail, got pass`, the same
  for `macro-call`). With the new rule each fails with
  `Cbuf_ExecutingServerText not called on one line (a split call, a macro or a pointer)`,
  and the check passes with 13 mutants.

### Proofs at the round-2 head

- `make test`: `yq2test: 859 tests, 0 failed` (the `runner_expect_exit_signalled`
  FAIL line is the runner's own expected output).
- `tests/check-player-only-commands.sh`: `ok (5 registrations, 9 readers, 13 mutants)`.
- `tests/check-cvar-docs.sh`: `ok`.
- `tests/check-doc-links.sh` and `tests/check-runbook-index.sh`: `ok`.

## Gate at merge

The full gate failed at head 78f32fc37 in `check-unit-sanitizers`:
`FAIL cmd_playeronly_baseline_equals_before (tests/unit/test_cmd_playeronly.c:302): check failed: f != NULL`.
The check builds the suite in a scratch tree that held only `Makefile`,
`src/`, `third_party/sdl3.make`, `tests/unit/` and `tests/pins/unit/`, so
`tests/baselines/player-only-commands.txt` was missing and the test's `fopen`
returned NULL. The check now copies that file into the tree; a missing file
still fails (the `cp` fails under `set -e`, and the test keeps its `T_CHECK`).

## Later: `setenv` and the open writers (FIX414)

`setenv` joined the baseline as a `command` line: a server's line set the
client's environment, and a lazy reader of a variable (`MGL_READBACK_DUMP`)
took it later. The baseline now also holds `open <name> <reason>` lines, the
commands whose handler writes the environment or a file that a server may still
run (since [FIX436](FIX436.md), every command that a server may run); `tests/check-player-only-commands.sh` requires every such command to be
player-only or one of them (`docs/runbook/FIX414.md`). The equality proof
skips `open` lines as it skips `reader` lines.
