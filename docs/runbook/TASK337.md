# TASK337: the keyboard presets (WASD, classic), slice 1: the tables

The owner asked for keyboard presets and a "restore defaults" for the controller in the controls menu (#1271,
card #1281). The card is three slices, each its own pull request: the tables (this one), the plan, apply and undo,
and the menu. This slice adds only the two keyboard tables and their accessors; nothing calls them yet, so no
behaviour changes.

## Slice 1

### The rule

`src/client/input/keypreset.c` (header `src/client/input/header/keypreset.h`), pure C like `padmap.c`:

- `KeyPreset_Count(preset)`, `KeyPreset_Row(preset, i, &key, &cmd)`: the rows of `KEYPRESET_WASD` (15) and
  `KEYPRESET_CLASSIC` (16), in the order of the tables in [doc/020_installation.md](../../doc/020_installation.md#keyboard).
  Any other id has no rows.
- `KeyPreset_InScope(preset, key)`: a keyboard preset covers the keys below `K_JOY_FIRST_BTN` except `K_ESCAPE`,
  `` ` ``, `~`, `^` and `K_CONSOLE`. `KEYPRESET_PAD` (reserved for slice 2) covers `K_JOY_FIRST_BTN` to `K_LAST`,
  the `_ALT` keys too.
- `KeyPreset_Target(preset, key)`: the row's command; for `KEYPRESET_PAD` it is `PadMap_DefaultFor`, so the
  controller has no second table. NULL for a key out of scope or that the preset leaves unbound.
- Classic follows the keys `default.cfg` binds, as `docs/runbook/TASK278.md` records them (arrows walk and turn,
  strafe, jump, crouch, next weapon, attack, inventory). `default.cfg` is game data and is not copied: the keys
  were written from the original layout (`,` and `.` strafe, `a` jump, `c` crouch, Ctrl attack, `/` next weapon),
  not read from a file here. A run against a real `default.cfg` that diffs it with the table is the check this
  slice does not do.
- WASD has `w a s d`, Space, `c`, Mouse 1, Shift, the wheel, `q`, `e`, Tab and the item keys. It binds keys only:
  mouse look is the `freelook` cvar, which the presets leave alone.

### Red, then green

Red (the tests with `keypreset.c` stubbed to return 0 and NULL), `make test TEST_ARGS=keypreset`:
`yq2test: 4 tests, 4 failed`. With the tables: `yq2test: 4 tests, 0 failed`.

- `keypreset_every_action_is_reached`: both presets reach `+forward +back +moveleft +moveright +moveup +movedown
  +attack +speed weapnext inven invuse invprev invnext` with a key in scope; classic has `+left` and `+right` on
  the arrows; WASD has `w a s d` and Mouse 1.
- `keypreset_no_key_twice`: no key in a table twice, every row found again by `KeyPreset_Target`, the row count
  matches, past either end nothing and the outputs untouched.
- `keypreset_never_binds_refused_keys`: no row is Escape, the grave, tilde, caret or `K_CONSOLE`, every row is in
  scope and below the gamepad keys; the scope's edges, and the controller's scope with the `_ALT` keys.
- `keypreset_tables_are_the_documented_ones`: both tables, row for row, as the doc shows them.

### Mutants

18 mutants of `keypreset.c`, each by one text replacement, each killed by `make test TEST_ARGS=keypreset`: a
duplicate key, a dropped `+attack`, a dropped `+left`, a pad key in a table, Escape and the grave in a table,
Escape or `K_CONSOLE` or the tilde let into the scope, the scope reaching the pad keys, the pad scope without the
`_ALT` keys, jump and crouch swapped, the wheel swapped, `Row` accepting `i == n` and a negative `i`, an unknown
id with rows, `Target` one row short, `Count` one short.

### What was not shown

- Nothing runs the tables yet: the plan, the apply, the undo and the menu are slices 2 and 3.
- The classic table against a real `default.cfg`.
