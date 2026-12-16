# TASK345: one rule for the game data of an iOS device or simulator

Card #1317. Slice A is AR-11 of [the architecture review of 2026-12-15](../reviews/2026-12-15-window-0b0b6d03.md):
`scripts/ios-device.sh` restated `scripts/ios-sim.sh`'s rule for which game data goes onto a device or simulator,
and two copies drift.

## Slice A

### The two rules as found

Both applied the same rule, each in its own text:

- the files `baseq2/*.pak` (a lower case `.pak` name, a regular file), then the folders `baseq2/players`,
  `baseq2/video` and `baseq2/music` where they exist, and nothing else of the data folder: not `config.cfg`, not a
  game library, not a stray or upper case pak, not `maps/` or other folders, not a pak outside `baseq2/`;
- a data folder with no `baseq2/*.pak` is refused before anything is built or copied.

Differences, kept as they were: `ios-sim.sh` copies with `cp` into the container's `Documents/baseq2`; `ios-device.sh`
copies with `devicectl device copy to` and leaves a pak out that is on the device with the same size. The two refuse
a data folder with no pak in their own words. Neither refuses an entry by name, it only never copies it.

### The change

`scripts/lib/ios-data.sh` defines the rule (`ios_data_dirs`, `ios_data_list`, `ios_data_has_pak`,
`ios_data_refusal`, which gives the reason a name is not copied). Both scripts source it from their own directory's
`scripts/lib` and call it in place of their globs. `tests/ci-map.txt` lists it under the mutants of `check-bounded-run`
and `check-ios`.

### Red then green

Each self-test has a `data-rule` case: a data folder with `pak0.pak`, `pak1.pak`, `players/`, `video/`, `music/`,
`maps/`, `config.cfg`, `game.dylib` and `PAK2.PAK`; it must list exactly `pak0.pak pak1.pak players video music`, and
refuse `config.cfg`, `game.dylib`, `PAK2.PAK`, `maps` and `other`.

Red (before the library), ios-device: `FAIL data-rule: copies "scripts/ios-device.sh: line 861: ios_data_list:
command not found "`, `1 of 114 cases failed`. Green: `ios-device: selftest: ok (114 cases)`. The ios-sim case, run alone
in a scratch copy without the library call: `FAIL data-rule: copies "scripts/ios-sim.sh: line 1137: ios_data_list:
command not found "`.

Mutants, each run on a scratch copy and each killed by the `data-rule` case of both self-tests:

- the library's list without `music`: `FAIL data-rule: copies "pak0.pak pak1.pak players video ", refuses music`
  (ios-device's `deploy-ok` fails too);
- the library accepting `config.cfg`: `FAIL data-rule: , accepts config.cfg`;
- a script not sourcing the library: `FAIL data-rule: copies "scripts/ios-sim.sh: line 1137: ios_data_list:
  command not found "` (and the same for ios-device).

### Review round 1

Two findings of the correctness review, each fixed with a case that is red on `99c7f5b` (the new cases on the old
code, in a scratch copy) and green after:

- A pak that is a link: the library's loop ran `cp -R` on every name, and `cp -R` copies a linked pak as the link,
  which dangles in the app container. `ios-sim.sh` copies a pak with `cp` again (the link followed) and a folder with
  `cp -R`, links inside it kept, as `origin/main` did. The `run-data` case links `pak2.pak` to a file outside
  `baseq2/` and checks that `Documents/baseq2/pak2.pak` is a file, not a link, with that file's bytes. Red:
  `FAIL run-data: pak2.pak, a link to a pak, is not a file with its bytes in Documents/baseq2`. `ios-device.sh`
  needs no case: it passes `devicectl` the same `--source` path as before the library, `$data/baseq2/<name>`.
- A name with a line break: `ios_data_list` prints a name a line, so a pak named `pak0.pak`, `..`, `pak1.pak` on
  three lines read as three entries, one of them `..`. `ios_data_refusal` now refuses a name with a line break,
  `ios_data_list` leaves such a pak out and prints `ios-data: <name> is not copied: a name with a line break in it is
  not copied` on stderr, and `ios_data_has_pak` counts only a pak that is copied. Red, both `data-rule` cases:
  `FAIL data-rule: , accepts pak0.pak` (the name continues on the next lines). Red, ios-device
  `deploy-data-newline`: `FAIL deploy-data-newline: its calls are not the expected ones`, its output
  `copied pak0.pak`, `copied pak0.pak`, `copied ..`, `copied pak1.pak` (a `devicectl` copy with the source
  `<data>/baseq2/..`). Red, ios-sim `run-data-newline`: `FAIL run-data-newline: the smoke failed (1)`, after
  `cp: <container>/Documents/baseq2/..: File exists` and `ios-sim: cannot copy .. into <container>/Documents/baseq2`
  (macOS `cp` refused to copy the data folder over `Documents`, so the run failed instead).
