# TASK277: touch targets on every form factor

FIX210 drew the touch overlay over its hit zones on four windows. This card puts one table of windows
under three tests, in `tests/unit/test_touch.c`: where the zones lie, how large a button is, and
whether a control is hit where it is drawn.

## The table (landscape)

Landscape was the orientation the app was locked to (`Info.plist`, `UISupportedInterfaceOrientations`
held the two landscapes; [FIX207](FIX207.md) adds portrait, so the same commands now open the app as the
simulator is held), and every row is landscape with the long side across. Each row is the app's
own `Screen:` line (and ref_metal's `safe area:` line) on a simulator of that device type, iOS 27.2,
Xcode 27.2, 2026-11-30, from `scripts/ios-sim.sh run` with the synthetic data and `+set vid_renderer metal
+exec smoke.cfg`. Insets are in points: left / top / right / bottom.

| device type | window (points) | density | insets | source |
| --- | --- | --- | --- | --- |
| iPhone SE (3rd generation) | 667x375 | 2 | 0 / 0 / 0 / 0 | simulator, this card |
| iPhone 17 | 874x402 | 3 | 62 / 0 / 62 / 20 | simulator, this card (equal to TASK172's) |
| iPhone 18 Pro Max | 956x440 | 3 | 62 / 0 / 62 / 20 | simulator, this card |
| iPhone Duo, outer display | 678x466 | 3 | 84 / 0 / 0 / 34 | the TASK172 runbook; this card's run could not take the simulator's screenshot of this device type, so no new log |
| iPhone Duo, inner display | 951x669 | 3 | 0 / 0 / 0 / 34 | the TASK349 runbook: the app's own `Screen:` line on the simulator, folded fully open in Device Hub, 2026-12-19 |
| iPad mini (A20 Pro) | 1158x756 | 2 | 0 / 0 / 0 / 20 | simulator, this card |
| iPad Pro 11-inch (M5) | 1210x834 | 2 | 0 / 0 / 0 / 20 | simulator, this card |
| iPad Pro 13-inch (M5) | 1376x1032 | 2 | 0 / 0 / 0 / 20 | simulator, this card |

The three iPads give the home indicator's bottom-only inset, 20 points. The iPhone 18 Pro Max stands
for the Pro Max size; the iPhone 17 Pro Max device type was not run.

Left out, with the reason, never guessed:

- The 12.9-inch and other iPad sizes: the 11-inch and 13-inch bracket them; none was measured.

## The tests

Each runs every row at the scales 0.5, 1 and 2, mirrored and not, in the game and in the menu.

- `touch_every_form_factor_zones_lie_in_the_safe_rectangle_and_do_not_overlap`: every button zone, and
  the two stick zones, lie in the window's safe rectangle; no two button zones overlap and no stick
  zone overlaps a button.
- `touch_every_form_factor_button_is_at_least_44_points_at_the_default_size`: at scale 1, every button
  target of the game (fire, jump, crouch, next weapon, use, menu, console) and of the menu (the d-pad,
  OK, Back, console) is at least 44x44 points (Apple's interface guidelines). It takes no row out.
- `touch_every_form_factor_each_drawn_button_is_hit_at_its_centre_and_corners`: each control from
  `Touch_Drawables`, mapped by `Touch_ToViddef` as the engine does, is taken back to window points (a
  drawn pixel plus the inset in pixels, over the density), and its centre and four corners (a twentieth
  of a point inside, since a rectangle owns its top and left edge only) are given to `Touch_Down`, the
  hit test the engine calls; the zone the finger gets must be that control's own. It does not use the
  mapping's formula, only the window's geometry. It covers the buttons and, in the game, the idle
  sticks' rings (`TD_RING`): a ring is mapped back to the stick zone it lies in (TZ_MOVE or TZ_LOOK)
  and its centre must hit that zone, since buttons are tested before sticks. The ring is tested at its
  centre only (a hint, not a button).

## Proof

Red, `make test TEST_ARGS=touch_every` on ffc0589a (today's layout, the tests only): 4 tests, 1 failed,
the size test; the placement and draw-over-hit tests pass on every row. Buttons below 44 points:

    iPhone SE (3rd generation): game buttons 41.25, menu and console 37.50
    iPhone 17: 42.02, strip buttons 38.20
    iPhone 18 Pro Max: only the strip buttons, 42.00
    iPhone Duo outer display: only the strip buttons, 43.20
    the three iPads: none

Green, on afb2c2c0: `touch_` gives 47 tests, 0 failed. The change in `Touch_MakeLayout`
(`src/client/input/touch.c`): the button and the top strip's button are each at least 44 points before
the scale applies (`TOUCH_MIN_TARGET`); at scale 1 on a window with a short side of 440 points or
more (every iPad) nothing moves. No existing layout pin changed.

Mutants (each applied to `touch.c` alone, then reverted):

- `ox = (float)left` replaced by `ox = 0.0f` in `Touch_ToViddef`, the drawn rectangle shifted by the
  left inset: the draw-over-hit test fails (`iPhone 17, scale 0.5, swap 0, game: control Fire, point 0
  (863.00, 371.00) hits zone -1, not 2`, and the rows with a left inset).
- `b *= scale` replaced by `b = b * scale - 1.0f`, a button one point too small: only the size test
  fails (`iPhone SE (3rd generation), game: zone 2 is 43.00 x 43.00 points, below 44`).

## Landscape only, and the cap

Review round 1 (6e8cd98) found two things; both are fixed.

- The floor applies only to a landscape safe rectangle (`safe.w >= safe.h`); a portrait one lays out
  exactly as on main. `touch_portrait_is_laid_out_without_the_44_point_floor` takes FIX210's
  "iPhone Duo portrait" window (466x678, safe 382x644) at scales 1, 1.5 and 2 and requires the zones to
  equal the unfloored formula (b = 0.11 u scale, top = 0.1 u scale, and the pitch, strip, look zone and
  d-pad from them). Red without the orientation condition: that test fails (the FIRE, JUMP, strip,
  look and d-pad checks); green with it.
- The floored, scaled sizes are capped so the layout fits the rectangle: the strip's top is at most a
  quarter of the height and 2.5 top at most the width (menu and console buttons); then b is at most
  (h - top) / 3.1 (the right column and the d-pad span 2 p + b) and, in landscape only, at most w / 6.2.
  The look zone is 0.5 w - 2 p = 0.5 w - 2.1 b wide; it stays at least one button wide (0.5 w - 2.1 b >= b,
  that is b <= w / 6.2), as main never gives it none. The cap is landscape only because in portrait at
  scale 2 b = 0.22 w exceeds w / 6.2 (0.161 w), so it would change a portrait layout. At scale 1 it does
  not bite above 6.2 * 44 = 273 points of width, and the smallest table row is 667 wide.
  `touch_small_landscape_rectangles_keep_every_button_inside_and_apart` takes 667x250, 380x354, 360x320,
  712x354, 180x180 and 365x365 at scales 1, 1.5 and 2 and asserts every button zone of the game set and
  of the menu set is inside the safe rectangle and no two of a set overlap, and (game mode) that the move
  zone is wider than 0 and the look zone at least a button wide. Red on 18a7bdb (the earlier cap): look
  zone 0.00 wide at 180x180 (every scale) and 365x365 at scale 2, 17.42 against a button of 77.42 at
  360x320 scale 2; green with w / 6.2. Red on 6e8cd98 (no cap):
  12 failures, e.g. `667x250, scale 2.0, mode 0: zone 6 is not in the safe rectangle` and `380x354,
  scale 2.0, mode 0: zones 6 and 8 overlap`; green with the cap. The cap never bites on a real device
  at scale 1: `touch_the_cap_does_not_bite_on_a_real_device_at_the_default_size` requires the fire and
  menu zones of every table row to equal the floored formula, and the size test still passes.

Portrait: not touched by this card. The table is landscape only. [TASK240](TASK240.md) has since given a
portrait rectangle its own layout, with 44 points at every scale from 341 points of width up, so what this
section says of portrait, and the portrait test that it names, are of this card's tree.

The ring mutant: `touch_every_form_factor_each_drawn_button_is_hit_at_its_centre_and_corners` maps ring
0 to TZ_MOVE and ring 1 to TZ_LOOK (the order `Touch_Drawables` emits them) and requires each ring
inside its own zone. `AddStick` drawing the look ring inside the move zone fails that test itself
(`iPhone SE (3rd generation): drawn control (null) is no zone`, on every row; 69 failures in all).

## Not run

No device: every row is a simulator, whose insets can differ from a real device's (FIX210's
iPhone 15 Pro Max has a bottom inset of 20 points as the simulators give). The overlay was not
looked at in the simulator; the tests compare geometry. The simulators booted were the throwaway
devices of `scripts/ios-sim.sh`, deleted by it; none is left booted. The launcher reported no crash on each run; SpringBoard's own log was not read.

## Merge of main, 2026-12-18

The branch was stacked on FIX210's own commits; FIX210 merged to main as a squash (3f533421c), and main
then gained FIX293 (ref_metal's placement of the frame), TASK330 (the overlay shows only when touch is
the only input) and TASK342 (the controller's default bindings). `origin/main` (80d593145) was merged
into the branch, not rebased onto it.

Conflicts, and how each was resolved:

- `docs/runbook/FIX210.md`, `src/client/input/header/input.h`, `src/client/input/header/touch.h`,
  `src/client/input/sdl3.c`: FIX210's original commits against main's squash and the later cards. Main's
  side was taken whole; this card changes none of them.
- `src/client/input/touch.c`: main's side taken whole, then this card's one change (afb2c2c08, the
  44 point floor, `TOUCH_MIN_TARGET` in `Touch_MakeLayout`) applied on it again unchanged.
- `tests/unit/test_touch.c`: two hunks were FIX210's original no-inset test against main's FIX293 form of
  it (`touch_overlay_follows_the_renderers_placement_when_viddef_is_not_the_safe_rectangle`); main's was
  kept. The third hunk was this card's table and three tests beside main's new
  `touch_a_stick_without_a_finger_keeps_no_value`; both were kept.
- `docs/runbook/INDEX.md` merged without a conflict marker but with FIX210's line twice (the branch's and
  main's); the branch's copy was removed, so `tests/check-runbook-index.sh` passes and TASK277's line is
  there once.
- One adaptation where main's behaviour differs: TASK330 took the physical-pad argument out of
  `Touch_Drawables`, so the draw-over-hit test calls `Touch_Drawables(&T, d, TOUCH_MAX_DRAW)`. The test
  passed 0 there before, the overlay shown, which is what main's call returns. Nothing else changed in
  the tests; the draw-over-hit test still maps back with the window's geometry (a drawn pixel plus the
  inset in pixels, over the density), and with viddef the safe rectangle FIX293's placement puts the
  frame at the same corner.

Results on the merged tree:

- `make test TEST_ARGS=touch_`: 56 tests, 0 failed. `make test`: 853 tests, 0 failed.
- Red on main's layout without the floor (afb2c2c08 reverted in `touch.c` alone): only the size test
  fails, with the same rows and sizes as the red run above (iPhone SE 41.25 and 37.50, iPhone 17 42.02
  and 38.20, iPhone 18 Pro Max 42.00, iPhone Duo outer display 43.20; no iPad).
- The shifted-rectangle mutant, rewritten for main's `Touch_ToViddef` (the `ox` variable is gone): the
  drawn x without `- (float)p.dst_x`, so the rectangle moves by the left inset. The draw-over-hit test
  fails 252 times (`iPhone 17, scale 0.5, swap 0, game: control Fire, point 0 (863.00, 371.00) hits zone
  -1, not 2`, and every row with a left inset), and FIX210's two overlay tests fail with it.
- The one-point-small mutant (`b *= scale` to `b = b * scale - 1.0f`): only the size test fails, 22
  times (`iPhone SE (3rd generation), game: zone 2 is 43.00 x 43.00 points, below 44`).

GNU Make 3.81 compares times to the second: a source restored in the same second as its object was
built is not recompiled. Between mutant runs, delete the object
(`build/release/test/src/client/input/touch.o`) before the next run.
