# TASK337: the binding presets (WASD, classic, the controller's defaults), slices 1 to 3

The owner asked for keyboard presets and a "restore defaults" for the controller in the controls menu (#1271,
card #1281). The card is three slices, each its own pull request: the tables, the plan, apply and undo, and the
menu. All three are here; slice 3, at the end, is the first that the player sees.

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
- `keypreset_tables_are_the_documented_ones`: compares both tables, row for row, with a copy typed into the test from
  `doc/020_installation.md`. It does not read the document, so an edit to the document alone leaves it green.

Since [TASK345](TASK345.md), slice F, neither test holds a copy: the first is in `test_menu_saved.c` and reads
`bindnames` itself, the second reads the document.

### Mutants

Of the first version of the tables, 18 mutants of `keypreset.c`, each by one text replacement, each killed by `make test TEST_ARGS=keypreset`: a
duplicate key, a dropped `+attack`, a dropped `+left`, a pad key in a table, Escape and the grave in a table,
Escape or `K_CONSOLE` or the tilde let into the scope, the scope reaching the pad keys, the pad scope without the
`_ALT` keys, jump and crouch swapped, the wheel swapped, `Row` accepting `i == n` and a negative `i`, an unknown
id with rows, `Target` one row short, `Count` one short.

### What was not shown

- Slice 1 ran the tables nowhere: the plan, the apply and the undo came with slice 2, the menu with slice 3.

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
  So does a key the player bound by hand since to the same text. The menu therefore drops the undo when the game
  directory changes.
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
the server owned the key: `was.server` says so, and the menu words it.

### Red, then green, of slice 2

Red, on empty bodies: `make test TEST_ARGS=keypreset` gave `yq2test: 14 tests, 10 failed` and `make test
TEST_ARGS=keybind` gave `yq2test: 27 tests, 2 failed`. Green: 14 and 27 tests, 0 failed, also with
`ASAN=1 UBSAN=1`. Apple's toolchain has no leak checker (`detect_leaks is not supported on this platform`), so every
round trip of a plan compares the zone's bytes and blocks before and after.
The undo's skip added three tests (`keypreset_undo_*`): 17 tests, 2 failed before it, 0 with it.

26 mutants of `keypreset.c` and `keybind.c`, each by one text replacement and with the object removed before each
build (this `make` compares whole seconds and otherwise reuses the last mutant's object), are each killed by those
two runs, and the unmutated control passes: each part of the listing rule, the scope, the `_ALT` and paddle
exceptions, five of the 15 commands dropped, the three server-text checks, a second apply and a second undo, an old
plan written, the save at the apply, the two frees, each slot of the restore, and the writer's rule.

### What slice 2 does not show

- `Key_WriteBindings` itself is in `cl_keyboard.c`, which the suite does not link: the tests read the lines of
  `Key_WriteBindingLines`, which it calls for every bind line.
- Slice 2 gave the three no caller; the menu of slice 3 calls them. Restoring the controller's defaults replaces a
  `+joyaltselector` on a button the table names (it is in the list), which leaves the `_ALT` layer bound and out of
  reach until the player binds the selector again.

## Slice 3: the menu

"presets & defaults" on the controls page (`s_options_menu`) opens a page with the three presets and "undo the last
preset" (`KeyPresets*` and `KeyPreset*` in `src/client/menu/menu.c`). The item's name has 18 letters, not the card's
"presets and defaults" (20): an item's name ends 16 units left of the middle, so 18 letters are all that 320 columns hold.

- A choice calls `KeyPreset_Plan` and opens the confirm page. It lists each change as `key: now X, then Y`, or
  `key: X, given back from the server` where a server bound the key over that text. Where the player's text is not
  the preset's either, the row is `key: now the server's (yours: X), then Y`: the first wording said "now X", which
  the key does not do, and a list planned again after a server took a key looked like the old one. The player's own
  text is there because the apply replaces it; the server's is never shown. The lines wrap to the screen
  (`M_WrapLines`, the wrap of the upscale pages) and "earlier" and "later" move the list a screenful; they are items,
  so a key, a controller's button, the pointer and a touch reach them. The cursor starts on "back".
- "apply" plans again. It writes (`KeyPreset_Apply`) only when the new plan lists the same keys with the same texts
  and owners; otherwise, or when the apply refuses, the page shows the new list with a line that says so. That covers
  a `game` change between the two: with `w` and the up arrow on `+forward` the list holds only the arrow's clear, and
  if the new directory's `config.cfg` unbinds `w` in between, the second plan lists `w` and nothing is written.
- No change to make: the page says so and "apply" is greyed with that reason.
- The applied plan is the undo. `KeyPresets_Leave`, the close hook of the controls page, frees it and the list, so
  Back, Escape and `M_ForceMenuOff` (the console key, a disconnect, a game started from the menu) all drop it; `KeyPresets_Undoable` frees it when
  `FS_Gamedir()` is no longer the directory of the apply. With none, "undo" is greyed with the reason, "nothing to
  undo".
- So after the `game` cvar changed the directory there is no undo: the next draw of the presets page, or press of
  "undo", drops it, and changing back does not bring it back. The preset is not taken back. `config.cfg` of the old
  directory, written at the change, holds it, and the keys keep it except where the new directory's configs bind
  them. A directory changed and changed back before such a draw or press keeps the undo.
- "undo" also brings back a binding a server had set on a key when the preset was applied: the server's text is in
  effect again, still marked as the server's, and `config.cfg` saves the player's own binding of that key, as before
  the apply.
- A choice, "apply" and "undo" in a server's line are ignored: the page, the list, its note, the cursor and the held undo
  stay, and the same press works later, except an "undo" after that line changed the game directory: the next draw drops
  the undo. No press comes there any more: one read while such a line runs (`skins`, `precache` and a level load pump the
  input) is the player's and acts, a key or a button since FIX457 ([FIX443](FIX443.md)), a tap since [FIX505](FIX505.md).
- A server that holds back a new directory's `config.cfg` with `wait` can make an undo outlive the change of
  directory: an "apply" in that window records the new directory with the old bindings. That is accepted, since the
  player must press both "apply" and "undo", and what comes back is what the keys held at the apply: the player's old
  texts, and a server's binding held then, still marked as the server's.
- The page says that the alternate layer goes out of reach when a listed button holds `+joyaltselector`, by the
  player's binding or a server's, and, after the apply, no button would. A paddle or a key that keeps it counts; an
  `_ALT` key does not, since only the selector reaches it, nor does a button whose binding in effect is a server's other one.
- A binding of more than 120 letters ends in "..." in its row (`bind` takes up to 1023; before, the row lost its
  "then" part and ran over the items). At 320 by 240, under the three lines the page can have above the list, 120
  letters can still wrap to 8 lines where 7 fit, so the first row of a screenful is cut further until it fits.
- The confirm page's items are placed from the bottom of the screen, and again when the window or the menu's scale
  changes while it is open: a phone turned from 320 by 568 to 693 by 320 had all four below its edge. Both pages, and
  the controls page, have a `layout` function for that ([FIX207](FIX207.md)).
- A new list that "apply" shows counts as another page for a tap ([TASK358](TASK358.md)): a second finger, down before
  the change or before a frame has shown it, writes nothing.

Red: on the commit before the pages `tests/menu/menukey_test.c` does not build (`s_options_presets_action` is
undeclared). Green: `tests/check-video-menu.sh`, `menukey_test: 275 checks, 0 failed`, with ASAN and UBSAN. The test
links the real `keybind.c`, `keypreset.c` and `padmap.c` and counts the zone's bytes and blocks: after each road out,
freeing the bindings leaves none. 16 mutants of the pages, each one text replacement, are each killed: the leave
hook without the undo, no close hook, the directory not compared, no second plan, the cursor on "apply", the list
not freed, the list cut at a screenful, "later" skipping a change, each wording, the undo never greyed, "back"
applying, the 20-letter name, the names right-justified, no room kept for a wrapped line, an outdated apply silent.

The review of the pages added 64 checks. Red, on the pages as they were: `menukey_test: 339 checks, 14 failed` (the
server's wording, the selector line, "1 change", the long bindings, the turn). Green: 339 checks, 0 failed. The
comparison of the two plans and the free of a held undo were right but untested; four mutants that passed the 275
checks now fail: the plans compared by length alone, the owner not compared, the key not compared, the first undo not
freed by a second preset. Without the comparison of the player's text the tests still pass, because
`KeyPreset_Apply` compares it again and refuses. Seven mutants of the new code fail too.

The second review added 16 checks. A new list starts at its first row however far the old one was scrolled, after
an outdated apply and after "back" (`test_keypreset_restart`): with `s_keypreset_top = 0` deleted from
`KeyPreset_Reset`, 2 of them fail. The line about the selector, on a button that holds it by a server's binding, and
the undo's reason each failed once before their change. Green: `menukey_test: 355 checks, 0 failed`.

The third review added 22 checks (`test_keypreset_server_text`): each of the three choices, "apply" and "undo" pressed
under server text, then pressed again. Red before the menu's three checks existed; with any one of them removed, the
test fails. Green: `menukey_test: 377 checks, 0 failed`.

The fourth review added 40 checks: "presets & defaults" and each of the three presets opened by Enter, by the
controller's A and by a pointer press, and the player's own `+joyaltselector` under a server's other binding, which
still gives the selector line. With the player's binding left out of `KeyPreset_LosesAlt`, the last one fails
(`417 checks, 1 failed`). Green: `menukey_test: 417 checks, 0 failed`.

On the lanes that land before this one (the taps of TASK358, FIX207's walk) a review found that a second tap on "apply"
wrote a list that no frame had shown. Red: `test_tap_new_list`, `menukey_test: 13519 checks, 6 failed`, 2 for each of its
three orders. Green: 13519 checks, 0 failed.

Not shown: no run on a device or in the engine (the pages were driven in the host test only, at 320 by 240, 320 by
568, 693 by 320 and 640 by 360 units, and in the turns of FIX207's walk through every page).
