# TASK359: the touch controls reach the inventory, the help computer and the previous weapon

A player with only a touch screen could open neither the inventory nor the help computer (the card's "mission
computer") in the game, and could go forward through the weapons but not back. The inventory and the previous weapon
were bound to gamepad buttons that no zone of the touch overlay pressed, and the iOS first start did not bind the help
computer's button either, so the console was the only way.

## What changed

- Three zones in the game's mode, in both layouts (`Touch_MakeLayout`, `src/client/input/touch.c`): `TZ_INVEN` presses
  the pad's view button, `TZ_HELP` its d-pad up and `TZ_PREVWEAP` its left shoulder. The keys' bindings do the rest, so
  a rebound button does what the player bound. The menu mode and its zones are as they were.
- The iOS first start binds `DP_UP` to `cmd help` too (`pad_touch_keys`, `src/client/input/padmap.c`). The other
  two keys were in that list already.

## The layout

With `t` the height of the strip at the top and `b`, `p` a button and the pitch, all as in the [TASK240](TASK240.md)
runbook:

- The strip reads, from the left: inventory, menu, console, help computer (mirrored: the other way round). The two new
  ones stand `0.25 t` outside the old two, so the four span `5 t`. In portrait `t <= 0.2 W`, so they fit at every scale.
  In landscape they fit in a window at least 440 points wide; a smaller, nearly square one makes the two new buttons
  narrower, `0.5 W - 1.5 t` and never below `0.5 t`. No device's window is that small.
- The previous weapon is one pitch above the next weapon and as large as it is: in landscape in the empty corner of the
  two columns, beside use item; in portrait the third row of the left column.

Points on an iPhone 17 at scale 1, not mirrored:

| zone | landscape (safe area 62, 0, 750x382) | portrait (safe area 0, 62, 402x778) |
| --- | --- | --- |
| inventory | 327, 0, 44x44 | 91, 62, 44x44 |
| help computer | 503, 0, 44x44 | 267, 62, 44x44 |
| previous weapon | 721.8, 245.6, 44x44 | 0, 501.9, 44.2x44.2 |
| next weapon, as before | 721.8, 291.8, 44x44 | 0, 548.3, 44.2x44.2 |

The portrait column is for SDL's own safe area. The app also keeps clear of the rounded corners ([FIX421](FIX421.md))
and has 18, 62, 366x778 there ([FIX207](FIX207.md)): the strip stays where it is, the previous weapon is at 18, 520.6
and the next weapon at 18, 566.8, both 44x44.

At `in_touch_scale` 0.5 the three are 22x22 points in landscape there, like every other button, and 44x44 in portrait;
at 2 they are 88x88 in landscape, and in portrait the strip's are 80.4x80.4 and the previous weapon 88.4x88.4.

Nothing gave way. A throwaway program linked `touch.c` of the base (`14bafa00c`) and of this card and compared the
sticks, the seven old buttons, the menu mode's zones and the stick radius over windows of 40 to 1600 points each way, 13
scales from 0.5 to 2, mirrored and not: 823,316 layouts, 410,592 of them portrait, 0 differ. For landscape the suite
holds this (`touch_landscape_and_square_layouts_are_byte_for_byte_the_base`, whose frozen copy is unchanged; the three
new zones are left out of its comparison).

A thumb in a fight is on a stick, fire, jump or crouch. The strip is above the sticks' zones and in the middle of the
width; the previous weapon touches no stick zone and is two rows above fire (landscape) or crouch (portrait).

## An existing configuration

The first start does not run again, so a `config.cfg` written before this card has no binding for `DP_UP`, unless the
player or the first physical controller made one, and the help computer's button prints "DP_UP (258) is unbound, hit F4
to set." The inventory and the previous weapon work, since those keys were bound before. Four ways to bind it; without
a controller none happens by itself:

- by touch: controls menu, "customize gamepad", "customize buttons", "help computer", OK, then the d-pad's up;
- `bind DP_UP "cmd help"` in the console;
- controls menu, "presets & defaults", "the controller's defaults", "apply" ([TASK337](TASK337.md)): it writes the whole
  default table, so a button that the player bound to something else changes too; the page lists each one first;
- the first physical controller that is connected fills it (`joy_autobind`), if no button was bound to something else.

Nothing was added to bind it silently: a start cannot tell a key that was never bound from one the player unbound.

## The inventory by touch

A tap opens it and a second tap closes it: `inven` is a toggle in the game (`Cmd_Inven_f`, `src/game/g_cmds.c`). With it
open, the use button uses the item that is selected (`invuse`). This card alone gave touch no way to move the selection:
`invprev` and `invnext` are on the d-pad's left and right, which none of its zones presses and its first start does not
bind. [TASK364](TASK364.md), which lands with it, closes that gap.

## Tests

`make test TEST_ARGS=touch`, `padmap` and `keybind`. The layout tests of TASK240 and TASK277 were extended, not doubled:
the form-factor table has the largest iPhone in portrait, Split View on the largest and the smallest iPad and a square;
its scales are now 0.5, 0.75, 1, 1.25, 1.5 and 2; the small landscape test also runs a grid of 540 windows from 40 to
1626 points wide, a square down to a third as high; and every label is measured in the pixels it is drawn in, at every
scale. New: `touch_the_added_zones_are_in_the_strip_and_above_the_next_weapon`, and
`padmap_every_touch_zone_presses_a_key_the_first_start_binds`, which presses each zone of the game and looks its key up
in the first start's list.

Red first, with the zones declared but not laid out, pressed, drawn or bound: 23 of 80 touch tests, 3 of 10 padmap
tests and 2 of 27 keybind tests failed ("zone 9 presses key -1, which the first start leaves unbound").

Each mutant was applied alone and the file restored; names are without `touch_`:

| mutant | killed by |
| --- | --- |
| the strip's two new buttons never narrowed | `small_landscape_rectangles_keep_every_button_inside_and_apart` |
| half as wide as the strip is high | `the_added_zones_are_in_the_strip_...`, `portrait_button_is_at_least_44_points_at_every_scale` and three more |
| the inventory laid over the menu button; the help computer over the console button; the inventory below the strip | `every_form_factor_zones_lie_in_...`, `the_added_zones_...` and five or six more |
| landscape: the previous weapon a row higher; on the look stick | `every_form_factor_zones_lie_in_...`, `the_added_zones_...` and more |
| portrait: the previous weapon on use item; a row higher | `portrait_zones_lie_in_...`, `the_added_zones_...` and three more |
| landscape: the next weapon moved up by a fiftieth of a button | `landscape_and_square_layouts_are_byte_for_byte_the_base`, `the_added_zones_...` |
| the right shoulder for the left; d-pad down for up; Start for the view button | `buttons_press_on_down_and_release_on_up`, `a_change_of_mode_lets_every_finger_go`, `padmap_every_touch_zone_...` |
| the help computer not drawn | `drawables_at_rest_...` and eight more |
| the label "Inventory" | `every_label_fits_its_rectangle_at_the_smallest_scale`, `every_form_factor_each_drawn_button_...` |
| a change of mode keeps the fingers | `a_change_of_mode_lets_every_finger_go`, `a_stick_without_a_finger_keeps_no_value` |
| `DP_UP` left out of the first start's list | `padmap_every_touch_zone_...` and four more |

## In the engine

Not at first on the iOS simulator: on 2026-12-21, after an update of the host to macOS 27.3.1 (Xcode 27.2), no iOS 27.2 device
that `scripts/ios-sim.sh run` created finished its first boot. Three, on both installed runtimes (iPhone 17 and iPhone
Duo), stayed in the system's data migration ("AddressBookLegacy.migrator") to the limit of 240, 300 and 900 seconds. A
fourth went on after the process of that migration was ended by hand, reported "Data Migration Failed", and then the app
printed nothing in 240 seconds, so that run says nothing about the app. On 2026-12-23, with iOS 27.3, the iPhone 17
simulator booted, and the script that [TASK364](TASK364.md) describes ran there at `a90ab4b09`: what each tap does is
in the table of the script.

What was run instead: a throwaway macOS build of this change with the input probe (`-DYQ2_INPUT_PROBE`) in which
`Touch_Supported` says yes, the first start's bindings are compiled in and the probe's finger goes to the engine's own
window. The software renderer, SDL's `dummy` video driver (no window on a screen), the owner's data, `base1`, a fresh
configuration, and a window of the iPhone 17's safe area in points, 750x382 and 402x778. A finger is
`in_probe finger`, at the centre of the zone, so `IN_TouchEvent`, the virtual gamepad, the key's binding and the game
all run. From `in_probe state` (layouts 2 is the inventory, 1 the help computer) and the bindings' own output:

| tap | what the log shows |
| --- | --- |
| at the start | `BTN_BACK` "inven", `DP_UP` "cmd help", `SHOULDR_LEFT` "weapprev", layouts 0 |
| inventory, and again | layouts 2, then 0 (both windows) |
| help computer, and again | layouts 1, then 0 (both windows) |
| previous weapon, twice, after `give all` | `v_blast`, then `v_bfg`, then `v_rail` |
| next weapon | `v_rail`, then `v_bfg` |
| the three, bound to `echo` by the player | "mine: view", "mine: up", "mine: left shoulder", and nothing else happens |
| inventory open, then use item (`invulnerability` given and selected) | layouts stays 2; in the frames the item leaves the list and its timer runs |
| help computer, with a `config.cfg` that does not bind `DP_UP` | "DP_UP (258) is unbound, hit F4 to set.", layouts 0 |
| on the "customize buttons" page: up three times, OK, up | `DP_UP` "cmd help"; Back, and the help computer opens and closes |

In that build's frames at scale 1, in both windows, mirrored and not, the buttons and labels are where the table above
puts them, and the open inventory and help computer leave the strip free. The strip's left half can lie over the
console's notify lines when one is longer than about 30 characters; the menu button already did.

Not shown: a finger on a device or on the simulator's own screen (the script's finger is the probe's), and the three
in the portrait window of an iPhone, in which the app opens since [FIX207](FIX207.md). The app asks for the whole
screen (`UIRequiresFullScreen`), so the Split View rows of the tests are made up.
