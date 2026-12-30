# TASK407: the free demo is tried, and the check of the download takes its folder

Card: TASK407 (#1766). This page is for the part that changes nothing in the game: one script and its check, and texts.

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

## Shown

- `tests/check-mac-download.sh` has a stand-in with the demo's map and recording, and one with neither map. Against the script before
  this change both are red.
- The real script with `--automatic` and the image of 2ce76fc64: every automatic step is PASS with the demo's folder and with the full game's.

## Limits

- Not tried with the demo: the window in which the folder is chosen, sound (this Mac has no sound device), a controller, full screen
  as a player has it, and the way through an exit from one level to the next.
- `scripts/mac-run.sh` still asks for `demo1.dm2`, so its speed tests need the full game.
- In `demo2` the console says twice that it refuses to download a skin of the tank with `..` in its path. The demo does not
  have that skin. The game goes on.
