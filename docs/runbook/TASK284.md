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

No other file in `src/` reads `Cbuf_ExecutingServerText`.

## After: the registry

| Baseline line | Registered in | Refusal printed |
| --- | --- | --- |
| `command upscale_textures` | `src/client/cl_main.c`, `Cmd_AddPlayerCommand` | `UPSCALE_SERVER_REFUSAL` (`src/client/header/upscale.h`), the same text |
| `command import_md5` | `src/client/cl_main.c`, `Cmd_AddPlayerCommand` | `MD5IMPORT_SERVER_REFUSAL` (`src/client/header/md5import.h`), the same text |
| `subcommand in_probe script` | `src/client/input/sdl3.c` (`IN_Init`), `Cmd_AddPlayerSubcommand` | the same literal |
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
