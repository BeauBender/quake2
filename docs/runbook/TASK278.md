# TASK278: a hardware keyboard on the iPad

With a keyboard attached to an iPad the game takes the bindings of the player's own `default.cfg`, as on a
desktop, with nothing to configure. Most of it was there already. Three things were missing: the touch overlay
stayed drawn, a keyboard that was disconnected left its held keys down, and a keyboard with no Esc key could not
open the menu. `S` below is `third_party/SDL3/src`. It landed together with [TASK330](TASK330.md), which replaced
this card's rule for the overlay. The runs below are of the task278 branch, before that merge.

## The open questions

1. **Does a press reach `Key_Event` once?** By `GCKeyboard` and the view's presses, yes: `pressesBegan`,
   `pressesEnded` and `pressesCancelled` send a key only when `SDL_HasKeyboard()` is false
   (`S/video/uikit/SDL_uikitview.m:561,574,587`), and a `GCKeyboard` is added with `SDL_AddKeyboard`
   (`S/video/uikit/SDL_uikitevents.m:188`). So no dedupe was added. There is a third route: the view
   controller's `keyCommands` sends the arrows and Esc with `SDL_SendKeyboardKeyAutoRelease`
   (`S/video/uikit/SDL_uikitviewcontroller.m:309-340`), as `textFieldShouldReturn` sends Return (`:661`). With
   the GC key held, SDL drops it (`S/events/SDL_keyboard.c:549-555`). A driver over the macOS build of this
   `libSDL3.a` (dummy video driver, SDL's own functions called in each order) printed:

        HasKeyboard before 0, after a GCKeyboard 1
        GC alone: down(which 7) up(which 7)
        GC down, command, GC up: down(which 7) up(which 7)
        command, GC down, release pass, GC up: down(which 0) up(which 7)
        command, release pass, GC down, GC up: down(which 0) up(which 0) down(which 7) up(which 7)
        GC down, GC up, command, release pass: down(which 7) up(which 7) down(which 0) up(which 0)

   In the last two orders a press of an arrow, Esc or Return is two. Whether a device delivers those orders is
   not known: owner step 4.
2. **Do keys work while no text input is active, and after the console closed?** Key events do not depend on
   text input: the `GCKeyboard` handler sends them itself (`SDL_uikitevents.m:190-193`). Typed characters do
   (`SDL_uikitviewcontroller.m:604`), and text input is wanted only in the console, a message or a menu's text
   field (`Touch_WantText`, `src/client/input/touch.c`). In the simulator run below text input was off and
   the bound keys ran, before and after a menu. The console of a running game was not opened and closed there.
3. **Are held keys released when the app goes to the background?** Yes, by SDL: the background takes the focus
   (`S/video/SDL_video.c:6225-6238`), and losing it queues a release of each held key before
   `SDL_EVENT_WINDOW_FOCUS_LOST` (`S/events/SDL_keyboard.c:348-355`, and `:224`). The releases run the `-`
   commands (`Key_Event`), which `Key_MarkAllUp` (`src/client/cl_keyboard.c:1610`) does not. The driver:
   `focus lost while held: down(which 7) up(which 0) focus_lost`. The same happens when the app is only
   inactive: the resign-active observer (`S/video/uikit/SDL_uikitevents.m:59,81-83`) and `sceneWillResignActive`
   (`S/video/uikit/SDL_uikitappdelegate.m:493-498`) call `SDL_OnApplicationWillEnterBackground`, which takes the
   keyboard focus as above. Owner step 6 confirms it on a device.
4. **And when the keyboard is disconnected?** They were not: `SDL_RemoveKeyboard`
   (`S/events/SDL_keyboard.c:150-170`) resets nothing (driver: `down(which 7) removed`). On iOS
   `SDL_EVENT_KEYBOARD_REMOVED` now calls `SDL_ResetKeyboard` (driver: `down(which 7) removed up(which 0)`).
5. **What stands in for Esc, the console key and F1 to F12?** A tap of the Command key alone is Esc, and Shift
   with that tap is the console, by the engine's own Shift+Esc rule (`cl_keyboard.c:1417`). The key under Esc
   on a full keyboard (`` ` ``) is the console too, where a keyboard has it (`src/client/input/sdl3.c`, the
   `SDL_SCANCODE_GRAVE` case). The function keys have no stand-in: the menu loads and saves, and any command
   can be bound to another key or typed in the console.
6. **Should the overlay stay drawn?** No. This card hid it at the first key pressed and brought it back at a
   touch. TASK330 replaced that: a connected keyboard hides it, a touch never brings it back.

## The change

- `Touch_CommandTap` (`touch.c`): press and release within 500 ms with no other key pressed between, on iOS
  only, and never when the Command key is bound. A key counts when its event names a keyboard (`which` not 0; the
  on-screen keyboard's is 0) and the window has the focus. The press is taken too: in a demo of the attract loop
  `Key_Event` turns any key into Esc, and the tap would close the menu again. A release SDL makes up when the
  focus goes names no keyboard, so Cmd+Tab and Cmd+H are no tap; nor is a release read once the focus is gone.
- `sdl3.c`: `IN_HardwareKey` hands each key event to it, in `TARGET_OS_IOS` builds only.
- `in_probe key` (test builds) names keyboard 1.

Known limits: the Controls menu cannot capture the Command key on iOS (the console's `bind COMMAND` can). A
release of Command that is read in an earlier frame than the loss of the focus is a tap: the menu is then open
when the player comes back (owner step 6).

## Proof

`make test TEST_ARGS=touch_keyboard` on 98e50829 (the tests, with stubs): `yq2test: 5 tests, 5 failed` (four of
them are left, the fifth was the overlay's). One of the red lines:

    touch_keyboard_a_command_tap_alone_is_escape: t_command(0, 1000 + TOUCH_TAP_MS) == TOUCH_TAP_ESCAPE: got 0, want 2

With the functions: `yq2test: 5 tests, 0 failed`. The mutants of `Touch_CommandTap` are in TASK330's table.

Simulator, iPad Air 11-inch (M3), iOS 27.2, `scripts/ios-sim.sh run` with `CFLAGS="-O2 -Wall -pipe
-DYQ2_INPUT_PROBE"`, `IOS_SIM_TYPE` and `--data` on a generated directory: the smoke's pictures, a generated
`default.cfg` (`bind F5`, `bind CTRL`, and an alias `d1` that says a line, which is what the console toggle runs
while disconnected) and an `in_probe` script; no `config.cfg`. `ios-sim: run ok, 1 start(s)`, no launcher crash.
The engine's log, in order:

| keys | log |
|---|---|
| F5 | `T278 f5`, once |
| Ctrl | `T278 ctrl`, once |
| Command tap | `key_dest 0` to `key_dest 3` (the menu) |
| Command tap | back to `key_dest 0` |
| Command held 120 frames | `key_dest 0` |
| Command+Tab | `key_dest 0` |
| Command tap, then Shift+Command tap | `key_dest 3`, then `T278 console toggled`, once |
| `` ` `` twice | `T278 console toggled`, once each |
| `bind COMMAND`, Esc, Command | `T278 bound command`, once, and `key_dest 0` |

The probe pushes the event past SDL's own key handling, so this run says nothing on question 1; the driver does.

In a level (a second run by the orchestrator, the same build and device type on 0f5845f4, the player's own data
in a throwaway simulator, `+map base1`, no `config.cfg`): the keys `default.cfg` binds were pressed by `in_probe`
and the player's state read before, while held and after. The arrows walked and turned, the strafe keys moved
sideways, the jump key lifted the player 22 units, the crouch key crouched and let go, the next-weapon key went
from the blaster to the shotgun, one press of the fire key took the ammunition from 100 to 99, and the inventory
opened. With the inventory open a Command tap closed it, and the next one opened the menu, as Esc does. `` ` ``
opened the console and closed it again, and the forward key walked after that. W is not bound by `default.cfg`
and did nothing. The run ended with no launcher crash.

A click of a trackpad or a mouse was, on iOS 17 and later, a mouse button and a finger that SDL makes of it as well
(UIKit takes a missing `UIApplicationSupportsIndirectInputEvents` as `YES`). Since [FIX374](FIX374.md) it is the
mouse button alone.

**Not run here:** one `Key_Event` down and up per press on a real keyboard; the keyboard-removed case in the app
(the driver shows SDL's part). No test reaches the
branches left in `sdl3.c`: the `TOUCH_TAP_ESCAPE` branch and the taken-key return were reached by the simulator
run, the `SDL_EVENT_KEYBOARD_REMOVED` case by nothing.

## Owner's steps, on an iPad with a keyboard and game data

1. Delete *config.cfg* from *Documents/baseq2*, start the game and load a level. Move, strafe, jump, fire and
   change weapon with the keys of `default.cfg`. Each press of a weapon key changes the weapon once.
2. The touch controls: the steps of [TASK330](TASK330.md).
3. On a keyboard without Esc: a Command tap opens the menu, another leaves it; Shift+Command opens the console
   and closes it. Type in the console, close it, and move again.
4. In the menu press an arrow, Return and (if there is one) Esc, quickly and slowly: the cursor moves one line,
   one screen opens, one screen closes. Two for one press is the third route of question 1.
5. Hold the forward key and switch the keyboard off (or detach it): the player stops.
6. Hold the forward key and go home with Cmd+H, then come back: the player does not run. Repeat with Cmd+Tab,
   quickly, and with the Control Center. Say if the main menu is open on return.
7. `bind COMMAND +attack` in the console: Command fires, and no longer opens the menu. `unbind COMMAND` after.
