# TASK407: the free demo is tried, and the check of the download takes its folder

Card: TASK407 (#1766), from [the review of 2026-12-30](../reviews/2026-12-30-window-bb18a937.md). Nothing below `src/` changed: the
script that checks the download, checks and a unit test, and texts.

## Tried on 2026-12-30

With `q2-314-demo-x86.exe` by the checksum of the manual, on macOS 27.3.1 in a virtual Mac, with the app of commit 2ce76fc64, in a
window. The steps of "The Free Demo" were typed in the Terminal, also the copying that the manual does in the Finder.

| step | result |
|---|---|
| a first start without settings | no message about missing files; `w` has `+forward`, and UPARROW nothing |
| `default.cfg` of the demo and of the full game | the same bindings, by `unbindall`, `exec default.cfg` and `bindlist`. So the rule of [TASK400](TASK400.md) holds |
| `d1`, the line that a start without a command runs, and the menu | the recording `q2demo1.dm2` plays, the menu opens over it |
| `newgame`, the menu's own command | `demo1`, the first map of the demo |
| `save`, a restart, `load` | the same map and place |
| `gamemap demo2`, `demo3`; a save in `demo2` | drawn; the save loads |

## Decided

- `scripts/check-mac-download.sh` said FAIL twice with the demo's folder, because it asked for `base1` and `demo1.dm2`. The first start now
  asks for `demo1` and then for `base1`. `map` leaves the game as it is when the level is not there (`SV_Map_f`), so the
  game itself says which one the folder has, and `mapname` tells the script. The recording follows from the map. With neither map
  the report says which two were looked for.
- The keys of 1997 that a first start changes are told in the manual and not changed. "classic Quake II" does not name Q, E, S and X, and a
  layout leaves keys alone that it does not name (`src/client/input/keypreset.c`). So the manual has the four lines for the console.
- Whether the README, the read-me of the image and `doc/010` name the right keys is asked in `tests/check-doc-names.sh`. The review
  proposed the unit test that has the table, but a change of the README alone runs no unit test (`scripts/text-select.sh`).

## Shown

- `tests/check-mac-download.sh` has a stand-in with the demo's map and recording, and one with neither map. Against the script before
  this change both are red.
- Three guards, each red with its line undone:

  | guard | undone |
  |---|---|
  | rule 5 of `tests/check-doc-names.sh`: the sentence on the keys, made from the layout's table, is in the three texts | other keys in each text, and another key in the table |
  | (t) of `tests/check-ios.sh`: `frame.o` for the simulator and for a device has the line that gives the keys | `FIRST_START` for the Mac alone. The two objects were built so, and the check's function refused both |
  | `save_on_a_volume_without_locks`: `flock` answers `ENOTSUP`, and `save` and `load` work | `Sys_LockDir` without its look at `EWOULDBLOCK` |
- The real script with `--automatic` and the image of 2ce76fc64: every automatic step is PASS with the demo's folder and with the full game's.

## Limits

- Rule 5 looks for the right sentence. A second one in the same text that names other keys is not seen.
- (t) looks for the line in `frame.o`. The same line stands there for a mod chosen in the first session (`src/common/frame.c:542`), so a
  change that takes the keys from the first start alone is not seen, and neither is a change inside `keypreset.c`.
- No network volume was used: only the answer of `flock` is played.
- Not tried with the demo: the window in which the folder is chosen, sound (this Mac has no sound device), a controller, full screen
  as a player has it, and the way through an exit from one level to the next.
- `scripts/mac-run.sh` still asks for `demo1.dm2`, so its speed tests need the full game.
- In `demo2` the console says twice that it refuses to download a skin of the tank with `..` in its path. The demo does not
  have that skin. The game goes on.
