# TASK283: every write-mode open in `src` is in a baseline with its path validator

CLAUDE.md says a new file-writing command validates its path itself, because
`FS_CreatePath` refuses `..` and `Q_fopen` does not. `tests/check-safe-names.sh`
enforced that for two functions only (AR-03, AR-04 of
`docs/reviews/2026-11-26-window-140.md`). `tests/check-qfopen-sites.sh` now
enumerates every site and compares it, in both directions, with
`tests/baselines/qfopen-write.txt` (`file`, `function`, `mode`, `validator`).

## What counts as a site

Comments are stripped first. A site is a call of `Q_fopen`, `fopen`,
`freopen`, `fdopen` or `SDL_IOFromFile` whose second argument is not the
literal `"r"` or `"rb"`: the call is read up to its closing parenthesis, over
several lines if need be, and a mode that is not a literal (a variable, a
macro, a ternary) reads `?`. A call of `creat` reads `creat`, and a line with
`O_WRONLY`, `O_RDWR`, `O_CREAT` or `O_APPEND` reads `open`. A declaration or
definition of one of those names is not a call. Renames and removals are not
opens and are not counted (see "Rework round 1").

## The 25 sites (read from the code)

Validator `FS_SafeRelativeName`, `RTP_NameOk`, `CL_DownloadFilter` or
`dotdot-test` is checked by the script: an `if (` line in the same function,
before the open, whose own body returns (the single statement after the
condition, or a statement of its `{ }` block one level deeper). A
`dotdot-test` also has to test the opened path, or an argument of the line
that builds it.

| File | Function | Mode | Validator | Why the path is safe |
| --- | --- | --- | --- | --- |
| `src/client/cl_console.c` | `Con_Dump_f` | w | `FS_SafeRelativeName` | `condump <name>` |
| `src/client/cl_download.c` | `CL_CheckOrDownloadFile` | r+b | `CL_DownloadFilter` | server-named file, refused by the filter first |
| `src/client/cl_download.c` | `CL_ParseDownload` | wb | engine-path | the temp name set by the call above after the filter |
| `src/client/cl_keyboard.c` | `Key_WriteConsoleHistory` | w | fixed-name | `console_history.txt` |
| `src/client/cl_main.c` | `CL_Record_f` | wb | `FS_SafeRelativeName` | `record <name>` |
| `src/client/cl_main.c` | `CL_WriteConfiguration` | w | fixed-name | `config.cfg` |
| `src/client/cl_upscale.c` | `CL_UpscaleWriteFile` | open | engine-path | `CL_UpscaleTempPath`, exclusive create, no symlink follow |
| `src/client/menu/rtpreset.c` | `RTP_SaveRows` | w | `RTP_NameOk` | `rt_preset save <name>` |
| `src/client/refresh/gl1/metal/mgl_frame.c` | `mgl_dump_open` | open | engine-path | pin harness directory, exclusive create, no symlink follow |
| `src/client/refresh/gl1/metal/mgl_frame.c` | `mgl_dump_open` | ? | engine-path | `fdopen` of the descriptor the `open` above made, mode `append ? "ab" : "wb"` |
| `src/client/vid/refrecord.c` | `Rec_StartRecord` | wb | engine-path | only caller `VID_StartRecord` refuses `..`, `/`, `\` and `:` first |
| `src/client/vid/vid.c` | `VID_PinManifest` | ab | engine-path | `<pins_dir>/manifest.txt`, callers refuse `..` in the directory |
| `src/client/vid/vid.c` | `VID_WriteTGA` | wb | engine-path | pin frame (callers refuse `..`) or `scrnshot/q2_NNNN.tga` |
| `src/common/clientserver.c` | `Com_VPrintf` | a | fixed-name | `qconsole.log` |
| `src/common/clientserver.c` | `Com_VPrintf` | w | fixed-name | `qconsole.log` |
| `src/common/cvar.c` | `Cvar_WriteVariables` | a | engine-path | the one caller passes `config.cfg` |
| `src/common/frame.c` | `Qcommon_Frame` | w | fixed-name | `stats.log` |
| `src/common/shared/shared.c` | `Q_fopen` | ? | wrapper | the wrapper's own `fopen(file, mode)`; every caller is its own site |
| `src/game/g_svcmds.c` | `SVCmd_WriteIP_f` | wb | engine-path | `<game>/listip.cfg`; every set of `game` passes `FS_GameDirValid` |
| `src/game/savegame/savegame.c` | `WriteGame` | wb | engine-path | name built by the server's save code |
| `src/game/savegame/savegame.c` | `WriteLevel` | wb | engine-path | name built by the server's save code |
| `src/server/sv_cmd.c` | `SV_ServerRecord_f` | wb | `dotdot-test` | `serverrecord <name>` refuses `..`, `/` and `\` |
| `src/server/sv_save.c` | `CopyFile` | wb | engine-path | `SV_CopySaveGame`, whose `savegame <dir>` caller refuses `..`, `/` and `\` |
| `src/server/sv_save.c` | `SV_WriteLevelFile` | wb | engine-path | `save/current/<map>.sv2`, a map that loaded (see "Rework round 1") |
| `src/server/sv_save.c` | `SV_WriteServerFile` | wb | fixed-name | `save/current/server.ssv` |

## Findings

No site takes a path from a console argument or the network without a
validator in its own function or in the only caller that supplies the path.
Two things for a person to judge, neither baselined as a defect:

- `engine-path` and `fixed-name` cannot be checked by text. A new site that
  claims them is a reviewer's call, which is the point of the baseline.
- `SV_WriteLevelFile` builds its name from `sv.name`, the map name; the
  trace that keeps it inside the game directory is in "Rework round 1".

## The check

`tests/check-qfopen-sites.sh` runs the site scan, the two-way comparison and
the validator rule, then self-cases (seventeen since rework round 1, twenty-two since round 2) on a scratch copy of the files the
baseline names, each refused for its own reason: an unlisted new site, a stale
baseline line, a mode changed from `rb` to `wb` at an unlisted site, a mode
changed at a listed one, the validator call deleted, its result ignored, moved
after the open, disabled, in a comment, and an unknown validator word. An
untouched copy must pass first. It needs no compiler, SDL or game data.

`tests/check-safe-names.sh` keeps its sixteen mutants of `Con_Dump_f` and
`CL_Record_f` but its rule is now `check-qfopen-sites.sh --rule`, so the two
checks cannot disagree; all sixteen are still refused (eighteen since rework
round 1).

Red first: the commit that added the script, before the baseline existed,
failed with `tests/baselines/qfopen-write.txt is missing`; the baseline made it
green.

## Rework round 1

Both review passes refused `bf48f4b` on one blocker and one important
finding.

**B1, the guard must return itself.** The delegated rule took any `return`
within 8 lines of the guard, so a guard that only printed and fell through to
an unrelated `if (...) { return; }` passed. The `return` must now be the single
statement after the condition, or a statement of the guard's own `{ }` block
at one level deeper than the `if`, whose previous line ends a statement (so
not the body of a nested `if`); the block ends at the `}` at the guard's
indentation. A condition may span lines (`SV_ServerRecord_f`). The
fall-through mutant is self-case 11 of `check-qfopen-sites.sh`, and a mutant
of both `Con_Dump_f` and `CL_Record_f` in `check-safe-names.sh` (18 mutants).

**I1, the mode of each call.** The mode was the last quoted string on the
line and was not reset between lines. Each call's mode is now its own second
argument, read up to the call's closing parenthesis, and anything but `"r"`
or `"rb"` is a site; `freopen`, `fdopen`, `creat` and `SDL_IOFromFile` are
counted. Today's tree gains two sites, both baselined above: the `fdopen` in
`mgl_dump_open` and the `fopen` inside `Q_fopen` (new word `wrapper`, not
checkable by text, like `fixed-name` and `engine-path`). New self-cases: a
variable mode after a read open (which also covers the stale mode), a call
split over two lines after a read open, a read-like literal later on the
line, `freopen` and `SDL_IOFromFile`. No unvalidated site turned up.

**N3, a `..` test on the right variable.** `dotdot-test` holds only when
`strstr` reads the opened path, or an argument of a line before the open, in
the same function, that builds that path (`Com_sprintf`, `snprintf`,
`strcpy` and the like with the path as their first argument). In
`SV_ServerRecord_f` the test reads `Cmd_Argv(1)` and `Com_sprintf(name, ...,
Cmd_Argv(1))` builds `name`. A self-case moves the test to `Cmd_Argv(2)`.
By text the check cannot see the path rebuilt between that line and the
open; a reviewer still reads a new `dotdot-test` line.

**N1.** `SVCmd_WriteIP_f` writes `<game>/listip.cfg`, not a fixed name. It is
`engine-path`: every set of the `game` cvar goes through `FS_GameDirValid`
(`src/common/cvar.c`: `Cvar_RefusedGameValue`, called from `Cvar_GetNew`,
`Cvar_Get`, `Cvar_SetVar` and `Cvar_FullSet`, and `Cvar_Command`), which refuses `..`,
`/`, `\`, `:` and control bytes (`src/common/filesystem.c`).

**N2, `SV_WriteLevelFile`.** `sv.name` is the map argument (`SV_SpawnServer`
in `src/server/sv_init.c`). Both callers, `SV_GameMap_f` and `SV_Savegame_f`,
require `sv.state == ss_game`, and a game level is only reached after
`CM_LoadMap("maps/<name>.bsp")` loaded the map; a failed load is
`Com_Error(ERR_DROP)`. That load goes through `FS_FOpenFile`, which refuses a
name with a `..` component (`FS_NameEscapes`). So the `.sv2` name is a map
that exists inside the search paths.

**N4.** The Windows `_wfopen` (`src/common/shared/shared.c`, inside the
Windows `Q_fopen`) and `_wfreopen` of stdout and stderr
(`src/backends/windows/system.c`) are not matched. Windows is not built
(record 0008); no change.

**Possible follow-up.** Renames and removals write too and are not counted:
`rename` and `unlink` in `src/client/cl_upscale.c`, `remove` in
`VID_WriteTGA` (`src/client/vid/vid.c`), `Sys_Rename` and `Sys_Remove` of the
download's temp file (`src/client/cl_download.c`) and `Sys_RemoveDir` of a
save slot (`src/client/menu/menu.c`). They are outside this card.

## Rework round 2

The security pass on `f2daff2` found two important findings and five notes.

**I1, what the scan sees.** The scan does not fail closed, and the docs no
longer say it does. It sees a write-mode call of one of the named functions
with the name and its opening parenthesis on one line. Two shapes it missed
are fixed: a line is a comment only when it starts with `/*`, `//`, `*/`, or
`*` followed by a space or the end of the line (so `*out = fopen(x, "wb");`
is a site), and code after a leading `/* ... */` on the same line is scanned
(`/* c */ f = fopen(x, "w");`). Each has a self-case. Three shapes are known
limits, written in the script header too, and not seen:

- `fopen` and its `(` on different lines;
- a function pointer assigned `= fopen` and called through;
- `open()` with its flags in a macro (`#define PW_FLAGS (O_WRONLY|O_CREAT)`
  then `open(x, PW_FLAGS, 0644)`): `#` lines are skipped and `open` is not a
  listed name.

**I2, the `..` test binding.** The builder's arguments are now split the
same way `callargs` splits a call, and one trimmed argument must equal the
expression `strstr` reads; a quoted literal (the format) and `FS_Gamedir()`
never count. Before, a substring match over the whole argument tail let
`strstr(s, "..")` pass (`s` is inside `sizeof`) and `strstr(FS_Gamedir(),
"..")` pass while `Cmd_Argv(1)` went unchecked. Self-cases for both.

**N1, the block rule is a text rule.** A guard's `return` is found by
indentation and line shape, not by parsing C. It does not see: a braced
conditional return written at the guard block's own indentation; `#ifdef`
blocks inside the guard; a guard nested inside one branch of another `if`.
The head rule and the rule on `origin/main` each miss a different
misindented case; both still refuse all 18 mutants of
`check-safe-names.sh`.

**N2, `wrapper`.** The call-name list is fixed. A function baselined as
`wrapper` that is not on that list would hide all of its callers, so a new
`wrapper` line needs the name added to the list as well; the header says so
next to the validator words.

**N3, anchored guards.** `RTP_NameOk`, `CL_DownloadFilter` and `dotdot-test`
are anchored as `FS_SafeRelativeName` is: after the validator call comes the
end of the condition or `||`, so `if (!RTP_NameOk(cmd, name) && 0 || ...)`
does not count. One self-case.

**N4.** Nothing to do. **N5.** The `INDEX.md` row now says 25 sites and 22
self-cases.

Revert proofs (each new self-case accepted with its rule reverted, refused
on the head):

- comment rule reverted: `self-case 'a code line that starts with *' was
  accepted` and `self-case 'code after a leading comment' was accepted`;
- binding reverted: `self-case '.. test on FS_Gamedir()' was accepted` and
  `self-case '.. test on a one-letter variable inside sizeof' was accepted`;
- `RTP_NameOk` anchor reverted: `self-case 'validator anded with 0' was
  accepted`;
- head: `check-qfopen-sites: ok (25 write sites, each in the baseline with
  its validator, 22 self-cases refused)`.

## TASK294, the remaining text-rule shapes

Closed, each with a self-case:

- A statement keyword (`return`, `else`, `case`, `goto`, `do`, `sizeof`) at
  column 0 before the name is a call, not a declaration:
  `return fopen(x, "w");` is a site.
- A `?` or a `,` outside any inner parentheses in a guard's condition refuses
  the guard (`|| c ? 0 : 0` and `|| 0, 0` after the validator call).

Known limits, written in the script header too, and not closed:

- a guard block left through `goto` rather than `return`: the rule reads
  returns only and does not analyse a `goto`, and a shape that is accepted
  has been seen;
- a guard inside a `/*` comment opened mid-line on an earlier line: the line
  is read as code;
- `open()` with numeric flags (`open(x, 0x601, 0644)`): not a site, since
  `open` is not a listed name and the flags are not `O_*` names.

Head: `check-qfopen-sites: ok (25 write sites, each in the baseline with its
validator, 25 self-cases refused)`.
