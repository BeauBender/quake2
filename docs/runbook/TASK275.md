# TASK275: one sourced file for the gate's mutants switch

TASK257 added the switch `CHECK_<NAME>_MUTANTS=0` that leaves a check's mutants out. Two things
about it were written twice, in `scripts/test.sh` and `scripts/ci-checks.sh`: the scrub of
inherited `CHECK_*_MUTANTS`, and the mapping from a check file name to its variable. The
architecture review (AR-45) asked for one copy.

## What changed

- **`scripts/lib/mutants-switch.sh`**, sourced with `.` and never run. POSIX `sh`, dash safe,
  builtins and `tr` only. It defines two functions and runs nothing:
  - `mutants_scrub` unsets every environment variable named `CHECK_*_MUTANTS` made only of
    `A-Z0-9_`. The loop is the one the callers held: it reads the shell's own `set` output through
    a here-document (no command found on PATH, so it works under `env -i PATH=/nonexistent`), takes
    the part of each line before the first `=`, and skips a line that is not one whole name of that
    shape.
  - `mutants_var <check file name>` prints the variable (`check-bench.sh` gives
    `CHECK_BENCH_MUTANTS`) and fails, printing nothing, on no argument or two, an empty name, a
    `tr` that fails, or a result holding a character outside `A-Z0-9_`. A caller writes
    `v=$(mutants_var "$n") || continue`, as it wrote `case $v in *[!A-Z0-9_]*) continue` before.
    A `tr` that fails used to leave the bare `_MUTANTS`, which passed the filter; now it fails.
- **`scripts/test.sh` and `scripts/ci-checks.sh`** source it at the place their copies stood,
  before the `cd`, from `$(dirname "$0")/lib/`, and exit 2 if it cannot be read. Both copies of
  the loop and of the mapping are gone.
- **`tests/check-ci-map.sh`** copies the file into each scratch repository (`MLIB`), and has a
  part (f) that calls the two functions directly under `/bin/sh`, `/bin/dash` and `/bin/bash`
  with `env -i`: the scrub removes `CHECK_BENCH_MUTANTS` and `CHECK_ZZ_MUTANTS` and keeps
  `KEEP_ME`, `OTHER_MUTANTS`, a lower-case `CHECK_x_MUTANTS`, `CHECK_A=B_MUTANTS=0`, and a value
  of another variable that holds a forged `CHECK_..._MUTANTS` line on a line of its own; the
  mapping maps two valid names and refuses six invalid ones and a wrong argument count. The two
  existing mutants that swapped the removed `unset` lines now swap the one in the shared file
  (`lmut`), and seven new mutants change the shared file.

## Every reader and writer, found by grep before the change

`git grep -n MUTANTS` outside `third_party/`, on `origin/main` at the card's start:

| Place | Role |
|---|---|
| `scripts/test.sh` | scrub (copy 1), mapping (copy 1), exports `CHECK_<NAME>_MUTANTS=0` |
| `scripts/ci-checks.sh` | scrub (copy 2), mapping (copy 2), exports the same, prints `--mutants` |
| `scripts/ci-select.sh` | prints names only (the `mutants` mode); sets nothing |
| `scripts/gate-checks.sh` | no reader, no writer, no scrub |
| `tests/check-bench.sh`, `check-bounded-run.sh`, `check-metalfx-report.sh`, `check-require-guards.sh` | read their own variable on one line |
| `tests/check-ci-map.sh` | tests both callers; its own `mvar` is an independent oracle of the mapping and stays |
| `tests/ci-map.txt`, `docs/runbook/TASK257.md`, `CLAUDE.md` | text |

`MFX_MUTANTS` and `RM_RTDIR_MUTANTS` are hand switches of their own and do not match.

## The scheduler is not scrubbed, on purpose

The card asked for `scripts/gate-checks.sh` to scrub at its start if that is cheap and safe. It
is not safe. Both callers export `CHECK_<NAME>_MUTANTS=0` for the checks whose mutants they leave
out, and then run the scheduler (`test.sh` as a child, `ci-checks.sh` with `exec`). A scrub at the
start of the scheduler would drop those switches in every run the callers start, so every mutant
would run on every gate and the whole of TASK257 would be undone. Telling a switch a caller set
from one inherited needs a marker the callers pass (a new variable or an argument), which is new
interface in the scheduler, whose process control decision 0016 freezes and whose check
(`check-gate-parallel`) is tier 2. A scheduler run started by hand with a switch in the environment still honours it: that is
the switch's documented use. Not done; a card can add the marker if the owner wants it.

## Decision 0016

No frozen primitive is touched. The change reads and unsets environment variables. It has no
signal, process-group, reap or watchdog code.

## Proof

- `sh -n` and `dash -n` pass on `scripts/lib/mutants-switch.sh`, `scripts/test.sh` and
  `scripts/ci-checks.sh`.
- Under `env -i PATH=/nonexistent CHECK_BENCH_MUTANTS=0 CHECK_ZZ_MUTANTS=0 KEEP_ME=x
  CHECK_A=B_MUTANTS=0 check_x_MUTANTS=0`, `/bin/sh`, `/bin/dash` and `/bin/bash` each report
  both switches unset and the other three values kept.
- `bash tests/check-ci-map.sh`: see the pull request for its final lines.
