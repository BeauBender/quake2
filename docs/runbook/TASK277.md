# TASK277: touch targets on every form factor

FIX210 drew the touch overlay over its hit zones on four windows. This card puts one table of windows
under three tests, in `tests/unit/test_touch.c`: where the zones lie, how large a button is, and
whether a control is hit where it is drawn.

## The table (landscape)

Landscape is the orientation the app is locked to (`Info.plist`, `UISupportedInterfaceOrientations`
holds the two landscapes), and every row is landscape with the long side across. Each row is the app's
own `Screen:` line (and ref_metal's `safe area:` line) on a simulator of that device type, iOS 27.2,
Xcode 27.2, 2026-11-30, from `scripts/ios-sim.sh run` with the synthetic data and `+set vid_renderer metal
+exec smoke.cfg`. Insets are in points: left / top / right / bottom.

| device type | window (points) | density | insets | source |
| --- | --- | --- | --- | --- |
| iPhone SE (3rd generation) | 667x375 | 2 | 0 / 0 / 0 / 0 | simulator, this card |
| iPhone 17 | 874x402 | 3 | 62 / 0 / 62 / 20 | simulator, this card (equal to TASK172's) |
| iPhone 18 Pro Max | 956x440 | 3 | 62 / 0 / 62 / 20 | simulator, this card |
| iPhone Duo, outer display | 678x466 | 3 | 84 / 0 / 0 / 34 | the TASK172 runbook; this card's run could not take the simulator's screenshot of this device type, so no new log |
| iPad mini (A20 Pro) | 1158x756 | 2 | 0 / 0 / 0 / 20 | simulator, this card |
| iPad Pro 11-inch (M5) | 1210x834 | 2 | 0 / 0 / 0 / 20 | simulator, this card |
| iPad Pro 13-inch (M5) | 1376x1032 | 2 | 0 / 0 / 0 / 20 | simulator, this card |

The three iPads give the home indicator's bottom-only inset, 20 points. The iPhone 18 Pro Max stands
for the Pro Max size; the iPhone 17 Pro Max device type was not run.

Left out, with the reason, never guessed:

- The iPhone Duo's inner display (669x951 points in portrait, per TASK172): no log of its landscape
  window or insets exists, and the simulator cannot fold the device or screenshot it here (the run
  failed at `simctl io screenshot`); TASK172 says it does not honour the supported orientations.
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
  mapping's formula, only the window's geometry.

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
the scale applies (`TOUCH_MIN_TARGET`); at scale 1 on a window with a short side of 400 points or
more (every iPad) nothing moves. No existing layout pin changed.

Mutants (each applied to `touch.c` alone, then reverted):

- `ox = (float)left` replaced by `ox = 0.0f` in `Touch_ToViddef`, the drawn rectangle shifted by the
  left inset: the draw-over-hit test fails (`iPhone 17, scale 0.5, swap 0, game: control Fire, point 0
  (863.00, 371.00) hits zone -1, not 2`, and the rows with a left inset).
- `b *= scale` replaced by `b = b * scale - 1.0f`, a button one point too small: only the size test
  fails (`iPhone SE (3rd generation), game: zone 2 is 43.00 x 43.00 points, below 44`).

## Portrait

Not touched (TASK240, #800). The table is landscape only; the portrait windows of FIX210 and TASK240
are where a button may still be below 44 points, and this card does not measure them.

## Not run

No device: every row is a simulator, whose insets can differ from a real device's (FIX210's
iPhone 15 Pro Max has a bottom inset of 20 points as the simulators give). The overlay was not
looked at in the simulator; the tests compare geometry. The simulators booted were the throwaway
devices of `scripts/ios-sim.sh`, deleted by it; none is left booted. The launcher reported no crash on each run; SpringBoard's own log was not read.
