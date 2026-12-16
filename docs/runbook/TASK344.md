# TASK344: site rules for the sdl3.c call sites, and doc/085 names every unit-linked file

From AR-05 and AR-06 of the architecture review `docs/reviews/2026-12-15-window-0b0b6d03.md`.

## The sdl3.c sites

`tests/check-input-sites.sh` is a new file rather than more rules in `tests/check-keyboard-sites.sh`: that check
holds `cl_keyboard.c`, takes that one file as its argument, and its mutants edit that file. The sites here are in
another file with another reason the suite cannot link it (SDL), so they get the same shape in a check of their own.
Each rule reads the comment-stripped, whitespace-collapsed body of the function that holds the call, found by its
name in column 0, and matches locals as any identifier, so a reflowed call or a renamed local passes.

| Card | Function | Rule |
|---|---|---|
| TASK330 | `IN_TouchEvent`, `IN_TouchOverlay`, `IN_TouchSend` | `IN_TouchShown()` before `Touch_Down`, `Touch_Drawables`, `Touch_Output` |
| FIX374 | `IN_TouchAttach` | `SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0")` |
| FIX374 | `IN_PointerEvent` | goes on only for `SDL_EVENT_MOUSE_REMOVED` and `SDL_EVENT_WINDOW_FOCUS_LOST`, then releases buttons `K_MOUSE1` to `K_MOUSE5` |
| FIX374 | `IN_Update` | the event loop calls `IN_PointerEvent` before its `switch` |
| TASK278 | `IN_HardwareKey` | asks `Touch_CommandTap`, sends an Esc press and release, returns the result against `TOUCH_TAP_PASS` |
| TASK278 | `IN_Update` | the key case asks `IN_HardwareKey` first and breaks when it says so |
| TASK333 | `IN_Controller_Init` | `Key_PadAutoBind(!touch_in_use)` for an open controller |
| TASK333 | `IN_Update` | `Key_PadAutoBindPending(controller != NULL, !touch_in_use)` |
| FIX376 | `IN_TouchSend` | each of the four stick values through `Touch_StickKept(touch_in_use, <axes>[TOUCH_AXIS_...], <value>)` after `Touch_Output` |

24 mutants, each refused by the rule of its site (checked with a copy of the check that printed the refusal of each):
the three `IN_TouchShown` calls removed and one moved after `Touch_Drawables`, the hint removed and set to `"1"`, the
release removed, the focus-lost case dropped, the release loop cut to one button, the `IN_PointerEvent` call removed,
the `IN_HardwareKey` call made `if (0)` and its `break` removed, the tap not asked, no Esc, `return false`, the
autobind removed and given `true`, the pending call removed, each `Touch_StickKept` line deleted, one given the wrong
axis, and an `IN_TouchShown` call put in a comment. Two equivalent forms pass: a `Touch_StickKept` call split over
lines with a comment in it, and the locals of four functions renamed.

```
check-input-sites: ok, 24 mutants refused
```

## doc/085 and TEST_OBJS

`tests/check-unittest-doc.sh` reads the `TEST_OBJS` assignment of the `Makefile` (with its continuation lines),
takes the basename of every `src/**.o` (less `main.o`, which the assignment filters out), and requires `NAME.c` in
`doc/085_unittests.md`, not as the tail of a longer name (`test_padmap.c` does not name `padmap.c`). The server
objects come in as `$(SERVER_OBJS_)` and the doc covers them as the objects of `q2ded`. Its self-check removes each
name in turn from a copy of the doc and requires a refusal.

Before the doc was fixed it named 23 of the 30: `cl_cinsize.c`, `keypreset.c`, `optimize.c`, `optsearch.c`,
`padmap.c`, `rtpreset.c` and `touch.c` were missing, the seven of AR-06. The doc now names each with its test file.
On a copy with `padmap.c` removed:

```
check-unittest-doc: .../085-nopadmap.md does not name padmap.c, which TEST_OBJS links into the unit suite
check-unittest-doc: ok, 30 files named, 30 mutants refused
```

`CLAUDE.md` now says "the client files `doc/085_unittests.md` lists" in place of its hand list of ten, and the
failing-test rule reads "one of the client files doc/085 lists".

## Wiring

Both checks are in `gate_quick` of `scripts/test.sh`, in `tests/ci-checks.txt`, and in the `fast` group of
`tests/ci-map.txt` (rubric item 1: text checks that run on every gate, in about 2 s and 1 s on the M6 host).

## Not shown

The checks read source text: they do not build `sdl3.c` or run the engine, and a site rewritten into a form the
rules do not foresee (a helper that wraps the call, say) is refused and needs its rule widened. `scripts/test.sh` was
not run by the implementer.
