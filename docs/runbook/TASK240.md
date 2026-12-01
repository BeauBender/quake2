# TASK240: the touch overlay has a portrait layout

`Touch_MakeLayout` (`src/client/input/touch.c`) had one layout, made for landscape. In portrait it put
the sticks at mid-height, left the look stick 102.8 points on the iPhone Duo's outer display, and laid
the lower buttons toward the middle. Portrait has its own placement now; landscape has the formulas it
had. The branch stands on FIX207, FIX210, TASK277 and TASK278.

**Nothing on this branch has been built or run yet.** Every number below was computed by hand from the
formulas, every test and mutant is "not run" (see "Runs still owed").

## The layout

Portrait is a safe area with `h > w`, with no hysteresis; a square is landscape. With `W`, `H` the safe
area's sides and `s` the scale, held to 0.5 to 2 as before:

    D      = min(0.4 H, 0.5 W)                             the height of the two stick zones
    t      = min(max(44, 0.1 W s), 0.2 W)                  the strip's two buttons
    b      = min(max(44, 0.11 W s), W / 4.5, (H - D - 0.2 W) / 3.1)
    p      = 1.05 b
    radius = min(0.18 W s, 0.2 W)

- Move and look: `W/2` by `D` each, side by side, at the bottom.
- Fire, jump, use: a column at the right edge, upwards from the top of the sticks, `p` apart. Crouch and
  next weapon: the same at the left edge. The middle between them is no zone.
- Menu and console at the top, the menu mode's pad, OK and Back at the bottom, and the mirror of
  `in_touch_swap`: today's formulas with this `t`, `b` and `p`.

Why the limits hold, for every `s` and every `H > W`:

- Look is `W/2` wide whatever the scale. `0.4 W < D`, so the ring (`2 radius <= 0.4 W`) is never held to
  its zone, and `D <= 0.4 H` keeps it in the lower half.
- `b <= W / 4.5` is less than a third, and the menu's pad and OK and Back need `4.1 b <= 0.911 W`.
- Three rows and the gaps are `3.1 b`, and `t <= 0.2 W`, so the top row ends below the strip.
- `(H - D - 0.2 W) / 3.1 >= 0.4 W / 3.1`, which is 44 at `W = 341`. Below 341 points fitting wins over 44.
- "The buttons do not cover the weapon" is the game's buttons. The menu mode's pad may reach the middle
  third of the width.

In landscape the 44 point floor is under the scale (TASK277); in portrait it is over it, so below about
1 a phone's buttons stop shrinking.

## A turn

`Touch_SetLayout` compares the portrait predicate of the layout it had with the new one's. When it
flips, every finger is let go (`Touch_Reset`), and a finger still down does nothing until it lifts and
touches again: its origin was a point of the other window. A change of the insets within one orientation
keeps the fingers, and so does a fold from one portrait display to another. The mode (game or menu) is
not touched. Whether UIKit cancels the touches on a turn was not determined; it does not matter here.

## What it relies on

- FIX210: `IN_TouchOverlay` (`sdl3.c`) maps each drawn rectangle by `Touch_ToViddef` with
  `touch.layout.safe`. Both the function and that field (`l->safe = safe`) are as they were, and the
  portrait rows go through the draw-over-hit test.
- TASK278: `IN_TouchEvent` calls `Touch_KeysInUse` before any layout, and `IN_TouchOverlay` passes
  `Touch_OverlayHidden` to `Touch_Drawables`. Neither reads the layout, and `Touch_Reset` clears the
  fingers alone, so a turn does not bring hidden controls back.
- `IN_TouchEvent` runs `IN_TouchSync`, and so `Touch_SetLayout`, before `Touch_Down` and `Touch_Motion`,
  so a late motion after a turn finds no finger. `IN_TouchSend` does not sync: until a synced event or
  drawn frame (a whole load with the screen disabled) it repeats the old value. A DOWN queued before a
  turn is scaled by the new window, since the sync runs when it is handled.
- The hit test (`Touch_Down`) is not changed: one finger to a zone, buttons before sticks.

## The numbers (by hand)

Each cell: button `b` / strip `t` / resting ring / gap between the strip and the column / width left over
by the menu's pad (`W - 4.1 b`).

| safe area (look width, D) | 0.5 | 1 | 2 |
| --- | --- | --- | --- |
| iPhone 17, 402x778 (201, 201) | 44/44/72.4/396.6/221.6 | 44.2/44/144.7/395.9/220.7 | 88.4/80.4/160.8/222.4/39.4 |
| iPhone Duo outer, 382x644 (191, 191) | 44/44/68.8/272.6/201.6 | 44/44/137.5/272.6/201.6 | 84.0/76.4/152.8/116.1/37.4 |
| iPad (A16), 820x1160 (410, 410) | 45.1/44/147.6/566/635 | 90.2/82/295.2/388/450 | 180.4/164/328/26.8/80.4 |
| iPad (A16) with the status bar, 820x1128 (410, 410) | 45.1/44/147.6/534/635 | 90.2/82/295.2/356/450 | 178.7/164/328/0/87.3 |
| iPhone Duo inner, 669x884 (334.5, 334.5) | 44/44/120.4/369.1/488.6 | 73.6/66.9/240.8/254.5/367.3 | 134.1/133.8/267.6/0/119.2 |
| iPhone SE turned, 375x667 (187.5, 187.5) | 44/44/67.5/299/194.6 | 44/44/135/299/194.6 | 82.5/75/150/148.8/36.8 |
| 600x620 (300, 248) | 44/44/108/191.6/419.6 | 66/60/216/107.4/329.4 | 81.3/120/240/0/266.7 |

The windows of the first four rows are the ones of the [FIX207](FIX207.md) runbook. The inner display's is
the safe size the [TASK172](TASK172.md) runbook gives; its insets are not logged. The SE's is its
landscape window turned and was not measured. The rest of the test's rows (600x601, 341x342, 180x600,
100x400) are made up, where the limits bite. The iPhone 18 Pro Max and the iPhone 15 Pro Max have no
measured portrait window and are left out.

Where the room for a button runs out it stops growing. A limit of `(H - D - t) / 3.1`, with the strip of
that scale, would let a button shrink as the size grows (600x620: 91.0 at 1.5 and 81.3 at 2), so the
limit takes the strip at its largest.

## The tests and their mutants

All in `tests/unit/test_touch.c`; the portrait rows run at the scales 0.5, 0.75, 1, 1.25, 1.5 and 2,
mirrored and not. TASK277's placement and draw-over-hit tests run over the portrait rows too; its size
test at the default size stays landscape alone, since portrait has its own.

| test (`touch_...`) | mutant of `touch.c` it is to kill | state |
| --- | --- | --- |
| `landscape_and_square_layouts_are_byte_for_byte_the_base` | `>=` for `>` in `IsPortrait`; the 44 floor after the scale in landscape; 0.1 or 0.11 changed there | not run |
| `portrait_zones_lie_in_the_safe_rectangle_and_do_not_overlap` | the `/ 3.1f` limit dropped (600x620 and 600x601 at size 2: Use above the safe top; the iPad with the status bar stays inside, its Use at 158.8); `/ 4.5f` dropped (180x600); the strip's `0.2` limit dropped (100x400) | not run |
| `portrait_button_is_at_least_44_points_at_every_scale` | the floor before the scale, for `b`; the same for `top`; `/ 3.1f` made `/ 3.3f` (341x342) | not run |
| `portrait_sticks_are_half_the_width_each_at_the_bottom` | `- 2.0f * p` on the look zone; the split at a third; `depth` without its `0.5`, without its `0.4`, at half the height, and at 0.6 of the height (the zone height is checked there, which `rings_at_rest` does not) | not run |
| `portrait_rings_at_rest_are_whole_and_in_the_lower_half` | the radius limit `0.2` dropped; zones that begin at the strip | not run |
| `portrait_game_buttons_stand_on_the_sticks_in_the_outer_thirds` | crouch in the second column; `- b` dropped from `y0`; jump and use exchanged | not run |
| `portrait_swap_mirrors_every_zone` | the mirror skipped in portrait | not run |
| `portrait_scale_is_held_to_its_range_and_never_shrinks_a_button` | `top` for `0.2f * safe.w` in the `/ 3.1f` limit (600x620); `scale` dropped from `b` | not run |
| `portrait_one_finger_to_a_zone_and_buttons_before_sticks` | the one-finger loop dropped; sticks before buttons; the move zone begun higher than the sticks | not run |
| `a_turn_lets_every_finger_go_until_it_lifts` | no reset; a reset only from portrait to landscape; only the other way; `IsPortrait` with a margin (600x600 to 600x601) | not run |
| `an_inset_change_within_one_orientation_keeps_the_fingers` | a reset on any change of the rectangle; on every call | not run |
| `every_form_factor_zones_...`, `every_form_factor_each_drawn_button_...` | TASK277's mutants, on the portrait rows | not run |

Before this card there was no pin of the landscape numbers, only properties. The first test holds a
frozen copy of the base's formula and compares every byte of the layout over every landscape and square
window of the file, at the six scales and three out of range.

## What only a person or a device can judge

- The thumbs' reach: at scale 1 the middle of an iPad's fire button is 455 points above the bottom, and
  in portrait the look thumb has to lift to press fire.
- Which column is better at which edge, and whether the weapon is clear. The weapon's place in a portrait
  view was not looked at: "the middle third" stands in for it. #801 (a black bar on the Duo's right) and
  #484 (the portrait view) can both move it, so look again after them.
- The HUD under the rings at the bottom, and the home indicator's gesture beside the sticks. A held ring
  is drawn where the finger is and may lie over a button, as in landscape.
- A real turn with the fingers down, and the fold.
- The insets of the Duo's inner display and of an SE in portrait.

## Notes for the owner

- On a near-square resizable window the status bar alone can flip the portrait predicate and drop the
  fingers (a 600x600 window with a bar of a few points).
- The menu pad's right key at 382x644 and scale 1: `b` 44, `p` 46.2, the key spans 92.4 to 136.4, and the
  middle third begins at 127.3, so it reaches the bottom middle third. The card's "no button" in the middle
  does not allow that if it means the menu's buttons. The orchestrator reads it as the game's buttons
  (as "The layout" says); the owner is to confirm.

## Runs still owed

1. Build: `make server game` and `make test TEST_ARGS=touch` (does it compile without a warning, and is
   it green); the red run of the new tests on the merged base's `touch.c`. By reading, on the base's
   `touch.c` the landscape, swap, scale and inset tests are green, so the red run is to name only the
   tests that go red there; any other red is a finding.
2. Every mutant of the table, one at a time on `touch.c`, each test's failing line kept here.
3. `make test` with `ASAN=1` and with `UBSAN=1`, `TEST_ARGS=touch`.
4. `tests/check-ios-screen.sh`, `tests/check-runbook-index.sh`, `tests/check-ios.sh`.
5. `scripts/test.sh`, whole.
6. An iPhone and an iPad simulator in portrait, with the synthetic data: frames looked at, game and menu.
