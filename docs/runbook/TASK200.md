# TASK200: the iPhone Duo's second screen

The iPhone Duo simulator has two integrated displays, `primary` (the outer, 1398x2034) and `primary-1`
(the inner, 2007x2853), and `xcrun simctl io <udid> screenConfig --display=<d> power on|off` is the only
lever on them. This card traces how SDL3 and UIKit report the two screens to the game, reproduces the
toggle that once trapped SpringBoard, and adds a toggle scenario to `scripts/ios-sim.sh`. Plan anchor:
[TASK172](TASK172.md).

Short answer: on the simulator the game is told nothing when a screen powers on or off (no SDL display
event, no window event, no scene or app lifecycle event), the simulator puts nothing on `primary-1` in
any state (it stays black with no app installed at all), and SpringBoard's crash is the simulator's own:
it aborts on an assertion in `-[SBMainDisplayConfigurationTransformer transformDisplayConfiguration:]`
whenever `primary-1` powers off, on a device with no app on it. So there is nothing for the game to
follow, and no change was made to how it draws.

## Trace

### What the code says (read before any run)

- **UIScreen.** SDL makes one SDL display per `UIScreen` in `[UIScreen screens]` at start
  (`UIKit_InitModes`, `third_party/SDL3/src/video/uikit/SDL_uikitmodes.m`) and adds or removes one on
  `UIScreenDidConnectNotification` and `UIScreenDidDisconnectNotification` (`SDL_DisplayWatch`), sending
  `SDL_EVENT_DISPLAY_ADDED` and `SDL_EVENT_DISPLAY_REMOVED`. Nothing else adds a display: an integrated
  screen that is not a `UIScreen` of the app's process is never an SDL display.
- **The scene.** `scene:willConnectToSession:` (`SDL_uikitappdelegate.m`) skips only the external-display
  roles and runs `SDL_main` in the first other `UIWindowScene`; the window is made in that scene, for the
  `UIScreen` the display stands for (`SDL_uikitwindow.m`). A scene's lifecycle reaches the game as SDL's
  app events (`sceneDidBecomeActive`, `sceneWillResignActive`, ... -> `SDL_EVENT_DID_ENTER_FOREGROUND` and
  the others), which the engine logs as `App: ...` lines (`src/client/input/sdl3.c`).
  `windowScene:didUpdateEffectiveGeometry:` passes on an orientation change only. A window on a screen
  that is not the scene's main one is never resizable or focused (`SDL_uikitwindow.m`).
- **The game.** The video code (`src/client/vid/glimp_sdl3.c`) makes the window on SDL's display and
  follows only `SDL_EVENT_WINDOW_SAFE_AREA_CHANGED` and `SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED`
  (`GLimp_ScreenEvent`, TASK172). So the game can follow a screen change only if UIKit tells SDL about
  one: a `UIScreen` connected or gone, the scene moved or resized, or the scene's lifecycle.

### What it logs (this card)

To see that, the engine now logs SDL's displays and the app's scenes once the window is made, and again
on every display event and window-visibility event SDL posts (`LogDisplays` and the event watch
`DisplayWatch` in `glimp_sdl3.c`, iOS only; they change nothing the game does). At the start of a run on
the Duo, both displays on:

```
Screen: window 678x466 points, 2034x1398 pixels, density 3.00, insets left 84 top 0 right 0 bottom 34 points, orientation 1, display 1
Displays (window made): 1, the window on display 1
Display 1: "1", 678x466 points at 0,0
Display scene (the window's): role UIWindowSceneSessionRoleApplication, state 0, screen 678x466 points, 1 window(s)
```

One SDL display (one `UIScreen`: the outer display), one connected scene, the application scene, in
the foreground and active (state 0), holding the game's one window on that screen. `simctl io <udid>
enumerate` meanwhile lists both integrated screens (`LCD`, `primary`, screen 1, and `LCD-1`,
`primary-1`, screen 3) beside the TVOut and wireless ports: the inner display exists for the simulator,
but not as a `UIScreen` of the app.

## Reproduction

Build `c43dcb0e3` (the trace above; nothing else changed), the iPhone Duo simulator on the iOS 27.2
runtime `iOS-27-2-iPhone19-4`, `base1` of the owner's data, Metal's validation layer on. Driver: a
scratch script around `IOS_SIM_TYPE="iPhone Duo" IOS_SIM_DISPLAY=primary scripts/ios-sim.sh run --data
<data dir> --launch "+map base1" --shot 268`, which, once the map had run 30 s, switched the screens with
`screenConfig` and after each switch (6 s to settle) took a BMP screenshot of a display that was on, read
SpringBoard's line from the device's `launchctl list` and copied the engine's log. Lit pixels (any channel
above 0) were counted by a script, never by looking. Artifacts: `<artifacts>/TASK200/run/trace/`.

| state | shot of | lit pixels | SpringBoard (pid, last exit status) |
| --- | --- | --- | --- |
| both on (start) | `primary` | 2275761 of 2843532 | 94239, 0 |
| `primary` off, `primary-1` on (3 times) | `primary-1` | 0 of 5725971, each time | 94239, 0 |
| both on again (3 times) | `primary` | 0 of 2843532, each time | 94239, 0 |
| `primary-1` off, `primary` on | `primary` | 0 of 2843532 | 53543, -6 (SIGABRT) |
| both on (end) | `primary` | 0 of 2843532 (now 1398x2034, portrait) | 57741, -5 (SIGTRAP) |

The engine's log did not change through all nine states: not one `Display event:`, `Screen:` or `App:`
line. The game kept running and drawing (the app was alive, and its log has no error), but no display,
window, scene or lifecycle event reached it, so it never knew a screen had changed. When SpringBoard
died, the system terminated the app, which quit through its own path (`shutting down`, the renderer's
teardown with 0 live objects).

### The same toggles with no app (the control)

A device of the same type and runtime, booted, nothing installed, SpringBoard's home screen alone
(`<artifacts>/TASK200/control1/` and `control2/`, each device made, shut down and deleted by the script):

| run | state | shot of | lit pixels | SpringBoard |
| --- | --- | --- | --- | --- |
| control1 | start | `primary` | 2842017 of 2843532 | 18454, 0 |
| control1 | `primary` off (3 times) | `primary-1` | 0 of 5725971, each time | 18454, 0 |
| control1 | `primary` on again (3 times) | `primary` | 0 of 2843532, each time | 18454, 0 |
| control1 | `primary-1` off | `primary` | 0 | 98588, -6 (SIGABRT) |
| control1 | `primary-1` on | `primary` | 0 | 2145, -5 (SIGTRAP) |
| control2 | start | `primary` | 2842017 of 2843532 | 57847, 0 |
| control2 | `primary-1` off, then on, 3 times | `primary` | 1176 after each off; 2833547, 2842017, 1176 after each on | a new pid at each off, last exit status -6 |

The device's own log (`simctl spawn <udid> log show`) gives the reason, the same in every crash:

```
SpringBoard: (Foundation) [com.apple.Foundation:general] *** Assertion failure in -[SBMainDisplayConfigurationTransformer transformDisplayConfiguration:](), SBMainDisplayConfigurationTransformer.m:71
launchd_sim: [user/501/com.apple.SpringBoard [18454]:] exited due to SIGABRT | sent by SpringBoard[18454], ran for 153635ms
SpringBoard: (SpringBoard) [com.apple.SpringBoard:Common] SpringBoard starting up after exiting with <RBSProcessExitStatus| domain:signal(2) code:SIGTRAP(5)>.
```

control2 logged that assertion 8 times in 3 power-offs of `primary-1` (a restarted SpringBoard can assert
again within seconds) and 3 restarts after SIGABRT.

### What causes what

- **The SpringBoard trap is the simulator's.** It happens with no app on the device: SpringBoard aborts
  on its own assertion each time `primary-1` powers off (3 of 3 in control2, 1 of 1 in control1 and in
  the app run), and a SIGTRAP (-5) exit follows when it powers on again after that. Switching `primary`
  alone never crashed it (9 switches with the app, 6 without). The card's run (2026-11-19) that saw one
  -5 exit fits this: a power cycle of `primary-1`, not anything the app holds. No drawable on a
  powered-off screen is involved: the crash comes with no app and no drawable at all.
- **`primary-1` shows nothing on the simulator, in every state, app or not.** 0 lit of 5725971 with the
  outer display off, with and without the game; the simulator puts no scene, and not SpringBoard's
  either, on the inner display (as TASK239 found in [TASK172](TASK172.md)).
- **After `primary` is powered off and on, it stays black until SpringBoard restarts**, also with no app
  (control1: 0 lit after each power-on with the same SpringBoard pid; control2: lit again once a crashed
  SpringBoard had restarted).
- **The game is told nothing.** No `UIScreen` connects or disconnects (SDL would post
  `SDL_EVENT_DISPLAY_ADDED` or `REMOVED`, which the watch logs), the window's scene neither moves nor
  resizes (no safe-area or pixel-size event, no `Screen:` line), and the scene's lifecycle does not change
  (no `App:` line).

Since: the head `536255ec9` changes only `scripts/ios-sim.sh` after `c43dcb0e3` (`git diff --stat
c43dcb0e3 536255ec9 -- src scripts/ios-sim.sh`: `scripts/ios-sim.sh | 228`, 222 insertions, 6
deletions): the `--toggle` scenario, its selftest and the header. `glimp_sdl3.c`, the traced logging, is
as measured, and the trace's run used no `--toggle`.

## The fix: none possible from the game

Step 3 of the card asks the game to move its window and drawable to the screen that is on. On this
simulator there is no such screen for it: the inner display is not a `UIScreen` of the app, no event
says a screen changed, and the simulator shows nothing on `primary-1` even for SpringBoard. UIKit does
not let an app put a window on a screen that is not one of its `UIScreen`s or move its application scene
between displays: the system places the scene (TASK239). So there is nothing in `glimp_sdl3.c` or the
iOS glue to change, and no change to the renderer API, the savegame format or the protocol would help
either. The trace logging stays, iOS only, so that a run on a real iPhone Duo (the owner's fold, the hand
steps in [TASK172](TASK172.md)) shows which of these events a real fold sends; the `Display event:` lines
are the ones to read.

Landscape is unchanged, since the change only logs: on the Duo's default state the same lines as TASK172
(`ref_metal: safe area: window 2034x1398 pixels, insets left 252 top 0 right 0 bottom 102`,
`Drawable size: 1782x1296`, `Screen: window 678x466 points, ... insets left 84 top 0 right 0 bottom 34
points, orientation 1, display 1`), and the iPhone 17's below.

## The scenario: `run --toggle N`

`scripts/ios-sim.sh run ... --shot SECONDS --toggle N` (iPhone Duo; `IOS_SIM_TYPE="iPhone Duo"
IOS_SIM_DISPLAY=primary`): after the shot, N times `primary` off and then on again. After each switch
and `IOS_SIM_TOGGLE_SECONDS` (8) it shoots the display that is on as a BMP
(`DIR/toggle.<n>.<k>.<display>-<on|off>.<shot display>.bmp`; it never shoots a display that is off,
whose screenshot hangs), counts its lit pixels, reads the launcher's launchd line against the boot's
baseline and checks that the app still runs, and prints one line per state:

```
ios-sim: toggle 1/2: primary off: primary-1 84 of 128 pixels lit, launcher no crash
ios-sim: toggle 1/1: primary off: FAIL: the game drew nothing on primary-1 (0 of 128 pixels lit, under 10%)
```

A state with under 10% of its pixels lit, a launcher crash (reported and passed with
`IOS_SIM_LAUNCHER_CRASH_OK=1`, as the run's own launcher line is) or an ended app fails the run ("a toggle
line above fails the run"), after every state has been shot and the device deleted. N is at most 999 and
the wait at most 4 digits. The switches count against the start's limit (`IOS_SIM_RUN_SECONDS`, 3600):
once it has passed before a switch, that switch does not begin and the run fails (TASK324). A screenshot
whose pixel offset lies inside its header, and one whose BMP header names a compression other than none
(`BI_RGB`) or `BI_BITFIELDS`, are refused, not counted. It switches only
`primary`: switching `primary-1` off crashes the simulator's SpringBoard by itself (above), which would
fail every run for the simulator's sake.

Its selftest cases (`scripts/ios-sim.sh selftest`, against the fake `xcrun`, whose game draws on the
display that is on): `run-toggle` passes with each state shot from the display that is on;
`run-toggle-dark` (the game draws nothing after a switch) and `run-toggle-launcher-crash` (the launcher
restarts at the first switch) fail with their own lines, and `run-toggle-launcher-crash-ok` passes it
with `IOS_SIM_LAUNCHER_CRASH_OK=1`; `run-toggle-app-ends` (the app ends during a switch's wait) fails
with "the app has ended"; `run-toggle-compressed` (a BMP with `BI_RLE8` in its header) fails with "a
compressed BMP"; `--toggle` without `--shot`, `--toggle 0` and `--toggle 99999999999999999999`
(`run-toggle-too-many`) are refused, and so are a wait over 4 digits (`run-toggle-wait-too-long`,
`run-background-too-long`), switches past the limit (`run-toggle-limit`) and a pixel offset inside the
header (`run-toggle-offset`). Five mutants, each a copy of the script with one marked line
replaced, run from a tree of its own:

| mutant | the line replaced | caught by | reason |
| --- | --- | --- | --- |
| `toggle-power` | the `screenConfig` call, by `true` (no switch) | `run-toggle` | the run failed: "FAIL: the game drew nothing on primary-1" (the outer display stayed on) |
| `toggle-lit` | the lit-pixel check, by `:` (always passes) | `run-toggle-dark` | the run passed: "primary-1 0 of 128 pixels lit" |
| `toggle-cap` | the 3-digit cap on N, by `:` | `run-toggle-too-many` | the run passed: "run ok, 1 start(s)" (the cycle's test errs and no toggle runs) |
| `toggle-alive` | the check that the app still runs, by `:` | `run-toggle-app-ends` | the run passed: "primary-1 84 of 128 pixels lit" (the ended app's home screen is lit) |
| `toggle-limit` | the limit's check before each switch, by `:` | `run-toggle-limit` | the run passed: "toggle 1/1: primary on: primary 84 of 128 pixels lit" |

### On the simulator

Build `d9a3dfff0` (the scenario; `glimp_sdl3.c` as at `c43dcb0e3`): `IOS_SIM_TYPE="iPhone Duo"
IOS_SIM_DISPLAY=primary scripts/ios-sim.sh run --out <artifacts>/TASK200/toggle1 --data <data dir>
--launch "+map base1" --shot 40 --toggle 2`:

```
ios-sim: toggle 1/2: primary off: FAIL: the game drew nothing on primary-1 (0 of 5725971 pixels lit, under 10%)
ios-sim: toggle 1/2: primary on: FAIL: the game drew nothing on primary (0 of 2843532 pixels lit, under 10%)
ios-sim: toggle 2/2: primary off: FAIL: the game drew nothing on primary-1 (0 of 5725971 pixels lit, under 10%)
ios-sim: toggle 2/2: primary on: FAIL: the game drew nothing on primary (0 of 2843532 pixels lit, under 10%)
ios-sim: start 1: the app ran 85 s
ios-sim: launcher: no crash
ios-sim: a toggle line above fails the run
```

So the scenario fails on this simulator, as it should while the simulator shows nothing on either display
after a switch (the control above shows the same with no app). Its engine log has the start's lines as
TASK172 records them (`ref_metal: safe area: window 2034x1398 pixels, insets left 252 top 0 right 0
bottom 102`, `Drawable size: 1782x1296`, the `Screen:` line above), one SDL display, and no `Display
event:` line through the four switches. Its two `App: back in the foreground.` lines come at the launch,
before `client_connect`, not at a switch; the first trace run had none there, so they are the launch's
timing (UIKit's app and scene callbacks), not the toggle. The device was deleted (`Booted` count 0 before
and after).

Since: the head `536255ec9` changes only `scripts/ios-sim.sh` after `d9a3dfff0` (`git diff --stat
d9a3dfff0 536255ec9 -- src scripts/ios-sim.sh`: `scripts/ios-sim.sh | 81`, 65 insertions, 16
deletions): the selftest, the parse of `--toggle` (the cap at 999), the header and messages, and two
checks on the toggle's run path. The launcher check at each switch now passes under
`IOS_SIM_LAUNCHER_CRASH_OK=1` (unset in this run) and reads "launcher unknown" with no baseline (this
run had one), and `lit_count` refuses a BMP compressed other than `BI_RGB` or `BI_BITFIELDS`: this run's
four BMPs are 32 bits a pixel with `BI_BITFIELDS` (3) in their headers, and the head's `lit_count` counts
them as above (0 of 5725971 and 0 of 2843532 pixels lit). So the measured lines stand.

## iPhone 17 unchanged

Build `d9a3dfff0`: `scripts/ios-sim.sh smoke --out <artifacts>/TASK200/smoke-iphone17` (the default iPhone
17): `smoke ok`, `launcher: no crash`, and TASK172's lines exactly:

```
ref_metal: safe area: window 2622x1206 pixels, insets left 186 top 0 right 186 bottom 60
Drawable size: 2250x1146
Screen: window 874x402 points, 2622x1206 pixels, density 3.00, insets left 62 top 0 right 62 bottom 20 points, orientation 1, display 1
Displays (window made): 1, the window on display 1
Display 1: "1", 874x402 points at 0,0
Display scene (the window's): role UIWindowSceneSessionRoleApplication, state 0, screen 874x402 points, 1 window(s)
```

Since: the head `536255ec9` changes only `scripts/ios-sim.sh` after `d9a3dfff0` (81 lines, as above), and
none of it is on the smoke's path: the smoke takes no `--toggle`, and the selftest, `--toggle`'s parse
and `toggle_screens` are all it touches.

## Simulators

Booted before and after every run: 0 (`xcrun simctl list devices | grep -c Booted`). Five devices were
made and deleted: the two `ios-sim.sh run` devices, the smoke's and the two control devices. SpringBoard
crashed in the first trace run and in both controls, each time at a power change of `primary-1`, as
above; never in a run of `--toggle`, which leaves `primary-1` on.
