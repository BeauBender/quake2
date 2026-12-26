# TASK384: the settings menus in their new order, slices 1 and 2

The plan is [`docs/menus/STRUCTURE.md`](../menus/STRUCTURE.md), in nine slices, step 5 of [TASK382](TASK382.md). One
section here for each of the first two; slice 3 is [TASK386](TASK386.md), slice 4 is
[TASK385](TASK385.md). The numbers of "before" are of the menus that still had the item "renderer",
which went with the software renderer.

## Slice 1: titles, widths, heights, and what a platform lacks

### The platform and its items

`VidRules_Platform()` says which platform the menus are drawn for: a Mac, an iPhone or iPad, an Apple TV or a Vision Pro.
`platform_items[]` in `src/client/menu/vidrules.c` says what each of them has; the pages ask `VidRules_Has()` as they are
built and add nothing for a "no". The rows under it move up, so there is no gap. No page has an `#if` on the platform any
more. A test sets the platform with `VidRules_SetPlatform()`; nothing else calls it.

| item | Mac | iPhone, iPad | Apple TV | Vision Pro |
|---|---|---|---|---|
| quit | yes | - | - | - |
| video mode, fullscreen, vertical sync, apply | yes | - | - | - |
| touch controls, touch size, left-handed | - | yes | - | - |
| address book | yes | yes | - | yes |
| Fine textures: MetalFX spatial, VideoToolbox ML | yes | - | - | - |
| HDR, HDR peak (Render options, Tuning; the Optimizer's HDR rank) | yes | yes | - | - |
| the temporal scaler, the denoised one and MetalFX's denoiser; the Optimizer's denoising rank | yes | yes | yes | - |

What a platform has and this device cannot do is there, greyed, with the reason as its help line; so are Metal's items
under a renderer library of the player's own, the one case in which a reason still names the Metal renderer. The row
"display" is gone everywhere: it was there on an iPhone alone, greyed, with one entry.

The black bar at the bottom of a page with no help line is in the same table: not on an iPhone or iPad (FIX421), as before.

### Where the plan and the code differed

- The plan has the optimizer's ranks on every platform. An Apple TV and a Vision Pro have no HDR in the game, which reads no
  headroom there, and a Vision Pro has no MetalFX denoiser: a rank for them decides nothing there, so it is not there. The numbers of the ranks are kept, so one can be
  missing in the row.
- The plan greys the mode, fullscreen and vertical sync nowhere but says that an iPhone lacks them; the code
  greyed them there. They are gone, and "apply", for which only they wait, with them. "apply" did one thing more: it took
  back a value of the preset in force that a server had written again (FIX444). Where it is not there, leaving the Video
  page does that (`LeavePage`), never inside a server's line, and with no restart: the player moved nothing, and a server
  would choose when the renderer starts again.
- A Vision Pro has the spatial scaler alone, so its denoiser is "off" or "bilateral". The renderer runs both, and the row
  can be used there; on the other platforms a GPU without the denoised scaler still greys it, until slice 5.
- The address book needs typing. An Apple TV's page is not there, and Join server starts on "refresh server list": without
  the address book its first item is a heading, on which the cursor stood.

### Widths and heights

A name has 18 letters at the most, a value 19, a help line 40, and a page 220 units (the key bindings 228). Every page has a
title: Options and Video keep their picture, the pages under them have a line of text.

`Menu_LayoutColumns` puts names and values around the middle and `Menu_LayoutLeft` gives a page with short names room for
long values; both keep the letters in the window of 320x240. Options was 230 units tall, and its last row stood under the
help line: its gaps are 5 units smaller.

### The test

`tests/menu/menuwalk.h`, a part of `menukey_test` (`tests/check-video-menu.sh`), opens every door from the main menu on,
and every page that a command opens, as each platform, once on a device that can do it all and once on one that can do
nothing of it. On each page, at 320x240, 640x480, 1280x720, 2250x1146 (an iPhone) and 1137x1923 (taller than wide):

- a title; the cursor on a row that can be chosen; no two rows in one place, and no gap of more than one row;
- no grey row without its reason, but for the actions on the pages of keys and buttons, which are all dark and have the
  line of their page; the walk takes a reason away once, and has to see it;
- names, values and help lines within their lengths, for each value of each list, and every letter inside the window;
- the same, at 320x240, of what the page says after an item was pressed: "ENDS the game: select again to start", "yes, reset
  them", a key that is waited for, "lose custom?" and the question before a saved game is deleted;
- no list that shows a value past its end;
- nothing written by opening and closing it, and no door to an empty page;
- and over all pages, that the items and values that differ between platforms are those of its table `differs[]`, no more
  and no fewer.

A page is left out only if it shows the same, letter for letter, as one that was walked: the list of each key layout is a
page of its own. Two pages may fill the window, that list and "Optimizer result", which is opened with the longest list of
changes. "apply" of a key layout is not pressed: it would write its bindings.

It sees two states of each page, and for a Vision Pro a third: a configuration from another device, whose scaler and
denoiser its lists do not have. `check-video-menu.sh` also reads every help line that is written out in the source; one
that a format or a "?" makes is seen only if a page shows it. Why a download of VideoToolbox's model failed is macOS's own
text, of any length: the help line says that it failed, and the console says why.

Run against the menus as they were (24859d1f2; the walk, with a header that stands for the platform function), it printed
807 faults on 232 pages. Of different ones:

| fault | before | now |
|---|---|---|
| a page with no title | 15 | 0 |
| a page too tall | 1 (Options) | 0 |
| a name longer than 18 letters | 18 | 0 |
| a value longer than 19 letters | 3 | 0 |
| a help line longer than 40 letters, on a page | 2 | 0 |
| a help line longer than 40 letters, in the source | 29 | 0 |
| an item with a letter outside the window | 71 | 0 |
| a page that writes a cvar as it opens | 1 (Deathmatch flags: `dmflags`, with the value that it has) | 0 |
| an item or value on a platform that lacks it, or one missing | 75 | 0 |

On an Apple TV without the address book the cursor's fault above came up while this slice was built; the old menus had the
book there.

### What a later slice does

Not in this slice, though a rule of the plan names it: three dots on every door; frame generation, colour light, "reset
to default" and "fit to this Mac", which an iPhone shows with this name too (slice 7); Retro among the presentations (slice 5); a page greyed because no keyboard, mouse, gamepad or gyro is
there (slices 2 and 3); one row for one cvar (slice 5); what a preset sets (slice 4).

Not held by the rule of 18 letters: an action that stands to the right of the middle, with no value beside it. Not held by
19: a value made of the player's own words, such as two keys bound to one action, a map, a mod, a model.

"upscale textures" of Preset actions is "fine textures..." now, the plan's name for it: with three dots the old one had 19
letters. The page behind it, which had that title, is "Textures and models" since [TASK387](TASK387.md); the pages of a run
have it still.

"color light" keeps its row in the later slices: the plan left it out because OpenGL 3.2 alone read it, and Metal reads it now.

### After the reviews

The reviews of this slice found these; the walk or a unit test holds each now.

| fault | held by |
|---|---|
| without "apply" a server's rewrite of a preset's value stayed the server's, and was not saved | `gfx_reclaim_without_apply` |
| the warning of the optimizer's "run" had 75 letters; a phone showed "more play, as long as a trial: select r" | the walk, which presses each item |
| the walk passed a list that shows a value past its end | the walk's third state of a Vision Pro |
| the walk's Vision Pro had scalers that no real one has, so it did not see the denoiser's row, which was dead there | the walk, with what a real one reports at the most |
| the pages behind the key layouts, and "Optimizer result", were never opened; the cursor of the latter stood outside a window of 320 units | the walk |
| "A/B" showed three letters of a preset's name; it shows ten | `test_tuning_screen` |
| `check-video-menu` passed when a file that it searches could not be read | its own first lines |

Eleven texts say more plainly why a row is grey or what it does. "my own settings" is "restore settings" in Preset
actions (since [TASK385](TASK385.md) "go back to"), and the page behind "render options..." has that name too.

### Not shown

- Pictures of the pages. The stored frames of the pins hold no menu; nothing was recorded.
- A real iPhone, iPad, Apple TV or Vision Pro. The test runs on a Mac and sets the platform; `tests/check-ios.sh` compiles
  the code for iOS, and `tests/check-tvos.sh` holds that a build for each of the four has its own platform.
- Closing Player setup with a skin that is not among the installed ones writes `skin` with one that is, as it always has.

## Slice 2: the row that switches and opens; Options, Mouse and keys, Touch controls

### The row

`open` in `menucommon_s` (`src/client/menu/header/qmenu.h`) makes a slider or a list a row with a page behind it; its name
ends in three dots. `Menu_OpenRow` in `qmenu.c` is the one place that opens it, for every such row of the later slices too.

| with | changes the value | opens the page |
|---|---|---|
| keys | Left, Right | Enter |
| gamepad, touch pad | d-pad left, right | A, OK |
| finger; a pinch on a Vision Pro | on the value | left of the value |
| a mouse on a Mac or an iPad | the keyboard's Left, Right | a button, wherever the pointer is: it is Enter on the row that the cursor is on |

Only a Vision Pro tells the menu where a press was (`IN_MenuPointer`, `src/client/input/sdl3.c`); on a Mac a click never had a
place, and no slice of the plan gives it one.

`QMF_GRAYED` greys the value alone; `QMF_SHUT` shuts the page. The name of an open door is light, as an action's is; a shut
one is dark, as the name of any other slider or list. So "mouse speed..." on a phone without a mouse shows a grey value
beside a light name. Rows with no page behind them do what they did.

### The pages

Options has 10 rows on a Mac and 11 on an iPhone or iPad, from 17: the sound, what the player holds, the crosshair, what is
rare. Mouse and keys, behind "mouse speed...", took "always run", "invert look", "free look" and "lookstrafe" and the key
layouts, whose page of their own is gone. Touch controls, behind "touch controls...", took the size and the side.

- "key bindings..." is grey only with neither a keyboard nor a mouse: its page binds the buttons of both. On an Apple TV it
  is never grey: the remote sends keys, and SDL lists no keyboard for it.
- "music" is `ogg_enable` and `ogg_shuffle` in one list: "off", the player's own order, and the other three after it
  (`MusicList`). So one step turns the music off and one step turns it on in the same order. Steps through the other orders
  on the way to "off" do not count: "off" writes the order that the player had when the cursor came to the row. It is the
  player's own number, never a server's (`Cvar_PlayersNumber`).
- "gamepad..." has the look speed (`joy_sensitivity`), which has left the Gamepad page. Where the player set the speeds one by
  one it says "custom", also while a server's `joy_sensitivity` is in force for the session: what a step would write over is
  the player's own five.
- "fine textures..." is reached from the video menu's "preset actions..." alone until slice 7 puts it on Video. Under a
  renderer library of the player's own that page was grey, and with it this door, although `scale2x` needs no Metal; since
  [TASK387](TASK387.md) the page opens there too.
- A page has the name of its door: "Key bindings" was "Customize controls", "Chat and wave keys" was "Multiplayer
  controls", "Fine textures" was "Upscale textures". Those behind the Gamepad page are slice 3's.
- `IN_Devices()` (`src/client/input/sdl3.c`) says what is connected. Both pages ask it at every drawing, so a row greys and
  comes back while the page is open; no row goes, so the cursor stays.
- On a Mac SDL always reports a keyboard and a mouse (`third_party/SDL3/src/video/cocoa/SDL_cocoavideo.m`, "Assume we have a
  mouse and keyboard"), so there only the gamepad's row goes grey.

"reset to defaults" asks first: the row turns to "yes, reset them", and another row or leaving the page takes the question
back. So does the step from "custom" to a speed of the slider, which writes over five values that the player set. The reset
runs `default.cfg` and `yq2.cfg`, whose `unbindall` takes the gamepad's buttons too, and the touch controls press those. The
line behind the two, `bind_gamepad`, gives each button that they leave without a command that of a new game; a button that
one of them binds keeps the file's. It is a line of the command buffer because a `wait`, the player's, a file's or a server's,
can hold the files back until long after the press, and what the menu itself did then would be taken by their `unbindall`. No
other line, cvar or mark of the buffer says that a file has run: the end mark of a `config.cfg` (`CBUF_CONFIG_END`) speaks for
that file alone, and all bits of a mark are taken. So it is a new command, and the player's alone: a server or a level that
sends it, or has an alias or a key with it run, is refused. While the lines wait, the buttons already have the commands of
"gamepad's own", which stay where the files have no `unbindall`. One thing differs from a new game on a Mac: there a gamepad
gets no command at all once a file binds one of its buttons to something else (`joy_autobind`), and the reset still fills the
others, as a new game does on an iPhone.
All of it is done or nothing. At the press the menu asks whether the command buffer has room for the lines and for the longer
of the two files, which goes in front of what waits there; a server can fill it. Without the room nothing is reset, the
gamepad neither, and the line of the row says "nothing was reset: try again in a moment". One case is left: a server that fills
the buffer after the press, while a `wait` holds the files back, has the files refused, and then the gamepad alone is reset.
On a Mac with a `yq2.cfg` in place the question is "again: controls, crosshair, full screen": the file that comes with the
game (`stuff/yq2.cfg`) sets `vid_fullscreen 0`, and the setting is saved.

Three dots end the name of each door on every page, and of nothing else; the walk of `tests/menu/menuwalk.h` holds it. A page
that asks, shows progress or shows a result is not behind a door: what leads there does something.

### Where the plan and the code differed

- The plan greys "gamepad..." on an iPhone with nothing connected, by `show_gamepad`. That flag is set there: the touch
  sticks are a virtual gamepad, and `joy_sensitivity`, the stick layout, "invert pitch" and the buttons are theirs. Greyed,
  nobody could set the look speed of the touch controls. It is grey where the touch controls are off and no gamepad is there,
  and its help line says "look speed by touch; tap name: buttons" where only they are.
- The table says that the pages of the game, the servers and the player stay as they are; rule 3 asks for the dots on every
  page. The rule won, and "connect to..." over the list of servers, which opens nothing, lost its dots.
- Slice 3 names three doors of the Gamepad page "buttons...", "stick tuning..." and "gyro...". They have these names now.

### Faults repaired

| fault | seen by |
|---|---|
| after "reset defaults" the page said "default" for the order of the music while the cvar said another | `test_music_row` |
| "OGG music" said "enabled" for `ogg_enable 2`, at which nothing plays | `test_music_row` |
| a `joy_sensitivity` that a line had just written was taken back by the menu when it asked before the sticks had its speeds | `joy_page_leaves_the_players_sensitivity` |
| the walk took the list of a key layout for the page before it, which had the same title and as many rows, and never looked at it | the walk, by its new title |

### After the reviews

| fault | seen by |
|---|---|
| "key bindings..." was shut for a player with a mouse and no keyboard, on an iPad say | `test_keys_row_needs_one_of_two` |
| the way to "off" by Left wrote each order that it passed, so the music came back as "default" | `test_music_row`, `music_off_saves_the_players_order` |
| while a server's `joy_sensitivity` was in force the row was the slider, and one step wrote over the player's own five speeds with no question | `joy_a_servers_number_does_not_skip_the_question` |
| a finger that went down on "custom" counted on the slider that had taken its place, and the other way round | `test_custom_speed_is_another_row` |
| after Escape from the Gamepad page, a step in the same frame went to the row as it was before | the same test |
| after "reset to defaults" no button of the gamepad or of the touch controls did anything, "fire" neither, and the question did not name them | `menu_reset_gives_the_buttons_back` |
| a `wait` that was pending at the reset, a server's or in a mod's file, still left the gamepad without a command, and the reset wrote over a button that a mod's `default.cfg` or a `yq2.cfg` binds | `menu_reset_ends_as_a_new_start`, `menu_reset_is_the_players_beside_a_server` |
| with a full command buffer the reset gave the gamepad its default buttons and left the keys and the mouse as they were, and only the console said why | `menu_reset_is_whole_or_nothing`, `test_reset_asks_twice` |
| on an Apple TV "key bindings..." was shut, although the remote's keys can be bound | `test_keys_row_needs_one_of_two` |
| the walk passed a grey row without a reason, and never saw seven rows of the Gamepad page: rumble, gyro and the five speeds | the walk |
| "a click" was said to work as a tap on every platform; on a Mac and an iPad it is Enter | `test_a_macs_click_is_enter` |
| no test held `IN_Devices`: the touch sticks could be reported with `in_touch 0` | `devices_are_what_sdl_and_in_touch_say`, on the function cut out of `sdl3.c`; the motor and the gyro of slice 3 too |

The help line of "custom" is "set one by one; Enter: buttons, rumble": it said "your own speeds", which is not so of those that
a server named. Where a tap or a pinch opens the page the lines say so in the place of "Enter", with a gamepad connected too:
"tap name" on an iPhone and an iPad, "pinch name" on a Vision Pro. The reasons on the page of a key layout begin without
"greyed:", as everywhere else.

`FIX538.md` and `FIX539.md` got one correction each with these slices, which has nothing to do with the menus: that the
renderer does not read the held level, and which settings a directory with a byte outside ASCII needs. The line on
`tests/check-codeql-changes.sh` in `docs/DEPENDENCIES.md` went because the base no longer has that script.

### The tests

`tests/menu/menurows.h`, a part of `menukey_test`: each row by key, gamepad, a pinch and a tap, on its name and on its value; a
grey value with an open door, and a shut one; each device that goes and comes back twice, with the cursor on its row; the two
questions, asked again after another row, another page and a finger that was down before. `tests/unit/test_menu_saved.c` walks
the two new pages over a server's values.

### What a later slice does

The look speed is the one row of the Gamepad page that moved here; "show advanced", rumble and gyro as greyed rows, the two
sets of buttons on one page and the greying of that page when the gamepad goes while it is open came with slice 3,
[TASK386](TASK386.md). Saving over a saved game does not ask, as it never did: the plan leaves the pages of saved games alone.

### Not shown

- A mouse click that has a place on a Mac: there is none.
- A real iPhone or iPad, and a keyboard, mouse or gamepad that is really unplugged: the tests set what `IN_Devices` says, or
  what SDL tells it.
- Pictures of the pages.
