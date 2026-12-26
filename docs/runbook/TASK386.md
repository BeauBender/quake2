# TASK386: the settings menus in their new order, slice 3: Gamepad, its buttons, Stick tuning, Gyro

The plan is [`docs/menus/STRUCTURE.md`](../menus/STRUCTURE.md), in nine slices. Slices 1 and 2, with the platform table, the
row that switches and opens and the walk of every page that this slice uses, are [TASK384](TASK384.md).

## The pages

| page | rows before | rows now | what moved |
|---|---|---|---|
| Gamepad | 5 to 12 | 6 | "stick layout" came from Sticks; the five speeds went to Stick tuning; "alt buttons..." is behind "buttons..." |
| Buttons, before "Gamepad buttons" and "Alternate buttons" | 20 and 20, on two pages | 20 and "showing" | "showing" says which set the 20 are: "main set" or "alt set" |
| Stick tuning, before "Sticks" | 11 | 15 | the five speeds, which "show advanced" hid |
| Gyro | 10, 11, 13 or 14 | 14 | the four rows that came and went are there and grey |

"show advanced" is the one row that is gone, as the plan has it. `joy_advanced` stays registered, so a `config.cfg` keeps
its line, and nothing reads it. Every other row writes what it wrote, with the same steps and limits.

New names: "invert look" (invert pitch), "stick layout" (layout), "rumble" (rumble intensity), "turn speed" (yaw speed, and
in Gyro yaw sensitivity), "extra turn speed", "pitch speed" (in Gyro pitch sensitivity), "outer threshold", "lower
threshold", "upper threshold". Each row has a help line.

## What the gamepad lacks

`IN_Devices()` says more of the gamepad in use: `INDEV_RUMBLE`, `INDEV_GYRO` (a gyro and an acceleration sensor) and
`INDEV_GYRO_ALONE` (a gyro without one). The pages ask at every drawing; no row goes, so the cursor stays on its own.

| connected | Gamepad | Stick tuning, buttons | Gyro |
|---|---|---|---|
| a gamepad with all of it | all live | live | live, but for what another row rules out |
| one without rumble | "rumble": "this gamepad has no rumble" | live | live |
| one without a gyro | "gyro...": "this gamepad has no gyro" | live | all grey, the same reason |
| one with a gyro and no acceleration sensor | "gyro...": "this gamepad has no acceleration sensor" | live | all grey, the same reason |
| the touch sticks of an iPhone or iPad alone | "connect a gamepad with rumble", "connect a gamepad with a gyro" | live | all grey |
| nothing | all grey: "connect a gamepad" | all grey | all grey |

In Gyro "local roll" is grey outside local space, and the multiplier and both thresholds while the acceleration is off. A
gyro that was never calibrated says so on "gyro mode", the row the page opens on, and on "calibrate"; before, the line of
the whole page said it, which now belongs to the rows.

When the gamepad goes while "press a button for this action" is on the screen, the question ends: nothing could answer it.

The 20 actions of Buttons are dark by design, as on the pages of keys: the line of the page says what they wait for, or
"connect a gamepad". "showing" has its own reason.

## While a server's value is in force

"invert look" shows the sign of `joy_pitchspeed` and not its size; "pitch speed", and the two speeds of Gyro, show the size
and not the sign. A key writes the number, so what the row does not show is taken from the player's own number, also where a
server's line named the cvar (`Cvar_PlayersNumber`). It was the default's then: a player with `joy_pitchspeed -240` who
pressed "invert look" under a server's 500 was left with 120 and with no word about it. "invert look" of Mouse and keys has
the same function. What a row does show is the value in force, and a step from it is the player's, as on every page.

"lower threshold" of Gyro takes "upper threshold" with it when it goes past it. It asks the player's own number for that too: it
asked the value in force, so one step under a server's 5 wrote 25 over a player's saved 200. And "upper threshold" stops at the
player's own lower number, not at a server's: under a server's 290 one step from 100 was saved as 290, and is saved as 105.
The row that the player does not move still shows the server's value; the upper one until the lower one passes the player's own.

"reset to defaults" on Options ends as a new game does, in both sets of Buttons: a button that `default.cfg` or `yq2.cfg` binds has
the file's command, in the alternate set too, and each other one of the main set that of "gamepad's own". The files that come
with the game bind no button, so with them the main set is "gamepad's own" and the alternate set is empty.

## The two sets of buttons

`button_sets[]` in `menu.c` names both. The commands `menu_buttons` and `menu_altbuttons` open the page with their set; where
it is open with the other one it is opened anew. "buttons..." opens it with the main set. When "showing" changes, a finger
that was down before is on none of the new rows.

## Which platform has what

`platform_items[]` has no line for these four pages: every row is there on a Mac, an iPhone, iPad, Apple TV and Vision Pro.

| what | why it is there on all of them |
|---|---|
| a gamepad with its sticks and buttons | GameController is on each; SDL reads it (`third_party/SDL3/src/joystick/apple/SDL_mfijoystick.m`) |
| rumble | `haptics`: `API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0))`, GameController.framework/Headers/GCController.h:255; the visionOS 27.2 SDK has the same line, and nothing marks it as missing there. SDL asks for it on each (`SDL_mfijoystick.m:970`) |
| gyro and acceleration sensor | `motion`: `API_AVAILABLE(macos(10.10), ios(8.0), tvos(9.0))`, GCController.h:238; the same for visionOS. SDL adds each of the two if the gamepad has it (`SDL_mfijoystick.m:948`, `:951`) |

So what is missing is this device's, not the platform's, and is grey. An Apple TV with nothing but its remote has no gamepad:
the game takes the remote as keys (`SDL_HINT_TV_REMOTE_AS_JOYSTICK` is "0" in `sdl3.c`), so "gamepad..." on Options is grey
with "connect a gamepad", and so is each row of the four pages if a command opens one. The same on a Vision Pro with no
gamepad.

## Where the plan and the code differed

- The slice was asked to grey "local space" without an acceleration sensor. In the code it is the other way round: local
  space uses the gyro alone, player and world space find the ground with the other sensor (`ApplyGyroSpace` in `gyro.c`), and
  the game turns both sensors off where one is missing (`IN_Gyro_and_LED_Enabling` in `sdl3.c`). So "gyro..." is grey as a
  whole then, with its own reason. To let such a gamepad aim in local space would be a change of the input code.
- The plan greys "stick layout" never. The two flick stick layouts were hidden without a gyro. By the rule for values in a
  list they are now there as one "flick stick (n/a)", which writes nothing and gives way to the layout in force when the
  cursor leaves the row. A flick stick that is in force already stays, and can be left.
- "place the gamepad on a flat, stable surface to..." ended in three dots, which are a door's. It ends in "then".
- The page behind "buttons..." is "Buttons", as those behind "stick tuning..." and "gyro..." have their doors' names.

## The tests

`tests/menu/menupads.h`, a part of `menukey_test`: the rows of the three pages with each of six states of the gamepad, opened
with it and changed from each to each other one, with the cursor on each row; each reason; each slider's lowest and highest
value and step, and each list's values, by key, gamepad, a pinch and a tap; the 20 names and commands of each set as the commit
before this slice had them, bound and cleared by the same four ways; "showing"; the gamepad that goes during a question. The
walk of `menuwalk.h` opens the pages with a gamepad that lacks both, one with a
gyro alone, the touch sticks, and a gyro that waits to be calibrated, and skips the text over "calibrate" no more.
`tests/unit/test_menu_saved.c` holds what is saved: a key on a greyed row leaves `config.cfg` as it was, with each of five
states of the gamepad, an action cleared in one set of buttons stays in the other, and the size of a speed behind "invert
look" and the sign behind a slider are the player's own over a server's number (`menu_invert_keeps_the_players_own_speed`,
red before). `devices_are_what_sdl_and_in_touch_say` there holds `IN_Devices`, cut out of `sdl3.c`, in each of 1024 states.

19 changes to the code were tried, each against `check-video-menu.sh`, among them the four rows hidden as they were before:
each made it fail. Two of them passed at first; the pages are opened with each gamepad since then.

## Not shown

- A real gamepad that is unplugged, and one with a gyro alone; no iPhone, Apple TV or Vision Pro.
- Pictures of the pages.
