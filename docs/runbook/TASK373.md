# TASK373: the benchmark runner says what it can do

Card: #1611. Slice 1: the rest of the runner's part, and the definition of the
timing protocol. The cards and their evidence, `CLAUDE.md`, and the test with
fresh agents are other slices.

## What was built

- `scripts/bench/bench.sh cases` prints a line for each file in
  `scripts/bench/cases/`: the name and the `description=`. A file that cannot
  be read ends it with status 2.
- The error for a case that is not there names that command and says that a new
  case is a file `scripts/bench/cases/<name>.case`.
- A full-screen case has `game_mode=1` in its settings, or a line
  `# no game_mode=1: <why>` in its file. `tests/check-bench-quake2.sh` fails
  on a case with neither or with both, and on a windowed one with
  `game_mode=1`.
- [The timing protocol](../../doc/100_renderpins.md#the-timing-protocol) is
  defined in `doc/100_renderpins.md`. TASK61, TASK124 and TASK196, the runbooks
  that used the words, link to it, and `docs/README.md` has it.
- The reports of `scripts/metalfx-report.sh` and `scripts/upscale-report.sh` say
  under their times that they compare options within one run and are no evidence
  for a timing criterion.

## The full-screen cases

| Cases | Count | Game Mode |
|---|---|---|
| `preset-5k-*` | 9 | needed, `game_mode=1` |
| `rtcost-5k-*` | 30 | recorded, not needed: they run from the app bundle, and the setting would change the case hash |
| `metalfx-scaler-5120x2880-*` | 6 | not recorded: they run the engine in `release/` |
| `present-metal-5120x2880-*` | 2 | not recorded, the same |

## Why a comment, and in the check

A stored baseline lies under the case's hash (`scripts/bench/core/store.sh`).
The hash is of the file without its comments and blank lines
(`scripts/bench/core/case.sh`), so a new key or a changed setting makes the
runner look elsewhere and the old baseline is not found. A comment does not.
`bench.sh case` gave the same hash for each of the 66 cases before and after the
38 lines were added.

The rule is in the check and not in the runner because the core names no game
and does not know what full screen is. So a case file outside the repository,
given by its path, is not held to it.

## What is not done

- The description of `preset-5k-quality` still has its old words (the Quality
  preset at three quarters of the size), and the list shows them. The preset is
  `preset-5k-enhanced-1` since FIX536. The description is part of the hash, so
  it stays until that case is measured again.
- Nothing was timed for this slice, and the game was not started.
