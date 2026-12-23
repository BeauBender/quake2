# TASK350: the iOS first start's controller defaults are tested by what they do

Card #1370, from the round-2 review of FIX386 (#1321).

## What was wrong

`Key_DefaultPadBinds` (`src/client/cl_keyboard.c`) is compiled only for iOS, tvOS and visionOS, so no unit test
reached it. Rule 7 of `tests/check-keyboard-sites.sh` held its text instead, with 73 lines of tests and 32
mutants, and each review round of FIX386 found another spelling that it let through.

## What changed

- The body is now `Key_PadDefaultsFirstStart(qboolean *done)` in `src/client/keybind.c`, which every platform
  compiles and the unit suite links. Its statements and their order are the old ones.
- `Key_DefaultPadBinds` keeps the platform's `#if`, the static flag of this start and the one call. The flag is
  an argument so that a test can begin a new start; no test hook is needed in the shipped code.
- Rule 7 holds those three things, whole, with one pattern and four mutants (no call, a flag that is not
  static, a flag set back before the call, the `#if` without `TARGET_OS_IPHONE`). The check went from 686 to 525
  lines and from 91 to 63 mutants.
- Rule 8 lists `Key_PadDefaultsFirstStart` of `keybind.c` as the caller of `Key_PadDefaultsWrite` in place of
  `Key_DefaultPadBinds`; a new caller is refused as before (`sdl3-defaults-write`).

## Tests

In `tests/unit/test_keybind.c`, with a real `config.cfg` in the suite's own game directories. The first two were
there and called `Key_PadDefaultsWrite` themselves; they now call the real function.

| Case of the card | Test (`keybind_pad_defaults_...`) |
|---|---|
| no `config.cfg`: the touch defaults are written | `first_start_rows`, `first_start_keeps_bound_key` |
| a `config.cfg`, in `baseq2` or (an empty one) in the running mod's directory: nothing is written | `first_start_config_binds_nothing` |
| a second call writes nothing, after a start that wrote and after one that did not | `first_start_runs_once`, `first_start_config_runs_once` |
| a server's unbinding is kept | `first_start_runs_once` |

The last case means a server that unbinds a key during play, after which a game directory change runs the
configuration files again. The first call comes from the engine's own start, before any connection, so there is
no server's binding for it to keep.

Red: with an empty `Key_PadDefaultsFirstStart`, four of the five tests failed; `first_start_config_runs_once`
wants nothing written and is proved by its mutants. Mutants of `keybind.c`, each caught:

| Mutant | Tests that fail |
|---|---|
| `>= 0` turned to `< 0`, or `have_config` inverted in the call | all five |
| `>= 0` turned to `== 0`, or `have_config` always 0 | the two `config` ones |
| `>= 0` turned to `> 0` | `config_binds_nothing` |
| `have_config` always 1 | all but `config_runs_once` |
| `PADDEF_AUTOBIND` for the rule | the two `config` ones |
| `PADDEF_RESTORE` for the rule | the two `config` ones, `keeps_bound_key` |
| `NULL` for the keys | `rows`, `keeps_bound_key`, `config_binds_nothing` |
| the flag never set, or not read | `runs_once`, `config_runs_once` |
| the flag set only by a start that wrote | `config_runs_once` |
| the test of the flag turned round, or the call left out | all but `config_runs_once` |
| a second write with `PADDEF_AUTOBIND` | all but `runs_once` |

The flag set after the write instead of before it, on every path, passes: neither the file lookup nor the
writer calls back into this function, so the two orders do the same.

## Not shown

- The platform's `#if` and the static flag are text to the suite: rule 7 holds them. A macro defined elsewhere
  that changes a name in that body is left to review, as before.
- A platform's `#if` inside the moved body (`Key_PadDefaultsFirstStart`): the suite compiles it for macOS only, rule 7
  reads `cl_keyboard.c` alone, and the iOS check compiles the file without running it. So no check sees it.
- `(void)(nkeys++, 0);` after the count reads one number behind the keys (nine then, twelve since
  [TASK364](TASK364.md)). That number was no controller button in the build tried, so the same keys were bound and only
  the address sanitizer reports it.
- That `Qcommon_ExecConfigs` (`src/common/frame.c`) calls `Key_DefaultPadBinds`: no check held it before, and
  none does now.
- Another caller of `Key_PadDefaultsFirstStart`, with a flag of its own: rule 8 holds who calls the writer, not
  who calls its callers.
