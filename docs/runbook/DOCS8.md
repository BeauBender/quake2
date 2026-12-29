# DOCS8: who can start `upscale_textures`, and where `game.dylib` is looked for

Card: DOCS8 (#1744). Texts only: three sentences of the manual that the code had overtaken.

| place | what it said | what the code does |
|---|---|---|
| `doc/030_configuration.md` and `doc/050_commands.md`, `upscale_textures` | a server that ends the connection first can still start it | the command is registered with `Cmd_AddPlayerCommand` (`CL_InitLocal`, `src/client/cl_main.c`), so `Cmd_ExecuteString` refuses it in a server's or a demo's text by whose text it is; the state of the connection is not asked |
| `doc/070_packaging.md`, "The Executables" | `game.dylib` is looked for beside the executable first | `Sys_GetGameAPI` (`src/backends/unix/system.c`) walks `FS_NextPath`: the write directory, then the directories of the game data in their order |

## The search for `game.dylib`, run

`q2ded`, which this card does not change, on this Mac, with `developer 1`, which prints the library that is opened. `<write>` is
`~/Library/Application Support/Portmanbeau` in a scratch home, `<exe>` the directory of the executable, and `t_mod` a made-up mod.

| where a `game.dylib` lies | started with | opened |
|---|---|---|
| `<exe>/baseq2` | | `<exe>/baseq2` |
| `<write>/baseq2`, `<exe>/baseq2` | | `<write>/baseq2` |
| the same | `-portable` | `<exe>/baseq2` |
| the same | `+set game t_mod` | `<write>/baseq2` |
| the same and `<write>/t_mod` | `+set game t_mod` | `<write>/t_mod` |
| the first two and `<exe>/t_mod` | `+set game t_mod` | `<exe>/t_mod` |

## Limits

- `-datadir`, a systemwide directory and the folder chosen in the app's window were not run with a library in them. Their place in the
  order is read from `FS_BuildRawPath`.
- `doc/020_installation.md` says in two places that the libraries lie beside the executable. Neither says that this
  place is the first, so they are as they were.
