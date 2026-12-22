# TASK337: the binding presets (WASD, classic, the controller's defaults), slices 1 and 2

The owner asked for keyboard presets and a "restore defaults" for the controller in the controls menu (#1271,
card #1281). The card is three slices, each its own pull request: the tables, the plan, apply and undo, and the
menu. Slices 1 and 2 are here; nothing in the engine calls them until slice 3, so no behaviour changes yet.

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

## Slice 2: the plan, the apply and the undo

The readings are those of INFORM29 (#1300), whose default stood after its 72 hours.

### Plan, apply and undo

- `KeyPreset_Plan(preset, &plan)` fills the caller's `keyplan_t` with every change, in key order: the key, the
  binding the player has (`was.player`) and the binding after (`to`, `""` for a clear). The texts are copies, so
  the menu can show the list for as long as it likes.
- A key the table names is listed unless it is the player's with that command already.
- A key the table does not name is cleared only when the player bound it to one of the 15 movement and look commands
  of the Keys page and the preset gives that command to some key. WASD gives none to `+left` and `+right`, so the
  classic arrows stay after it. The text is compared whole, as the Keys page does: `+forward; say go` stays.
- For `KEYPRESET_PAD` the clear never touches an `_ALT` key or a paddle (`K_PADDLE_RIGHT_1` to `K_PADDLE_LEFT_2`),
  even one that holds a stale command: a paddle bound to jump beside the button is what paddles are for. The default
  table names neither.
- `KeyPreset_Apply(&plan)` writes the plan. It refuses (returns 0, writes nothing) when a listed key no longer has
  the player's binding the list shows, since that binding would be lost unseen: a server's `game` change runs the
  new directory's `config.cfg` as the player's text while a menu is open. The caller plans again. It also refuses a
  plan that is applied, or the undo would remember the preset instead of what was there.
- `KeyPreset_Undo(&plan)` puts back the three slots of a key the apply wrote (`Key_SaveBinding`,
  `Key_RestoreBinding` in `keybind.c`): the binding in effect, the player's own and the owner. NULL stays NULL, which
  `Key_Event` tells from `""`. It returns the number of keys put back and frees the plan.
- The undo skips a key whose player's binding is no longer the text the apply wrote: one bound by hand since, or by the
  new directory's `config.cfg` after a `game` change, stays, and `config.cfg` saves it. A server's own write does not
  change the player's binding, so that key is put back. The test is of the text: a key the new directory binds to the
  preset's command, or leaves unbound where the preset cleared it, counts as the apply's and gets the old binding back.
- Under server text the three do nothing. They are functions the menu calls, not commands, so no registration can
  refuse for them: each is a `reader` line of `tests/baselines/player-only-commands.txt`, as `Key_PadDefaultsFill` is.
- The controller's defaults are written by `Key_PadDefaultsWrite`, the one writer (TASK342), with a third rule,
  `PADDEF_RESTORE`: every key given, whoever bound it. `KeyPreset_Apply` is the only new caller of `Key_SetBinding`.

### A key a server owns

#1281's comment says to skip a key the server owns; reading 4 of #1300 says that a clear takes one back. Traced
through `Key_SetBinding`, `Key_ClearForPlayer` and `Key_WriteBindingLines`:

| the key | listed | after the apply | why |
|---|---|---|---|
| the table names it | yes, also when the player's saved binding is the preset's already | the preset's command, the player's; `config.cfg` saves it | A press runs the server's text, so the key is not as the preset wants. Skipped, the player who chose WASD has a dead `w`, and after a server's `unbindall`, which marks every key the player had bound, the preset would do nothing at all. It is what the player's own `bind` does. |
| not named, the player's saved binding is stale | yes | unbound, the player's; `config.cfg` drops the line | Skipped, `config.cfg` keeps the stale line and it is back at the next start. `Key_ClearForPlayer` would put the stale binding into effect, the opposite of the plan, so the clear is a player's `""`. |
| not named, nothing stale saved | no | as before, the server's | What the server bound is not the player's to judge, `+forward` too. Here the skip holds. |

So the skip is for the keys a preset has no business with, and for a writer that nobody asked (the autobind, FIX383,
whose rule is unchanged). In each row the player's saved binding is lost only if the list shows it, and nothing the
server wrote reaches `config.cfg`, since only the player's text is saved. Where the two texts of a change are equal,
the server owned the key: `was.server` says so, for slice 3 to word.

### Red, then green, of slice 2

Red, on empty bodies: `make test TEST_ARGS=keypreset` gave `yq2test: 14 tests, 10 failed` and `make test
TEST_ARGS=keybind` gave `yq2test: 27 tests, 2 failed`. Green: 14 and 27 tests, 0 failed, also with
`ASAN=1 UBSAN=1`. Apple's toolchain has no leak checker (`detect_leaks is not supported on this platform`), so every
round trip of a plan compares the zone's bytes and blocks before and after.

The undo's skip came with three more tests (`keypreset_undo_*`: a later binding, a new
directory's, a server's write). On the undo that put every key back, `yq2test: 17 tests, 2 failed` (the server's write
passes there too); with the skip, `yq2test: 17 tests, 0 failed`.

26 mutants of `keypreset.c` and `keybind.c`, each by one text replacement and with the object removed before each
build (this `make` compares whole seconds and otherwise reuses the last mutant's object), are each killed by those
two runs, and the unmutated control passes: each part of the listing rule, the scope, the `_ALT` and paddle
exceptions, five of the 15 commands dropped, the three server-text checks, a second apply and a second undo, an old
plan written, the save at the apply, the two frees, each slot of the restore, and the writer's rule.

### What slice 2 does not show

- `Key_WriteBindings` itself is in `cl_keyboard.c`, which the suite does not link: the tests read the lines of
  `Key_WriteBindingLines`, which it calls for every bind line.
- Nothing in the engine calls the three yet; the menu is slice 3. Restoring the controller's defaults replaces a
  `+joyaltselector` on a button the table names (it is in the list), which leaves the `_ALT` layer bound and out of
  reach until the player binds the selector again.
