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
