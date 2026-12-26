# TASK379: who owns a console line and a setting

Card #1651. The first slice is a record and changes no code:
[record 0021](../decisions/0021-who-owns-a-line-and-a-setting.md) has the model, the
faults and the slices that follow. This page says how the tables of the record were
made.

## What was read

At d4154940d: all of `src/common/cvar.c`, the command buffer in
`src/common/cmdparser.c`, and every call outside them of a function that writes a
setting, in `src/client`, `src/server` and `src/common`. The marks of a byte are in
[FIX456](FIX456.md), which stays right. Also read were the open tickets of the class
and the reports of the reviews of the menus.

Each line number of the record was compared again with the file by a script, after the
text was written.

## How the engine knows

A line has its mark (`cbuf_source`, and one byte of mark for each byte that waits). A
setting has a flag word in `cvar_t` and nothing about its owner there. The rest stands
in `src/common/cvar.c`, in lists that are searched by name:

| List | Line | What it holds |
|---|---|---|
| `cvar_servermarks` | 688 | the server that wrote the value in force, the own value that it replaced, whether `config.cfg` keeps that one, and whether a value of the player's waits |
| `cvar_lostmarks` | 692 | the same of a value that the player wrote over, until the renderer has read the new one |
| `cvar_loaded` | 882 | settings that a load of the config files wrote |
| `cvar_serverdefaults` | 686 | settings that a server's line created, with the default |
| `cvar_borrowed` | 1157 | settings that the engine uses for a while, with the own value and its mark |
| `cvar_saved` | 357 | values of a savegame whose setting is not registered yet |
| `cvar_playeronly` | 585 | settings that no server's line writes |

`game` has four more: `userGivenGame`, `game_flags`, `game_restored` and `game_owed`. Who
writes is said by the line, or by `cvar_writer` for one write. Outside `cvar.c` the menus
keep `by_server` in a text field and a slider, and `servers` in what a try puts back.

## What was run

A scratch copy of the tree got a few tests, which are not committed. They use the
helpers of `tests/unit/test_menu_saved.c` (a line of the player's, one of a server's,
what `config.cfg` would hold), and the real `cl_screen.c`, `cl_main.c`, `ogg.c` and
`menu.c`. A row is what the setting holds after the step. Owner 0 is the player, 2 the
game that runs here, 3 the player's words in a server's line, 4 a server, 7 both.

| Row | Step | In force | Owner | Own value kept | `config.cfg` |
|---|---|---|---|---|---|
| C1 | the player's line, 3 | 3 | 0 | | 3 |
| C2 | then a server's line, 5 | 5 | 4 | 3 (`Cvar_OwnNumber` says 7, the default) | no line |
| C3 | then `Cvar_RestoreGame`, as at the end of a connection | 5 | 4 | 3 | no line |
| C4 | then the player's line, 5 | 5 | 4 | 3 | no line |
| C5 | then a menu's write, 5 | 5 | 0 | | 5 |
| C6 | the engine's 6 over a server's 5, outside a line | 6 | 4 | lost | no line |
| C7 | the engine's 6 over the player's 3, outside a line | 6 | 0 | | 6 |
| C8 | the client limits 110 to 100 in a server's line | 100 | 4 | 110 | no line |
| C10 | the client limits a server's 110 to 100 in the player's line | 100 | 0 | | 100 |
| K1 | the renderer limits 110 to 100 in a server's line | 100 | 0 | | 100 |
| K2 | the renderer limits a server's 110, own 3, outside a line | 100 | 4 | 3 | no line |
| K3 | the client does the same | 100 | 4 | lost | no line |
| K4 | the client limits a server's 110, own 3, in a server's line | 100 | 4 | 3 | no line |
| K5 | `CL_FixCvarCheats` with 8 players over an own `g_footsteps 0` | 1 | 0 | | 1 |
| K6 | derived 5 over an own 3, `Cvar_PutBack` of the same 5 | 5 | 4 | 3 | 3 |
| K7 | derived 5 over an own 3, a menu's 6, `Cvar_PutBack` of the 5 | 5 | 4 | lost | no line |
| K8 | the userinfo while an own setting in it is borrowed | the lent value is sent | | | |
| K9 | the player types a server's value again, with the flag "saved" | 5 | 4 | 3 | no line |
| D1 | derived from a server's, own 3 | 5 | 4 | 3 | 3 |
| D2 | then named by a server's line, 9 | 9 | 4 | 3 | 3 |
| D3 | named by a server's line first, 9 | 9 | 4 | 3 | no line |
| D4 | then derived | 5 | 4 | 3 | 3 |
| E1 | a server's 9 over an own 3, a menu's 4, `Cvar_PutBack` of the 9 | 9 | 4 | lost | no line |
| E2 | the same with `Cvar_SetBack` | 9 | 4 | 4 | no line |
| E3, E4 | a server's 9 borrowed, then given back | 1, 9 | 4 | 3 after it | no line |
| E5 | an own 3 borrowed | 1 | 0 | 3 | 3 |
| E6, E7 | the player's 8 and a server's 2 meanwhile, then given back | 2, 8 | 4, 0 | 8 | 8 |
| F1 | a server's line with a flag and the same value, own 3 | 3 | 0 | | no line |
| F2 | then the player's line, 4 | 4 | 0 | | no line |
| F3 | then the engine registers the setting again | 4 | 0 | | 4 |
| G1 | `reset` in a server's line, own 3 | 7 | 3 | 3 | no line |
| G2 | `inc` by the player over a server's 9 | 10 | 0 | | 10 |
| G3 | the game module's number over an own 3 | 9 | 0 | | 9 |
| G4 | the game module's word over an own 3 | the word | 2 | 3 | no line |
| G5 | `Cmd_ExecuteServerString`, as `rcon` in a hosted game | 5 | 2 | 3 | no line |
| H1 | a server's 5 waits over an own 3 | 3 | 4 | 3 | no line |
| H2, H3 | the player's line, 4, waits, then is taken | 3, 4 | 4, 0 | | 4 once taken |
| H5, H6 | a menu's 6 waits over a server's 5, then is taken | 5, 6 | 4, 4 | lost | no line |
| H7 | a savegame's 8 over an own 3 | 8 | 7 | 3 | no line |
| M1 | "upper thresh" one step up, own 20 and 100, a server's lower 190 | 190 | 0 | | 190 |
| M2 | "lower thresh" one step up, own 20 and 200, a server's upper 5 | 25 | 0 | | upper 25, lower 25 |
| M3 | `InvertSpeed`, own 240, a server's 5 | -120 | 0 | | -120 |
| M4 | the player page opened, own `hand 1`, a server's 7 | 0 | 4 | lost | no line |
| M5 | "falling damage" changed over a server's `dmflags` | 8 | 4 | lost | no line (never saved) |
| M6 | the call of the skill page over a server's `skill` | 3 | 4 | lost | no line (never saved) |
| O1 | `OGG_RecoverState` in a server's line, own `ogg_shuffle 1` | 1 | 4 | | left out |
| O2 | the same in the player's line, a server's 1 | 1 | 0 | | written |
| V1 | `SCR_CalcVrect` in a server's line, own `viewsize 110` | 100 | 4 | | left out |
| V2 | the same in the player's line, a server's 300 | 100 | 0 | | written |

A row that looked like a fault and is none: the renderer's limit of 100 counted as a
server's where a server had set the very same 100 before and no frame had been drawn
since. That is the case that [FIX508](FIX508.md) names under what is not shown.

## Not shown

- For O1, O2, V1 and V2 the owner was read and no file was written. By C2 and C5 the
  owner decides what the file holds.
- `ogg.c` was built without its jump into the music file, which needs a file.
- C3 called the function that restores `game`, not all of `CL_Disconnect`.
- Read and not run: the limits of `sdl.c`, `frame.c` and `glimp_sdl3.c` in their own
  files, the save of a preset, `windowed_mouse`, and the rank in a fit.
- The slices are estimates. None of their code was written.
- The 238 existing tests of ownership were not run for this page, since no code
  changed. They are in `test_cvar_source.c`, `test_cmd_playeronly.c`,
  `test_menu_saved.c`, `test_gfx_saved.c`, `test_end_error.c`, `test_cbuf_source.c` and
  `test_alias_source.c` under `tests/unit/`.
- Aliases and bindings keep an owner of their own by the same words. They were read
  for the first table of the record and not walked.
