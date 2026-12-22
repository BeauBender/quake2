# TASK310: check-ref-metal, check-ci-map and check-ios run their mutants only on change

The card (#1084) came from a read-only look at a full passing gate on 2026-12-06: 69 checks,
3415 s of wall time, 3 at a time. The checks' times sum to about three times the wall time, so
every second cut from a check saves about a third of a second of every lane's gate. Three checks
of the fast and ios groups ran every mutant on every gate and had no off-switch.

## What changed

- **One switch per check.** `CHECK_REF_METAL_MUTANTS`, `CHECK_CI_MAP_MUTANTS` and
  `CHECK_IOS_MUTANTS`. Each check reads its own on one line, `[ "${CHECK_<NAME>_MUTANTS:-}" = 0 ]`.
  Only `0` leaves the mutants out. Unset, or any other value, runs every mutant, so a standalone
  run is unchanged. With the switch off, each mutant is still made, and the check prints one line
  with the count of mutants made and not run.
- **The new `mutants` lines** in `tests/ci-map.txt`. For these checks a line is no trigger, since
  the check runs on every change. It says when the mutants run.
  - `check-ref-metal.sh`: `tests/check-ref-metal.sh`, `tests/metal/*`, `tests/fixtures/*`,
    `src/client/*`, `src/common/*`, `third_party/SDL3/include/*`, `third_party/sdl3.make`,
    `Makefile`, `scripts/rt/*`. The mutants copy and edit the Metal renderer, the shared loaders,
    the menu and touch code, the shim, the test sources and the Makefile build probe.
  - `check-ci-map.sh`: `tests/check-ci-map.sh`, `tests/*`, `scripts/test.sh`,
    `scripts/bench/core/common.sh`. Its mutants edit the selector, the map, `scripts/ci-checks.sh`
    and the workflows, which are all `full` paths already. They also run in trees that copy every
    `tests/check-*.sh`.
  - `check-ios.sh`: `tests/check-ios.sh`, `Makefile`, `stuff/ios/*`, `third_party/sdl3.make`. Its
    mutants are scratch objects, plists and make arguments. The real builds, the self-tests of
    `scripts/ios-sim.sh` and `scripts/ios-device.sh` and the good samples run whatever the switch says.
- **Rules in `tests/check-ci-map.sh`.** A static rule for each of the three: the map has its
  `mutants <check> tests/<check>` own-file line, and the check reads its switch on one line as
  above. Two mutants prove it: the switch default flipped to `:-0`, and the own-file line dropped.
  Both are refused.

## Why the selector, the gate and ci-checks.sh changed

The card said not to touch the supervisor, the lock or `scripts/gate-checks.sh`, and none of
those changed. Three other files had to, and the reviewers confirmed it.

- **`scripts/ci-select.sh`** refused a `mutants` line for any check that was not a harness check,
  and its mutants mode skipped checks of other groups. A `mutants` line for a fast or ios check
  could not even be loaded. It now accepts a check of any group.
- **`scripts/test.sh`** chose the checks to give the mutants mode from the harness list only. It
  now gives it every check it runs, so the switch is set for fast and ios checks too.
- **`scripts/ci-checks.sh`** read the change only for the harness group. It now reads it on every
  pull request, in every group, so the fast and ios jobs set the switches too. A push to `main`
  and the nightly run still pass no change, so every mutant runs there.

## Measured times (seconds, this host)

| Check | With mutants (the card's gate) | Without mutants (round 1, load 13 to 15) |
|---|---|---|
| check-ref-metal | 1706 | 220 |
| check-ci-map | 1543 | 198 |
| check-ios | 960 | 801 |

- **check-ci-map without mutants** also took 113 s and 126 s in two review runs at load about 10 to 14.
- **check-ci-map with mutants, this branch (round 2):** 1167 s, 54 mutants refused, at load 7 to 13 (closing line: "check-ci-map: ok (67 checks in the map, 54 mutants refused)").
- **check-ios without mutants failed on wall-clock bounds,** not on a mutant: `launcher-run-unknown`
  took 35 s against its 30 s bound, and `launcher-hup-stops-read` and `sign-hup-hang` ran over
  theirs too. The host was at load 13 to 15. These self-tests run whatever the switch says, so
  the switch saves little there: most of check-ios is its real builds and self-tests.

## Limits

- A guard that rotted with no edit to a file its mutants read is caught by the push to `main`
  or the nightly run, not before the merge. This is the same accepted risk as TASK257.
