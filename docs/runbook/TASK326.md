# TASK326: one directory walker, and the other Minor findings of the 2026-12-11 architecture review

Card: TASK326 (#1194). The findings are AR-06 to AR-10 of `docs/reviews/2026-12-11-window-be1c5cc8.md`, and three
from the card's comments.

## One walker, and one `..` rule for two of its callers (AR-06)

`FS_MakeDirs` in `src/common/filesystem.c` is the only loop that makes the directories of a path. Its three callers:

- `FS_CreatePathTry` answers false for a directory that cannot be made.
- `FS_CreatePath` is `FS_CreatePathTry` plus the fatal error. A refused `..` stays a warning there, as before.
- `FS_CreatePathChecked` walks below a base, takes no link for a directory and removes what it made when it fails.

The `..` rule of `FS_CreatePath` and `FS_CreatePathTry` is `FS_NameEscapes`, which `FS_FOpenFile` already used: a path
with a `..` component, between `/` or `\`, is refused with a warning. `FS_CreatePathChecked` keeps its own rule,
`FS_SafeRelativeName`: any `..` in the part below the base is refused, and no warning is printed.

Verdicts for each name below an existing directory, in the order `FS_CreatePath`, `FS_CreatePathTry`,
`FS_CreatePathChecked`. "Refused" is the warning, "fails" is the fatal error or false.

| Name | Before | Now |
| --- | --- | --- |
| `..`, `../x/f`, `a/../b/f`, `a/..`, `a\..\b/f` | refused, refused, fails | the same |
| `a..b/f`, `..a/f`, `a../f`, `a/b..c` | **refused**, made, fails | **made**, made, fails |
| `./f`, `/a/f`, `a//b/f`, `a/b/`, the empty name | made, made, fails | the same |
| `file/f`, `file/a/f`, where `file` is a file | fails, fails, fails | the same |
| `a/b/f`, `f` | made, made, made | the same |
| a path of 4,095 bytes (`MAX_OSPATH` - 1) | made, made, made | the same |
| a path of 4,096 bytes | **cut and made**, fails, fails | **fails**, fails, fails |

The test is `mkdir_names_have_one_verdict` in `tests/unit/test_mkdir_nonfatal.c`.

Why the rule that refuses less won: `FS_CreatePath` has one caller, the search path build, and the name it passes
is the player's own write directory plus a game name that `FS_GameDirValid` has checked, which refuses every `..`
by itself. So no name from a server opens. The other choice would have stopped downloads, saves, `condump` and
`record` for a player whose write directory is called `Quake II..v8`, which work today.

Why `FS_CreatePathChecked` still refuses `a..b`: it takes only an `FS_SafeRelativeName`, because its names come out
of game data. Giving it the shorter rule would open names that are refused today, so it is left as it is.
`upscale_textures` also keeps its own refusal of any `..` in the write directory.

A relative path whose first component is one character (`g/h/f`) does not get that component made. The old walkers
did the same, and the engine passes such a path only when the home or XDG directory is set to one.

## The callers

| Caller | The name comes from | When the directory is refused or cannot be made |
| --- | --- | --- |
| `FS_CreatePath`: `FS_AddDirToSearchPath`, `src/common/filesystem.c` | the home directory and the `game` cvar, which a server can set; `FS_GameDirValid` | warning, or the fatal error |
| `FS_CreatePathTry`: `Con_Dump_f`, `src/client/cl_console.c` | the player; `FS_SafeRelativeName` | a line, no dump |
| `CL_Record_f`, `src/client/cl_main.c` | the player; `FS_SafeRelativeName` | a line, no recording |
| `CL_ParseDownload`, `src/client/cl_download.c` | the server; `CL_DownloadFilter` | "Failed to open", the next download |
| `RTP_SaveRows`, `src/client/menu/rtpreset.c` | the player; `VidRules_PresetNameError` | "cannot write", no preset |
| `SV_GameMap_f` and `SV_Map_f`, `src/server/sv_cmd.c` | fixed: `save/current/` | a line, the running game stays |
| `SV_ServerRecord_f`, `src/server/sv_cmd.c` | the player; no `..`, `/` or `\` | a line, no recording |
| `SV_CopySaveGame`, `src/server/sv_save.c` | the player's save name (no `..`, `/` or `\`), `current` or `save0` | a line, no save or load |
| `FS_CreatePathChecked`: `CL_UpscaleStepMakeDirs`, `src/client/cl_upscale_cmd.c` | texture names of the game data | the file is counted as failed |
| `import_md5`, `src/client/cl_md5import.c` | names in a pak | the file is counted as failed |

Which command may make a directory where is the subject of #969, #973 and #976. Nothing of it changed here.

## A dropped result (AR-07)

`tests/check-create-path-callers.sh` refuses `FS_CreatePathTry` at the start of a line, after `;`, `{`, `)`, `else`,
`do` or the colon of a `case` or `default` label on the same line, and cast to void. A `? :` that reads the result is
not refused. The check reads single lines, so it does not see a result that is dropped in another way, such as `y &&
FS_CreatePathTry(x);` or a variable that nobody reads. The attribute `warn_unused_result` was tried with Apple clang
21 and `-Werror=unused-result`: it refuses the plain statement and accepts the cast, so the check does the work.

## The two CI lists (AR-09)

`tests/check-ci-map.sh` holds `tests/ci-checks.txt`, and the `fast` and `fast2` lines of `tests/ci-map.txt` taken as one
list, to `LC_ALL=C` order of the check's name. The other lines of the map stand in sections under comments that
explain them, and sorting them would take the sections apart, so they have no order. A new check goes in at its place;
that is still an added line for the selector.

A change to `stuff/macos/` now runs the mutants of `check-ios.sh`, and `check-ci-map.sh` reads from that check which
files its mutants use, so a missing glob is refused.

## Who requires the full panel for a settings or hook change (AR-10)

Something does. `risk.highPaths` in `.claude/dev-loop.json` names `.claude/settings.json` and `*/hooks/*`, so such a
change is tier H, and the dev-loop plugin's merge guard asks for the correctness, security and specification passes for
tiers M and H. Measured with plugin 0.30.1 in a throwaway repository that held this repository's risk settings, with
a stamp of one pass on a commit that changed one file:

| File changed | Tier | Answer of the stamp check |
| --- | --- | --- |
| `.claude/settings.json` | H | `tier H needs passes correctness,security,spec; stamped: correctness`, exit 1 |
| `.claude/hooks/checkout-current.sh` | H | the same, exit 1 |
| `docs/a.md`, the control | L | `review-clean`, exit 0 |

No merge gate was run; that the merge guard runs this check was read in its source. Its limits: the guard is a hook of
the plugin, so a merge from the GitHub page or from a session without the plugin does not meet it, and the ruleset of
`main` asks for CI alone.

## From the card's comments

- `bench.sh compare` already says when `pre.game_mode` differs between the two sides: FIX363 added a line for every
  `pre.` value, and the fixture is in `compare_test` of `tests/check-bench-quake2.sh`. Nothing was left to do.
- The settings optimizer reads `cl_serverdata_count` itself at the play and at each frame. `Optimize_Frame` no longer
  takes it as an argument.

The other comments are left for card FIX368 (#1248).
