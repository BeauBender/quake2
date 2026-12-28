# TASK379: who owns a console line and a setting

Card #1651. [Record 0021](../decisions/0021-who-owns-a-line-and-a-setting.md) has the model, the
faults and the slices. The record, its slices 2, 3 and 5 and the repair of two crashes of
the music landed together, as one change. Slice 6, the check, and slice 4 came
later, and slice 1, the walk, after those. This page says how the tables of the record were
made, and which slices are built.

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

## What is built

The rows above are of d4154940d. Slices 2, 3 and 5 of the record changed these. Each
test failed on the code before its slice, but for `optimize_a_fit_leaves_the_rank_alone`,
which calls a function that is new.

| Rows | What they hold now | The test |
|---|---|---|
| V1, V2, C8, C10, K3 | the limit, with the owner from before. The own value stays under a server's, in no line, the player's and a server's | `engine_a_limit_changes_no_owner`: view size, volume, speed of the console, both frame limits, the display, `hand` |
| O1, O2 | the text and the owner from before | `engine_a_sound_restart_leaves_the_shuffle_setting` |
| K5 | the fixed value in the game, the own one in `config.cfg` all along and in force after it | `engine_a_multiplayer_game_gives_the_players_values_back`: for the three settings and three ways out of the game |
| the rank in a fit | the player's, before, in and after the run | `gfx_fit_leaves_the_rank_alone`, `optimize_a_fit_leaves_the_rank_alone` |
| E1, K7 | the server's value over the own one from before the choice | `gfxleave_the_players_own_value_stays_under_a_servers`, `vid_start_the_players_mode_stays_under_a_servers` |
| M4 | 0, a server's, over the own 1 | `engine_a_limit_changes_no_owner`, with the lines of the player page cut out of `menu.c` |

Slice 4 came after the check. Its rows failed before it, with the line given:

| Rows | What they hold now | The test and its red line |
|---|---|---|
| F1, F2 | the flag of the player's or the engine's stays, and a server's is added. The own 3, and then the 4, is in `config.cfg` | `cvar_a_servers_line_takes_no_flag_away`: `var->flags == own \| added: got 1, want 3` |
| none | a setting that only a server knows has the flag of that server's last line, as before. Once the engine or the player has given it one, that one stays | `cvar_a_servers_own_cvar_changes_its_flag`: `var->flags == CVAR_SERVERINFO \| CVAR_ARCHIVE: got 1, want 5` |
| H5, H6 | the server's 5 over the own 3 while the 6 waits. Then 6, the player's, and saved. So it is where a server's line had made the very same value wait | `cvar_a_menus_value_that_waits_becomes_the_players`: `Cvar_ServerWrote(cv) == after ? TEXT_SERVER : TEXT_PLAYER: got 4, want 0` |
| M5, M6 | the player's: the skill at once, `dmflags`, and what "begin" and the skill page write for the next game | `menu_the_choices_for_a_new_game_are_the_players`: `"easy" in state 0: skill is "0", want "0", owner 4` |

The new menus came between d4154940d and these slices. They changed three rows more:

| Rows | What they hold now | The test |
|---|---|---|
| M1, M2 | the own upper threshold, moved only where the two own numbers break the rule | `menu_gyro_keeps_the_players_upper_threshold` |
| M3 | -240 | `menu_invert_keeps_the_players_own_speed` |

What the new pages put back goes through `Cvar_PutBackWhole` as before. No write of
theirs is a limit, so none needed `Cvar_SetByNobody`. What the video page writes as it is
left is the player's choice (`Cvar_SetByPlayer`), but for one that the renderer refused:
there the server's value stays, over the own one. Red before, in
`gfxleave_the_players_own_value_stays_under_a_servers`: the own value was in force and
saved after the pages were left, though the player had not chosen it there.

`Cvar_PutBack` alone still does what E1 says, for the tests that call it. In the engine
only values of the player's go through it alone.

Slice 7 changes the width of a mark and no owner. `CBUF_LOAD_LINE` is what `CBUF_MADE`
beside `CBUF_LOAD` said. The test is `cbuf_src_a_mark_keeps_its_high_bits`
(`tests/unit/test_cbuf_source.c`): one scenario, run for each of the six free bits, with that
bit on every line it queues. Only the body of an alias is expected without it. Changed by hand
in `src/common/cmdparser.c`, it was red. For a cut to a byte the table gives the first bit, 0x0400:

| The change | What is red |
|---|---|
| `Cbuf_MoveMarks` moves `count` bytes | the text behind the alias falls apart: `Unknown command "_"` |
| `Cbuf_CopyToDefer` alone copies so many bytes | `inserted=0000 last=0000`, not `inserted=0400 last=0403` |
| `Cbuf_SetMarks` stores `mark & 0xBFFF`, or the line that runs loses 0x4000 | `front=0000 first=0000`, not `front=4000 first=4000` |
| `Cbuf_CopyToDefer` clears 0x0800 | `front=0000 first=0000`, not `front=0800 first=0800` |
| the mark is cut to a byte in `Cbuf_AddText` | `first=0000`, not `first=0400` |
| it is cut in `Cbuf_Insert`, or where `Cbuf_Execute` runs the line | `front=0000`, not `front=0400` |
| `saved` and `linesrc` in `Cbuf_Execute` are a `byte` again | the compiler: `implicit conversion loses integer precision` |
| `CBUF_LOAD_LINE` is 256, as `CBUF_SLOT` | the static assertion: `no two flags share a bit` |

## The writes that still took the wrong owner

A later change of the card. Each test failed before it, with the line given.

| What it was | What holds now | The test and its red line |
|---|---|---|
| A server's line in the very frame of a step on a video row was taken for a refusal by the renderer | the server's value stays, a server's, with the step under it. No message comes. As the page is left, the step is the player's and saved | `vidapply_a_line_in_the_frame_of_a_step_is_no_refusal`: `Cvar_VariableString("r_anisotropic") == "2": got "4"` |
| The player's own line there, the same | their value stays | the same test |
| After such a line the row went on showing the step | the row shows the value in force | the same test: `curvalue == 1: got 3` |
| The renderer refused the step in a line that draws, and a server's line wrote after it, or the player's own line had gone over a server's value before the step. The first repair took that for a server's line, and the renderer's number or an old one was saved | the value from before the step is back, with its owner, and the message comes | `vidapply_a_refusal_in_a_line_that_draws_is_not_missed`, eleven orders, each with the player's and a server's line that draws: `gs_saved("r_anisotropic") == saved: got "1", want "2"` |
| The same over a server's value, and the server's line then wrote the very number of the step. The step was taken for one that stands, and the own number was lost | the same | two of those eleven orders: `gs_saved("r_anisotropic") == saved: got "(not saved)", want "8"` |
| No line drew. A server's line went over the step, the player's own wrote the step's number again, and the renderer refused it with the server's number | the same | `vidapply_a_refusal_with_a_servers_number_is_not_missed`: `Cvar_VariableString("r_anisotropic") == "4": got "2"` |
| `reset` of a lent setting that a server's line had created | the default waits as that server's, and is in no file | `cvar_reset_of_a_lent_one_keeps_the_defaults_owner`: `check failed: !file_has(path, "theirs")` |
| A set saved during "measure speed" | each line has the player's own value, also under a server's from before or during the measurement, and one that they typed meanwhile | `rtpreset_a_set_saved_while_lent_holds_the_own_values`: `got "set r_rt_shadows "0.333"`, the lent value |
| The slider of the gamepad's look speed over a pitch speed that a server named | the player's own sign | `joy_the_players_sensitivity_is_saved`: `joy_pitchspeed is "300", want -300`; and `joy_a_servers_number_does_not_skip_the_question`. Both had asked for the sign to go |

**The music after a restart of the sound.** Two faults were looked for in
`OGG_RecoverState`, and slice 2 had mended both: it looked for the old place in a file
that was not open, and it wrote `ogg_shuffle`. With the guard taken out,
`ogg_a_sound_restart_without_the_musics_file` ends with signal 11. With the write put
back, `engine_a_sound_restart_leaves_the_shuffle_setting` is red. Nothing was changed.

**The settings of OpenGL 3.2 in a mod's directory (AR-3).** The experiment is
`old_renderers_settings_of_a_mod_that_a_running_game_enters`. The mod's `config.cfg` is
from before the mark and has five of the six old settings, `gl3_particle_size 60` and
`gl3_intensity 1.8` among them.

| How the mod is first entered | `gl1_particle_size` and `gl1_intensity` at the next start in it |
|---|---|
| by a start of the game in it | 60 and 1.8 |
| by a change of `game` in a running game | 40 and 2, the defaults |

In the second case the mod's file is written with the mark `1` and without the old
lines. So the player loses for good what they had set there for that renderer: the size
and the shape of particles, their soft edge, the brightness of the world and of the menu,
and the ripple under water turned off. Nothing else of the file is lost, and each can be
set again under Metal's name. The limit stays; the record says why.

## What a mod could feel of slice 4

- A mod's line `set x 1 u`, sent to a client (`stufftext`), leaves the flags that the
  player or the engine gave to `x`, and adds its own. Before, it took "saved" and "sent" from
  it. A setting that only the mod's lines know changes its flag with each line, as before.
  On one that a mod's line created, only the flags that the engine or the player named are
  safe from a line. From any other setting a line takes no flag, not even one that a server
  had added to it.
- The same holds for a line that the running game queues on the host (`gi.AddCommandString`),
  on a dedicated server too. Its `set x 1 u` no longer takes a flag from `x` that the operator
  or the engine gave: a setting that was in the serverinfo stays there.
- `gi.cvar_set` and `gi.cvar_forceset` name no flag and write as before. One thing is new,
  and no game reads it: where `gi.cvar_set` writes outside a line, over a server's value, and
  the new one has to wait, the engine still knows the player's own value, also once it is taken.
- The deathmatch flags, the skill and the settings of a new game hold the player's mark
  after a choice in the menu. A line that takes such a value with `$` then runs as the
  player's. Each of them is a number that the menu made. None is saved, unless a server's
  line added the flag for it (`a`): then the choice is.
- A press on the deathmatch flags page makes the bits that its items show the player's, a
  server's too. A bit that no item shows, "quadfire drop" (65536) say, stays as the player had
  it, and a server's is dropped. "teamplay" shows its bits now; it always opened as "disabled".
  `menu_the_deathmatch_flags_are_what_the_page_shows` was red before: `"teamplay" shows 0,
  want 1`, and `own 0, a server's 65536: a press writes 65540, want 4`.

## The check of the writers

`tests/check-setting-owners.sh` is slice 6. Its table,
`tests/baselines/setting-owners.txt`, has 136 rows. A new write needs a row there:
`tests/check-setting-owners.sh --list` prints what the source has, and Decision 3 of the
record says which function to use. It takes about 2 s with its 34 mutants (M6, 2026-12-27),
so it is one of the gate's quick checks.

Four writes were found that the record did not name. Two places have a `known:` row and are
not mended, and the third is:

| Where | What is so |
|---|---|
| `SCR_TouchPics` in `cl_screen.c` | a crosshair above 3 is made 3 in the structure itself. The text keeps the player's number, so `config.cfg` does too |
| `R_SetLightLevel` and `R_DrawAliasModel` of Metal | the light at the player goes to the client in the structure of `r_lightlevel` |
| `Key_PadDefaultsFill` in `keybind.c` | mended. `joy_autobind 0` was written with `Cvar_Set`. Over a server's 1 it stayed the server's by row C6 and was not saved, and the server's 1 filled a button again that the player had emptied |

The fill asks for the player's own number now (`Cvar_PlayersNumber`). `Cvar_OwnString` would
say "" where no own value is known, and that would be "do not fill"; the number falls back to
the default, 1. So a server's 1 fills nothing over an own 0, and a server's 0 keeps the
defaults from nobody. The 0 is written as the player's (`Cvar_SetByPlayer`), also where it
stood under a server's value already. Red before, in `tests/unit/test_keybind.c`:

| Test | Red line |
|---|---|
| `keybind_pad_autobind_own_zero_holds_under_a_servers_one` | `kb_pad_defaults(&total) == total - 1: got 15, want 14`, and `saved == "set joy_autobind \"0\"\n": got ""` |
| `keybind_pad_autobind_own_one_fills_under_a_servers` | `kb_pad_defaults(&total) == total: got 0, want 15`, and the same line of the saved 0 |

A third, `keybind_pad_autobind_off_is_not_rewritten`, was green before too: without a server
an own `0.0` stays as it was typed.

One thing follows from row C4 of the record. Where the own number is 0 and a server has set
1, a typed `set joy_autobind 1` changes nothing: the value stays the server's, and the next
controller fills nothing. With `set joy_autobind 0` typed first, the 1 is the player's. Run
in a unit test that was not kept: 0 of 15 buttons filled without the 0, 15 of 15 with it.
`doc/040_cvarlist.md` says so where it tells how to get the defaults back.

**What the check learned after its review.** A read through a function's result
(`Cvar_FindVar("crosshair")->value`) or an array's element counts as a read. So does a
write through the result of `Cvar_Get` or `Cvar_FindVar` as a write, and one whose `=`
stands on the next line. A declaration over several lines ends with its `;`; before, the
writes of the next function were listed under its name.

## The twin walk

Slice 1 is `menu_every_item_twice_beside_a_servers_values` in
`tests/unit/test_menu_saved.c`. It opens the main menu, presses what a key can reach, and so finds
the pages behind it. A slider or a list is stepped left and right, a field gets a letter, and
another item gets Enter, twice where it asks first. Each step is made from the same own
values: alone, with the lowest value that the menus offer in the other settings, and with
the highest, as a server's line writes them. Then the file and the own values under a
server's are compared.

- **Its numbers**, as the test prints them: 32 pages, 98 items walked, 24 that open a page
  and write nothing, 115 not walked. In the whole suite two pages more are there, which
  other tests leave something for: "mods..." and the optimizer's result. An item counts once by its page and its name.
- **The settings** are those of `docs/menus/AUDIT.md`. `r_presentation` gets a 1 as well,
  an older build's, which the menus do not offer.
- **The item's own settings** are what its first three steps each way change, and what
  is written as the page is left. They stay the player's.
- **Not walked** are the rows of `tw_left`, each with its reason: bindings, saved games, the
  deathmatch flags and other settings that are not saved, and rows that run a command. An
  item that writes nothing and has no row there is red, and so is a row of which the walk finds no item.
- **One difference stands**, in `tw_stands`: "water reflections", which starts from what it
  shows. A row whose difference is gone is red. The resolution had a row too, a fault that
  [FIX547](FIX547.md) mended.
- **A process of its own** has the walk, for it presses what a player can. The search for
  servers is a stub in it, so no packet leaves it.
- **The runs** are Metal with HDR and MetalFX on, with both off, and another renderer, as a
  Mac; then an iPhone, an Apple TV and a Vision Pro. An item that wrote something in one run
  is not walked again in a later one.

Old faults, put back by hand one at a time, with red lines of each (shortened):

| Fault | Red line |
|---|---|
| `Cvar_PlayersNumber` gives the value in force (1) | "lower threshold", right: `the player's gyro_accel_upper_thresh is "100", and "25" with a server's lowest value`; "upper threshold", right: `is "105", and "300" with a server's highest value` |
| the save of a preset leaves out what a server wrote over (2) | "graphics preset", left: `the player's vid_preset_saved is "preset=2:off:1:hdr r_presentation=0 ...` |
| the switches of the effects ask for the `r_presentation` in force ([TASK388](TASK388.md)) | "shadows", left: `the player's r_rt_water is "0", and "1" with a server's lowest value` |

Three more were put back and stayed green: `LightNote` and the order of "music" from the
values in force, and the pair of the sun from the one in force. The first two change what
the row shows or keeps for a later step. The third is one setting, the item's own, and the
walk leaves that the player's. So it does not see a server's value in the item's own
setting: "invert look" over a server's speed has `menu_invert_keeps_the_players_own_speed`.

## Not shown

- Of slice 1: a setting whose server's value greys the item stays the player's in that
  item's walk, and so do those that a server may not write. The speeds behind the
  gamepad's look speed are a stub in the walk; the `joy_*` tests have them. No renderer
  runs, so a refusal is not in it. The GPU has no known speed. With a measured one and a
  server's value in the size of the frame, a graphics preset may take a lighter look than
  alone. That is the rule of `GfxSizeKnown`, and the walk does not hold it.

- Where a server writes `joy_autobind` and no controller is opened after that, `config.cfg`
  has no line for it, as for every setting that a server named (rule 8 of the record). The
  next start then has the default 1 and may fill an emptied button. Run in a unit test that
  was not kept, with the next start imitated by a reset to the default: no line was saved,
  and the emptied button was filled. `doc/040_cvarlist.md` says it too. The repair above
  holds from the moment a controller is opened.
- Of slice 4: no game was started from a page. The test presses the item and lets the
  waiting values be taken, as the start of a game does. Of the deathmatch flags three items
  were pressed; all of them end in the same write. `capturelimit`, which only a CTF directory
  has, was read and not run.
- Of the later change: the measurement itself was not run with a save in it. The test
  lends each setting as the measurement does. The step and the line in one frame were run
  for "anisotropy"; every row that acts at once goes through the same functions. The
  refusals are the test's: Metal takes every anisotropy that the menu offers. The orders
  that the record says can remain have no test.
- A refusal in a frame that does not draw the open page would be taken for a line's value
  at the next frame. No such frame was found in the engine.

- Of slice 7: with `CBUF_LOAD_LINE` left on the line that runs, the unit tests stay green.
  An `exec` hands on no such flag (`Cbuf_SourceWith`), and the lines of a load are `exec` lines
  and, at a first start, two of `set` (`Qcommon_LoadConfigs`, `src/common/frame.c`).
- For O1, O2, V1 and V2 the owner was read and no file was written. By C2 and C5 the
  owner decides what the file holds.
- For O1 and O2 `ogg.c` was built without its jump into the music file, which needs a
  file. `tests/unit/test_ogg.c` has the whole of `ogg.c`, for a restart after which no
  track opens. No test plays a real track over a restart.
- C3 called the function that restores `game`, not all of `CL_Disconnect`.
- Read and not run for the record: the save of a preset and `windowed_mouse`.
- The slices that are not built are estimates.
- No game with a real server or a real renderer was run for the slices. The functions of
  `sdl.c`, `frame.c`, `glimp_sdl3.c` and `vid.c` run in the tests as text cut out of
  their files.
- The 238 existing tests of ownership were not run when the tables above were made,
  since no code had changed then. They ran unchanged and passed with slices 2, 3 and 5,
  in the whole unit suite, but for
  `gfx_fit_writes_back_no_rank_of_a_server`, which went later with the line that it held.
  They are in `test_cvar_source.c`, `test_cmd_playeronly.c`,
  `test_menu_saved.c`, `test_gfx_saved.c`, `test_end_error.c`, `test_cbuf_source.c` and
  `test_alias_source.c` under `tests/unit/`.
- Aliases and bindings keep an owner of their own by the same words. They were read
  for the first table of the record and not walked.
