# PERF20: the checks of the Mac download run when the download changed

Card: PERF20 (#1722). `check-release-mac` and `check-mac-download` ran in each gate and each pull request that was not
text alone. They open real disk images, and once a fault of macOS made a gate red for a change that had nothing to do
with them.

## The choice

Both are `harness` checks of `tests/ci-map.txt` now, with one line for each file. The local gate and GitHub read those
lines through `scripts/ci-select.sh`, as for the other harness checks. No new kind of line was needed. The nightly run
and `GATE_ALL=1` run both.

They also run where the map runs the whole harness group: for a `full` or an `all` path (`scripts/test.sh`,
`scripts/bench/`), for `.github/`, and for a path that the map does not know (`tests/check-ci-map.sh` holds it).

What the local gate and GitHub select of the two, for one changed path:

| Changed path | Before | Now |
| --- | --- | --- |
| `src/client/menu/menu.c` | both | none |
| `scripts/release-mac.sh` | both | `check-release-mac` |
| `LICENSE` | both | `check-release-mac` |
| `scripts/lib/supervise.c` | both | both |
| `docs/README.md` | none: a text (`scripts/text-select.sh`) | none |

`LICENSE` was a `product` path of the map, for what the harness checks do not read. It goes into the image, so that line is gone.

## The list, and a file that is missing from it

`tests/lib/listed.sh` copies the files of a check's `harness` lines and of the `full` lines into a scratch folder, and
the check works there. A file that it reads and the map does not name is not there. Each of the 27 lines was taken out in
turn, and the check was red each time. A line whose file is gone is red too.

Not noticed: a file that is read before the copy is made (now the map and `listed.sh`), one that a check
reads by an absolute path, and one whose absence the check does not mind.

## The times

In the job `fast` of six pull request runs of 2026-12-27 (52110081903 to 52180627966) the two took 136 to 227 s
together, 179 s on average. A job runs two checks at a time (`GATE_JOBS` in `.github/workflows/macos.yml`), so by calculation `fast` ends about 90 s sooner. It took 1,686
to 2,463 s in those runs.

They land in `invariants_macos (harness)`, which took 195 to 2,147 s in five of the runs and was skipped in the sixth.
A change that selects both adds about 90 s to it, by the same calculation from the 179 s. A change of `LICENSE` alone now starts that job, for
the one check. What GitHub takes with this change is not measured.

## The other parts

- `scripts/lane-checks.sh` has a line for the checks that it left out and that belong to the change, with the
  command to run them. It asks `scripts/ci-select.sh`, so there is no second list. For `scripts/lib/grant.c` it names
  `check-grant` and the harness checks that run the grant.
- `tests/check-release-mac.sh` starts a third process beside the `hdiutil` that stands still, under the name
  `bystander`. It has to live on, and the case ends it. Without the name test in `leftovers` the check is red.
- `tests/check-grant.sh` reads `tests/lib/sanitize.sh`: the map has the `mutants` line now.
