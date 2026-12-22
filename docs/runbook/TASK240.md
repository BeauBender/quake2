# TASK240: the touch overlay has a portrait layout

`Touch_MakeLayout` (`src/client/input/touch.c`) had one layout, made for landscape. A safe area taller
than it is wide now has its own placement. Landscape and square windows are laid out as before.

## What a player reaches today

No iPhone build shows this layout. `stuff/ios/Info.plist.in` lists the two landscape orientations, and
the view controller allows only the window's own aspect, so the app never turns to portrait
([#795](https://github.com/BeauBender/quake2/issues/795)). The unfolded Duo's window is landscape too
(the [TASK352](TASK352.md) runbook). Whether an iPad window mode can make a window taller than wide was
not checked. `in_touch` does nothing off iOS. Nothing here was run on a device or a simulator: the
layout is proven by the unit tests alone.

## The layout

Portrait is `h > w` of the safe area, with no hysteresis; a square is landscape. With `W`, `H` the safe
area's sides and `s` the scale, held to 0.5 to 2:

    D      = min(0.4 H, 0.5 W)                             the height of the two stick zones
    t      = min(max(44, 0.1 W s), 0.2 W)                  the strip's two buttons
    b      = min(max(44, 0.11 W s), W / 4.5, (H - D - 0.2 W) / 3.1)
    p      = 1.05 b
    radius = min(0.18 W s, 0.2 W)

- Move and look: `W/2` by `D` each, side by side, at the bottom.
- Fire, jump, use: a column at the right edge, upwards from the top of the sticks, `p` apart. Crouch and
  next weapon: the same at the left edge.
- Menu and console at the top, the menu mode's pad, OK and Back at the bottom, and the mirror of
  `in_touch_swap`: the landscape formulas with this `t`, `b` and `p`.

Why the limits hold, for every `s` and every `H > W`:

- `0.4 W` is below half the width, and the ring is at most `0.4 W` across. `D <= 0.4 H` keeps the
  sticks, and so the rings at rest, in the lower half.
- `b <= W / 4.5` is less than a third of the width, and the menu's pad with OK and Back needs
  `4.1 b <= 0.911 W`.
- Three rows and the gaps are `3.1 b`, and `t <= 0.2 W`, so the top row ends below the strip.
- The limit takes the strip at its largest (`0.2 W`, not `t`), so a larger size is never a smaller
  button.
- `(H - D - 0.2 W) / 3.1 >= 0.4 W / 3.1`, which is 44 at `W = 341`. Below 341 points fitting wins over 44.

In landscape the 44 point floor is under the scale (TASK277); in portrait it is over it, so a scale
below 1 stops shrinking a phone's buttons.

The menu mode's pad is a cross 3.1 buttons wide at the bottom left, so it reaches into the middle third
of the width (at 382x644 and scale 1 its right key spans 92.4 to 136.4, the third begins at 127.3). A
cross of 44 point keys left of the third needs a width of 410 or more. "No button in the middle third" is
held for the five game buttons.

Landscape's limit of the strip to `W / 2.5` is gone: there `t <= 0.25 H <= 0.25 W`, so it never applied.

## A turn

`Touch_SetLayout` compares the portrait predicate of the layout it had with the new one's. When it
flips, every finger is let go (`Touch_Reset`), and a finger still down does nothing until it lifts and
touches again: its origin was a point of the other window. A change of the insets within one orientation
keeps the fingers. The mode (game or menu) and the switch (`in_touch`, `Touch_SetOn`) are not touched,
and the switch does not touch the layout, so the two come out the same in either order
(`touch_the_switch_and_a_turn_or_a_resize_in_either_order`). Switched off, the game has the Menu button
alone, at the top in both layouts.

`IN_TouchEvent` (`sdl3.c`) syncs the layout before `Touch_Down` and `Touch_Motion`, so a late motion
after a turn finds no finger. `IN_TouchSend` does not sync: it repeats the old values until a touch
event or a drawn frame syncs. On a window that is nearly square, a change of an inset alone can flip the
predicate and so let the fingers go.

## Where the test's windows come from

- 466x678 with insets right 84 and bottom 34 (the Duo's outer display, 382x644): the
  [TASK172](TASK172.md) runbook.
- 669x884, the Duo's inner display: the safe size of TASK172's 2007x2652 pixels; no insets logged.
- iPhone 17 and iPad (A16): simulator runs of 2026-12-01 on a build that allowed portrait, which is not
  in this tree. The row with a 32 point status bar is the same iPad window with that inset.
- The iPhone SE row is its landscape window turned, and was not measured. The other rows are made up,
  where the limits bite.

## Tests

In `tests/unit/test_touch.c`. The portrait rows run at the scales 0.5, 0.75, 1, 1.25, 1.5 and 2,
mirrored and not; `touch_portrait_every_size_keeps_the_zones_inside_apart_and_off_the_middle` runs a grid
of widths 40 to 1600 and heights from a point over the width to four times it.
`touch_landscape_and_square_layouts_are_byte_for_byte_the_base` compares every byte of the layout with a
frozen copy of the landscape formula as it was before this card.

## Mutants

Each was applied to `touch.c` alone, `make test TEST_ARGS=touch` run, and the file restored. All 36 were
killed. Names below are without the `touch_` prefix; where a row lists several, `...` stands for the rest
of the failing tests.

| mutant | killed by |
| --- | --- |
| `>=` in `IsPortrait` | `landscape_and_square_layouts_are_byte_for_byte_the_base`, `a_turn_lets_every_finger_go_until_it_lifts` |
| `IsPortrait` with a margin of 2 points | `a_turn_lets_every_finger_go_...` and six portrait tests |
| landscape strip: the 44 floor after the scale | `landscape_and_square_...byte_for_byte_the_base` |
| landscape strip 0.12 for 0.1; button 0.12 for 0.11 | `landscape_and_square_...`, `the_cap_does_not_bite_on_a_real_device_at_the_default_size` |
| landscape `top <= h / 4` dropped | `landscape_and_square_...`, `small_landscape_rectangles_keep_every_button_inside_and_apart` |
| landscape `b <= (h - top) / 3.1` dropped | the same two |
| landscape `b <= w / 6.2` dropped | the same two |
| portrait `/ 3.1f` limit dropped | `portrait_zones_lie_in_...`, `every_form_factor_zones_lie_in_...`, the grid test |
| `/ 4.5f` dropped | `portrait_zones_lie_in_...`, `portrait_game_buttons_stand_on_the_sticks_in_the_outer_thirds` and four more |
| the strip's `0.2 W` limit dropped | `portrait_zones_lie_in_...`, `every_form_factor_zones_lie_in_...`, the grid test |
| the 44 floor before the scale, for `b`; for `top`; `/ 3.3f` for `/ 3.1f` | `portrait_button_is_at_least_44_points_at_every_scale`, the grid test |
| look zone `- 2.0f * p`; the split at a third | `portrait_sticks_are_half_the_width_each_at_the_bottom`, `portrait_rings_at_rest_...` |
| `D` without its `0.5` | `portrait_sticks_are_half_...`, `portrait_one_finger_to_a_zone_and_buttons_before_sticks` |
| `D` without its `0.4`; at half the height; at 0.6 of it | the same two, `portrait_button_is_at_least_44_...`, the grid test |
| ring limit dropped | `portrait_rings_at_rest_are_whole_and_in_the_lower_half` |
| stick zones begun at the strip; the move zone begun higher | `portrait_sticks_are_half_...`, `portrait_zones_lie_in_...` and more |
| crouch in the second column | `portrait_game_buttons_...`, the grid test, `portrait_one_finger_...` |
| jump and use exchanged | `portrait_game_buttons_...` |
| `- b` dropped from the first row | `portrait_game_buttons_...`, `portrait_zones_lie_in_...` and two more |
| mirror skipped in portrait | `portrait_swap_mirrors_every_zone`, `portrait_sticks_are_half_...`, `portrait_game_buttons_...` |
| the strip's `t` for `0.2 W` in the `/ 3.1f` limit; `scale` dropped from `b` | `portrait_scale_is_held_to_its_range_and_never_shrinks_a_button` |
| one-finger check dropped | `a_zone_takes_one_finger`, `finger_sliding_out_of_its_zone_keeps_its_binding`, `portrait_one_finger_...` |
| sticks before buttons | `portrait_one_finger_...` |
| no reset on a turn; reset in one direction only (either) | `a_turn_lets_every_finger_go_until_it_lifts` |
| reset on any change of the rectangle; on every call | `an_inset_change_within_one_orientation_keeps_the_fingers` |
