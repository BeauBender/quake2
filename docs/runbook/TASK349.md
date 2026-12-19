# TASK349: the iPhone Duo's inner display in landscape has no measurement yet

The card asks for a row in `forms[]` (`tests/unit/test_touch.c`, [TASK277](TASK277.md)) for the inner
display in landscape, from a recorded log. No row was added: with the tools installed here and no window
opened, the app never reaches the inner display, so no log has its window or insets. The numbers are not
derived from the portrait size or from the outer display's insets.

Measured 2026-12-18, Xcode 27.3 (27C47), device type iPhone Duo (`iPhone19,4`), runtime iOS 27.2
(24B91016s, `iOS-27-2-iPhone19-4`), booted with `simctl boot`, Simulator.app not running. The app is this
repository's at d93b31f2e, `make ios` with the synthetic data of `scripts/ios/smokepak.py`.

## What was tried

| control | result |
| --- | --- |
| `simctl` (`help`, `help io`, `help ui`) | no fold, posture or rotate command; `io screenConfig` has `power` and `geometry` only |
| `devicectl device simulate` | biometrics, location, shake and statusBar; no hinge |
| `devicectl device orientation set` | turns the device; the app stays on the outer display (below) |
| `screenConfig --display=primary power off`, then a fresh start | the outer display stays the active one and the app opens on it (below) |
| `screenConfig --display=primary-1 geometry 2853x2007@3` | `No mode found with scale factor 3.0 that supports size 2853x2007` |
| `XCUIDevice.shared.hinge` (XCUIAutomation, new since TASK172) | present, but reading and setting its angle are refused (below) |
| Xcode's device interaction tool, which has a hinge command | refuses to start on this device: `None of the available devices are supported for Device Interaction` |

`devicectl device appResize` was not used: it resizes an app on the separate "Resizable" display, so its
window would be a size someone typed in, not the inner display's.

### The hinge

A UI test (a scratch project, `xcodebuild test-without-building -parallel-testing-enabled NO`) launched
the app, then set `XCUIDevice.shared.hinge?.angle = .pi`. The read (a first run) and the set (a second):

```
Failed to get hinge angle: Getting hinge angle is unsupported on this device, ignoring.
Failed to set hinge angle: Setting hinge angle is unsupported on this device, ignoring.
```

What fits that: `testmanagerd` in this runtime holds no string with "hinge" (`strings | grep -ic hinge`
gives 0; the host's XCUIAutomation has 14 lines with "hingeangle"), and `devicectl device info details`
lists no hinge feature for the device. That the runtime is older than the API is an inference; no newer
Duo runtime is installed to compare with. Of the installed iOS runtimes only this one lists the device type.

### The outer display off, the device turned

In each state the app was ended and started again (`simctl launch <udid> org.yquake2.quake2 +set
vid_renderer metal +set logfile 2 +set s_initsound 0`) and its `qconsole.log` read. Its lines were the
same three times: both displays on and `devicectl device orientation set landscapeLeft`; then `simctl io
<udid> screenConfig --display=primary power off`; then `orientation set landscapeRight`.

```
Screen: window 678x466 points, 2034x1398 pixels, density 3.00, insets left 84 top 0 right 0 bottom 34 points, orientation 1, display 1
Displays (window made): 1, the window on display 1
Display 1: "1", 678x466 points at 0,0
Display scene (the window's): role UIWindowSceneSessionRoleApplication, state 1, screen 678x466 points, 1 window(s)
```

`devicectl device info displays` named `LCD (primary) (active)` and left `LCD-1` inactive in all three.
With the outer display off it gave `Main display orientation: unknown`.

These lines are the outer display's, and equal the row the table already has from TASK172.

## What is needed

Any one of these gives the log line:

- The device window's hinge slider (known here only by a name in Xcode's DeviceKit,
  `HingeSliderActionBarContent`), or a fold from
  Simulator's Device menu as in TASK172's hand steps. Both need a window on the Mac's screen, which this
  card's run was not allowed to open, so neither was tried.
- A Duo runtime whose test daemon supports the hinge. The UI test above then needs no window.
- A real iPhone Duo, unfolded and held in landscape.

Then read the last `Screen: window` line of `qconsole.log` with the device open. The row is its points,
density and four insets. If the window is portrait there (TASK172 says that the inner display does not
honour the supported orientations), there is no landscape row to add, and the card's premise changes.
