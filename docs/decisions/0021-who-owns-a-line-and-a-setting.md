# 0021. Who owns a console line and a setting

Status: accepted as the model. The code follows it in the slices below, and until
a slice has landed the list of faults says where the code differs. Built so far:
slices 1 to 7. The tables describe the code before the first slice. Card TASK379
(#1651), from AR-1 of [the review of 2026-12-25](../reviews/2026-12-25-window-56c8bca9.md).
The trace behind it, at d4154940d, is on [the card's page](../runbook/TASK379.md).

## Context

The engine remembers who wrote a console line and who wrote the value of a
setting (a cvar). That decides what is refused, what `config.cfg` holds and what a
server is sent. The rules grew fix by fix. A caller has seventeen functions to
write a setting with, and a wrong choice compiles and looks right.

The same fault came back four times on 2026-12-26 alone. A menu read the value in
force, which a server had set. It computed from it, and wrote the result as the
player's own. A model has to make that wrong step visible.

## Words

- **The value in force** is the text in `cvar_t`: what the game uses now.
- **The player's own value** is what the player chose. It is the value in force, or
  it lies under a server's value or under a value that the engine has lent.
- **A server** is the game's server on another computer, a demo, or the game that
  runs here. The words `TEXT_GAME`, `TEXT_LINE`, `TEXT_SERVER` and `TEXT_BOTH` in
  `common.h` tell them apart. All four are "a server's" for a setting.
- **Named**: a server's line says the setting's name. **Derived**: the engine
  computes the value from another setting that a server wrote.

## Decision 1: the model in ten rules

1. **A line has one owner.** There are six, and no fewer will do (table 1). The
   flags beside the owner say what the line is for or why it runs, never whose it is.
2. **A setting has one value in force with one owner**, the player or a server, and
   under a server's value the player's own.
3. **A line writes for its owner, if it changes the value.** A write of the same
   value changes no owner. So a file that is read back takes nothing over.
4. **A choice with a key, a finger or a button is the player's**, whatever line runs
   at that moment, and also where the value stays the same. A key runs in no line
   (`Cbuf_BeginKey`). A page that a server's own line closes makes no such choice.
   A choice of a setting that is lent waits, as a typed value does, and is in force and
   saved as the player's once it is given back (FIX548).
5. **A value that comes from elsewhere has the owner of where it came from.** That
   holds for a value that is derived, copied, put back or read from a savegame. Of
   two sources, the one that may do less counts.
6. **Nobody's write changes no owner and loses nothing.** The engine and the
   renderer limit a number, refuse one or report one. No text chose that. The line
   that happens to run does not count, and the player's own value stays under it.
7. **What the engine needs for a while is lent.** The player's own value waits, is
   the one that is saved, and comes back.
8. **`config.cfg` holds the player's own values, and never a server's.** Under a
   derived value the player's own is written. A setting that a server named is left
   out, which the tests hold (see "Decided without asking").
9. **The end of a connection gives back `game` and what was lent, and nothing else.**
   The server's waiting text is dropped. A setting keeps its value and its owner.
10. **A value that waits for the next game has the owner of its writer** from the
    moment the setting takes it. Until then the owner in force stays.

The flags of a setting (saved, sent to a server) belong to the code that registers
it, and to a player's line that names one. A server's line may add one to a setting, and
takes none of these away. On a setting that only a server knows, its own last line counts.

## Table 1: the owners of a line

All in `src/common/cmdparser.c` unless another file is named.

| Who | Where the line gets its owner | Owner | A write of a setting in it |
|---|---|---|---|
| the player at the console, a key, `+set`, `+command` | `Cbuf_AddText` `:486`; a key `Cbuf_BeginKey` `:907`; the command line `:1273` | `CBUF_PLAYER` | the player's |
| a binding or an alias | the one who made it, with the line that uses it (`Cbuf_SourceWith` `:588`) | the stricter of the two | that one's |
| the player's config files | `Cbuf_AddConfigText` `:689` | `CBUF_PLAYER`, or `CBUF_HELD` where a server is why they run | the player's, both |
| a menu | none: it runs outside every line, or queues a line of the player's | none | rule 4 or 6, by the function |
| a server's text, a demo's | `Cbuf_AddServerText`, `src/client/cl_parse.c:1562` | `CBUF_SERVER` | a server's |
| a file or an alias of the player's that a server's line runs | `Cbuf_SourceWith` `:588` | `CBUF_LINE` with `CBUF_MADE` | a server's |
| a line with a server's value in it | `Cmd_ExecuteLine` `:2711` | `CBUF_BOTH` | a server's |
| the game that runs here, and a level's text through it | `Cbuf_AddGameText`, `src/client/cl_parse.c:1558` | `CBUF_GAME` | a server's |
| `rcon` in a game that this program hosts | `src/server/sv_conless.c:424` | `CBUF_GAME` | a server's |
| `rcon` on a dedicated server | `src/server/sv_conless.c:417` | `CBUF_PLAYER` | the administrator's |
| the engine, the renderer | none, or the line that happens to run | none | rule 6. The code keeps it for the renderer only |

Six are needed because each differs from its neighbour in an answer that a test
holds: `CBUF_HELD` keeps the player's secrets in
(`cmd_secret_config_files_because_of_a_server`), `CBUF_GAME` may start a level
(`sv_own_text_still_plays_and_saves`), `CBUF_LINE` is not sent
(`cmd_send_no_line_of_the_players_for_a_server`), `CBUF_BOTH` is what is left of two
(`cvar_two_values_have_one_mark`).

## Table 2: what each write does today

All in `src/common/cvar.c`. "Own" is the player's own value. "Sent" is the
userinfo, which always holds the value in force, also a lent one (`Cvar_BitInfo`
`:2278`, run: K8). "Run" names the row of the probe on [the card's page](../runbook/TASK379.md).

| Writer and function | In force | Own value under it | `config.cfg` | Rule | Run |
|---|---|---|---|---|---|
| the player's line, `Cvar_SetVar` `:1301` | new, the player's | is the value | the new value | 3 | C1 |
| the same with the value a server gave | unchanged, a server's | kept | no line | 3 | C4 |
| a menu, `Cvar_SetByPlayer` `:1632` | new, the player's, also if the same | is the value | the new value | 4 | C5 |
| a server's line, `Cvar_NoteWriter` `:1014` | new, a server's | kept (`replaced`) | no line | 3, 8 | C2 |
| a server's connect message, `Cvar_SetByServer` `:1661` | the same, for `game` | the player's name is in `userGivenGame` | no line | 5 | read |
| the game module, a text, `Cvar_SetByGame` `:1775` | new, the running game's | kept | no line | 5 | G4 |
| the game module, a number | new, the owner of the line, or unchanged | the new value counts as own over an own one | the number | 3, 6 | G3 |
| `rcon` in a hosted game | new, the running game's | kept | no line | 3 | G5 |
| a savegame, `Cvar_SavedTake` `:438` | new, `TEXT_BOTH` | kept | no line | 5 | H7 |
| `reset` in a server's line, `Cvar_ResetVar` `:2369` | the default, `TEXT_LINE` | kept | no line | 5 | G1 |
| the engine outside a line, `Cvar_Set` `:1438` | new, owner unchanged | **lost** under a server's | a server's: no line. The player's: the engine's value | 6, and fault 5 | C6, C7 |
| the engine inside a line, `Cvar_Set` | new, the owner of that line | kept or lost by chance | by chance | against 6: fault 3 | C8, C10 |
| the renderer, `Cvar_SetByRenderer` `:1458` | new, owner unchanged in every line | kept | as before the write | 6 | K1, K2 |
| derived, `Cvar_SetFrom` `:1702` | new, the source's owner | kept | the own value | 5, 8 | D1 |
| put back, `Cvar_PutBack` `:1609` | old, its old owner | **lost** | no line | 5, and fault 7 | E1, K7 |
| put back, `Cvar_SetBack` `:1686` | old, its old owner | kept | no line | 5 | E2 |
| lent, `Cvar_Borrow` `:1191`, `Cvar_GiveBack` `:1218` | the engine's, then the old one | kept with all marks | the own value | 7 | E3 to E7 |
| a value that waits, `Cvar_GetLatchedVars` `:1917` | the old one, then the new one | kept | no line until taken | 10, and fault 8 | H1 to H6 |

## Table 3: what comes back, and when

| Moment | What the code does | Rule |
|---|---|---|
| the connection ends, `CL_Disconnect` (`src/client/cl_network.c:453`, `:456`) | `config.cfg` is written, then `game` gets the player's name (`Cvar_RestoreGame` `cvar.c:1871`). A server's value of any other setting stays in force and stays a server's (run: C3) | 9 |
| a map change | nothing comes back. A setting that waits is taken when a game starts (`src/server/sv_init.c:492`) | 9, 10 |
| a change of `game` | `config.cfg` is written (`src/common/filesystem.c:2429`), then the config files of the new directory run as the player's lines. A server's value goes where a file has another one | 3 |
| a restart of the renderer | the three settings of the window that a failed renderer wrote go back (`src/client/vid/vid.c:1172`), and the video menu puts back what the renderer refused | 5, 6 |
| the next start | what `config.cfg` holds, else the default | 8 |

## Where the code follows no rule, or two places disagree

"Run" was run with the suite's own helpers, "read" was not. Line numbers are those of
d4154940d. Numbers 1 and 2 are the fault that the menus kept repeating. Mended since:
1 and 2, by the new menus ([TASK386](../runbook/TASK386.md) for the thresholds and
"invert", [TASK385](../runbook/TASK385.md) for the save of a preset); 3 and 4, by slice
2; 6 and the last part of 9 (`optimize_rank`), by slice 3; 8, 10 and the rest of 9, by
slice 4; 5 and 7, by slice 5; 12, by the change that is told below the table.

| | Where | What a player sees | |
|---|---|---|---|
| 1 | Pairs. `src/client/menu/menu.c:1998` and `:1999`: a step of one gyro threshold reads the other one's value in force | the own upper threshold 100 is saved as 190, a number that a server chose, or 200 as 25 | run M1, M2 |
| 2 | What an item does not show. `menu.c:2319` takes the default size of a speed where a server named it; `videomenu.c:2946` leaves the own value out of the save of a preset | "invert pitch" turns an own speed of 240 into 120. "Restore my settings" does not bring back a setting that a server had changed | run M3; read |
| 3 | The client's own limits write in the running line: `src/client/cl_screen.c:344`, `:349`, `src/client/sound/sdl.c:863`, `:867`. The renderer's do not since FIX508 | a view size of 110 is limited to 100 while a server's line draws, and is gone from `config.cfg`. The other way round, a server's 300 is saved as the player's 100 | run V1, V2; `sdl.c` read |
| 4 | There and back by hand: `src/client/sound/ogg.c:779`, `:785` set `ogg_shuffle` to 0 and back | after a restart of the sound that a server asks for, the own shuffle setting is not saved. After one of the player's, a server's is saved as theirs | run O1, O2 |
| 5 | A limit outside a line forgets the own value under a server's: `src/common/frame.c:887`, `:892`, `src/client/vid/glimp_sdl3.c:116`, `menu.c:7298`. In `glimp_sdl3.c` the neighbours at `:643` and `:1009` use the renderer's function and keep it | nothing at once. A later "invert" or "go back" finds the default in place of the own value | run C6, K2, K3, M4 |
| 6 | The fixed values of a multiplayer game go over the player's own for good: `src/client/cl_main.c:847` | footsteps that the player had turned off are on, and saved as on, after one visit to a multiplayer game. `g_swap_speed` and `g_machinegun_norecoil` the same. The game module registers the three as saved | run K5 |
| 7 | `Cvar_PutBack` keeps the owner and forgets the own value; `Cvar_SetBack` and `Cvar_GiveBack` keep both. Callers: `videomenu.c:510`, `:940`, `:967`, `:3082`, `vid.c:1172` | after a mode that did not work, the own value under a server's is gone | run E1, E2, K7 |
| 8 | A menu's write that has to wait stays the server's once it is taken (`cvar.c:1593`). A typed one becomes the player's | nothing today: no menu item writes a setting that waits and is saved | run H3, H6 |
| 9 | Menu items that write as the engine: `menu.c:4682` to `:4713`, `:5736` to `:5754`, `:6296`, and `videomenu.c:3278`, which borrows `optimize_rank` by hand | the choice counts as the server's that was there before. None of the first three is saved, unless a server's line adds the flag for it (`a`). If the game ends during a fit, the rank "resolution" is saved as the player's | run M5, M6; the last read |
| 10 | Flags. `Cvar_FullSet` (`cvar.c:1541`) puts the flags of a line in the place of those that the setting has, whoever wrote the line | a server can leave an own setting without its flag "saved". It is then missing in `config.cfg`, also after the player sets it again, until the engine registers it anew | run F1 to F3 |
| 11 | `config.cfg` under a server's value depends on the order: a setting that was derived first and named later is written, one that was only named is not | the same two lines of a server save a speed or lose it | run D1 to D4 |
| 12 | "The player's own number" has two answers. `Cvar_OwnNumber` says the default where a server named the setting, `Cvar_ServerReplaced` has the real one | the cause of 2 | run C2 |
| 13 | A setting that holds the engine's own state and is saved: `windowed_mouse`, `src/client/cl_main.c:865`, `:872` | an own 0 never holds | read |

Three things look like faults and are rules that a test or an earlier card holds:

- The same value typed at the console leaves a server's value the server's, and the
  same value chosen in a menu does not (rules 3 and 4,
  `cvar_player_same_value_keeps_server`).
- `inc`, `dec`, `toggle`, `sizeup` and `sizedown` start from the value in force, or from
  what comes back where the setting is lent, as a slider does (Decision 2, points 1 and
  2; `Cvar_AfterLoan`, [FIX549](../runbook/FIX549.md)). A server's number that is in force
  counts. The result is the player's (run: G2).
- A number that the renderer writes over a player's new one goes back to the server
  where it is the server's old number (FIX508). A limit that happens to be that very
  number is taken for a refusal.

The reviews of the new menus found two more, which were mended before the menus landed
(TASK385). "Presentation" read the four effects in force. Now it asks the player's own
switches where the answer decides what is written (`LightNote`, for "ray tracing...",
which took the place of that item). And `r_md5 2`
from a server, over a preset's 1, was not taken back as the player's. `GfxMeans` takes
any number that is on for the preset's. Both were rule 5 broken as in 1.

The later slices of the menus mended three more of the same class. A step of "sun
height" saved a server's "sun direction", the other half of the pair, and a switch of an
effect moved under a server's `r_presentation 1` saved all five
([TASK388](../runbook/TASK388.md)). And a server's line that came between a choice and
the end of the video page kept the choice out of `config.cfg`; leaving the page now
writes it again as the player's (`MineLeave`, [TASK389](../runbook/TASK389.md)).

The review of 2026-12-27 found two more, mended by [FIX541](../runbook/FIX541.md). A
saved set (`RTP_SaveRows` in `src/client/menu/rtpreset.c`), and so the set
`before-optimize`, left out a setting that a server had written, and the player's own
value with it: fault 2 again. It holds the own value now, and never the server's. And
Metal in the place of a renderer that is gone or does not start was written with
`Cvar_Set` (`src/client/vid/vid.c`), as was the renderer before a failed one
(`src/client/menu/videomenu.c`): fault 5 again. Nobody chose those names, so
`Cvar_SetByNobody` writes them, and the own `vid_renderer` stays under a server's.
Side B of `rt_ab` was looked at and stays: where no set says otherwise, a setting that a
server wrote has its default there (`RTPreset_RowValue`).

The last place of 2 is mended (TASK379). The slider of the gamepad's look speed sets the
pitch speed too (`IN_WriteJoyPreset` in `src/client/input/sdl3.c`). It took the default's
sign where a server had named the pitch speed, and an own "invert look" was lost. It
takes the player's own sign now, from `Cvar_PlayersNumber`. `Cvar_OwnNumber` is gone, and
12 with it: the own number has one answer.

Three more writes took the wrong owner, and are mended with it:

- **A line in the frame of a step.** A server's line that wrote a setting between the
  player's step on a video row and the next picture was taken for a refusal by the
  renderer, and so was the player's own line. The value from before the step came back as
  the player's. `NowLines` in `src/client/menu/videomenu.c` asks before the picture is
  drawn, when only a line can have written. A server's value stays, over the step, and
  leaving the page brings the step back. Where a line of that frame draws, the renderer may
  really refuse the step in it. What lies under a server's value tells the two apart: the
  step itself, or what the renderer made of it, or nothing, which only a refusal leaves
  there (`NowOther`). For that, a menu's item now empties what a server's value had
  replaced also where the player's own line had gone over that value first. The tests hold
  a line of each kind in the frame of the step, and a refusal in a line that draws, with
  and without a server's line after it. They do not hold every order. The player's own line
  and a line that draws, both in that frame, cannot be told from a refusal in the drawing,
  and the value from before the step may come back over what they typed. A step that a
  server's line covers is not tried by the renderer until the page is left. If it is
  refused then, no page puts the old value back. Other orders of several lines, a refusal
  and a step in one frame can remain. In these the player's older number is lost. In none
  that was run was a server's number, or the renderer's for a step, then saved as the
  player's. No player can meet a refusal today: as the code reads, Metal takes every value
  that the video pages offer (an anisotropy up to 16, and only the scalers that the GPU
  reports).
- **`reset` of a lent setting.** The default waits until the engine gives the setting
  back. Where a server's line had created the setting, that default is the server's
  (rule 5), and it waited as the player's. `Cvar_ResetVar` gives it its owner there too.
- **A set saved while its settings are lent**, during "measure speed", held the
  measurement's values as the player's. `Cvar_OwnString` is the one answer for a file that
  the player saves: the value that waits, or the one in force, or the own one under a
  server's. The save of a graphics preset (`GfxSave`) asks it too since
  [FIX544](../runbook/FIX544.md), and a preset chosen meanwhile waits like a typed value.
- **A row moved while its setting is lent** was lost: the key wrote over the lent value,
  and the end of the measurement brought the old one back. A choice had two functions, and
  each page had to know which. Now `Cvar_SetByPlayer` and its forms let it wait
  themselves, and the video pages show what waits ([FIX548](../runbook/FIX548.md)).

The check of slice 6 found one more, mended with it: `joy_autobind`, the mark that the
controller's buttons were filled once (`Key_PadDefaultsFill` in `src/client/keybind.c`).
The fill read the value in force and wrote the 0 with `Cvar_Set`: faults 2 and 5 again. A
server's 1 filled a button that the player had emptied, and the own 0 was not saved. The
fill is the player's own matter, so it asks `Cvar_PlayersNumber`, and the 0 is written with
`Cvar_SetByPlayer`, also where only a server's value has to go from over an own 0.

## Decision 2: what a menu does

1. **It shows the value in force.** That is what the player sees in the game. Of a
   setting that is lent it shows what comes back (`Cvar_AfterLoan`), so a row stays where
   the player moved it, and its next step starts there. A slider, the video pages and
   "handedness" do so.
2. **A step starts from what the item shows.** A slider that shows a server's 5 goes
   to 6, and the 6 is the player's: they saw it.
3. **What the item does not show comes from the player's own value**: the sign of a
   speed, its size behind "invert", the other setting of a pair, the rest of a group,
   the save of a preset. It never comes from the value in force.
4. **It writes with one function, `Cvar_SetByPlayer`** or its form for a number, and
   it reads the own value with one function. `Cvar_PlayersNumber` is that one: it gives
   the value under a server's, named or derived, else the default. It came with the new
   menus and is the only one now. The save of a preset and
   that of a set need the text, and ask `Cvar_OwnString`, which also knows a lent
   setting.
5. **A pair is decided from the two own values.** The one that moved has its new
   number. The other is written only if the two own values break the rule between
   them. If a server's number is in the way, it stays in force and is not saved. A
   group, such as a preset or a presentation, asks "are they all on" of the own
   values where the answer decides what is written, and of the values in force where
   it only decides what a row says.
6. **A text field** stays with `M_FieldFromCvar` and `M_FieldToCvar`, which carry the
   owner. A page that borrows a setting uses `Cvar_Borrow`.

## Decision 3: what a new kind of writer does

It answers one question first: who chose this value?

| Who chose it | What it calls |
|---|---|
| the text of the line that runs | `Cvar_Set` |
| the player, by a key, a finger or a menu | `Cvar_SetByPlayer`, or `Cvar_ForceSetByPlayer` where a setting that waits for the next game has to take it at once |
| nobody: a limit, a report, a state | `Cvar_SetByNobody` (slice 2) |
| the renderer, which limits, reports and also refuses | `Cvar_SetByRenderer`: the same, and a refused value of the player's gives way to the server's that was there |
| another setting | `Cvar_SetFrom`, with `Cvar_StricterOf` for two sources |
| someone earlier, and it is put back | `Cvar_PutBackWhole`, with the own value that `Cvar_OwnUnder` read beside value and owner (slice 5). For a text field `Cvar_SetBack` |
| the engine, for a while | `Cvar_Borrow` and `Cvar_GiveBack` |
| someone earlier, where the engine may have lent the setting | `Cvar_PutBackAfterLoan`, with what `Cvar_AfterLoan` read (FIX544). The player's choice needs no other function there (FIX548) |
| a message, a savegame, the game module | a write that names its `TEXT_*`, as `Cvar_SetByServer` and `Cvar_SetByGame` do |

A new source of text gets its owner in one place, where its bytes enter the buffer. If
none of the six fits, that is a change of this record. A setting that a server must
never write goes into `cvar_playeronly`.

## Decision 4: one more fact about a line

**Yes, a developer can add one, by a wider mark.** Before slice 7 a byte of text had a mark
of eight bits, and all were used. Two facts shared bits: `CBUF_SLOT` was two other
flags together, and `CBUF_MADE` meant something else beside `CBUF_LOAD`. The mark
has 16 bits now. The owner keeps three, five flags were there, those two have a bit of
their own (the second is `CBUF_LOAD_LINE`), and six are free.

The cost is about 64 KB for the two arrays of marks. The mark crosses no module API:
`cbufline_t` is in `common.h`, which the renderer interface includes, but it is in no
structure of `ref.h` or `game.h`. Nothing of it is saved or sent. The rule for a new
fact: it is a flag, it says which owners it stands with, and it is never asked in
order to find out whose a line is.

## The way there

Each slice is a change of its own with at most 300 lines, tests included. In none do
`cvar_t`, the module APIs, the protocol, the savegames or an existing test of ownership
change, but for the two tests named below. The first had to wait for the new menus, so
2, 3 and 5 came before it. Those three did not keep to that size: they landed together
with this record and the repair of two crashes of the music, as one change. Nor did the
change of the four writes that is told under "Where the code follows no rule": it has
several small repairs, each with its test, and the experiment of decision 5. The tests
are more than half of its lines, and each repair alone would have needed this record
changed again. Slice 6 is longer too: about a quarter of it is the table.

That change is also the exception for the tests. Two of them asked for something else
before it, `joy_the_players_sensitivity_is_saved` and
`joy_a_servers_number_does_not_skip_the_question` (`tests/unit/test_menu_saved.c`). They
wanted the slider of the look speed to drop an own "invert look" where a server had
named the pitch speed. That was the last place of fault 2: rule 8 and point 3 of
decision 2 say the opposite. Now they ask for the player's own sign. That a server's
sign is never taken they still ask.

| | What | Files | The test that is red first |
|---|---|---|---|
| 1, built | The twin walk. A menu item is stepped twice with the same own values, once with a server's value in the other settings of the menus. What `config.cfg` holds of the player's must be the same | `tests/unit/test_menu_saved.c` | `menu_every_item_twice_beside_a_servers_values`, red on both gyro thresholds if `Cvar_PlayersNumber` gives the value in force |
| 2, built | One write in nobody's name for the renderer and the client. The limits use it, and `ogg_shuffle` is not written (3, 4) | `cvar.c`, `cl_screen.c`, `sdl.c`, `ogg.c` | each limit in no line, in the player's and in a server's: V1, V2, O1, O2, K3 of the card's page (`tests/unit/test_engine_writes.c`) |
| 3, built | The saved ones among the fixed values of a multiplayer game are lent, and `optimize_rank` is not written (6, 9) | `cl_main.c`, `cl_network.c`, `optimize.c`, `videomenu.c` | K5: the own 0 is in `config.cfg` during the game, and in force after it (`tests/unit/test_engine_writes.c`) |
| 4, built | A server's line takes no flag away, and a menu's write that waits is the player's once taken. The menu items of fault 9 write as the player (8, 9, 10) | `cvar.c`, `menu.c` | F1, F2, H6, M5, M6 (`tests/unit/test_cvar_source.c`, `test_menu_saved.c`) |
| 5, built | A value is put back with its whole state: value, owner, own value. The callers of `Cvar_PutBack` use it, and the last limits write in nobody's name (5, 7) | `cvar.c`, `videomenu.c`, `vid.c`, `frame.c`, `glimp_sdl3.c`, `menu.c` | E1, K3, K7, M4 (`tests/unit/test_gfx_saved.c`, `test_vid_start.c`, `test_engine_writes.c`) |
| 6, built | The check of the next section | `tests/check-setting-owners.sh`, `tests/baselines/setting-owners.txt` | one wrong write of each writer |
| 7, built | The mark of 16 bits (Decision 4) | `cmdparser.c`, `common.h` | a static assertion that a free bit is there, and `cbuf_src_a_mark_keeps_its_high_bits` (`tests/unit/test_cbuf_source.c`) |
| 8, 9 | One entry for each setting in place of five lists: the server's marks, the lost marks, the loaded names, the server's defaults, the borrowed ones. First the three lists of marks, then the other two. `cvar_saved` stays, since it holds names that are no settings yet | `cvar.c` | none is red: the existing tests stay green. The check of slice 6 does not read `cvar.c` |
| 10 | One write that takes the owner as an argument. The old functions become one line each, and go where neither the engine nor a test calls them | `cvar.c`, `common.h`, the callers | the check of slice 6, with fewer names allowed |

Slice 10 may need a second change for the callers. `Cvar_Set`, `Cvar_ForceSet` and
`Cvar_FullSet` keep their names, because the code from upstream calls them. The tests
of ownership call most of the others, and pass unchanged, so those stay as one line.

### What the slices taught

**Slice 1, built.** The walk found one fault more, in the pair of the resolution and the
fullscreen mode. While a server has `vid_fullscreen` at 2, "apply" writes -2, the size of
the desktop, as the player's `r_mode`, and not the resolution that they chose
(`ApplyChanges` in `src/client/menu/videomenu.c`): fault 1 again. [FIX547](../runbook/FIX547.md)
mended it. The two are decided from the player's own fullscreen mode. The walk also shows where points 2 and 3 of decision 2 meet: a server's `r_presentation 1`
turns "water reflections" on, so a step of that row turns an own 0 into 0, not into 1.

**Slice 2, built.** `Cvar_SetByNobody` is the first half of what `Cvar_SetByRenderer`
did, under a name of its own, and the renderer's function calls it. The renderer's
could not serve for a limit. It takes a number that equals the server's old one for a
refusal, and gives the setting back to the server. A player's 110 over a server's view
size of 100 was then not saved. `ogg_shuffle` needs no write at all: `OGG_PlayTrack`
does not read it for a track that has to start at once. The same function looked for the
old place in the music also where no track had opened, and crashed. That is mended too
(`tests/unit/test_ogg.c`). The speed of the console,
`scr_conspeed`, is limited in the same way and is in the same table of the test. Fault
13 is no limit, and stays.

**Slice 3, built.** The three are lent from the first frame of a multiplayer game,
also where the player's own value is the fixed one. So a line in the game waits, and a
server's line does not reach the own value. They come back in `CL_Disconnect`, in the
first frame of a game for one, and where the client gives up an address. The client now
registers them as saved, as the game module does. On another computer's server no game
module is loaded here, and `config.cfg` left them out. `optimize_rank` is not lent, for
the engine does not write it any more. The run of "fit 3D resolution" takes the word
`resolution` itself (`Optimize_FitFromMenu`). A lent rank would have waited for a run
that may never start. The line that set the old rank again after the run is gone.

**Slice 4, built.** The flags are joined in `set` itself, not in `Cvar_FullSet`: the engine
calls that one too, inside a server's line, and means every flag that it names. A setting
that a server created remembers which flags only a server gave it. Those the server may
change, as before, also later. A flag that the engine registers or the player's line names
is no longer one of them. The player's own line still puts its flag in the place of the others, so `set x 1 u`
takes "saved" away until the next start. For what waits, the mark that a typed value has
serves a menu's as well. The skill is forced, for a running game would make it wait.
`dmflags` is one number with many items. A press on its page writes the bits that the
items show, a server's among them, for the player saw those (Decision 2, points 2 and 3).
The bits that no item shows come from the player's own number.

**Slice 5, built.** The limits of fault 5 use the write of slice 2. For fault 7 a caller
keeps one thing more beside the value and its owner: `cvar_own_t`, the player's own
value and whether `config.cfg` has it. It is not one structure with all three, because
the pages read value and owner in many places, and those lines are being changed by
other cards. Only the callers of `Cvar_PutBack` needed it. `Cvar_SetBack` keeps the own
value already: what a field gives back goes over the player's newest one. "Apply" takes
the newest own value too, where the player and then a server wrote the mode after the
renderer had started. An item that the renderer refuses brings back the own value that
was there when the page opened or the renderer started. An own value of 64 bytes or more
is not kept there. The video page writes the player's choices again as it is left
(`MineLeave`). A choice that was refused, with a server's value back in its place, is none
of them (`MineForget`), or the own value under it would end the server's.

**Slice 7, built.** The mark is a type of its own, `cbufmark_t`, and in `cmdparser.c`
the compiler refuses a value of it put into a `byte` (`-Wimplicit-int-conversion`, an error
there). It does not see a length in bytes where a count of marks is meant, so the marks are set and
moved by two small functions. A test puts each of the six free bits on every line of one
scenario: added, put in front, deferred, left by a wait, run, and queued by a line. A new flag
does not reach the body of an alias or a file by itself: `Cbuf_SourceWith` names what it hands on.

## The check

`tests/check-player-only-commands.sh` has a start of it (its rule 8): a write whose
value is no constant needs a sentence that says whose it is. It does not read the
forms for a number, so the write of the gyro page was never listed. And it cannot use
the sentence.

- **What it reads.** The text of `src/`, but for `cvar.c` and the game module, and each
  mention there of a function that writes a setting, the forms for a number included.
  A write into `cvar_t` itself counts too. A table holds a row for each function that
  writes: one word for the writer, file, function, the name it writes with, count and
  reason. The words are `line`, `player`, `nobody`, `derived`, `back`, `lent`, `server`
  (a savegame's too) and `module`.
- **What it refuses.** A write without a row, and a wrong count. A name that does not go
  with the word. A word that the directory may not have: a file of the menu has no
  `line`, and the renderer and `glimp_sdl3.c` only `nobody`. A function with the word
  `player` that also reads a value in force, unless its row says `player-reads` and why
  no server's number gets in, or that the item shows it. A `line` that reads one, which
  may be lent, needs `line-reads` and a reason too, but for what `Cvar_AfterLoan` gives
  (FIX549).
- **What does not follow the record yet** has a row whose reason starts with `known:`.
  There are 27. Most are the engine's own state, such as `paused` or the kind of game, written with `Cvar_Set`,
  `Cvar_FullSet` or into `cvar_t`. Such a row goes when the write is mended: the check
  refuses a `known:` that is none.
- **Who saves** (FIX548). A function that writes a file or a setting that keeps others
  (`..._saved`), and reads a value in force, has a row `saves` with the number of its reads
  and the reason. The player's own value for a file comes from `Cvar_OwnString`. The two old
  faults, in `GfxSave` and in `RTP_SaveRows`, are red when they are put back.
- **Why it reads no object code.** The first plan had the undefined names of each object
  compared (`nm -u`), to find a call through a macro or a pointer. That needs a build.
  A mention counts as a call does, so the place where the macro or the pointer gets the
  name needs a row.
- **How it is shown red.** One wrong write for each writer, in a scratch copy:

| Writer | The wrong write |
|---|---|
| `player` | a gyro item writes with `Cvar_SetValue`; and one reads the other threshold in force |
| `server` | the connect message sets `game` with `Cvar_Set` |
| `module` | `PF_CvarSet` calls `Cvar_Set` |
| `nobody` | `SCR_CalcVrect` calls `Cvar_Set`; the renderer gets `Cvar_Set` as its function |
| `derived` | a speed of `joy_sensitivity` is written with `Cvar_SetValueByPlayer` |
| `back` | `M_FieldToCvar` calls `Cvar_Set` |
| `lent` | the optimizer sets `timedemo` with `Cvar_Set`, beside two of its own: the count is wrong |
| `line` | a new command calls `Cvar_SetByPlayer` |

**Where it cannot see a wrong write.** The header of the check lists the forms of a write
into `cvar_t` that it does not know. And it does not follow a value. If a menu reads the
value in force into a variable or an item in one function and writes it in another,
the check is green. So it is if the word in a row is false, or if a right function
gets a wrong number. No check of the text finds those. The twin walk of slice 1 does
for the menus, because it compares what is saved. For the limits, the table of slice 2
does, which runs each one in every kind of line.

## Decided without asking

Each is the answer that can be taken back, and the owner of the repository may change it.

1. **A setting that a server named stays out of `config.cfg`**, although the engine
   now knows the player's own value. A player who does not touch the setting again has
   the default at the next start. A test holds that
   (`cvar_fix168_file_omits_marked_until_player_writes`), and the card asks that it
   passes unchanged. The better rule would be to write the
   own value in every case, which would also end fault 11. It is a change of what a
   player finds after a start, so it waits for a word.
2. **A server's value stays in force after the connection ends.** To give each own
   value back would be the same kind of change, and would go with the first.
3. **A step starts from the value that is shown**, not from the own one. A slider that
   jumps to a number that nobody saw is worse.
4. **The fixed values of a multiplayer game are lent**, but only those that are saved.
   `paused` and `timedemo` are the engine's state, and giving them back could stop a
   game.

5. **The settings of the removed OpenGL 3.2 renderer are not taken over from a game
   directory that a running game enters** (AR-3 of
   [the review of 2026-12-27](../reviews/2026-12-27-window-f65d04b4.md)). The experiment
   shows the loss: [the card's page](../runbook/TASK379.md) has it. The limit stays, and
   the manual names it at `vid_gl3_taken`. To mend it, the mark and the old settings of
   the directory that is left have to be put away before the files of the new one load,
   also where a server chose the directory and where an error stops a file. That is a
   change of what a directory's settings are, and not a small one, for six settings of a
   renderer that is gone.

## Alternatives

- **Write rules and change no code.** It costs nothing and risks nothing at once. But
  the rules stood in comments already, and four new faults were written beside them.
- **Two fields in `cvar_t`, the owner and the own value.** That is the plain way, with
  no list to search. But the structure is shared with the game module and the
  renderers. A mod that was built before would read the wrong places.
- **Settings of a server in a layer of their own**, laid over the player's and thrown
  away when the connection ends. It would make rules 8 and 9 simple and most marks
  needless. It changes what a player finds after a game, breaks tests that must pass
  unchanged, and mods write through the same functions. The entry of slices 8 and 9
  holds both values, so this way stays open.
- **Refuse every write of a server to a saved setting.** Nothing would have to be
  remembered. But servers and mods set settings this way by design, and no
  breaking change is allowed.
- **A second array for new facts about a line**, in place of a wider mark. The old one
  would stay as it is. But each move of text would have to move three arrays in step,
  and one that is forgotten gives a line to the wrong owner.

## Costs and risks

- Ten changes in the most sensitive file of the engine. Each is small, but
  together they need ten reviews, and a mistake can save a server's value or give its
  text more rights. The order puts the test before each change.
- The table of the check needs a row for each new write. That is the point of it, and
  a cost for every new menu item.
- Slices 8 and 9 have no red test. They rest on the existing ones, of which there are
  238 in the seven files that the card's page names.
- The twin walk leaves an item's own settings the player's. A new item that takes a
  server's value for the hidden part of its own setting, a sign say, is still found by a
  reviewer or a test of its own.

## How to go back

Each slice can be reverted alone, but for 9 on 8 and 10 on 6, and for 2, 3 and 5, which
are one commit with the record. The record itself
changes no behaviour.
