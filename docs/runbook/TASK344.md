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

## Round 1

The three-pass review of `6da3f96` found two Important items and some notes; security was clean. Each fix is a commit
of its own.

- **A site compiled out passed (correctness I1).** `IN_PointerEvent(&event)` and the `IN_HardwareKey` test in
  `IN_Update` sit under `#if defined(__APPLE__) && TARGET_OS_IOS`. The `#` lines were kept by the flattening but read
  by no rule, so `#ifdef NEVER_DEFINED` in place of the guard passed. Rules 3 and 4 now require that guard as the line
  right before each call and `#endif` right after it (the loop's brace, guard, call, `#endif`, `switch`; in the key
  case no other preprocessor line between the case's brace and the guard). The mutants `pointer-compiled-out` and
  `hardware-key-compiled-out` find the guard by pattern (the guard line whose next line holds the call) and turn it
  into `#ifdef NEVER_DEFINED`; the check of `6da3f96` passes both copies, this one refuses them.
- **The autobind fill under a dead condition (spec I1, the owner's comment on #1313).** Rule 6 of
  `tests/check-keyboard-sites.sh` accepted `if (0) Key_PadDefaultsFill(physical);`. It now requires the call to follow
  a `;` or `}` and to be the last statement of the flattened body. New mutant `autobind-fill-dead`. Only rule 6 and
  its mutant changed (TASK342 adds a rule 7 to that file).
- **Dead-code forms (spec N2, correctness N5).** Rule 7 of `tests/check-input-sites.sh` reads the eight held bodies
  in one pass and refuses `if (0)` and `#if 0`, with any spacing, in any of them. Mutants `dead-if-0` (in
  `IN_TouchSend`) and `dead-hash-if-0` (around the hint in `IN_TouchAttach`). Its header says what it does not catch:
  a `return;` or `goto` before a site, `if (false)`, `while (0)`, an `#if` on an undefined macro, a branch that makes
  a call unreachable.
- **The doc check (correctness N1 to N3, security N2).** A name now ends at a non-name character on the right as on
  the left, in the check and the mutant `sed` alike, so `sw_view.cfg` does not name `sw_view.c`.
  `src/backends/unix/main.o` is skipped by its full path, so a `main.o` elsewhere is required as `main.c`. Every
  assignment to `TEST_OBJS` is read, `+=` included (the choice was to read them, not to refuse them). Three cases
  are refused: a `.cfg` name in a copy of the doc, a `src/client/main.o` line and a `TEST_OBJS +=` line in copies of
  the `Makefile`; the check of `6da3f96` passes all three.
- **Times (spec N4).** The `gate_quick` comment in `scripts/test.sh` lists `input-sites 3` and `unittest-doc 1`,
  measured alone on an 8-core host at load 5, where `keyboard-sites` took 2; the list stays in order of time.

```
check-input-sites: ok, 28 mutants refused
check-unittest-doc: ok, 30 files named, 33 mutants and cases refused
check-keyboard-sites: ok, 31 mutants refused
```

`scripts/test.sh` was not run by the implementer of this round.

## Round 2

The review of `aac52db` found spec clean, one correctness Important item and a security note. Each fix is a commit
of its own, in `tests/check-input-sites.sh`.

- **Two rules looser than the header (correctness I1).** Rule 4 matched the Esc press and release without their
  condition, so deleting `if (r == TOUCH_TAP_ESCAPE)` passed; it now requires the two `IN_KeyEvent(K_ESCAPE, ...)`
  calls as the block of `if (<result> == TOUCH_TAP_ESCAPE)`. Rule 3 did not hold the loop's start or the index passed
  to `GLimp_ButtonChanged`; it now requires `for (<i> = 0; ...` and `GLimp_ButtonChanged(..., <i>, false)`. New
  mutants `hardware-key-escape-unconditional`, `pointer-from-second-button` and `pointer-releases-button-zero`; the
  check of `aac52db` passes all three copies, this one refuses each by its own rule.
- **Preprocessor conditionals (correctness N2).** Rule 7 refuses any `#if`, `#ifdef`, `#ifndef` or `#elif` in the
  held bodies that is not one of the six guards they hold today, listed once in `$guards` and compared after comments
  are removed and white space collapsed; `#if 0` is now one case of that rule. New mutant `hint-compiled-out` wraps
  the mouse-touch hint in `#ifdef NEVER_DEFINED`. The header lists what rule 7 still does not catch, now including a
  listed guard moved around a site and an `#else` branch of a listed guard.
- **A decoy definition (security N1).** `body()` read the first column-0 `NAME(` line, so a copy of a held function
  above the real one (under `#ifdef NEVER_DEFINED`, outside every body the rules read) became the body every rule
  read. Rule 0 requires exactly one such line for each held function (`$held_fns`, which rule 7 reads too). New
  mutant `decoy-above-real` adds a decoy `IN_TouchAttach` and blanks the real hint. A `grep` or `awk` error in rule 7
  now fails the check, where `|| true` read it as no match.

```
check-input-sites: ok, 33 mutants refused
```

`scripts/test.sh` was not run by the implementer of this round.
