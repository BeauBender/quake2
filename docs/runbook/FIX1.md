# FIX1: a cut-off download answer ends the connection, and save names follow one rule

Card #40. Two weaknesses beside the fixes of TASK1: `CL_ParseDownload`
(`src/client/cl_download.c`) took a cut-off message for an answer, and
`SV_Savegame_f` and `SV_Loadgame_f` (`src/server/sv_save.c`) checked the name of
a save against a list of what is forbidden.

## A download answer that is cut off

An `svc_download` has a header of 3 bytes, the size and the percentage. A
message can end after 0, 1 or 2 of them. The trace on
[FIX267](FIX267.md)'s head, for a precache with a file open:

1. `CL_ParseServerMessage` (`src/client/cl_parse.c`) looks for the end of
   the message before it reads the opcode, and calls `CL_ParseDownload`.
2. `MSG_ReadShort` returns -1 past the end and moves `readcount` on by 2 all the
   same (`src/common/movemsg.c`); `MSG_ReadByte` does so by 1. So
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
(`src/client/cl_network.c`). `CL_Disconnect` closes the file and keeps the
half, and the next connection starts with nothing out (`CL_DownloadConnected`).
All that is the way of any other `ERR_DROP`.

## The names of a save

`""` and `.` passed the old check (`..`, `/` and `\` were refused), and both are
`save/` itself. `save ""` deleted the savegame files in `save/` and wrote the new
ones there. `load` also said `Loading game...` before it refused a name.

There are two rules now, both in front of the first message:

- **`save`** takes letters, digits, `_` and `-`, at least one and fewer than
  `MAX_QPATH` (64) of them (`SV_SaveNameValid`). Any other name gets one line:
  `Not saved: a save's name has only letters, digits, '_' and '-', at most 63.`
- **`load`** keeps the old rule and its `Bad savedir.`: no `..`, no `/`, no `\`.
  `save "before boss"` worked in every earlier version, and with one rule for
  both commands that save could never be loaded again. The name stays in the save
  directory: it is one directory below `save/`, or `save/` itself.

`load` has no bound of its own: a directory's name has 255 bytes at most, a longer
one is `No such savegame`.

`save` refuses `current` before it looks at the rule, and now in every spelling
(`Q_stricmp` in `SV_Savegame_f`), with the line it had. The compare was
`strcmp`. Where the volume ignores case, `save Current` wrote `save/current`, had
nothing left to copy ([FIX271](FIX271.md)) and said `Done.`; the next level or
the next `load` wrote over it, and the player had no save.

### Who hands over a name

| Who | Names | `save` | `load` |
| --- | --- | --- | --- |
| the load menu (`LoadGameCallback` in `src/client/menu/menu.c`) | `quick`, `save0` to `save55` (4 pages of 14) | | taken |
| the save menu (`SaveGameCallback` there) | `save1` to `save55`; a pop-up answers for the other two | taken | |
| what the menus show (`SV_SaveSlotState` from `Create_Savestrings` there) | the same | reads the slot, asks neither rule | |
| quick save and quick load (`stuff/yq2.cfg`) | `quick` | taken | taken |
| a level change (`SV_GameMap_f`, `src/server/sv_cmd.c`) | `current`, `save0` | `SV_CopySaveGame` itself, no rule asked | |
| the autosave | it is the row above: `save0`; there is no slot `autosave` | | taken |
| `current` | itself | refused in every spelling | taken; another spelling: see below |
| the iOS client | no caller of its own: the menus and the bindings above | | |
| the game module (`gi.AddCommandString`) | none in the stock game, which opens the load menu (`respawn` in `src/game/player/client.c`) | | |
| the console, a binding, an alias, a config | any; the typed console has ` ` to `~` only (`SDL_EVENT_TEXT_INPUT` in `IN_Update`, `src/client/input/sdl3.c`) | the new rule | the old names |
| `+load` on the command line | any without a space, see below | the new rule | the old names |
| the text of a server, or of a demo (`CL_ParseServerMessage`, `src/client/cl_parse.c`) | any | the new rule, and only while this process runs the game (`SV_Savegame_f`) | the old names |

The last row is as the card says it: `SV_InitOperatorCommands`
(`src/server/sv_cmd.c`) registered both with `Cmd_AddCommand`, and
`tests/baselines/player-only-commands.txt` listed both as `open`. Since
[FIX455](FIX455.md) both are `local`: only the text of the game that this
process runs may give them. [FIX461](FIX461.md) changed where a line of the
command buffer ends, not who may run these two.

The buffers on the way: a token has 1023 bytes at most (`COM_Parse`), and each
path in `sv_save.c` is built in `MAX_OSPATH`, 4096. A name of 255 bytes, the
longest a directory can have, comes through whole (`savegame_old_name`).

### What happens to a name before the rule

None of this is new, and none of it is changed here:

- **Without quotes a name ends at the first space, and at the first byte that is
  not ASCII** (`COM_Parse` reads a signed character): `save café` writes `caf`,
  and `load café` finds it.
- **`+load "before boss"`** on the command line loses its quotes
  (`Cbuf_AddLateCommands`, `src/common/cmdparser.c`) and gives the usage
  line. In the console it loads.

### `load ""` and `load .`

What `save ""` or `save .` of an earlier version wrote is in `save/` itself, and
both names load it. The trace, for a save there and for none:

1. `SV_ReadServerFile` (`sv_save.c`) opens `save//server.ssv` or
   `save/./server.ssv`, which is `save/server.ssv`. If it is not there, the answer
   is `No such savegame`; if it is damaged, the load is refused. Both come before
   anything is copied or deleted, and a running game goes on.
2. `SV_CopySaveGame(dir, "current")` asks `SV_SameSaveSlot`:
   `save/` and `save/current/` are two directories, so it goes on.
3. `SV_WipeSavegame` is called for the destination alone. It deletes the
   savegame files in `save/current/`, as for any `load`, and none in `save/`.
4. The files are copied from `save/` to `save/current/`. `CopyFile` opens what it
   copies for reading only, and nothing else in `save/` or its slots is opened.

Measured with the stock game: over both names, with a save in `save/` and without
one, the files below `save/`, those of `save/current/` apart, had the same names
and one checksum before and after. `savegame_old_name` loads such a save three
times in a row.

### `load Current` and `load Save0`

They lose nothing, so `load` still tells the two names apart by case. On a volume
that ignores case:

1. `SV_ReadServerFile` finds the slot's `server.ssv`, as under the
   name in small letters.
2. `load Current` comes to `SV_CopySaveGame("Current", "current")`. There
   `SV_SameSaveSlot` finds one directory under both names and returns
   **before** `SV_WipeSavegame`. Nothing is deleted and nothing copied.
   `load Save0` copies from another directory, as `load save0` does.
3. `SV_Loadgame_f` compares the name with `save0` and `current` by `strcmp`, so
   `isautosave` is false. It has one reader, `SV_CheckForSavegame`
   (`src/server/sv_init.c`): for an autosave of a level the player comes back
   to, it runs the level for 10 seconds before they enter. Under the other
   spelling the level starts as it was left, as in any other save.

Measured with the stock game, in a level entered a second time: after
`load current`, `load Current`, `load save0` and `load Save0` each file of the
slot is byte for byte what it was, and the game runs. A save made at once is at
frame 162 of the level for the two names in small letters, and at frame 62, that
of the slot, for the other two.

On a volume that has regard to case, `Current` and `Save0` are slots of their own,
which an earlier version could write. A compare without case there would take a
player's save for an autosave and run its level for 10 seconds.

### What a player notices

A new save cannot have a space, a `.` or an accent in its name, so a save of such
a name cannot be written over: it loads, and goes on under a new name.
[FIX264](FIX264.md) had kept `save a.b`; a slot of that name loads as before. The
same holds for the one save in `save/` itself. The refusal says which names are
taken.

## Tests

`download_cut_header` (`tests/unit/test_download_dirs.c`) runs a real precache with
a file open and a held `configstrings`, cuts the header after 0, 1 and 2 bytes, and
compares all of `cls` and `cl` and the stage. `savegame_new_name` and
`savegame_old_name` (`tests/unit/test_savegame.c`) save and load in the stock game
on a small map; `savegame_new_name` tries all 128 spellings of `current`, and counts
the lines, so it says the same on a volume of either kind. `loadgame_savedir`
(`test_download.c`) has the names that `load` refuses, and `""` and `.`, which it
looks for; `dotdir_save` (`test_mkdir_nonfatal.c`) a slot with a `.`, also from a
server's text.

Red on FIX267's head, with these tests (cut; the first line has the size -1 and 0
bytes, and it is the same for 1 and 2):

```
FAIL download_cut_header: size -1, 0 of 3 bytes: the request is out, the file closed, precache_check 291, was 290, sent "configstrings 7 0|download sound/f267/b.wav|"
FAIL download_cut_header: size 3, 2 of 3 bytes: the request is answered, the file open, precache_check 290, was 290, sent "configstrings 7 0|"
FAIL loadgame_savedir: load ".." is not refused by its name:
FAIL dotdir_save: child lacks "Not saved: a save's name has only "; it said:
FAIL savegame_new_name: save "": written
FAIL savegame_new_name: save "t1 b": written
```

Red with the tests of the spellings and `strcmp`, on a volume that ignores case and
on one that does not:

```
FAIL savegame_new_name: t1_count(out, "Done.") == ARRLEN(t1_new) + 1: got 136, want 9
FAIL savegame_new_name: t1_count(out, "Can't save to 'current'") == T1_SPELLINGS: got 1, want 128
```

`savegame_old_name` is green on FIX267's head, since `load` took those names. It is
red on the first version of this card, merged into the same head, which had one
rule for both commands and its check behind `CL_DownloadAnswered`:

```
FAIL savegame_old_name: load "before boss": no game
FAIL dotdir_save: child lacks "dotdir: the load ends the running game"; it said:
FAIL download_cut_header: size -1, 0 of 3 bytes: the request is answered, the file open, precache_check 290, was 290, sent "configstrings 7 0|"
```

A later version of this card had `load` refuse `""` and `.`, and `save` say
`Bad savedir.`. Red there:

```
FAIL savegame_old_name: load "": no game
FAIL savegame_old_name: load ".": no game
FAIL loadgame_savedir: console lacks "No such savegame: "; it was:
FAIL dotdir_save: child lacks "Not saved: a save's name has only "; it said:
```

Each of these changes, made alone in a copy, is caught:

| Changed | Caught by |
| --- | --- |
| the check of the header taken out; behind `CL_DownloadAnswered`; behind the look at -1; before the percentage is read (four) | `download_cut_header` |
| its `>` as `>=` | `download_chunk_size` and eleven more |
| `load` takes `..`, `/`, `\` or any name (four); says `Loading game...` first; goes on after the refusal | `loadgame_savedir` |
| `load` refuses `""` or `.` (two) | `savegame_old_name`, `loadgame_savedir` |
| `load` with the rule of `save` | `savegame_old_name`, `loadgame_savedir`, `dotdir_save` |
| the refusal of `save` without its line, or with the old one (two); with 64 for 63 | `savegame_new_name`, the first two `dotdir_save` too |
| `SV_CopySaveGame` on `FS_CreatePathTryNamed`, which FIX264 left alone | `savegame_old_name` |
| `save` with the rule of `load`; goes on after the refusal; takes a `.` (three) | `savegame_new_name`, `dotdir_save` |
| `save` takes `""`, a space, 64 letters or any number (four); refuses 63 letters, `_` or `-` (three); each of the six ends of the ranges one further in, and one further out (twelve) | `savegame_new_name` |
| `current` compared with `strcmp`; not compared; compared the other way round; as the start of a name (`current1`); no return after the line; another line (six) | `savegame_new_name` |
