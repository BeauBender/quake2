# TASK333: a controller works at once, with the names printed on it

Asked for by the owner: on the Mac a controller's buttons were unbound (`BTN_EAST (248) is unbound, hit F4 to
set.`), and the default bindings existed for iOS only (TASK150). This is the first slice of the card: the
controller's default mapping and the button names. The keyboard presets (WASD with mouse look, classic Quake II),
"restore defaults" for the controller in the controls menu, and the preview, the question and the undo of a preset
are left for a card of their own.

## The rule

`Key_PadAutoBind` (`src/client/cl_keyboard.c`), called by `IN_Controller_Init` (`src/client/input/sdl3.c`) after
it opened a controller, with the pure parts in `src/client/input/padmap.c`:

- **When**: the controller opened is a physical one, not the iOS touch pad (`touch_in_use`); `joy_autobind` is
  `1`; and no controller button is bound by the person (`PadMap_Untouched`).
- **"No controller button bound by the person"**: every gamepad key, from `K_JOY_FIRST_BTN` to the last `_ALT`
  key, is unbound (no binding, or an empty one) or holds exactly its own default command. A key the table has no
  default for, bound to anything, is the person's; so is a default key bound to anything else. The keyboard and
  the mouse do not count.
- **What**: each key of the table that is unbound gets its command, written as the player's (so `config.cfg`
  saves it as a `bind` line). A bound key is never replaced. Then `joy_autobind` turns to `0`.
- **Once**: `joy_autobind` is archived, so the fill happens once per configuration, not at every connect. A
  button the person unbinds later stays unbound, even when the rest still holds the defaults. Deleting
  `config.cfg` resets the bindings and the cvar together. `joy_autobind 1` asks for the fill again, but the
  fill still needs `PadMap_Untouched`: while any controller key holds a binding of the person's, nothing is
  filled. To get the defaults back today: unbind the controller keys, `joy_autobind 1`, reconnect the
  controller. "Restore defaults" in the controls menu comes with TASK337 (#1281). The plain rule "fill while
  nothing is bound" was not taken: it would undo a person who unbound one default and kept the others.
- **Not from a server line, but later**: a controller can be opened while server text runs: a server's
  `precache` runs `CL_RegisterSounds`, which calls `IN_Update` (`cl_parse.c`), and the countdown there runs
  `IN_Controller_Init`. Filling then would make the bindings the server's, so `Key_PadAutoBind` only marks the
  fill pending. `Key_PadAutoBindPending`, called at the start of every `IN_Update`, runs it at the first call
  outside server text, if a controller is still open (the physical test and the judge in `Key_PadDefaultsFill`
  are asked again then); with no controller open the pending fill is dropped, and the next open asks again.
  (`vid_restart` does not reopen input, so it is not such a path.)
  2026-12-22 (FIX457): a key that the same `IN_Update` reads is the player's own, whatever line runs. Only the
  fill, which no key starts, waits.
- **The configs run first**: `Qcommon_ExecConfigs` (`exec default.cfg`, `config.cfg`, `autoexec.cfg`) runs
  before `CL_Init`, and so before the first `IN_Controller_Init`.

### The iOS touch defaults

2026-12-18 (FIX386): stale. TASK342 merged the tables: `Touch_DefaultBind` is gone, and `Key_DefaultPadBinds` writes the touch keys through `Key_PadDefaultsWrite` with `PADDEF_FIRST_START`. The paragraph below is as TASK333 wrote it.

They stay separate and unchanged: `Touch_DefaultBind` still binds, on a fresh start of iOS, tvOS and visionOS
(`Key_DefaultPadBinds`), the nine keys the touch controls press. The controller table holds those nine keys with
the same commands (a test), so a start that has them is "untouched", and a physical controller opened later
fills the rest (the d-pad, LT, the right stick's press), as long as no controller key holds a binding of the person's by
then. With the touch pad only, nothing is filled: an iPad
with the touch controls is unchanged.

### The names

`PadMap_LabelStyle`: with `joy_labels -1`, an Xbox controller (by SDL's type) gets A/B/X/Y, a PlayStation one
(by type, or a south button labelled cross) CROSS/CIRCLE/SQUARE/TRIANGLE, a Nintendo one its own, and any other
physical controller the Xbox names (before: the SDL names). The touch pad and no controller keep the SDL names
(`BTN_SOUTH`), as before. The name tables moved from `cl_keyboard.c` to `padmap.c` unchanged.

The table itself is in [doc/020_installation.md](../../doc/020_installation.md#controllers).

## Proof

Red, 67f5c16a9 (the tests with a stub `padmap.c`), `make test TEST_ARGS=padmap`: `yq2test: 8 tests, 8 failed`.
With the module: `yq2test: 8 tests, 0 failed`.

36 mutants of `padmap.c`, each written into the file, built and run with `TEST_ARGS=padmap`, all killed:

- `PadMap_Default`: the start test dropped; the end off by one.
- `PadMap_DefaultFor`: never found; always the first entry.
- `PadMap_Untouched`: an empty binding counted; the first gamepad key, the `_ALT` keys, the last key skipped; a
  key with no default allowed; a changed default allowed; always true.
- `PadMap_AutoWanted`: each of `joy_autobind`, physical and untouched ignored. 2026-12-15: TASK342 removed
  `PadMap_AutoWanted` and these three mutants: it had no caller after FIX383 moved the judge into
  `Key_PadDefaultsFill` (`keybind.c`), whose `keybind_pad_autobind_*` tests hold the three cases.
- `PadMap_StyleName`: the SDL style not refused; a style past the end not refused; the face range taking the
  d-pad or losing the south button; the trigger range taking an `_ALT` key, or no triggers; the paddle range
  taking the touchpad, or losing MISC1; an empty name (Start) returned.
- `PadMap_LabelStyle`: an out-of-range request kept; a request of `0` ignored; no pad detected; the touch pad
  detected; an unknown controller left with SDL names; the detected kind ignored.
- The tables: attack dropped; the inventory dropped; one key twice; a touch default changed; Start bound; the
  Xbox A and the PlayStation cross renamed.

## What was not shown

There is no controller on this machine, so the engine was not run with one. No test reaches `Key_PadAutoBind` or
`Key_PadAutoBindPending` (their `cl_keyboard.c` is not linked into the unit suite) or the detection switch in `IN_GamepadLabels_Changed`.

A run with a real controller should check, with `-portable` and no `config.cfg`:

1. An Xbox controller: each button of the table does its command; `bindlist` shows them; the console printed
   `The controller has the default mapping (joy_autobind).`; the binding page names A, B, X, Y, LB, RT.
2. Quit, start again: `joy_autobind` is `0` in `config.cfg`, the bindings are there as `bind` lines.
3. `unbind DP_UP`, reconnect the controller: DP_UP stays unbound.
4. A PlayStation controller (DualShock 4 or DualSense): the binding page names CROSS, CIRCLE, SQUARE, TRIANGLE.
5. A third-party pad SDL reports as a standard gamepad: the Xbox names.
6. A `config.cfg` with one controller button bound to something else and `joy_autobind 1`: nothing filled.
7. On an iPad with the touch controls: the overlay's buttons do what they did; a controller connected later
   gets the full table.
