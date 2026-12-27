# TASK335: Vulkan and OpenGL 4.6 leave the menus, slice A

The owner asked on 2026-12-13 (card #1273) that every menu setting apply without quitting the app, and that the
settings for renderers this fork does not have be removed. The card is split: this slice removes the two renderers
the fork does not build, upstream's OpenGL 4.6 (`gl4`) and Vulkan (`vk`), from the menus. The engine is unchanged.

## What was removed

- The renderer list of the video menu (`Renderer_FillRenderdef` in `src/client/menu/videomenu.c`) no longer has
  `[OpenGL 4.6]` and `[Vulkan    ]`; `MAXRENDERERS` is 4 (gl1, gl3, soft and, on Apple platforms, metal), and the
  menu's `renderer_type` and `CurrentRendererByCvar` lose `ref_gl4` and `ref_vk`.
- The rules (`src/client/menu/vidrules.c`, `header/vidrules.h`) lose `VIDREF_GL4` and `VIDREF_VK`, and with them the
  `gl4_*` and `vk_*` cvar names of the intensity, overbright and color light items. Color light is "OpenGL 3.2 only".
- Two items of the renderer page existed only for those renderers and are gone with their rules, their cvars'
  reads and their apply: "bloom" (`VIDITEM_BLOOM`, `r_bloom`, OpenGL 4.6 only) and "dynamic light"
  (`VIDITEM_DYNLIGHT`, `vk_dynamic`, greyed "Vulkan only" under every other renderer). The intensity slider's Vulkan
  range went too. Every other item serves gl1, gl3, soft or metal and stays.
- `doc/040_cvarlist.md`: `vid_gamma` names the OpenGL 3.2 renderer alone; `vid_renderer` says what an old `gl4` or
  `vk` does; the `gl4_*`/`vk_*` entry says nothing reads them. `tests/baselines/undocumented-cvars.txt` loses
  `gl4_colorlight`, `r_bloom` and `vk_dynamic`, as `tests/check-cvar-docs.sh` asked once nothing in `src` names
  them. `tests/baselines/upstream-names.txt` is upstream's frozen list and keeps its rows; the check asks nothing
  of it.

No module API, savegame field, network message or engine cvar registration changed; `VID_LoadRenderer` and the
fallback in `VID_CheckChanges` (`src/client/vid/vid.c`) are untouched.

## What an old configuration does now

A `config.cfg` with `vid_renderer vk` or `vid_renderer gl4`: in the default build no `ref_vk` or `ref_gl4` library
is found and `VID_CheckChanges` tries its order from `gl3` and writes the one that loads, as before. When the menu
still meets such a name (a static build, which never rewrites `vid_renderer`, or a name typed in the console), it
is unknown to the menu like any other: the renderer item opens on its last entry, `[Custom    ]` (on iOS the one
greyed entry, `metal`), never an index out of the list; the renderer's items are greyed with their reasons; apply
leaves `vid_renderer` as it was and writes none of the old renderers' cvars. The `gl4_*` and `vk_*` cvars of such a
file load as unused cvars.

The tests:

- `test_old_renderer_names` in `tests/menu/videomenu_test.c` (run by `tests/check-video-menu.sh`, desktop and iOS
  builds) opens the menu with `vk`, `gl4` and `mylib`, with every renderer library present. On main it failed 21
  checks: `vk` opened on index 3 of 7, `[Vulkan    ]`, with intensity and overbrights enabled, and the list offered
  both renderers and the bloom and dynamic light items. On main an unknown name already landed on `[Custom    ]`,
  in range; only the two old names were special. At this slice's head it passes.
- `vidrules_old_renderer_names_are_unknown` in `tests/unit/test_vidrules.c` (`make test TEST_ARGS=vidrules`):
  `vk`, `gl4` and `VK` are `VIDREF_UNKNOWN`, with the rules and cvars of an unknown name.

## Slice B: the audit table

[`docs/menus/AUDIT.md`](../menus/AUDIT.md) has one row for each of the 297 items the menu code builds (29 pages): its
cvar or command, the `file:function` that reads it, how it is applied today and what the card asks for. Where a
reader is not in this repository (the CTF, rogue and xatrix game modules) or was not found, the cell says "not
traced". `tests/check-menu-audit.sh` (in the `fast` CI group and run by the gate through `tests/ci-checks.txt`) reads the items from the
`Menu_AddItem` statements of `src/client/menu/*.c`, expands the loops over the key-binding, ray-tracing, tuning and
optimizer tables into one item per entry, and fails, naming the item, on an item with no row, a row with no item,
or two rows for one item. Shown failing on a new `Menu_AddItem` with no row (`s_options_menu/s_options_new_box`) and
on a deleted row (`s_rt_menu/rt_controls:sun floor`). No menu behaviour changed.

It fails closed where it could miss a new item:

- any mention of `Menu_AddItem` (outside its definition) that is not a statement `Menu_AddItem(&<page>, <item>);`
  alone on its line, a space before the parenthesis included;
- a second `Menu_AddItem` with the page and argument of one of the table loops or of the three helpers
  (`OptAddAction`, `OptAddField` and one of the page "Tuning", which went with [TASK391](TASK391.md)), such as a second loop that adds `g` to `s_rt_menu`: its items
  would be read from the first one's table and need no row;
- a function, other than those three helpers, whose `Menu_AddItem` adds one of its own parameters: a new helper
  would be one row for every item it adds, so it has to be named in the check;
- a call of a known helper whose first argument is not a plain `&<identifier>`, and a row of `rt_controls` or
  `rt_tune` whose two strings do not follow its brace on the same line.

Each run ends with four self-tests on a copy of `src/client/menu` in a temporary directory, which must fail with
their messages: a second `Menu_AddItem(&s_opt_menu, a)`, a new helper `TuneAddSlider`, and a `Menu_AddItem` with a
space before its parenthesis, and a helper that casts its parameter with `(void*)`. The copies are made with
`cp -RL` and rewritten before the append, so a symlink never leads a write into the real sources, and the self-tests run
even when `MENU_AUDIT_SELFTEST` is set in the environment. The check, self-tests included, takes under a second. It still cannot see an item
added through another function, a helper that adds a local copy of its parameter, or whether the cells other than
the key are true.

What the table found, for the slices to come: besides `in_touch` (read at start until slice C), five settings show only after a
renderer restart that the item does not start: brightness under gl1 and Metal and "min. light level" say "apply
required" in the status bar alone, "color intensity" (gl1 and Metal) says nothing, and multisampling and the
presentation wait for "apply" or "apply (restart)". Several items behind "apply" are read each frame and could
apply at once (ui scale, vertical sync, aniso filtering, color light, the MetalFX, denoiser, water and AO lists,
colour space).

## Slice C: `in_touch` at once, and the menu follows the renderer that runs

### The touch controls

What was wrong: `IN_TouchAttach` (`src/client/input/sdl3.c`) attached the virtual gamepad at the start only if `in_touch`
was on, and nothing read the cvar again; the menu said "read at start".

What changed: the gamepad is attached wherever there is a touch screen, and `IN_TouchShown`, which every touch event,
every frame and the overlay already ask, reads `in_touch` there and then. So the menu, the console and a loaded
configuration are one path: they write the cvar, and the next use sees it. Nothing is attached or detached while the
game runs, so a switch pauses nothing and opens no controller again.

A change of the switch lets every finger go (`Touch_SetOn`, `src/client/input/touch.c`): the virtual gamepad rests in
the same frame, and its releases reach the engine as any controller's do. A finger that stays down presses nothing
until it is lifted.

How the menu stays usable: with `in_touch` 0 and touch as the only input, the game keeps the Menu button and nothing
else, and a menu, the console or a chat message keeps its d-pad, OK, Back and console button. Without the Menu button
a person who left the menu could not come back. A connected keyboard or controller hides these too, since it works the
menu, and they come back when it is disconnected.

Traced, since the off state refuses touches: with `in_touch` 0 at the start, a finger used to be a mouse click
(SDL's default): it fired in the game and was Enter on the current item in a menu, which has no way to move the
cursor by touch. That click is gone; the d-pad replaces it. A mouse or trackpad on an iPad is not affected: its events
are not touches. macOS, tvOS and visionOS attach nothing, as before (`Touch_Supported`).

### The Menu button under a layout

What was wrong in this slice's first version (found in review, by reading): the Menu button was a plain Esc. While a
layout is up (scoreboard, help computer, inventory), Esc only sends `cmd putaway`, and Esc never counts as "any key".
A deathmatch intermission, a dead player in deathmatch, or a server that never takes the layout down left a person with
the switch off no menu and no way on. On `main` the finger was a mouse click, which counted as any key.

What changed: the Start button of the touch pad goes through `IN_TouchMenuKey` (`src/client/input/ingate.c`). With
`in_touch` 0, in the game and with a layout up, a press is Esc as before and counts as any key while it is held; if the
layout is still up at the next press, that one opens the main menu. So the menu is at most two presses away. The game
ends a deathmatch intermission on any key after five seconds: a first press before that does nothing, the second opens
the menu, and the press after the menu is closed counts again. `Key_Event` is untouched, so a keyboard's Esc and a
controller's Start are as on `main`, and with `in_touch` 1 the button is the plain Esc it was.

Where Esc does something else, and the Menu button with the switch off (traced in `cl_keyboard.c`, not run):

| State | The Menu button |
| --- | --- |
| A cinematic or a still picture | Opens the menu; the cinematic waits and goes on after it. No finger skips it with the switch off, since Esc does not. |
| The console | Not there: the touch pad is in its menu mode. The console button (`toggleconsole`) closes the console, then Menu works. |
| A chat message | Not there. Return on the on-screen keyboard sends the message and closes it; the d-pad, OK and Back do nothing there, with the switch on as well. |
| A demo | Opens the menu, as every key does; a layout recorded in the demo takes the second press. |
| Disconnected, connecting | Opens the menu; no layout is left from the last server. |
| The loading plaque | Nothing opens until the map is loaded or the plaque times out (two minutes), as on `main`. |
| A menu | Not there: Back goes back. |

The end of a unit in a single-player game also waits for any key, but has no layout: there the Menu button opens the
menu at the first press, and the way on is to switch the touch controls on in it. In a cooperative game that
intermission has the scoreboard, which the first press puts away; a press in the first five seconds does not end it, and
then the way on is the same.

### The renderer's name

What was wrong: a static build keeps an archived `vid_renderer vk` or `gl4` and runs its one renderer; the video menu
took the renderer from the cvar, so it greyed Metal's items while Metal ran.

What changed: `VidRules_Running` (`src/client/menu/vidrules.c`) gives `vid_loaded_renderer`, or `vid_renderer` while none
is loaded; the video menu's pages and the optimizer's two refusals use it (the optimizer's page is enabled by the same
name, so the run had to agree with it). In the dynamic build the two names are the same after every load. They differ
only after `vid_renderer` was changed with no `vid_restart`; the items then follow the renderer on the screen, and the
renderer list still shows the cvar. `apply` leaves an unknown `vid_renderer` as it was.

### Tests and their mutants

- `touch_switch_applies_at_once_from_the_menu_the_console_and_a_configuration` (`make test TEST_ARGS=touch`): the cvar is
  written by the menu item's call, by a console line and by an `exec`; red before (a held stick, look, fire and jump
  stayed held, and every zone still reacted). Kills: `Touch_SetOn` without the reset; `ZoneOn` always true.
- `touch_switched_off_the_menu_can_be_opened_and_worked_by_touch`: kills `ZoneOn` without the Menu button, and a reset on
  every call.
- `touch_shown_only_while_touch_is_the_only_input` has a column for the off state: kills a keyboard that leaves the
  menu's controls with the switch off.
- `ingate_touch_off_the_menu_opens_under_a_layout_that_never_goes` (`make test TEST_ARGS=ingate`), red with the plain
  Esc: kills a button that never opens the menu, one that does not count as any key, and a count left above or below 0.
- `ingate_touch_off_the_menu_button_is_esc_where_esc_opens_the_menu` kills a second press that opens the menu itself
  though the layout went, a memory of an earlier layout, and a rule that ignores the loading plaque or an open menu.
- `ingate_touch_on_the_menu_button_is_esc` kills a rule that ignores the switch;
  `ingate_in_a_pin_run_the_menu_button_is_dropped` one that goes past the input gate.
- `tests/check-input-sites.sh` rule 8 holds the glue the unit suite cannot link, with the mutants `switch-not-read`,
  `switch-not-applied`, `switch-not-shown` and `switch-at-start`, and for the Menu button `menu-button-plain`,
  `menu-button-switch-not-read`, `menu-button-any-pad` (a controller's Start) and `menu-button-falls-through`.
- `vidrules_the_running_renderer_is_the_loaded_one`, `optimize_refuses` and, in `tests/check-video-menu.sh`,
  `test_items_follow_the_loaded_renderer` (desktop and iOS builds; 15 checks red before): kill the cvar's name taken
  first.

### Shown on the simulator

`scripts/ios-sim.sh run` on a throwaway iPhone 17 (iOS 27.2), its own synthetic data, built with `-DYQ2_INPUT_PROBE`; the
fingers are `in_probe finger`, and `in_probe nokbd 1` hides the simulator's keyboard. Three starts, each ended with its
own quit; no launcher crash; the device was deleted.

    stick left_y -32767 key_dest 0      in_touch 1, a finger holds the move stick
    stick left_y 0 key_dest 0           console: in_touch 0, the finger still down; a new finger moves nothing
    stick left_y 0 key_dest 3           a tap on Menu: the main menu is open
    "in_touch" is "1", then "0"         right, then left on "touch controls", by the d-pad
    "in_touch" is "0"                   the next start: from config.cfg; a finger on the stick moves nothing
    stick left_y -32767 key_dest 0      console: in_touch 1, with no restart

The engine's frames show both sticks and the buttons with 1, the Menu button alone with 0, and the d-pad, OK, Back and
console button in the menu with 0. With `vid_renderer vk` at the start, "color intensity", "overbrights" and
"min. light level" are not greyed, and the cvar is still `vk` at the end.

Not shown: the Menu button under a layout in the app (unit tests and source rules only; the run above is from before
that change); a real finger and a real device; a map (the synthetic data has none, so "in the game" is no menu open and no
server, where the same touch mode is used); a held fire button ending `+attack` in a running game (the unit test and
the stick's path show the release); a keyboard or a controller connected while the controls are off (unit test only);
macOS, where the item is greyed. The MetalFX items are greyed on the simulator, which has no MetalFX.

Left as it was, found on the way: `src/client/cl_cin.c`, `SCR_TileClear` and the `perfdisplay_next` command in
`src/client/cl_screen.c` also take the renderer from `vid_renderer`, so an archived `soft` in a static build would send
them down the software renderer's path. FIX432 (#1465) is the card for these three.

## Slice D: video settings apply at once, or the renderer restarts by itself

### What was wrong

*vertical sync*, *aniso filtering*, *ui scale*, the colour space and the MetalFX items waited for "apply", though each
renderer reads their cvars in its next frame. *brightness*, *color intensity* and *min. light level* wrote their cvars at
each step, but Metal and OpenGL 1.4 read them only as they start, so nothing was to be seen until something else
restarted the renderer. *presentation* had an "apply (restart)" of its own on the tuning page.

### The rule

`VidRules_Applies(cvar, renderer)` (`src/client/menu/vidrules.c`) is the one place; the status bars, `docs/menus/AUDIT.md`
and `doc/040_cvarlist.md` say what it says, and a test compares them.

| Setting | at once | as the page is left |
| --- | --- | --- |
| `r_vsync`, `r_anisotropic` | every renderer that has them | |
| `r_msaa_samples` | | OpenGL 1.4 and 3.2; greyed for Metal and now for Software, which never reads it |
| `vid_gamma` | OpenGL 3.2, Software | OpenGL 1.4, Metal |
| `gl1_intensity`, `gl1_minlight` | (OpenGL 3.2 has a cvar of its own, `gl3_intensity`) | OpenGL 1.4, Metal |
| `r_presentation` | | Metal |

"apply" is left for the renderer, the video mode, fullscreen and, until slice F, the preset. An item writes its cvar as
it moves (`ItemWrite`, `SliderChanged`, `src/client/menu/videomenu.c`). `LeavePage`, the close hook of the video, renderer options
and tuning pages, restarts the renderer once, only for a value the player changed with an item, and only if it is
another one than the page opened with and than the renderer runs with. So a change made and undone, and a value from the
console, a configuration file or a server, restart nothing (undone, an item loses its mark, `LeaveMark`). Metal
could take the brightness without a restart, but only by uploading each texture again; that is not done here.

A value that applies at once or on leaving goes back when it is not taken, and a box in the menu says so
(`M_ShowMessage`): after a restart that ended in another renderer, after one whose renderer wrote another value
(`VID_MenuRestarted`), and in the frame after a change at once (`NowCheck`). If the player is in the game by then, the box
waits for the next time the video page opens. Traced: OpenGL writes `r_anisotropic` and `r_msaa_samples` back only when the
GPU has less, Metal `r_metalfx` only when the device lacks the scaler; a value they take is put back only if something
else, a server's line say, writes the cvar before the check. New for a player: 16x on a GPU that has 8x used to become 8x
and is now the old value, with the box. Not so yet: what "apply" wrote (slice E), where another renderer or the last mode
is taken with a line in the console only; and a vertical sync that the driver refuses, which no renderer reports.

The old value goes back with its writer (`PutBack`), so a server's is not saved as the player's (FIX158). It is not put
back at all where the cvar was the player's again before the item moved, or is since, by "restore my settings" or a line of
their own: that value stays, and no box says anything of it. The item itself takes the cvar from the server
([FIX443](FIX443.md)): what it writes is the player's, and saved.
A preset that the renderer does not start with is put back, each value with its writer (slice F).

The software renderer made its window again for `r_vsync`, and in fullscreen could leave the change out. It now calls
`SDL_SetRenderVSync` ("Toggle VSync of the given renderer.", `third_party/SDL3/include/SDL3/SDL_render.h`:2762).

### What a restart does to a menu and a game

- `VID_Restart_f` only notes the request; `VID_CheckChanges` acts on it later in the same `CL_Frame` when that frame is
  drawn, so two requests before it are one restart. A video page opened again before it keeps what waits. It is called
  directly, not as console text: `M_ForceMenuOff` also runs while a connection ends, inside a server's line, and the text
  would be dropped with it.
- The page stack and the key focus are not touched: the page stays, and a single player game, a hosted one and a demo go
  on. The renderer's start builds the video pages again from the cvars, which lost a choice still waiting for "apply";
  it is kept now (`ChoicesKeep`).
- The dynamic build tries the next renderer when one does not start. A static build (iOS) has one, and
  `VID_LoadRenderer` failing there is a fatal error, as before: nothing is left to draw a message with.
- "apply" and "restore my settings" restart by themselves and then close the menu: the hook sees that a restart is asked
  for, and asks for no second one.
- The optimizer (`GfxFit`, `OptRun`): a restart in the frame it starts in comes before its first counted frame, and
  `Opt_Check` allows it there. From before it the run has only the start of its time cap and its inputs, the cvars that
  the restart puts in force: the frame times and the presented counts are the counted frames', and the renderer reads a
  trial's settings from `r_rt_ab` each time.
- `vid_restart` still ends a texture upscale that is running, and so does the restart as a page is left: a player who
  changed the brightness, started "upscale textures..." and closes the menus has to start it again.

### Tests and their mutants

`make test TEST_ARGS=vidapply` runs the real menu code: 16 tests of this card, 15 red before the code they hold;
`apply_and_preset_restart_once` holds what stays. Each mutant was built and run, and each is killed:

- `each_item_under_each_renderer`: the brightness taken as at once for Metal; anisotropy taken as waiting; a restart at
  each step; no close hook on the video page or on the renderer options.
- `undone_is_no_restart`: no comparison at all; only with the running value; only with the opened one; an undone item
  that keeps its mark.
- `page_opened_again_before_the_restart`: the row that waits cleared, or its opened value; an undone item that still
  waits; a later value not wanted.
- `a_server_value_never_becomes_the_players`: put back always, or never; each of the four places that put back without
  asking. `an_item_over_a_servers_value_and_back` ([FIX443](FIX443.md)) has the item that took the cvar from a server.
- `an_optimizer_run_outlives_the_restart` (both ways to start one) and `optimize_restart_before_the_first_frame`
  (`test_optimize.c`): the run ended by every restart, by none, or by none before the first frame of each play.
- `console_and_server_values_restart_nothing`: the player's mark not asked; a mark that outlives its restart.
- `a_refused_value_is_put_back_and_said`, `a_restart_that_fails_is_undone_and_said`,
  `a_value_refused_at_once_is_put_back_and_said`: the value not put back; the other renderer not noticed; no message; a
  message shown into the game; no check of a value at once.
- `preset_shown_after_a_mode_that_does_not_apply`: the pages not built again, so that the preset's item still says
  "Custom"; the mode that was stepped to no longer shown.
- `restart_keeps_the_choices_for_apply`: the choices not kept. `presentation_on_both_pages`: a mode that does not apply
  written; no close hook on the tuning page. `the_documents_say_the_rule`: a rule changed without its documents.
- `tests/check-video-menu.sh`: `test_video_left` leaves with the real `menu.c` by Escape, a controller's B (which is what
  the touch "Back" sends), the menu forced off, the video page opened again and the main menu, from the video and from
  the tuning page; `test_main_menu_under_video` kills a main menu that keeps the old ui scale and one that draws no box;
  `videomenu_test` kills a second request from the next page closed.

### Shown on macOS

A build with `-DYQ2_INPUT_PROBE`, a 640x480 window, the licensed data, keys by `in_probe`, on a Mac without ray tracing:

- Metal, `base1`: three steps of brightness, then Escape: one restart, then the main menu, and the game where it was. One
  step and back: none. *vertical sync* and *aniso filtering*: none, there and then. *min. light level* on the
  renderer options: one restart as that page is left, then the video page; leaving that one: none. *ui scale*: at once.
- Metal, `demo1.dm2`: two steps of brightness, Escape: one restart, and the demo goes on.
- Metal's library moved away while the menu was open: Software started, brightness was the old one again, and the box
  "The renderer did not start with this." stood on the video page the next time it opened.
- Software: brightness and *vertical sync* with no restart and no new window.

Not shown: *presentation* in the app (greyed without ray tracing; unit tests only); an optimizer run started after a
change of the brightness (unit tests only); OpenGL (it does not start here; unit tests only); a hosted game with a second
player; fullscreen; that vertical sync changes the pace of the frames (the cvar and the call only); the runs above are
from before the review's corrections (a change undone, a server's old value, the page opened again, the optimizer) and
from before the join with FIX444, FIX207 and FIX458; only the unit tests and `tests/check-video-menu.sh` show those.

Open, iOS and a Mac with ray tracing: start as `docs/runbook/TASK364.md` says with this script, and count the
"refresher initialization" lines after each mark. It must give one after `leave`, none after `at once`, and
`key_dest` 0 at the end; the two cvars printed show that the keys reached the right items. From the top, brightness is
item 5 of the video page and *vertical sync* item 9, or 10 on iOS, where "display" stands before it. With ray tracing, do
the same for *presentation*, item 15, or 16 on iOS.

    wait 120
    map base1
    wait 240
    menu_video
    wait 10
    in_probe key Down 1
    in_probe key Down 0
    (these two lines three times more)
    in_probe key Right 1
    in_probe key Right 0
    vid_gamma
    echo ---- leave
    in_probe key Escape 1
    in_probe key Escape 0
    wait 120
    menu_video
    (Down four times more, five on iOS, as above)
    echo ---- at once
    in_probe key Left 1
    in_probe key Left 0
    r_vsync
    in_probe key Escape 1
    in_probe key Escape 0
    wait 120
    in_probe state

Left as it was: "apply" with nothing changed still restarts the renderer on macOS (until slice E); "reset to default" only
builds the page again from the cvars, so it now drops no more than the renderer, mode, fullscreen and preset not yet
applied.

## Slice E (TASK366, #1554): "apply" asks, and goes back by itself

### What was wrong

After "apply" with another renderer, video mode or fullscreen nothing asked whether the picture is there. A person who
saw nothing had no way back. A renderer that did not start left another one running and said nothing; a mode that it did
not take became mode 4 in a window. "apply" wrote all three as the page showed them, over what a line in the console had
set since, and restarted the renderer also when nothing had changed.

### Found first

- A message box (`M_ShowMessage`) is closed by any key, so it cannot ask. A page can: `Default_MenuKey`, `M_Tap` and the
  gamepad's keys all come through `M_Keydown`, and every way out of a page runs its close hook: Escape, the console
  (`Con_ToggleConsole_f`), a disconnect or the end of a demo (`CL_Disconnect`), `menu_video` from a server's line, and
  `menu_main` from one, but only when the main menu is open under it: a page that is not under it opens on top. A new map
  leaves the menu open.
- `VID_Restart_f` only notes the request. `VID_CheckChanges` (`CL_Frame`) starts the renderer, falls back through `gl3`,
  `metal`, `gl1` and `soft`, writing `vid_renderer`, and then calls `VID_MenuRestarted`. After `soft`, the last, it ended
  the game, so a Software that did not start could not be put back. A renderer that cannot set the
  mode writes `r_mode` 4 and `vid_fullscreen` 0 (`prev_mode`); `GLimp_InitGraphics` writes `vid_fullscreen` as the
  window was made. So what was refused is seen by comparing the cvars with what "apply" wrote.
- `config.cfg` is written at the end of the game, by a fatal error too, at a disconnect, when `game` changes, which a
  server can cause, and as iOS puts the app in the background: always through `CL_WriteConfiguration`.
- A cvar that a server's line wrote is marked and is not saved (FIX158). `Cvar_Set` inside a line gives the value to the
  line's writer, so a value put back there would change hands.
- None of the preset's rows (`VidRules_GfxRow`) is the renderer, the mode or fullscreen. The worst they do is a renderer
  that does not start with `r_presentation`, `r_md5` or the others, which slice D's way puts back. So the preset can
  apply on leaving (slice F).
- On iOS the three items are greyed and `ApplyChanges` finds none moved: the question never comes up.

### What changed

- "apply" writes the items that the player moved (`ChoicesKeep` tells them from the others), and with none moved, or moved
  to what runs, restarts nothing, but for the preset that the player applied last ([FIX444](FIX444.md)). Else the values that ran, each with its writer, are kept (`s_try`), and after the
  restart a page asks (`AskOpen`): "no, go back", where the cursor is, "yes, keep it", and the seconds left, 15.
- The close hook of that page is the "no", so whatever closes it brings the old three back with one restart; only its
  "yes" is a yes. `VID_MenuTick`, each frame in `CL_Frame`, closes it at the end of the time, by `cls.realtime`, which goes
  on in a paused game and with a silent server. The time starts at the page's first frame, and a "yes" from before that
  frame, a key pressed while the renderer started, does not count.
- `Cvar_PutBack` (`cvar.c`) puts a value back with its writer, also inside a line. `VID_MenuHoldScreen` puts the old three
  in the cvars while `CL_WriteConfiguration` writes, so a game that ends before the yes starts with them again.
- What the player's own line sets while the question waits stays; what a server's line sets goes with a "no", and so does
  what the engine writes in a restart meanwhile, another mode or renderer: each frame notes which of the three the try
  still holds (`s_try.held`), and what differs after the restart that follows is the engine's.
- A "yes" makes the values that were tried the player's, also where a server's line wrote the same value meanwhile. A
  "no" puts no server's value over one that the player had set since.
- `VID_CheckChanges` tries the renderer that ran before, once, after the last of the order. At the engine's start there is
  none, and a build with one renderer has no order.
- A renderer that does not start, a mode or fullscreen that it does not take: the old three are back, no question, and the
  box names the item, also a mode or fullscreen that ran before and that the player had not moved. With seven pages open
  the question has no room: the old three are back, a box says so, and the video page is on top again. A brightness that waits for the same restart is tried again with the old mode, not dropped.
- The one restart of "apply" is for the graphics preset too; a "no" is for the three alone.
- Left from slice D's review: a value refused at once is put back in the next frame outside a line (`NowCheck`); the
  preset's name follows a change on the pages over the video page; a renderer that is another one after a restart is said
  in a box also when nothing could be put back.

### Tests

`tests/unit/test_gfx_saved.c`, `try_*`, with the real menu, cvar and command code and the engine's own `VID_CheckChanges`
(the Makefile cuts it out of `vid.c`), red on slice D's code or, for what the reviews found, on the code before the
mend; and the pages with the real `menu.c` in `test_video_question` and `test_video_question_no_room`
(`tests/menu/menukey_test.c`). Each fault below was put in and is caught:

| test | the faults it catches |
| --- | --- |
| `try_only_yes_keeps_it` | closing is no "no"; no question; the time never ends, or ends a second early; `config.cfg` gets the try |
| `try_the_time_starts_with_the_question` | a key from before the question answers it |
| `try_what_fails_is_put_back_and_said` | nothing goes back; with another renderer the mode is not named; a restart too many; the brightness that waits is lost; Software that does not start ends the game; a mode that ran and was not moved does not count, or the renderer is named where it was not moved |
| `try_the_old_renderer_after_the_last_one` | the renderer that ran before is tried for ever |
| `try_a_restart_while_it_asks` | the engine's mode 4, or its other renderer, stays after a "no"; the player's own line does not stay |
| `try_the_engine_ends_while_it_asks` | the mode or the renderer that a restart wrote is saved when the engine ends in it, also from inside a renderer's own start; the player's own line is lost, there or while a map loads |
| `try_another_renderer_after_a_no_is_said` | nothing is said when another renderer runs after a "no" or the end of the time |
| `try_yes_is_for_what_was_tried` | a "yes" makes a server's own value the player's |
| `try_no_brings_no_servers_value_over_the_players` | a "no" brings a server's mode back over the player's |
| `try_a_server_does_not_answer` | a restart gives more time; the server's value stays; the writer is not put back, or is always the player |
| `try_the_players_own_line_stands` | "apply" writes the page and not the change; the player's line is undone by a "no" |
| `try_apply_with_nothing_changed` | the fullscreen window keeps the mode shown |
| `try_apply_twice_in_one_frame` | a second "apply" before the restart closes the page |
| `gfx_apply_restarts_for_the_preset_applied_last` | the restart for a value of the preset that was written away and back is not asked for |
| `try_leftovers_of_slice_d` | put back inside a line; the preset's old name after HDR; the other renderer not said |
| `try_the_client_runs_it` | the frame does not run the time (`cl_main.c` is read as text) |
| `test_video_question` | the cursor starts on "yes"; keys, pad, finger, the time under a page and a box over it |
| `test_video_question_no_room` | nothing is said; the page that takes no key stays on top |

### Shown on macOS

As slice D: a build with `-DYQ2_INPUT_PROBE`, a 640x480 window, `base1` with the menu open and so paused, keys by
`in_probe`. The screen was locked: the states were read with `menu_probe`, and the look of the page from two `screenshot`
frames of an earlier build of this slice, which draws the question with the same code. These runs are from before the
first review; the mends of both reviews were shown by the unit tests only, and the game was not run again with them.

- Metal, mode 4 to 5: the question; no key: after its 15 s one restart, mode 4, and the video page.
- Mode 4 to 5, Down, Return: mode 5 stays, no further restart.
- Metal to Software: the question; Escape: Metal again, and the video page.
- `gl3` with a file in place of its library: Metal ran again after one start, and the box named "renderer".
- "apply" with nothing changed: no restart, the menu closed.
- Mode 5 to 6 and `quit` while the question waited: `config.cfg` has mode 5.

Not shown: fullscreen (never on this shared screen; unit tests only); a controller and a finger in the app
(`menukey_test` only); a Software that does not start (unit tests only); OpenGL: its real library starts on this Mac with
Apple's software renderer, after which the script did not go on for two minutes and the program was killed. No time can end
while the engine itself stands still. A program that is killed writes no `config.cfg`: the file stays as it was.

Known: a "yes" is saved when the game next writes `config.cfg`, as any setting. The console opened over the question is
a "no". `r_mode` set in the console and not run yet runs with the next "apply" that restarts the renderer (with nothing
changed only the one for the preset does, and the mode then runs without a question), and a "no" then brings back the mode that ran, unless a server had set that one. A "yes" after a
server's line wrote another value than the one tried leaves the server's, which is not saved. If the engine fell back to
a window meanwhile, a "yes" saves that window (`vid_fullscreen` 0). When only the renderer was moved and the new one
refuses the mode, the box names "video mode" alone, though the renderer went back too. Where the game directory changes
while the question waits and the menu stays open, `config.cfg`, just written with the old three, can bring them back before
the answer: either answer then gives the old settings, and a "no" costs one restart that changes nothing. A mode that is refused can also
turn `vid_rate` to -1 (`GLimp_InitGraphics`) and halve `r_msaa_samples` or turn it to 0 (there, and in the mode setting
of both OpenGL renderers): that code is older, and the two do not come back with the old mode (read, not run). Software
that was kept, or that waits for its answer, is itself the renderer that ran before: when it does not start again in a
restart, the game ends; while the question waits, `config.cfg` has the old three then. An old renderer that does not
start again after a "no" gives way to the next one, and a box says so.

### With FIX444

[FIX444](FIX444.md) made a preset ask for a restart only when one is needed. Both hold:

- With a preset, "apply" asks for one when a value marked "restart" is not the one that runs; a slider that waits has its
  restart as "apply" closes the page (`LeavePage`), so `s_slider_waits` is gone.
- FIX444's restart for an `r_mode` typed in the console since the renderer started, with a preset, stays, and asks no
  question, for the item was not moved. It compares with what slice E keeps of the running renderer (`s_ran`), so
  `s_mode_runs` is gone, and a mode that a server wrote does not count: `gfx_restart_for_a_mode_typed_after_the_start` is
  red when it does. The restart that every "apply" asked for on a Mac went with slice E.
- The pages are built again after each change (`PagesRefresh`) with `VideoMenu_Init`, not `VID_MenuInit`: that one is the
  renderer's start, and would clear the marks of the restart values it does not run. `make test TEST_ARGS=gfx_restart`
  kills the other call.
- An item writes at once, so moving one of a preset's own ends the preset before "apply" is chosen. `s_gfx_found` keeps the
  one that was in force when the page was opened, and "apply" still makes the player's again what a server wrote over it
  with the same number (`GfxReclaim`). Without it `gfx_apply_reclaims_a_respelled_value` is red.

## Slice F (TASK368, #1563): the graphics preset applies as the page is left

### What was wrong

A player who picked a preset and left the page without "apply" had changed nothing, though no value of a preset can
take the picture away (slice E, "Found first").

### What changed

- `GfxLeave` (`videomenu.c`) writes the preset that the list was moved to, and `LeavePage` asks for the one restart that
  covers it and the page's other changes. It runs in the page's close hook, so by every way out.
- The newer choice stands. "presentation" and "aniso filtering" are items of the page and in the preset's row: one that
  the player moves after the preset keeps their value (`s_gfx_own`, marked in `LeaveMark`), also when it is moved back to
  what it was, or to a presentation that does not apply, which leaves the one that the page opened with. The rest of
  the row is written, and the list then reads Custom. Each move of the preset's list takes all the marks away, so a preset
  picked after the item has the item's value too. A mark outlives a restart, as the choice does. When the renderer does
  not start with the preset, the item's value stays, but for a presentation that waited for the same restart.
- A page opened from the video page builds on the preset: "fit to this Mac" needs one in force, "restore my settings" a
  save, "renderer options..." and "ray tracing..." show its values. So opening one writes it too, with its restart there
  and then (`GfxForPage`). What the player changes on that page stands, and leaving both restarts nothing more for the
  preset. So the preset's restart is over before "upscale textures..." can start a run, which a restart would end.
  There is at most one restart each time that a page is opened from the video page or that one is left, and one more, to
  go back, for a preset that the renderer does not start with. A visit in which another preset is picked between two
  such moments has one for each.
- "apply" writes the preset with the three and restarts once; the question is about the three, and says "The graphics
  preset stays.".
- Moved away and back, the list is where it opened, and nothing is written.
- When another renderer runs after the restart, each cvar of the row goes back with its writer (`GfxRefused`,
  `Cvar_PutBack`), but not one that the player's line set since; `vid_preset_saved` is again what it was before this
  preset, unless "restore my settings" emptied it since; the box names "graphics preset". A preset with no restart of its own (Balanced to Quality is
  `r_metalfx_scale` alone) goes back too when an item of the page asked for that restart (`LeavePage`). With "apply" to
  another renderer Metal has not started with the preset yet, so it can still go back after a "no".
- The window's close button and Cmd+Q reach the engine as `SDL_EVENT_QUIT` (`SDL_SendQuit`, called in
  `third_party/SDL3/src/events/SDL_windowevents.c`:317 and `third_party/SDL3/src/video/cocoa/SDL_cocoaevents.m`:59),
  which ended the game with the page still open and so lost a preset not written yet. `sdl3.c` now closes the menu
  first, as `quit` does in a game (`CL_Disconnect`). Player setup and the address book save what was typed then too, as
  with `quit`. Still lost, read and not run: a pick on the page when `quit`, from a key or after SIGINT or SIGTERM, comes
  while no game or demo runs (`CL_Disconnect` then returns at once), when a crash or a fatal error ends the engine, and on
  iOS when the app is ended in the background with the page open.
- The choice waits over a restart that something else asked for, a server's `vid_restart` or Alt+Return, and so do the
  lists that wait for "apply": `VID_MenuTick` notes them in each frame, before `VID_CheckChanges`. `menu_video` while the
  page is open, on top or under another, builds it again with them.
- A page that a server's line closes, or opens from the video page, drops the choice: else the server would choose the
  moment, while the player steps through the presets. The cost is that a player whose server closes the menu picks again.
  A connection that ends with an error is not such a line, also when a server's `disconnect` raises it (`Com_Error` resets
  the source first), nor is `svc_disconnect` or a lost one: the page is left as by any way out. So a server can still
  choose that moment, by ending the game; what is written is the preset that the player's own list stands on. A server's
  `connect` or `quit`, or its `reconnect` while a map runs, closes the page inside its line and drops the choice; the
  `reconnect` of a map change leaves the page open, and the choice waits (read, not run).
- `Cvar_SetByPlayer` gives the value to the player also in a line of the player's: a key bound to `menu_video` leaves the
  page inside one, and a value that a server had written, the same as the preset's, stayed the server's and unsaved. In a
  server's line it is `Cvar_Set`, as before ([FIX426](FIX426.md) has the reasons).

### Tests

`make test TEST_ARGS=gfxleave` (11 tests, `tests/unit/test_gfx_saved.c`), and the real pages in `test_video_left`,
`test_video_question` and `test_video_question_no_room` (`tests/menu/menukey_test.c`). Run one by one on slice E's code,
five of the first eight are red. `back_is_no_change`, `a_servers_line_applies_nothing` and
`apply_asks_about_the_three_alone` passed there, since a preset left alone wrote nothing and "apply" already took it: they
hold what must stay. The review added three: `an_item_moved_after_it_stands` and `the_window_closed_keeps_it`, red on the
code before their mends, and `one_restart_each_time`, which holds a count that was so. Each fault was put in and is
caught:

| test | the faults it catches |
| --- | --- |
| `gfxleave_in_force_by_every_way_out` | the hook does not write it; one of the three pages does not; no save; a server's equal value stays the server's in the player's line; the status bar does not say when |
| `gfxleave_a_page_builds_on_it` | the page shows the old values; no restart; an item moved in the same frame, before the preset, counts as refused |
| `gfxleave_an_item_moved_after_it_stands` | the preset over the item; the mark kept over a new pick, lost in a restart, not set for a presentation that does not apply, or gone as the item is moved back; the list still waits after the preset is written; an earlier preset's equal value goes back |
| `gfxleave_one_restart_each_time` | a restart too many as a page over the video page is left; no second one to go back |
| `gfxleave_back_is_no_change` | written though nothing changed |
| `gfxleave_a_servers_line_applies_nothing` | written in a server's line, or later; `Com_Error` closes the menu before it resets the source, so that the page is not left as by any way out |
| `gfxleave_a_choice_outlives_a_restart` | lost in a restart, or by `menu_video` from under a page |
| `gfxleave_a_preset_that_another_library_runs_after_is_put_back_and_said` | nothing back; the server's value back as the player's; the player's own line undone; the server's line kept; the save left full, emptied though an earlier preset had filled it, or back though "restore my settings" emptied it; not after a "no"; still after a "yes"; the preset's page offers what is gone; one with no restart of its own stays when an item's restart fails; one that a server's line dropped counts as written |
| `gfxleave_the_window_closed_keeps_it` | the window's close button ends the game with the menu open (`sdl3.c`, read as text); the hook does not write it |
| `gfxleave_two_before_the_restart` | the first preset comes back, not what ran |
| `gfxleave_apply_asks_about_the_three_alone` | "apply" forgets it; a "no", or a mode that fails, takes it along, also the old mode after a "no" (the Metal condition in `GfxRefused`) |
| `vidapply_restart_keeps_the_choices_for_apply` | a renderer chosen and not applied is lost when the old one needs a second restart |

`tests/check-ref-metal.sh` counts the menu's reads of renderer cvars. The four new ones, a row's string and the save's,
each kept to be put back and compared with what is there, apply no rule of the renderer and are on its list with that
reason (31 to 35).

### Shown on macOS

As slice D: a build with `-DYQ2_INPUT_PROBE`, a 640x480 window, `base1`, Metal, keys by `in_probe`, on a Mac without ray
tracing and without the temporal scaler; restarts counted as "refresher initialization" lines. All of it was run again
after the review's first mends, with the screen locked: the values and the cursor are from the console and `menu_probe`,
the pages' look from `screenshot` frames. What is later has unit tests only: a preset with no restart of its own goes back
with the item that asked for one, and the join with the lanes ahead, [FIX444](FIX444.md) among them (below). In these runs *aniso filtering* still
counted as a value that needs a restart.

- Three steps to Performance and one of brightness: no cvar of the preset written. Escape: one restart, all in force, the
  game goes on.
- Balanced, then "preset actions...": one restart with that page open; both pages left: none.
- Two steps away and back, Escape: none.
- Quality, `vid_restart`: not written, and still chosen; then mode 5 and "apply": one restart, the question with its
  line on the preset; "no": mode 4 with one more, and Quality's values stay.
- "restore my settings": the values from before the first preset, and the save is empty.
- Metal's library moved away, Performance, Escape: Software ran, the values from before were back, the save was empty, and
  the box named "graphics preset" when the page was opened next.
- Performance, then `quit` with the page open: `config.cfg` has it.
- Quality, then *aniso filtering* from off to 4x, Escape: one restart, `r_anisotropic` 4 and Quality's other values, and
  the list reads Custom. Then Performance, Escape: `r_anisotropic` 16. Balanced, *aniso filtering* to 8x, a `vid_restart`,
  Escape: `r_anisotropic` 8 and Balanced's other values, in `config.cfg` too.
- Performance, then the window closed with the page open: `config.cfg` has it; with the old `sdl3.c` it did not. No hand
  closed the window: a copy of the build pushed `SDL_EVENT_QUIT`, the event that the button and Cmd+Q end in.

Not shown in the app, unit tests only: the Ray traced presentation (this Mac's Balanced is stock light), *presentation*
moved after a preset, leaving by the menu key or the console, "renderer options..." or "ray tracing..." opened with a
preset chosen, a preset over a server's values or closed by a server, a server that ends the connection with the page
open, a controller (`menukey_test`), fullscreen, iOS.

Known: after an item was moved over the preset, "fit to this Mac" asks for a preset first, since the row is none's.
On a device without the temporal scaler a preset now writes the scaler that Metal runs, so the item keeps its name
([FIX439](FIX439.md)); when this slice was built Metal turned 2 to 1 in its next frame and the item read Custom. A preset whose values are in force when the page opens or is built again is not written, so where a
server wrote those values they stay the server's (FIX426), but for those that "apply" takes back (FIX444). A build with one renderer (iOS) ends when that does not
start, as in slice D. With eight pages open the last takes no key (older): a page opened from the video page can be that one, with the preset in force.

### With FIX444

- `GfxLeave` writes each row by FIX444's `GfxWrite`: a preset restarts the renderer only when it changes a value marked
  "restart", or when one was written since the renderer started, also back to what it was (FIX444 says why). So *aniso
  filtering* and the MetalFX values alone restart nothing.
- "apply" with a preset still restarts for an `r_mode` typed since the renderer started. Leaving the page does not.
- `vid_preset_saved` names the preset, so it changes with each one, also where the player's own values stay as an earlier
  preset kept them: the whole text is put back, not only emptied.
- "apply" with no preset chosen takes back a value of the preset that the player applied last where a server wrote the same
  number over it (`GfxReclaim`), if that preset was in force as the page was opened or was written in this visit. When the
  renderer did not start with it, it is the one before (`s_gfx_found`). `gfx_apply_reclaims_a_respelled_value` is red without either.

## Slice G: the manual says when each menu setting applies

`doc/040_cvarlist.md` has an entry for each cvar that a menu item changes, and the entry, or the head of its section
(sound, gamepad, touch controls), says when a change takes effect. 19 of them had no entry (`skill`, `dmflags`, `s_volume`,
`freelook`, `sw_texture_filtering` and others) and left `tests/baselines/undocumented-cvars.txt`.

Each was traced to the code that reads it. All apply at once, but for:

| Settings | When |
| --- | --- |
| `name`, `skin`, `adr0` to `adr8`, the graphics preset's (`r_md5` and `r_retexturing` among them) | as the page is left |
| `vid_gamma`, `gl1_intensity`, `gl1_minlight`, `r_msaa_samples`, `r_presentation` | as the page is left, where the renderer reads them as it starts (slice D) |
| `vid_renderer`, `r_mode`, `vid_fullscreen`, `game` | with "apply" |
| `deathmatch`, `coop`, `singleplayer`, `maxclients`, `hostname`, `timelimit`, `fraglimit`, `capturelimit` | with the game that "begin" starts |
| `skill` | with the new game that the choice starts |
| `optimize_rank`, `optimize_target` | with the optimizer's next run |

The audit was wrong about the "rules" item (it writes no `gamerules`, which nothing in this repository reads, but it sets
`singleplayer` to 0), about the texture filter's reader in the software renderer, and about several of the deathmatch flags.
Two kinds of flag apply later than the page let a player think, and were left as they are (slice H gave them a line): "allow powerups", "allow
health", "allow armor" and the ammunition of "infinite ammo" decide what lies in the map, which is settled as the map
starts (`SpawnItem`); "fixed FOV" reaches a player when they next spawn or change a userinfo setting
(`PutClientInServer`, `ClientUserinfoChanged`). The manual says so.

What a change in the console does is not always what the menu does, and the manual says it for two. `skill` is latched, so
it waits for the next new game (`Cvar_GetLatchedVars` in `SV_InitGame`). `ogg_enable 0` stops the music at once
(`OGG_Stream`), but `1` needs `snd_restart`, which starts no track (`OGG_RecoverState` has none saved): the music begins
with the next `OGG_PlayTrack`, as a level starts. The menu's item starts the level's track itself. The `allow_download`
settings are read by the client's own requests for a level's files and by a server that gives files out, and since
[FIX531](FIX531.md) for a server's `download` line too, not for one that the player types.

`tests/check-menu-audit.sh` holds it: a cvar that a row names and that has no entry, or an entry that does not say when,
fails, and so does a cvar that `menu.c` or `videomenu.c` writes by its name and that no row names, and a name in a row that
is neither a cvar nor a command. Its self-tests take the entry of `fov` away, take the statements of `crosshair` and of
`r_vsync` (behind the Audio section, whose head must not speak for it) away, write a cvar that no row names and misspell
`r_rt_ao_range` in the table; each is refused. Whether a
statement is true it cannot see: for the video pages `vidapply_the_documents_say_the_rule` compares it with the code.

Nothing was run in the app for this slice: it is read from the code.

## Slice H: what was left after the menus were laid out anew

Since slice G Metal is the only renderer in this repository ([TASK382](TASK382.md)) and the video pages are others
([`STRUCTURE.md`](../menus/STRUCTURE.md)), so the lists of the slices above name items and renderers that are gone.

- "allow powerups", "allow health", "allow armor", "infinite ammo" and "fixed FOV" say in the line at the bottom that they
  apply with the next map, or when a player next spawns. The line of the other rows is `dmflags = <number>`, as before.
  `test_deathmatch_flags_say_when` (`tests/menu/menukey_test.c`) was red without the line.
- `vidpage_every_row_applies_with_no_apply` (`tests/unit/test_gfx_saved.c`) finds the rows of the video page and of the
  pages behind it by walking them, as each of the four platforms, and moves each row that moves a step down, a step up and
  two up. It must write its setting with no restart while the page is open, and restart the renderer once as the page
  is left for the six settings that Metal reads as it starts, never for another. The rows that wait or run something are
  in `gs_no_rows`, each with its reason. Four faults were put in, and each is caught: `r_md5` taken as at once, a restart
  at each step, *vertical sync* not written, no restart on leaving. The test passed as soon as it was written: no row was wrong.
- `tests/check-menu-audit.sh` refuses a row of the table that says "read at start", with a self-test.

A vertical sync that the driver refuses, open since slice D: Metal sets a property of its layer (`rmb_set_vsync`,
`rmb_device.m`), and that call returns nothing that could refuse. No other renderer is in this repository, and only a Mac has
the item.

When Metal itself does not start, nothing is left to draw a menu with, on a Mac as on iOS: a box of the system gives the
reason and the game ends (`VID_NoRenderer`, `vid.c`). `config.cfg` keeps a preset chosen just before, but not a mode or
fullscreen that waits for its yes (`gfxleave_a_preset_stays_where_metal_does_not_start`, `try_the_engine_ends_while_it_asks`).

### Shown on macOS

A build with `-DYQ2_INPUT_PROBE`, a window of 640x480, the licensed data, keys by `in_probe script`, on a Mac without ray
tracing and HDR; the screen was locked, and the pictures are the engine's own `screenshot`. Restarts are the "refresher
initialization" lines. The build had the menu code of this slice.

- `base1`: *vertical sync*, *field of view*, *interface size* and *MetalFX...* with no restart.
- Three steps of *brightness*, Escape: one restart, and the player where they stood. *minimum light* on "advanced...", Escape:
  one restart, and the video page with the cursor on "advanced...". *fine models* there and back: none.
- *resolution* to 800x500, "apply": the question; no key: 640x480 again and the video page. The same with "yes": 800x500 stays.
- The preset Performance, Escape: one restart, `r_anisotropic` 0 to 16 and `r_md5` 0 to 1, and the game goes on.
- A copy of the Metal library under the name `mylib`, moved away before "apply" with 800x500: Metal ran, 640x480 was
  back, and the box said "The renderer did not start with this. The old setting is back: resolution".
- `q2dm1`, hosted, with a second game connected over 127.0.0.1: *brightness* and Escape, then 800x500, "apply" and Escape at the question. After each
  of them `status` lists both players.

Not shown: ray tracing's "all light" (greyed here; unit tests only), HDR, fullscreen (unit tests only), Metal that refuses a
mode or does not start (unit tests only), and the video pages on iOS: no simulator starts on this Mac.
