# TASK358: on iPhone and iPad a tap on a menu item selects it

Until now a finger in a menu worked only the d-pad, OK and Back drawn over it; one on an item did nothing.
A tap on an item is now a press at that place, the press a pinch already is on visionOS
([TASK175](TASK175.md)). `S` below is `third_party/SDL3/src`.

## The way of a tap

1. `Touch_Down` (`src/client/input/touch.c`): in the menu mode a finger that lands on no control, nor between the
   four keys of the pad ([FIX505](FIX505.md)), is kept as a press, with the place where it went down.
2. `Touch_Motion`: further than 10 points (`TOUCH_TAP_SLOP`) from that place it is a press no more, wherever it
   lifts. There is no time limit.
3. `IN_TouchTapped` (`src/client/input/sdl3.c`), on `SDL_EVENT_FINGER_UP` only: brings the layout, the mode and the
   page up to date, asks `Touch_Tapped`, and turns the place into viddef pixels with `Touch_ToViddef`, the same
   conversion the controls are drawn with. So the item is the one drawn there, whatever the insets.
4. `M_Tap` (`src/client/menu/menu.c`): `M_PointerKey` at that place. The place is an argument, not a state, so the
   next click, gamepad A or Enter does what it did before. It is the player's, whatever line runs ([FIX505](FIX505.md)).

SDL gives a lifted finger the coordinates of its last motion (`S/events/SDL_touch.c`, the up branch of
`SDL_SendTouch`), so the motion events alone tell the distance. The last stretch of a very fast flick is therefore
not counted: UIKit's place of the lift is handed on (`S/video/uikit/SDL_uikitview.m:397-400`), and SDL replaces it by
the last motion's (`S/events/SDL_touch.c:457-459`). A touch that the system takes away is
`SDL_EVENT_FINGER_CANCELED` (`S/video/uikit/SDL_uikitview.m`, `touchesCancelled`) and is never asked about.

`developer 1` logs each one: `Menu tap at X Y of WxH (x y points).`

## What makes a finger no tap

| what happens while it is down | how |
|---|---|
| a menu opens over the game, or the last one closes | `Touch_SetMode` lets every finger go |
| another menu, the next page of saved games, a new list of a key preset, a warning, the delete question, a wait for a key, a message box that opens or ends, a server found, another `r_menuscale`, a window that turned at the same one, another size or side of the touch pad | `Touch_SetPage` with `M_PageNumber`: the presses go, a held control stays held |
| one of these has happened, and no frame has shown it yet | the same: each answer of `M_PageNumber` is a new one until `M_Draw` |
| the loading picture stands over the menu, or did and no frame has shown the menu since | the same ([FIX505](FIX505.md)) |
| the safe rectangle moves or changes its size | `Touch_SetLayout`: the picture moved under the finger |
| the controls are hidden (a controller is connected) | `Touch_SetShown` lets every finger go |
| the console or a chat message is up when it lifts | `IN_TouchTapped`: a menu only |

A finger that was down before is not taken up again: it has to lift first. The buttons of the touch pad have the same
rule since [FIX505](FIX505.md): the press of a held one reaches the menu only on the page that it began on, but for Back
([FIX513](FIX513.md)) and the Menu button, which is Esc.

**A warning, a question, a wait for a key.** In these places a select changes what the next select or key does, and
no page opens. Each keeps that in a flag, and `M_SetArmed` (`menu.c`) alone changes such a flag, which counts as a new
page, begun or ended:

| where | flag | what the next select or key does |
|---|---|---|
| the optimizer's page, "run" | `s_opt_armed` | ends the running game |
| the preset actions, "fit to this Mac" | `s_gfx_fit_armed` | ends the running game |
| the load and the save page, after the delete key | `menukeyitem_delete` | deletes the saved game |
| the two keyboard and the two controller binding pages | `menukeyitem_bind` | is bound to the action |

Without it a second finger that was down before "ENDS the game" was shown confirmed it, even from beside the item, as
the longer name grew under it. `tests/check-menu-audit.sh` fails on such a flag that is changed another way; its
header says what it cannot see. The quit question and the start of an upscale run are pages of their own, and so is
the optimizer's result after a run that ended with one; where the screen was open already and the run fails, its rows
move with no new page, and only "back" is live.

"fit to this Mac" now takes its warning back when another item becomes the current one, as "run" always did. A tap
comes back to it from anywhere, and would have ended the game with no warning on the screen. Someone who leaves it and
comes back with keys is warned again too.

**What no frame has shown** takes no tap either. In one long frame a finger can lift, come down and lift again: the
second tap would confirm a warning that was never drawn, or write a saved game through a message box that is still on
the screen but whose time is over. `M_Draw` notes what it shows, and `M_PageNumber` compares. "Down before the page was
shown" is judged when the event is read, so a finger that lands in the rest of the frame that drew the change counts
as a new one.

**A message box** ends by its time, with no key and no new page. On the save page the row behind it writes a saved
game with no question, so a finger that went down on the box and lifted after it would have overwritten one.
`M_PageNumber` looks at the count of the boxes opened and at whether one is up. What lay behind a box that ended by its
time counts as shown a quarter of a second later than its first frame ([FIX505](FIX505.md)), for a finger that was on its
way to the box.

**A server found** makes a row of the server list live that did nothing before, and joining one ends the game that
runs. It counts only while that list is on top, and not under a box, where a tap closes the box whatever the row.

**A key preset's list** is replaced under "apply" when a key was bound since it was drawn
([TASK337](TASK337.md), slice 3).

**The menu scale**, which a server's line can change too, moves the rows under a finger.

**A turn** moves them as well, in the frame after it ([FIX207](FIX207.md)). A finger that was down before loses its tap
with the safe rectangle. One that comes down between the turn and that frame has not seen the menu where it is about to
be: `M_PageNumber` compares the window's size too, which the scale alone does not tell when `r_menuscale` is set, and
the safe rectangle, which a half turn can move alone (`test_tap_turned`, [FIX458](FIX458.md)).

**Looked at and left**, since a press there loses nothing of the player's: a list shows one value and never opens, and
the one page with items that scrolls, a key preset's list, keeps "apply" for the whole list; a field in edit keeps its
text; the rows of the upscale pages that go live or grey open a page or fetch the model, and "cancel" turns into "back"
when a run ends, and moves, alone on its page, when the text above it takes another number of lines; the video menu is
built again after "reset" with the same rows, and the optimizer's rows that go live with a result, or move when its text
takes another number of lines, write settings, or a preset, only.

## What a tap does

| on | effect |
|---|---|
| an item | Enter on it; a greyed one takes the cursor and refuses, as it refuses Enter |
| a slider | one step towards the finger |
| a list | the next choice, after the last the first; it shows one value, so there is no side to tap |
| a text field | it becomes the current item, and the on-screen keyboard comes as it does with the pad |
| no item | nothing |
| anything, while a message box is up | the box closes, and nothing else happens |
| the saved game about to be deleted | yes; anywhere else is no |
| a screen that waits for a key | the wait ends, nothing is bound |
| the d-pad, OK, Back, the console button | what they did; never the item under them |
| between the four keys of the d-pad | nothing ([FIX505](FIX505.md)) |

**A wait for a key.** The tap is passed on as Esc, wherever it is. On the two controller pages and on the
multiplayer keys page every button of the touch pad would itself be bound, OK and Back too, so with touch alone these
three had no way out of a wait begun by mistake. On the keys page OK and Back end it and bind nothing. The mouse button,
which is what a click gives there, would have bound `MOUSE1`. The tap that begins the wait cannot end it, and nor can a
finger that was down before.

**Quit** is greyed on iOS, so a tap on it takes the cursor and no more. The credits, the quit question, a cinematic
and the console have no items; there a tap does nothing, as before.

**The on-screen keyboard** covers the lower part and moves nothing. SDL moves the view only when a text input area is
set (`S/video/uikit/SDL_uikitviewcontroller.m`, `updateKeyboard`), and the engine sets none. The touch coordinates and
the safe area stay as they are, and a tap above the keyboard hits what is drawn there.

## Where a tap works

- Wherever the controls of a menu are shown: touch alone, and with a hardware keyboard. With `in_touch 0` too, as
  the pad, OK and Back stay there (with a hardware keyboard and `in_touch 0` they are hidden, and a tap does nothing).
- Not with a physical controller: the controls are hidden and no finger is followed ([TASK330](TASK330.md)).
- Not with a Pencil: SDL makes a mouse button of its press and then a finger event as well (`S/events/SDL_pen.c`). The
  button is Enter on the current item, as before; both would act twice.
- iPhone and iPad only. Elsewhere there is no touch pad (`Touch_Supported`), and `IN_TouchTapped` returns first.

A row of a menu is 10 menu pixels high, about 10 points on an iPhone. `r_menuscale` makes it larger.

## Proof

Host tests, and real taps in two simulators ("In the simulator"). No device has run it.

| tests | red, e8b189c7a (stubs that do nothing) | with the change, 737badb8f |
|---|---|---|
| `make test TEST_ARGS=touch` | `84 tests, 5 failed` | `84 tests, 0 failed` |
| `tests/check-video-menu.sh`, `menukey_test` | `1196 checks, 572 failed` | `1197 checks, 0 failed` |

One of the five red unit tests is no tap's: the third row of the portrait buttons against the strip, an assertion
added to TASK240's grid test, missed at 40 x 41 points by rounding alone. It allows 0.01 points now, as its
neighbours do.

- `tests/unit/test_touch.c`, `touch_tap_*`: the recogniser by itself, in every window shape of the file.
- `tests/menu/menukey_test.c`, `test_tap_*`: the real `touch.c`, `menu.c` and `qmenu.c` from a finger's points to the
  item. The windows are an iPhone 17 and an iPad in landscape and in portrait with their insets, and one with four
  different insets. The test repeats the steps of `IN_TouchTapped`, since `sdl3.c` cannot be linked there.
- `tests/check-input-sites.sh`, rule 10, holds those steps in `sdl3.c` by its text: 63 mutants refused, 16 of them new.

Two reviews found more, each shown red on the sources before its fix by `menukey_test`:

| tests | red | with the fix |
|---|---|---|
| `test_tap_message_box`, `test_tap_server_found` | 775f3b192: `1251 checks, 42 failed` | `1251 checks, 0 failed` |
| `test_tap_warning`, with the real `videomenu.c`, for "run" and for "fit to this Mac"; `test_tap_not_shown_yet`, `test_tap_scale_changed`; a server found on another page | 89eba5ab7: `1551 checks, 104 failed` | `1551 checks, 0 failed` |

A third review found a fault in the tests: before a frame is drawn nothing is a tap, so a check that a tap does
nothing cannot fail there. The one for the d-pad, OK, Back and the console button was such a check. Each now draws a
frame first, but for those whose name or comment says that they are about what no frame has shown.

Mutants, each built in a scratch copy and run with the `touch_tap_*` tests and `menukey_test`: 44, all killed.

- `touch.c`, 20. The distance: exactly 10 points too far, not looked at, across alone, down alone, a way that is no
  number taken as short, measured from the last place. A tap in the game, on a control, by a second finger on a held
  one, on hidden controls; a place that is no number; x and y exchanged; any finger's press; presses that fill the
  room of the controls. A press kept by a reset, a moved safe rectangle, a new page and a lift; the new page letting go
  of the held controls too; the page not remembered.
- `menu.c`, 9. The waiting key gets the button; a tap outside the menus; the place kept, or the last button's place
  used; Enter on the current item; yes to the delete question anywhere; no other page after one left, one opened, the
  next saved games.
- What the reviews found, 15. A flag changed, or cleared, that is the same page; "run" or "fit" armed without
  `M_SetArmed`, or still armed when another item is the current one; the page, the boxes opened, a box's end or the
  scale not looked at; taps on what no frame has shown, or that began before the frame that shows it; a server found
  not counted, counted under the box, or counted on any page.

Every check that a tap or a press does nothing, in these two and in `videomenu_test`, was then matched with a mutant
that fails it, 30 more among them. Most need one fault; where several guards hold the same thing it takes all of them
at once: a stick held as a menu opens (the mode, the page and the control, 3), a control held over a change of page
(2), a turn of the window (2), a greyed slider (2).

## In the simulator

Run on 2026-12-24 at `6249993e6`, the commit of this change on `main`: an iPhone 17 and an iPad Air 11-inch
(M3), both simulated, iOS 27.3 (24C64), Xcode 27.3 (27C47), in landscape. So the event path of `sdl3.c` has run there:
SDL's finger events, the window's real safe area, the on-screen keyboard over a text field.

Every row of the table below came out as it says, on the iPhone (`in_touch 1`). On the iPad (`in_touch 0`, `in_probe
nokbd 1`) the first three rows were run, with the same result. The taps were XCUITest presses of 0.15 s. A first round
on the iPad did not count: the simulated device had not been turned, so the points of XCUITest arrived rotated.

"customize controls" loses keys where the item has two. `bindlist` stays the same for an item with one key
("backpedal"). For one with two ("walk forward": the up arrow and `MOUSE3`) both are gone after the wait, and nothing
is added: `KeyBindingFunc` (`src/client/menu/menu.c`) clears an action that has two keys as the wait begins, so any way
out of the wait loses them. By the code Enter does the same (read, not run). It is no fault of the tap, but a tap
elsewhere ends a wait easily. It is a card of its own, FIX526 (#1622).

Not run: the two checks at the end that need a real device, and a tap in portrait, in which the app opens since
[FIX207](FIX207.md).

An earlier try, on 2026-12-21 with iOS 27.2, ended before the app was installed: new devices did not finish booting on
the build host (`simctl bootstatus` stayed at "Waiting on Data Migration", plugin `com.apple.addressbook.migrator`).

To run it again, on an iPhone 17 and on an iPad Air 11-inch (M3), in landscape (turn the device first: the app opens as it is
held, and a new simulator is upright):

    CFLAGS="-O2 -Wall -pipe -DYQ2_INPUT_PROBE" IOS_SIM_TYPE="iPhone 17" IOS_SIM_RUN_SECONDS=900 \
      scripts/ios-sim.sh run --out DIR --data DATA \
      --launch "+set developer 1 +set in_touch 1 +set s_initsound 0 +in_probe script watch.txt"

`DATA/baseq2` holds the paks. `watch.txt`, in one of them, is `menu_main`, `wait 60`, then some 500 times `menu_probe
state`, `sensitivity`, `crosshair`, `cl_run`, `wait 30`, and `quit`. The taps come from an XCUITest that attaches to
`org.yquake2.quake2` on the device the script names, or from a hand on the Simulator's window. On the iPad use
`+set in_touch 0` and make `in_probe nokbd 1` the first line of `watch.txt`: the simulator lists a keyboard of its own,
which hides the pad while `in_touch` is 0.

Each tap that counts must log one `Menu tap at ...` line, and the next `menu_probe:` line must show:

| tap | must show |
|---|---|
| each of the five items of the main menu, Back in between | the item's page; for quit, which is greyed, the cursor on it |
| beside the items | a `Menu tap` line, the same screen and cursor |
| the pad's down key | no `Menu tap` line, the cursor one further |
| options, "mouse speed": right of the knob twice, then left of it | `sensitivity` up, up, down by one step |
| options, "crosshair", twice | `crosshair` one choice further each time |
| a drag of 40 points from "always run" | no `Menu tap` line, `cl_run` as before |
| "always run", held still for 1.5 s | one tap, `cl_run` changed |
| "customize controls", an item, then another item | `bind mode`, then none, and `bindlist` as before where the item has at most one key |
| multiplayer, "join network server", "address book", the third field, then the first | the cursor on them, the on-screen keyboard up, and no new `Screen:` line with other insets |

On a device, besides: a finger held on the move stick while someone presses the menu button, then lifted, selects
nothing; and with a controller connected a tap does nothing.
