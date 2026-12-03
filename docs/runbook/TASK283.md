# TASK283: every write-mode open in `src` is in a baseline with its path validator

CLAUDE.md says a new file-writing command validates its path itself, because
`FS_CreatePath` refuses `..` and `Q_fopen` does not. `tests/check-safe-names.sh`
enforced that for two functions only (AR-03, AR-04 of
`docs/reviews/2026-11-26-window-140.md`). `tests/check-qfopen-sites.sh` now
enumerates every site and compares it, in both directions, with
`tests/baselines/qfopen-write.txt` (`file`, `function`, `mode`, `validator`).

## What counts as a site

A line outside a comment with `Q_fopen(` or `fopen(` whose last quoted string
is a mode that writes or updates (`w`, `a`, or any mode with `+`), or a line
with `O_WRONLY`, `O_RDWR`, `O_CREAT` or `O_APPEND` (the mode column then reads
`open`). `fdopen` is not counted, its descriptor came from a counted `open`.
Windows `_wfreopen` of stdout and stderr (`src/backends/windows/system.c`) is
not counted: both paths are fixed, built beside the binary.

## The 23 sites (read from the code)

Validator `FS_SafeRelativeName`, `RTP_NameOk`, `CL_DownloadFilter` or
`dotdot-test` is checked by the script: an `if (` line in the same function,
before the open, with a `return` within 8 lines.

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
| `src/client/vid/refrecord.c` | `Rec_StartRecord` | wb | engine-path | only caller `VID_StartRecord` refuses `..`, `/`, `\` and `:` first |
| `src/client/vid/vid.c` | `VID_PinManifest` | ab | engine-path | `<pins_dir>/manifest.txt`, callers refuse `..` in the directory |
| `src/client/vid/vid.c` | `VID_WriteTGA` | wb | engine-path | pin frame (callers refuse `..`) or `scrnshot/q2_NNNN.tga` |
| `src/common/clientserver.c` | `Com_VPrintf` | a | fixed-name | `qconsole.log` |
| `src/common/clientserver.c` | `Com_VPrintf` | w | fixed-name | `qconsole.log` |
| `src/common/cvar.c` | `Cvar_WriteVariables` | a | engine-path | the one caller passes `config.cfg` |
| `src/common/frame.c` | `Qcommon_Frame` | w | fixed-name | `stats.log` |
| `src/game/g_svcmds.c` | `SVCmd_WriteIP_f` | wb | fixed-name | `<game>/listip.cfg` |
| `src/game/savegame/savegame.c` | `WriteGame` | wb | engine-path | name built by the server's save code |
| `src/game/savegame/savegame.c` | `WriteLevel` | wb | engine-path | name built by the server's save code |
| `src/server/sv_cmd.c` | `SV_ServerRecord_f` | wb | `dotdot-test` | `serverrecord <name>` refuses `..`, `/` and `\` |
| `src/server/sv_save.c` | `CopyFile` | wb | engine-path | `SV_CopySaveGame`, whose `savegame <dir>` caller refuses `..`, `/` and `\` |
| `src/server/sv_save.c` | `SV_WriteLevelFile` | wb | engine-path | `save/current/<map>.sv2` |
| `src/server/sv_save.c` | `SV_WriteServerFile` | wb | fixed-name | `save/current/server.ssv` |

## Findings

No site takes a path from a console argument or the network without a
validator in its own function or in the only caller that supplies the path.
Two things for a person to judge, neither baselined as a defect:

- `engine-path` and `fixed-name` cannot be checked by text. A new site that
  claims them is a reviewer's call, which is the point of the baseline.
- `SV_WriteLevelFile` builds its name from `sv.name`, the map name. The map
  command's own checks are what keep it a plain name; this card did not trace
  them.

## The check

`tests/check-qfopen-sites.sh` runs the site scan, the two-way comparison and
the validator rule, then ten self-cases on a scratch copy of the files the
baseline names, each refused for its own reason: an unlisted new site, a stale
baseline line, a mode changed from `rb` to `wb` at an unlisted site, a mode
changed at a listed one, the validator call deleted, its result ignored, moved
after the open, disabled, in a comment, and an unknown validator word. An
untouched copy must pass first. It needs no compiler, SDL or game data.

`tests/check-safe-names.sh` keeps its sixteen mutants of `Con_Dump_f` and
`CL_Record_f` but its rule is now `check-qfopen-sites.sh --rule`, so the two
checks cannot disagree; all sixteen are still refused.

Red first: the commit that added the script, before the baseline existed,
failed with `tests/baselines/qfopen-write.txt is missing`; the baseline made it
green.
