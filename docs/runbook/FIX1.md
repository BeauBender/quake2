# FIX1: a cut-off download answer ends the connection, and save names follow one rule

Card #40. Two weaknesses beside the fixes of TASK1: `CL_ParseDownload`
(`src/client/cl_download.c`) took a cut-off message for an answer, and
`SV_Savegame_f` and `SV_Loadgame_f` (`src/server/sv_save.c`) checked the name of
a save against a list of what is forbidden.

## A download answer that is cut off

An `svc_download` has a header of 3 bytes, the size and the percentage. A
message can end after 0, 1 or 2 of them. The trace on
[FIX267](FIX267.md)'s head, for a precache with a file open:

1. `CL_ParseServerMessage` (`src/client/cl_parse.c:1465`) looks for the end of
   the message before it reads the opcode, and calls `CL_ParseDownload`.
2. `MSG_ReadShort` returns -1 past the end and moves `readcount` on by 2 all the
   same (`src/common/movemsg.c:1027`); `MSG_ReadByte` does so by 1. So
   `readcount` is behind `cursize` in all three cases.
3. `CL_DownloadAnswered` marked the request as answered and sent a held
   `configstrings`.
4. The size -1 means "the server does not have this file": the open file was
   closed, `precache_check` went on, and the next file was asked for. With 2
   bytes and another size, the chunk check ended the connection, after step 3.
5. Only then did the loop's own look at the end of the message end the
   connection.

Now `CL_ParseDownload` looks at `readcount` right after it has read the header,
**in front of `CL_DownloadAnswered`**, and ends in `Com_Error(ERR_DROP, ...)`. A
message that is cut off is no answer: the request stays out, the file stays open
and `precache_check` stays where it is until `CL_Drop` disconnects
(`src/client/cl_network.c:160`). `CL_Disconnect` closes the file and keeps the
half, and the next connection starts with nothing out (`CL_DownloadConnected`).
All that is the way of any other `ERR_DROP`.

## The names of a save

`""` and `.` passed the old check (`..`, `/` and `\` were refused), and both are
`save/` itself. `save ""` deleted the savegame files in `save/` and wrote the new
ones there. `load` also said `Loading game...` before it refused a name.

There are two rules now, both in front of the first message:

- **`save`** takes letters, digits, `_` and `-`, at least one and fewer than
  `MAX_QPATH` (64) of them (`SV_SaveNameValid`).
- **`load`** takes what the old rule took, without `""` and `.`
  (`SV_LoadNameValid`). `save "before boss"` worked in every earlier version, and
  with one rule for both commands that save could never be loaded again. The
  name stays one directory below `save/`: it has no `/`, no `\` and no `..`.

`load` has no bound of its own: a directory's name has 255 bytes at most, a longer
one is `No such savegame`.

### Who hands over a name

| Who | Names | `save` | `load` |
| --- | --- | --- | --- |
| the load menu (`src/client/menu/menu.c:4433`, `:4437`) | `quick`, `save0` to `save55` (4 pages of 14) | | taken |
| the save menu (`menu.c:4615`) | `save1` to `save55`; a pop-up answers for the other two | taken | |
| what the menus show (`SV_SaveSlotState`, `menu.c:4359`, `:4385`) | the same | reads the slot, asks neither rule | |
| quick save and quick load (`stuff/yq2.cfg:59`) | `quick` | taken | taken |
| a level change (`SV_GameMap_f`, `src/server/sv_cmd.c:288`) | `current`, `save0` | `SV_CopySaveGame` itself, no rule asked | |
| the autosave | it is the row above: `save0`; there is no slot `autosave` | | taken |
| `current` | itself | refused by a line of its own, as before | taken |
| the iOS client | no caller of its own: the menus and the bindings above | | |
| the game module (`gi.AddCommandString`) | none in the stock game, which opens the load menu (`src/game/player/client.c:1419`) | | |
| the console, a binding, an alias, a config | any; the typed console has ` ` to `~` only (`src/client/input/sdl3.c:1512`) | the new rule | the old names |
| `+load` on the command line | any without a space, see below | the new rule | the old names |
| the text of a server, or of a demo (`src/client/cl_parse.c:1539`) | any | the new rule, and only while this process runs the game (`sv_save.c:671`) | the old names |

The last row is as the card says it: `src/server/sv_cmd.c:807` registers both
with `Cmd_AddCommand`, and `tests/baselines/player-only-commands.txt` lists both
as `open`. FIX461, on a later lane, changes where a line of the command buffer
ends, not who may run these two.

The buffers on the way: a token has 1023 bytes at most (`COM_Parse`), and each
path in `sv_save.c` is built in `MAX_OSPATH`, 4096. A name of 255 bytes, the
longest a directory can have, comes through whole (`savegame_old_name`).

### What happens to a name before the rule

None of this is new, and none of it is changed here:

- **Without quotes a name ends at the first space, and at the first byte that is
  not ASCII** (`COM_Parse` reads a signed character): `save café` writes `caf`,
  and `load café` finds it.
- **`+load "before boss"`** on the command line loses its quotes
  (`Cbuf_AddLateCommands`, `src/common/cmdparser.c:501`) and gives the usage
  line. In the console it loads.
- **`save Current`** on a volume that ignores case says `Done.`, but there is no
  save of that name: it is `save/current`, which the next level or the next `load`
  writes over ([FIX271](FIX271.md) made the copy do nothing for one and the same
  slot). The rule takes the name, since it is letters only.

### What a player notices

A new save cannot have a space, a `.` or an accent in its name, so a save of such
a name cannot be written over: it loads, and goes on under a new name.
[FIX264](FIX264.md) had kept `save a.b`; a slot of that name loads as before.

## Tests

`download_cut_header` (`tests/unit/test_download_dirs.c`) runs a real precache with
a file open and a held `configstrings`, cuts the header after 0, 1 and 2 bytes, and
compares all of `cls` and `cl` and the stage. `savegame_new_name` and
`savegame_old_name` (`tests/unit/test_savegame.c`) save and load in the stock game
on a small map. `loadgame_savedir` (`test_download.c`) has the names that `load`
refuses, `dotdir_save` (`test_mkdir_nonfatal.c`) a slot with a `.`, also from a
server's text.

Red on FIX267's head, with these tests (cut; the first line has the size -1 and 0
bytes, and it is the same for 1 and 2):

```
FAIL download_cut_header: size -1, 0 of 3 bytes: the request is out, the file closed, precache_check 291, was 290, sent "configstrings 7 0|download sound/f267/b.wav|"
FAIL download_cut_header: size 3, 2 of 3 bytes: the request is answered, the file open, precache_check 290, was 290, sent "configstrings 7 0|"
FAIL loadgame_savedir: load "" is not refused by its name:
FAIL dotdir_save: child lacks "Bad savedir."; it said:
FAIL savegame_new_name: save "": written
FAIL savegame_new_name: save "t1 b": written
```

`savegame_old_name` is green there, since `load` took those names. It is red on the
first version of this card, merged into the same head, which had one rule for both
commands and its check behind `CL_DownloadAnswered`:

```
FAIL savegame_old_name: load "before boss": no game
FAIL dotdir_save: child lacks "dotdir: the load ends the running game"; it said:
FAIL download_cut_header: size -1, 0 of 3 bytes: the request is answered, the file open, precache_check 290, was 290, sent "configstrings 7 0|"
```

Each of these changes, made alone in a copy, is caught:

| Changed | Caught by |
| --- | --- |
| the check of the header taken out; behind `CL_DownloadAnswered`; behind the look at -1; before the percentage is read (four) | `download_cut_header` |
| its `>` as `>=` | `download_chunk_size` and eleven more |
| `load` takes `""`, `.`, `..`, `/` or `\` (five); says `Loading game...` first; goes on after the refusal | `loadgame_savedir` |
| `load` with the rule of `save` | `savegame_old_name`, `dotdir_save` |
| `save` with the rule of `load`; goes on after the refusal; takes a `.` (three) | `savegame_new_name`, `dotdir_save` |
| `save` takes `""`, a space, 64 letters or any number (four); refuses 63 letters, `_` or `-` (three); each of the six ends of the ranges one further in, and one further out (twelve) | `savegame_new_name` |
