# TASK330: the touch controls are shown only while touch is the only input

Asked for by the owner on an iPad with a hardware keyboard: the on-screen controls stayed drawn over the game.
`S` below is `third_party/SDL3/src`. It landed together with [TASK278](TASK278.md), whose rule (a key pressed
hides the overlay, a finger brings it back) it replaces: a trackpad click was a mouse button and a finger as well on
an iPad (the button alone since [FIX374](FIX374.md)), and what counts is what is connected.

## The rule

`Touch_Shown` (`src/client/input/touch.c`), asked on every frame, finger event and draw:

| connected | in the game, the console, a message | in a menu |
|---|---|---|
| touch alone | shown | shown |
| a hardware keyboard, or several | hidden | shown |
| a physical controller, with or without a keyboard | hidden | hidden, as before: the controller drives the menu |

Hidden (`Touch_SetShown`): not drawn, every finger is let go, and one that goes down is not followed. So a held
control is released, and a finger already on the glass presses nothing when the controls return.

- **The virtual gamepad** is not a controller here: the fact is `touch_in_use`, set when the pad the engine opened
  is the touch pad. If SDL lists a controller that `IN_Controller_Init` never handles (the #1133 case), the
  controls stay. When it runs and `SDL_OpenGamepad` fails, it still skips the touch pad because a physical
  gamepad is listed (`src/client/input/sdl3.c`, "Skipping the touch controls"), so no controls are shown, as on main.
- **The on-screen keyboard** does not count. On iOS `SDL_HasKeyboard` is true only for an entry of
  `SDL_AddKeyboard` (`S/events/SDL_keyboard.c:120,172`), and the UIKit driver adds one only for a `GCKeyboard`
  (`S/video/uikit/SDL_uikitevents.m:188`). The on-screen keyboard sends its keys as `SDL_GLOBAL_KEYBOARD_ID`
  (`S/video/uikit/SDL_uikitviewcontroller.m:588`) and adds none. The only other caller in an iOS build is the Xbox
  chatpad (`S/joystick/hidapi/SDL_hidapi_gip.c:1250,2463`), which is a real one.
- **Nothing is kept from an event**: the keyboard list is read each time, so a change that SDL learns of when the
  app returns from the background is followed. If SDL loses a keyboard that is still there, the controls come
  back, the safe side.
- **A controller that is plugged in** takes over after a countdown of 100 updates. The controls go at once
  (`pad_coming`), while the touch pad is still open: SDL sends button events only for an open gamepad
  (`S/joystick/SDL_gamepad.c:475`) and closing one sends none (`:4303`), so a trigger held through the swap would
  have kept firing. In the first countdown after the start the engine opened nothing and the controls stayed, until
  [FIX331](FIX331.md): a controller that comes in it is one that is plugged in.
- **A stick's return to rest** is dropped by `IN_Update` in a menu or a pause. Hidden controls send no later one,
  so `IN_TouchSend` rests the sticks itself.
- A pin run (FIX48) asks for no keyboard and draws what it drew.
- macOS, tvOS and visionOS: the keyboard is asked for under `TARGET_OS_IOS` only, and the touch pad is attached
  nowhere else (`Touch_Supported`).

Known limit: with a keyboard that has no Esc key and the Command key bound, no key opens the menu until one is
bound to `menu_main`. Disconnecting the keyboard brings the Menu button back.

## Proof

Red, b737ebd4d (the tests with stubs that keep the old behaviour), `make test TEST_ARGS=touch`:
`yq2test: 52 tests, 4 failed`. With the rule, 50bb441ea: `yq2test: 52 tests, 0 failed`.

23 mutants of `touch.c` on 50bb441ea, each built in a scratch copy and run with `TEST_ARGS=touch`; 22 killed:

- `Touch_Shown`: each of the touch pad, the coming controller and the keyboard ignored; a keyboard that hides the
  menu's controls too; the menu term inverted.
- `Touch_SetShown`: no release on hiding; a release on every call; never hidden; never shown again.
- `Touch_Down` that follows a finger while hidden; `Touch_Drawables` that draws while hidden.
- `Touch_CommandTap` (TASK278): other systems too; a chord, a second Command key, a chord at the release; a bound
  key taken, or bound meanwhile; a press or a release that names no keyboard; no time limit, the limit off by
  one; the held state not cleared. The survivor drops `ms >= t->ms`: the difference is unsigned, so an earlier
  time is over the limit anyway, and the mutant changes nothing.

Simulator, 50bb441ea, iPad Air 11-inch (M3), iOS 27.2, `scripts/ios-sim.sh run` with `CFLAGS="-O2 -Wall -pipe
-DYQ2_INPUT_PROBE"` and a pak of generated pictures and an `in_probe` script, `developer 1`:
`ios-sim: run ok, 1 start(s)`, `launcher: no crash`.

| step | the engine's log | the engine's own screenshot |
|---|---|---|
| the start, `key_dest 0` | `Touch controls hidden: keyboard 1, controller 0.` | no control |
| `menu_main`, `key_dest 3` | `Touch controls shown: keyboard 1, controller 0.` | the d-pad, OK, Back and the console button |
| Esc, `key_dest 0` | `Touch controls hidden: keyboard 1, controller 0.` | not taken |
| `in_probe pad`, 200 frames | `Gamepad in use: 'Gamepad', the touch controls are idle.` | no control |

`keyboard 1` is the simulator's own: `simctl create` and `boot`, with no Simulator window, gave a device on which
SDL has a `GCKeyboard`. `simctl` has no command that takes it away, so the drawn overlay of the game **without** a
keyboard, and a keyboard connected or removed while the game runs, were not shown in the simulator. It follows
that the touch controls of the game can no longer be pressed or seen in a simulator run like this one. The same
simulator has a gamepad of its own, which appeared within the first countdown and did not hide anything until
`in_probe pad` started the next one.

No test reaches these branches of `sdl3.c`: that `keyboard` is asked for and the input gate beside it and
`pad_coming` in `IN_TouchShown` (the run above reached the first), the rest of the sticks in `IN_TouchSend`, and
`SDL_EVENT_KEYBOARD_REMOVED`.

## Owner's steps, on an iPad with a keyboard

1. Start with no keyboard and load a level: the controls are drawn and work.
2. Attach the keyboard: they go. Tap the glass: nothing happens and they stay away. A click of the trackpad fires
   ([FIX374](FIX374.md)).
3. Open the menu: its d-pad, OK and Back are drawn and can be touched. Go back to the game: they are gone.
4. Detach the keyboard: they are back at once. Do steps 2 and 4 again with the app in the background in between.
5. Hold the move stick and fire while someone attaches the keyboard: the player stops and the weapon too.
   Keep the fingers down, detach it: nothing moves until they are lifted and put down again.
6. Start with the keyboard attached: no controls from the first frame of the game.
7. With a controller that the game sees (#1133), connect it while fire is held: the controls go, the firing stops;
   turn it off: they come back.
8. With a Bluetooth keyboard as well as the attached one, remove one: note whether the controls stay hidden.
