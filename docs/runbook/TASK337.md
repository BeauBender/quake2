# TASK337: the keyboard presets (WASD, classic), slice 1: the tables

The owner asked for keyboard presets and a "restore defaults" for the controller in the controls menu (#1271,
card #1281). The card is three slices, each its own pull request: the tables (this one), the plan, apply and undo,
and the menu. This slice adds only the two keyboard tables and their accessors; nothing calls them yet, so no
behaviour changes.

## Slice 1

### The rule

`src/client/input/keypreset.c` (header `src/client/input/header/keypreset.h`), pure C like `padmap.c`:

- `KeyPreset_Count(preset)`, `KeyPreset_Row(preset, i, &key, &cmd)`: the rows of `KEYPRESET_WASD` (18) and
  `KEYPRESET_CLASSIC` (26), in the order of the tables in [doc/020_installation.md](../../doc/020_installation.md#keyboard).
  Any other id has no rows.
- `KeyPreset_InScope(preset, key)`: a keyboard preset covers the keys below `K_JOY_FIRST_BTN` except `K_ESCAPE`,
  `` ` ``, `~`, `^` and `K_CONSOLE`. `KEYPRESET_PAD` (reserved for slice 2) covers `K_JOY_FIRST_BTN` to `K_LAST`,
  the `_ALT` keys too.
- `KeyPreset_Target(preset, key)`: the row's command; for `KEYPRESET_PAD` it is `PadMap_DefaultFor`, so the
  controller has no second table. NULL for a key out of scope or that the preset leaves unbound.
- Classic follows `default.cfg` as the engine binds it. The probe: the engine's bindings after `+unbindall
  +exec default.cfg`, read with `bindlist`, on the real game data
  (`<engine> -datadir <q2data> -portable +set vid_renderer soft +unbindall +exec default.cfg +bindlist +condump
  <file> +quit`). 15 of the 16 rows of the first table matched; `a` was wrong (it is `+lookup` there, and jump is on
  Space), so it was corrected, and the `default.cfg` keys of the controls menu's Keys-page commands that classic
  lacked were added (Page Down, `a`, `z`, Delete, End, `\`, Insert, Backspace, F1, Mouse 1). No game data was
  copied: only the key and command names are in the table. `default.cfg` binds no `weapprev` key, so classic omits
  it, for that reason.
- WASD has `w a s d`, Space, `c`, Mouse 1, Shift, the wheel, `q`, `e`, Tab and the item keys, and F1 (`cmd help`,
  the original help key), Backspace (`invdrop`, the original drop key) and `x` (`centerview`, a free key beside
  `w a s d`). `weapprev` is the wheel down. It binds keys only: mouse look is the `freelook` cvar, which the
  presets leave alone.
- "Each action" is every command of the controls menu's Keys page (`bindnames` in `src/client/menu/menu.c`). The
  omissions, each with its reason: classic has no `weapprev` (the original binds none); WASD has no `+left`,
  `+right`, `+lookup`, `+lookdown`, `+mlook`, `+klook` or `+strafe` (it turns and looks with the mouse; free look
  is on by default). The test lists the same omissions and checks they stay absent.
- A preset sets the keys its table names and keeps every other binding; which other keys it clears is slice 2.

### Red, then green

Red (the new tests on the parent commit f309149, whose tables lack the added rows), `make test TEST_ARGS=keypreset`:
`yq2test: 4 tests, 2 failed` (`keypreset_every_action_is_reached` and `keypreset_tables_are_the_documented_ones`).
With the tables: `yq2test: 4 tests, 0 failed`.

- `keypreset_every_action_is_reached`: both presets reach every command of the Keys page (a literal copy of
  `bindnames`) with a key in scope, except the omissions above, which must stay absent; classic has `+left` and
  `+right` on the arrows, Space for jump, `a` for look up; WASD has `w a s d`, Mouse 1, F1, Backspace and `x`.
- `keypreset_no_key_twice`: no key in a table twice, every row found again by `KeyPreset_Target`, the row count
  matches, past either end nothing and the outputs untouched.
- `keypreset_never_binds_refused_keys`: no row is Escape, the grave, tilde, caret or `K_CONSOLE`, every row is in
  scope and below the gamepad keys; the scope's edges, and the controller's scope with the `_ALT` keys.
- `keypreset_tables_are_the_documented_ones`: both tables, row for row, as the doc shows them.

### Mutants

Of the first version of the tables, 18 mutants of `keypreset.c`, each by one text replacement, each killed by `make test TEST_ARGS=keypreset`: a
duplicate key, a dropped `+attack`, a dropped `+left`, a pad key in a table, Escape and the grave in a table,
Escape or `K_CONSOLE` or the tilde let into the scope, the scope reaching the pad keys, the pad scope without the
`_ALT` keys, jump and crouch swapped, the wheel swapped, `Row` accepting `i == n` and a negative `i`, an unknown
id with rows, `Target` one row short, `Count` one short.

### What was not shown

- Nothing runs the tables yet: the plan, the apply, the undo and the menu are slices 2 and 3.
