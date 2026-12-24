# TASK342: one table and one writer for the controller's default bindings

From the architecture review of the window to 91e8af0aa (AR-02, [the review](../reviews/2026-12-15-window-0b0b6d03.md)).

## What moved

- **One table.** `pad_defaults` in `src/client/input/padmap.c` is the only table of the controller's default
  bindings. The keys the iOS touch overlay presses are a filter over it: `pad_touch_keys`, nine K_ codes in the
  order the iOS first start bound them, read through `PadMap_TouchKeys(&keys)`. The string table
  `default_binds` and `Touch_DefaultBind` left `src/client/input/touch.c`. Each old key name resolved, through
  `cl_keyboard.c`'s `gamepadbtns` table, to the K_ code that now stands in its place (`SHOULDR_LEFT` is
  `K_SHOULDER_LEFT`, and so on), and each command was already the padmap row's.
- **One writer.** `Key_PadDefaultsWrite(keys, nkeys, rule, have_config)` in `src/client/keybind.c` writes the
  default command of each key of `keys` (or, with `keys` NULL, of each row of `pad_defaults` in its order) where
  the rule consents:
  - `PADDEF_FIRST_START`: `Touch_WantBind(have_config, the key is bound in effect)`, the rule
    `Key_DefaultPadBinds` had;
  - `PADDEF_AUTOBIND`: the player's slot is empty and the server does not own the key, the rule
    `Key_PadDefaultsFill` had (FIX383); `have_config` is not read.
- **The triggers are unchanged.** `Key_DefaultPadBinds` (`cl_keyboard.c`, iOS only) still runs once per start,
  reads `config.cfg` and now calls the writer over `PadMap_TouchKeys` with `PADDEF_FIRST_START`; it has no loop
  of its own. `Key_PadDefaultsFill` keeps its server-text, physical and `joy_autobind` checks, sets
  `joy_autobind` to 0, judges with `PadMap_Untouched(keybindplayer)`, calls the writer with `keys` NULL and
  `PADDEF_AUTOBIND`, and prints its one line. `Key_PadAutoBind`'s deferral is untouched.
- **The entry point for TASK337.** The controller preset (`KEYPRESET_PAD`, card #1281) can call
  `Key_PadDefaultsWrite` with a rule of its own; no preset was added.
- No module API, savegame, cvar or command changed; `sdl3.c` and `frame.c` are unchanged.

## The equivalence tests

Four tests in `tests/unit/test_keybind.c` assert, for every key, the exact (key, command) set each trigger
writes, as the player's own binding, and that nothing else is bound:

- `keybind_pad_defaults_autobind_rows`: `Key_PadDefaultsFill(true)` on an empty table writes the 15 rows.
- `keybind_pad_defaults_autobind_keeps_bound_key`: a key the server bound keeps that binding and stays the
  server's; the other 14 rows are written.
- `keybind_pad_defaults_first_start_rows`: the iOS first start on an empty table without a `config.cfg` writes
  the twelve touch rows (nine before [TASK359](TASK359.md) and [TASK364](TASK364.md)).
- `keybind_pad_defaults_first_start_keeps_bound_key`: a key the player bound, and then a key the server bound,
  is kept with its owner and the other eleven rows are written; with a `config.cfg` nothing is written.

`Key_DefaultPadBinds` is compiled only under `TARGET_OS_IPHONE` and cannot be reached from the unit build. So
the first-start tests run its body: before the change, a copy of its loop (`Touch_DefaultBind`, the key names
resolved as `gamepadbtns` resolves them, `Touch_WantBind` over `keybindings`, `Key_SetBinding`); after it, the
call it now makes, `Key_PadDefaultsWrite` over `PadMap_TouchKeys` with `PADDEF_FIRST_START`. The expected rows
and every assertion are the same in both.

2026-12-22 (TASK350): the body is now `Key_PadDefaultsFirstStart` (`keybind.c`), which every platform compiles,
and the first-start tests call it. Only the platform's `#if`, the flag and the one call stay in
`Key_DefaultPadBinds`.

Green on the code before the change (commit c6bbfcff1, on top of origin/main ed67b4702):

```
ok keybind_pad_defaults_autobind_keeps_bound_key
ok keybind_pad_defaults_autobind_rows
ok keybind_pad_defaults_first_start_keeps_bound_key
ok keybind_pad_defaults_first_start_rows
yq2test: 4 tests, 0 failed
```

Green after it (commit ff4103dae): the same four `ok` lines and `yq2test: 4 tests, 0 failed`.

## Tests that moved

- `touch_default_bindings_are_the_gamepad_set` (`test_touch.c`) moved to `test_padmap.c` as
  `padmap_touch_defaults_are_the_gamepad_set`: the same nine rows in the same order, the key names as their K_
  codes, the commands through `PadMap_DefaultFor`. Its past-the-end checks became a check of the count (9).
- `padmap_holds_the_touch_defaults` (`test_padmap.c`) reads `PadMap_TouchKeys`: each touch key has a row in the
  table, and none is listed twice.
- `touch_default_binds_are_made_only_without_a_config_and_over_no_binding` (`test_touch.c`, the
  `Touch_WantBind` truth table) is renamed `touch_default_bindings_are_made_only_without_a_config_and_over_no_binding`,
  its assertions unchanged.
- The FIX383 autobind tests in `test_keybind.c` are unchanged.

## Proof

- `make test`: `yq2test: 837 tests, 0 failed` (the lone `FAIL runner_expect_exit_signalled` line is the runner's
  self-test).
- `make client` and `make ios` build; the iOS simulator executable links `Key_DefaultPadBinds` (its `done`
  flag, so the `TARGET_OS_IPHONE` branch), `Key_PadDefaultsWrite` and `PadMap_TouchKeys`. The app was not run.
- `grep -rn 'default_binds\|Touch_DefaultBind' src tests` is empty.

## Round 1

The review of d11abd6 left one Important finding (I1) and one note (N2).

- **I1 (a), `PadMap_AutoWanted` removed.** It had no caller since FIX383 moved the judge into
  `Key_PadDefaultsFill` (`keybind.c`). It, its declaration in `padmap.h` and its test `padmap_auto_wanted` are
  gone. Of the test's three cases, the touch pad (`keybind_pad_autobind_fresh_gets_defaults`) and a binding of
  the player's (`keybind_pad_autobind_own_binding_refused`) were already held against the real function;
  `joy_autobind` off is now asserted in `keybind_pad_autobind_fresh_gets_defaults`: with it `0`, a physical
  controller fills nothing. A mutant of `Key_PadDefaultsFill` that ignores `joy_autobind` makes that test
  fail. The TASK333 runbook notes the three removed mutants. `git grep PadMap_AutoWanted -- src tests` is
  empty.
- **I1 (b), doc/020's controllers paragraph** now says what `Key_PadDefaultsFill` does: the judge reads the
  person's own saved bindings, not the ones in effect; a button a server bound keeps the server's binding;
  `joy_autobind` turns to `0` whether or not the defaults were written.
- **N2, rule 7 of `tests/check-keyboard-sites.sh`.** `Key_DefaultPadBinds` (`cl_keyboard.c`) is compiled only
  under `TARGET_OS_IPHONE`, so no unit test reaches it. The rule requires its body to hand
  `PadMap_TouchKeys`'s list to `Key_PadDefaultsWrite` with `PADDEF_FIRST_START`, with no loop and no
  `PadMap_Default` call of its own. Three mutants are refused: `first-start-autobind-rule`
  (`PADDEF_AUTOBIND`), `first-start-null-keys` (`NULL` keys) and `first-start-own-loop` (a loop over
  `PadMap_Default` after the call, refused by the loop clause alone).

Proof: `make test`: `yq2test: 836 tests, 0 failed` (837 before, less `padmap_auto_wanted`; the lone `FAIL
runner_expect_exit_signalled` line is the runner's self-test). `tests/check-keyboard-sites.sh`:
`check-keyboard-sites: ok, 33 mutants refused` (30 before).
