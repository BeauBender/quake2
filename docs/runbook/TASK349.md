# TASK349: the iPhone Duo's inner display in landscape, measured

On the iPhone Duo simulator the inner display's window is 951x669 points at density 3, with insets 0 / 0 / 0 / 34 (left, top, right,
bottom), and `forms[]` in `tests/unit/test_touch.c` ([TASK277](TASK277.md)) now has a row for it. The touch
form-factor tests loop over the table, so they run it: no button is below 44 points at the
default size (scale 1) and no zone lies outside the safe rectangle.

Measured 2026-12-19 with Xcode 27.3 (27C47), device type iPhone Duo (`iPhone19,4`), runtime iOS 27.2
(24B91016s). The app is the one built at d93b31f2e, this time with real game data, started with `+map
base1`, in Device Hub (Xcode 27.3 has no Simulator.app; Device Hub is its window).

## The log

While the game ran, the owner pressed the "fully open" button, the rightmost of the three fold buttons in
Device Hub's bar. The game moved to the inner display live (a selection of the log's lines):

```
Display 5: "5", 669x951 points at 678,0
ref_metal: safe area: window 2853x2007 pixels, insets left 0 top 0 right 0 bottom 102
Screen: window 951x669 points, 2853x2007 pixels, density 3.00, insets left 0 top 0 right 0 bottom 34 points, orientation 2, display 1
Screen: UIKit view insets left 0 top 0 right 0 bottom 34, window insets left 0 top 0 right 0 bottom 34, scene interfaceOrientation 4
Drawable size: 2853x1905 (live)
```

So the window is landscape on the inner display. Only the one landscape turn (`interfaceOrientation 4`) was
seen: `devicectl device orientation set` reported the new value and `get` still said portrait, so the other
turn's insets are not measured.

## Two things seen there, each with its own card, not changed here

- The black strip under the picture is the home indicator's inset (TASK352, #1412).
- Notify lines at the top left are cut by the rounded corner, since UIKit gives no inset at the top or the
  sides (FIX421, #1413).

## What could not fold the device

None of these moved the app off the outer display. Each was tried on 2026-12-18 with no window opened, except the two rows that name their dates:

| control | result |
| --- | --- |
| `simctl` | no fold, posture or rotate command |
| `devicectl device simulate` | no hinge |
| `devicectl device orientation set` | turns the device; the app stays on the outer display |
| `screenConfig --display=primary power off`, then a fresh start | the outer display stays the active one |
| `screenConfig --display=primary-1 geometry 2853x2007@3` | `No mode found with scale factor 3.0 that supports size 2853x2007` |
| `XCUIDevice.shared.hinge` | reading and setting the angle are refused: `Getting hinge angle is unsupported on this device` |
| Xcode's stand-alone device interaction session | refuses the device on 2026-12-18 and on 2026-12-19: `None of the available devices are supported for Device Interaction` |
| Xcode's device interaction session tied to a project | on 2026-12-19, with Device Hub's window open, starts on the device; its `hinge 180` command answers `Device does not have a hinge.` |

So the fold was one click by hand, in Device Hub.
