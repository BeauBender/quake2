# TASK364: an item is chosen in the open inventory by touch, and with the first start's bindings on a controller

[TASK359](TASK359.md) gave the touch controls a button for the inventory. The use button used the selected item, but
nothing on the screen moved the selection, so a quad damage could be used only when the game happened to have it
selected. The first start of iOS, tvOS and visionOS bound no button to `invprev` or `invnext` either.

## What changed

- While the inventory is open, the previous weapon button is labelled `^` and presses the pad's d-pad left (`invprev`),
  and the next weapon button is `v` and presses its d-pad right (`invnext`). `Touch_SetInven`
  (`src/client/input/touch.c`) holds that state. No zone moves or is added, and no other button or stick changes.
- `IN_TouchSync` (`sdl3.c`) sets it on every finger event and drawn frame, from the bit of `STAT_LAYOUTS` by which
  `SCR_UpdateScreen` draws the inventory. So the two are `^` and `v` exactly while the list is on the screen.
- The first start binds `DP_LEFT` to `invprev` and `DP_RIGHT` to `invnext` (`pad_touch_keys`, `padmap.c`), over no
  binding, and only without a `config.cfg`, like the rest of that list.

## Why this design

The two buttons stand one above the other in both layouts, beside or across from use item, and the list runs the same
way: `invprev` is up and `invnext` down, round the ends. `^` and `v` are the labels of the menus' pad, where the player
has already moved through a list with them; one character fits the smallest zone at every scale. While the list is open
the player gives up changing the weapon by those two, but the weapons are in the list.

Not taken:

- Two new zones: they need a place in both layouts that is free in every window, for buttons seldom drawn.
- A tap on a line of the list: the game has no command that selects an item by number, so the client would have to send
  the right count of `invnext`; the list also lies over both sticks' zones, and at the default HUD scale its lines
  are at most 16 points high.
- "Next" and "Prev" as they were, with the other meaning: the player could not tell which of the two they have.
- Letting every finger go, as a change of mode does: the inventory does not pause the game, so a player who opened it
  while running would stop.

## What happens in between

- **A tap before the server's answer.** The state is the server's, so for the time of the answer after a tap on Inv the
  two buttons still say Prev and Next, and change the weapon. After the tap that closes it they say `^` and `v` a
  moment longer and move the selection, which the game does with the list closed as well. What is pressed is always
  what the label drawn says, but for a frame on which the answer arrives: a finger that lands in it gets the button's
  new meaning under the old label. A server can make that frame recur, by opening and closing the list again and again.
  The swap stays within each button's own pair: Prev with `^`, and Next with `v`.
- **A finger that is held.** When the state changes, a finger on one of the two is let go: the pad sends the release of
  what it pressed, so a `+` command bound there ends, and the finger must lift before it presses again. A finger
  anywhere else is held on.
- **A menu, the console or a message** has its own zones, as before. A finger where the game has the inventory, the help
  computer or a weapon button taps the menu ([TASK358](TASK358.md)), unless a control of the menus' pad is there. The
  list opening or closing behind the menu takes neither a tap nor a held control away, and a finger that is on one of
  those buttons as a menu opens taps nothing (`touch_tap_where_the_game_has_the_added_buttons`).
- **Death** in a deathmatch shows the scores and closes the list, so the two are the weapon buttons again. In single
  player and coop the game leaves the list open, on the screen and for the two buttons, until the respawn or the load.
- **A mod.** The client draws the inventory by the same bit, so a mod that sets it gets the list and `^` and `v`
  together. A menu that a mod draws as a layout (bit 1) leaves the two as they are. Both commands go to the game as
  text. The game module here knows both; it answers a command that it does not know as a chat line, so that is the
  worst a module without the two that is made from it would do.

## A controller

The d-pad's left and right were free: the table of the default mapping (doc/020) had them as `invprev` and `invnext`
already, and nothing else used them in the game. So no button changes its meaning on a controller. What a pad does
with them, before this card and now:

| start | before | now |
| --- | --- | --- |
| macOS, no controller button bound by the player | the first controller that is opened gets the whole table (`joy_autobind`) | the same |
| iOS, tvOS, visionOS, no `config.cfg` | unbound, until a controller is opened and `joy_autobind` fills the table | bound by the first start |
| the same, but the player bound another controller button first | unbound: `joy_autobind` then fills nothing | bound by the first start |
| any start with a `config.cfg` | what it says | the same |

tvOS and visionOS have no touch controls (`Touch_Supported`), so there the two are a controller's alone. The Siri
Remote is keys, not a pad ([TASK23](TASK23.md)), and is not affected.

## An existing configuration

Nothing in it changes. Without the two bindings `^` and `v` print "DP_LEFT (260) is unbound, hit F4 to set." (261 for
`DP_RIGHT`). To bind them: `bind DP_LEFT "invprev"` and `bind DP_RIGHT "invnext"`; or on the "customize buttons" page,
"prev item", OK, the d-pad's left, and "next item", OK, its right.

## Tests

`make test TEST_ARGS=touch`, `padmap` and `keybind`. The table of the zones' buttons and labels
(`touch_buttons_press_on_down_and_release_on_up`) runs with the inventory closed, open and closed again.
`t_same_open` holds, in every window, scale and mirroring of TASK359's layout tests, that the layout with the inventory
open is `Touch_MakeLayout`'s byte for byte, so what they show of overlaps and the safe area holds then too; the test
that hits every drawn button also runs with it open. New:
`touch_the_inventory_lets_go_of_the_two_buttons_it_changes_alone`.

Red first, with `Touch_SetInven` keeping the state and nothing reading it: 2 touch, 3 padmap and 2 keybind tests failed
("got 512, want 8192": the left shoulder for the d-pad's left).

Each mutant was applied alone and the file restored. `T` is the table's test, `H` the new one, `P`
`padmap_every_touch_zone_presses_a_key_the_first_start_binds`:

| mutant | killed by |
| --- | --- |
| the held fingers are not let go; every finger is; only when it opens; only when it closes; on every call | `H` |
| d-pad left and right exchanged; the buttons do not change; use item changes too | `T`, `H`, `P` |
| the buttons are the open ones always | `T`, `H`, `P`, `touch_a_change_of_mode_lets_every_finger_go` |
| the labels exchanged; they do not change; they are the open ones always | `T` |
| the label "Item up" | `T`, `touch_every_form_factor_each_drawn_button_...` |
| a zone moves by a point when it opens | the two `touch_every_form_factor_...` tests of the zones, both grids of sizes |
| `DP_LEFT`, or `DP_RIGHT`, left out of the first start | `P` and four more |
| the look stick dead while the list is open | `H` |
| behind the menu the list opening takes a tap away; the menu takes a finger on the hidden buttons as theirs | `touch_tap_where_the_game_has_the_added_buttons` |

The line of `IN_TouchSync` is in no unit test (`sdl3.c` is not linked there); the run below is what shows it.

## In the engine

A throwaway macOS build that takes the iOS touch path, made and run as the TASK359 runbook says (software renderer, no
window on a screen, `base1`, a fresh configuration, the probe's fingers), in 750x382 and 402x778, with the same results
in both. The game does not print the selected item, but use item on a weapon raises it, which `in_probe state` shows.
With Blaster, Shotgun, Machinegun and Quad Damage in the list and the last selected:

| tap | what the log shows |
| --- | --- |
| at the start | `DP_LEFT` "invprev", `DP_RIGHT` "invnext", and `joy_autobind` still 1: no controller bound them |
| Inv | layouts 2 |
| `^` twice, Use | `v_shotg` |
| `v`, Use | `v_machn` |
| `v` twice, Use | past the Quad Damage and round to `v_blast` |
| `^`, Use | the Quad Damage: in the frames it leaves the list and its timer runs |
| `^`, Use | `v_machn`: the Quad Damage is gone from the list |
| a finger on Inv, and one on Prev or `^` a frame later, before the answer | with the list closed the left shoulder and then layouts 2; with it open d-pad left and then layouts 0 |
| Inv, then Prev, then Next | layouts 0, then `v_shotg`, `v_machn` |
| Prev held, bound to `+movedown`; Inv | duck 1; layouts 2 and duck 0 with the finger still down |
| the two bound to `echo` by the player | "mine: left", "mine: right" |
| both unbound, then bound on the "customize buttons" page by touch | `DP_LEFT` "invprev", `DP_RIGHT` "invnext" |
| a virtual controller, `joy_autobind` 0: View, d-pad left, X; d-pad right twice, X; View | layouts 2, `v_shotg2`, `v_chain`, layouts 0 (the Machinegun was selected) |
| a `config.cfg` that binds `BTN_BACK` and `DP_RIGHT` alone, then a controller | `^` prints that `DP_LEFT` is unbound, `v` runs the player's own; no binding is added |

On the merge with TASK358 (`054dee29d`) the same steps gave the same values again, in both windows. A run of its own
there, with the list open: a finger held on `^` while the main menu opens taps nothing when it lifts; one tap each where
the game has Inv, Help and Prev is a `Menu tap at ...` line and changes nothing, as no item is there; on the "customize
buttons" page a tap on an item begins the wait for a key, and the d-pad's left then ends it and is bound; and after Back
the list is still open and `^` and Use raise the Shotgun.

The virtual controller is SDL's, attached by the probe. Not shown: a finger on a device, one on the simulator's own
screen, a real controller, and tvOS and visionOS beyond the compile. No simulator finished its first boot on this host
(TASK359); the run in one on another computer is below.

## To run it on an iOS simulator

`tests/ios/touch-inventory.txt` is the probe's script for an iPhone 17 in landscape, for this card and for TASK359. Its
first lines hold what each step must show and which criterion it answers. The places of its fingers are the centres of
`Touch_MakeLayout`'s zones there, so a zone that moves needs new ones. A new simulator is held in portrait and the app
opens in it ([FIX207](FIX207.md)), so the script asks for landscape first (`ios_orientation landscapeleft`). On a Mac whose simulators boot, with a folder
`<data>` whose `baseq2/` holds the game's paks:

    mkdir -p <data>/baseq2/players
    cp tests/ios/touch-inventory.txt <data>/baseq2/players/
    CFLAGS="-O2 -Wall -pipe -DYQ2_INPUT_PROBE" scripts/ios-sim.sh run --out <dir> --data <data> \
      --launch "+set in_initjoy 3 +set vid_renderer metal +set logfile 2 +in_probe script players/touch-inventory.txt"

The simulator has a gamepad of its own and the engine opens the first one it finds; 3 is right as long as that pad and
the touch controls are the two before the probe's. The script lists them with `in_probe pads`, before and after it
attaches the probe's pad for step 20.

It must end with "run ok, 1 start(s)"; `<dir>` then holds pictures of the game and stays out of the repository.

It was run on 2026-12-23 in an iPhone 17 simulator, iOS 27.3, at `a90ab4b09`, with this launch line; the two
`in_probe pads` came into the script after it. All 20 steps show what the table in the script says. Without
`in_initjoy 3` the engine took the simulator's own pad, and step 20 alone failed: the inventory did not open.
