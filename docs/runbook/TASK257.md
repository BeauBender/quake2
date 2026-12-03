# TASK257: the gate's checks follow a rubric, and four checks run their mutants only on change
<!-- index: the gate's checks follow a five-tier rubric (the header of `tests/ci-map.txt`): `check-require-guards`, `check-bench`, `check-bounded-run` and `check-metalfx-report` run their mutants only when a file those mutants change or read changed (`mutants` lines, `CHECK_<NAME>_MUTANTS=0` from the selector alone), `full` lines run everything, `check-gate-parallel`'s glob narrowed; every case and mutant kept, a push to main and the nightly run run them all -->

The audit of 2026-11-29 (the card, #895) found the gate's length set by a few harness
self-tests, and mostly by their mutation runs, whose record of real catches is thin next to
their cost. `check-require-guards` ran on 260 of 261 merges and was the longest pole of every
measured gate, and `check-gate-parallel`'s `tests/check-*.sh` glob ran it on most gates though
its real inputs changed in few merges.

## What changed

- **The rubric is in the header of `tests/ci-map.txt`,** and in the gate paragraph of
  `CLAUDE.md`. Each slow check is placed in a tier:

  | Tier | When | Checks |
  |---|---|---|
  | 1 | every gate | the fast group (the invariants, `check-ref-metal`, the savegame, cvar, doc and pin checks), and `check-ios` (the ios group; see Limits) |
  | 2 | path-triggered, whole | `check-gate-parallel` (narrowed), `check-bench-entry` |
  | 3 | plain cases on their `harness` globs, mutants on their `mutants` globs | `check-require-guards`, `check-bench`, `check-bounded-run`, `check-metalfx-report` |
  | 4 | main push and nightly only | the mutants of tier 3 when no `mutants` glob matched |
  | 5 | everything, every mutant | a change to `scripts/lib/supervise*`, `scripts/bench/core/lock.sh` or `scripts/gate-checks.sh` (`full` lines), as to the selector, its lists and `.github/`, and every doubt |

- **One switch per check.** `CHECK_REQUIRE_GUARDS_MUTANTS`, `CHECK_BENCH_MUTANTS`,
  `CHECK_BOUNDED_RUN_MUTANTS` and `CHECK_METALFX_REPORT_MUTANTS`. Each check reads its own on one
  line, `[ "${CHECK_<NAME>_MUTANTS:-}" = 0 ]`: only `0` leaves the mutants' runs out. Unset, or
  any other value, runs every mutant. With the switch off, each mutant is still made (the
  change applied to its copy), so a mutant whose line an edit moved still fails as "does not
  apply". Only the runs are left out, and the check prints one line with the count. The
  accounting mutants of `check-require-guards` (pure text, 7 of them) always run.
- **The trigger is data.** Two new kinds of map line, read by `scripts/ci-select.sh`:
  - `mutants <check> <glob>`: the check's mutants run when a changed path matches. A match also
    runs the check. Each of the four has one for its own file and one for each file its
    mutants change or read. The checks name their mutated files in their mutant lines, and
    `tests/check-ci-map.sh` reads them from there.
  - `full <glob>`: every harness check and every mutant (rubric item 5).
  - `scripts/gate-checks.sh` moved from `all` to `full`. `check-gate-parallel` lost
    `tests/check-*.sh` and gained `scripts/lib/*` and `tests/lib/*`. It sources
    `tests/lib/proc.sh`, which no glob of its own named before. `check-bounded-run` gained
    `tests/lib/*`, which it sources too.
- **The selector's `mutants` mode.** `scripts/ci-select.sh <map> mutants <changed> <check>...`
  prints the harness checks with a `mutants` line whose mutants a change leaves out. It prints
  none (every mutant runs) with `-` (a push, the schedule) and on every fail-closed reason: a
  fixed path, a `full` glob, a path in no entry, an empty list, a list not ended by a NUL. An
  `all` path runs every harness check, but turns on only the mutants its own `mutants` lines
  name. A path in no entry now runs every mutant too. The harness mode no longer stops reading
  at the first `all` path, so a later `full` or unmapped path is still seen.
- **The callers set the switch from the selector alone.** `scripts/test.sh` and
  `scripts/ci-checks.sh` first drop every `CHECK_*_MUTANTS` from their environment. Then:
  - `scripts/test.sh` asks for the `mutants` list only when the harness checks were chosen with
    no doubt. A selector that fails, prints a name that is not a harness check, or prints one
    twice leaves every mutant on. It exports `CHECK_<NAME>_MUTANTS=0` for each listed check
    that runs, and prints one line, `test.sh: mutants not run, as in CI: ...`, naming those
    checks. Every reason that runs every check also runs every mutant.
  - `scripts/ci-checks.sh` does the same for a pull request's harness group, once its checks
    were chosen from the change. Its new `--mutants` mode prints the variables it would set
    and runs nothing. A push, the schedule, another group, or a fallback sets none.
- **No workflow change.** A push to `main` and the nightly run pass "every path" (`-`), so they
  run every check with every mutant, as before.

## Readers and writers

Found by `git grep -l -e ci-map.txt -e _MUTANTS` on the branch, outside `docs/`:

| File | `tests/ci-map.txt` | `CHECK_<NAME>_MUTANTS` |
|---|---|---|
| `scripts/ci-select.sh` | reads (the grammar, the `mutants` and `full` kinds) | names it in its usage text |
| `scripts/test.sh` | passes it to the selector | drops it from the environment, sets it to 0 |
| `scripts/ci-checks.sh` | passes it to the selector | drops it from the environment, sets it to 0, prints it (`--mutants`) |
| `tests/check-ci-map.sh` | reads and copies it, mutates copies | reads each check's line, checks what the stubs see |
| `tests/check-require-guards.sh`, `tests/check-bench.sh`, `tests/check-bounded-run.sh`, `tests/check-metalfx-report.sh` | named in comments | each reads its own |
| `.github/workflows/macos.yml` | named in comments | none (a push and the schedule never set it) |
| `CLAUDE.md` | the gate paragraph | the gate paragraph |

No file writes the map. The other `_MUTANTS` names in the tree (`MFX_MUTANTS`,
`RM_RTDIR_MUTANTS`) are hand switches of their own and do not match `CHECK_*_MUTANTS`.

## Cases and mutants kept

Counted by grep on `origin/main` (before) and on the branch (after). No case and no mutant was
removed or changed. Only the runs are now gated.

| Check | Cases | Mutants | Before | After |
|---|---|---|---|---|
| `check-require-guards` | 13 cases (each run set and unset), 4 unforced guards | 18 behavioural (13 print-only, probe-first, bench-round1, inverted, next-line-if, piped-while), 7 accounting | 13 / 25 | 13 / 25 |
| `check-bench` | 55 tests | 76 `mutant` and `mutant_next` calls, and gc-notice | 55 / 77 | 55 / 77 |
| `check-bounded-run` | the guard, the probes, the supervisor cases, the Python probe | 66 guard mutants, 17 supervisor-case mutants (11 sites, three of them loops), 10 Python mutants | 93 | 93 |
| `check-metalfx-report` | the assertion groups on the real code | 130 `mutant` calls, and 2 copies of the check itself | 132 | 132 |

The counts with the switch off, from each check's own last line, are in Proofs.

## Proofs

**The four checks with the switch off,** on the branch's head, each once in the foreground.
Every plain case passed, and each check counts the mutants it made and did not run. The counts
equal the table above: `check-require-guards` 18 not run and 7 accounting mutants refused,
`check-bench` 77, `check-bounded-run` 93, `check-metalfx-report` 132.

```
check-require-guards: ok (8 variables, 13 cases, 4 unforced guards, 7 mutants refused; 18 mutants written and not run: CHECK_REQUIRE_GUARDS_MUTANTS=0, no file they read changed; 42s)
check-bench: ok (every test; 77 mutants made and not run: CHECK_BENCH_MUTANTS=0, no file they edit changed)
check-bounded-run: ok (guard, probe, the supervisor cases, pyprobe; 93 mutants made and not run: CHECK_BOUNDED_RUN_MUTANTS=0, no file they edit changed)
check-metalfx-report: ok (real code; 132 mutants made and not run: CHECK_METALFX_REPORT_MUTANTS=0, no file they edit changed)
```

None of the four was run here with the switch unset. Each takes more than 5 minutes with its
mutants (the card's medians: 628, 933, 379 and 1,708 s). The gate runs them, with their
mutants, on this branch: its paths include each check's own file, so every `mutants` trigger
fires. The code path with the switch unset is the one before this card, apart from
`check-bounded-run`'s `else` turned into `elif [ -z "$sv_skip" ]`, which is true there.

**`tests/check-ci-map.sh`** passes: `check-ci-map: ok (64 checks in the map, 50 mutants
refused)`, up from 32 mutants. Part (f) is new, and each mutant now prints the line that refused
it. The 18 new mutants, each caught (lines cut at 200 characters). This run was made before the
last `tmut` was renamed `gate-mut-stranger-trusted`, and the rename lost a blank, so the check
on the reviewed head stopped before its `ok` line. Review round 1 below fixed it and re-ran the
whole check:

```
check-ci-map: mutant mut-doubt-open: refused (case mut-unmapped: want [], got [check-bench.sh check-bounded-run.sh check-metalfx-report.sh check-require-guards.sh])
check-ci-map: mutant all-as-full: refused (case all-not-full: [] lacks check-bench.sh)
check-ci-map: mutant mutants-unrecorded: refused (case own:check-metalfx-report.sh: [check-bench.sh check-bounded-run.sh check-metalfx-report.sh check-require-guards.sh] holds check-metalfx-report.sh)
check-ci-map: mutant hasmut-ignored: refused (case mut-metal: want [check-bench.sh check-bounded-run.sh check-metalfx-report.sh check-require-guards.sh], got [check-bench-entry.sh check-bench.sh check-bounded-run.sh check-gate-par
check-ci-map: mutant full-dropped:scripts/gate-checks.sh: refused (case full:scripts/gate-checks.sh: want [check-bench-entry.sh check-bench.sh check-bounded-run.sh check-gate-parallel.sh check-metalfx-report.sh check-require-guard
check-ci-map: mutant full-dropped:scripts/lib/supervise*: refused (case full:scripts/lib/supervise.c: want [check-bench-entry.sh check-bench.sh check-bounded-run.sh check-gate-parallel.sh check-metalfx-report.sh check-require-guar
check-ci-map: mutant full-dropped:scripts/bench/core/lock.sh: refused (case full-mutants:scripts/bench/core/lock.sh: want [], got [check-require-guards.sh])
check-ci-map: mutant gate-parallel-wide: refused (case other-check: want [check-require-guards.sh], got [check-gate-parallel.sh check-require-guards.sh])
check-ci-map: mutant own-file-dropped: refused (tests/ci-map.txt has no "mutants check-bench.sh tests/check-bench.sh" line: a change to the check would not run its mutants)
check-ci-map: mutant mutated-file-dropped: refused (the mutants of check-bench.sh change scripts/bench/core/common.sh, which no "mutants check-bench.sh" or "full" glob of tests/ci-map.txt matches)
check-ci-map: mutant case-check-dropped: refused (the mutants of check-require-guards.sh change tests/check-ref-metal.sh, which no "mutants check-require-guards.sh" or "full" glob of tests/ci-map.txt matches)
check-ci-map: mutant default-off: refused (tests/check-bench.sh does not read CHECK_BENCH_MUTANTS on one line as [ "${CHECK_BENCH_MUTANTS:-}" = 0 ] (unset must run every mutant))
check-ci-map: mutant env-kept: refused (case run-harness-env: the check did not see CHECK_BENCH_MUTANTS unset)
check-ci-map: mutant mut-stranger-trusted: refused (case mut-sel-stranger: want [], got [CHECK_REQUIRE_GUARDS_MUTANTS=0])
check-ci-map: mutant mut-twice-trusted: refused (case mut-sel-twice: want [], got [CHECK_REQUIRE_GUARDS_MUTANTS=0 CHECK_REQUIRE_GUARDS_MUTANTS=0])
check-ci-map: mutant env-mutants-kept: refused (case env-mutants:mutants: want [], got [CHECK_BENCH_MUTANTS=0 CHECK_ZZ_MUTANTS=0])
check-ci-map: mutant mut-stranger-trusted: refused (case mut-stranger:mutants: want [], got [CHECK_NOPE_MUTANTS=0])
check-ci-map: mutant mut-skip-unfiltered: refused (case src-only:mutants: want [CHECK_REQUIRE_GUARDS_MUTANTS=0], got [CHECK_BENCH_MUTANTS=0 CHECK_BOUNDED_RUN_MUTANTS=0 CHECK_METALFX_REPORT_MUTANTS=0 C
```

The two old selector mutants `empty` and `unterminated` now swap the rewritten lines
(`if [ -z "$fwhy" ] && ...`), and are still caught by their cases.

`tests/check-ci-parity.sh` passes too. It lints the skip lines of every check, and the new
lines print no "skip".

## Expected gate

From the card's per-check medians. Each check runs on its own, so a gate's wall time is set by
its longest check:

- **A renderer-only merge** (`src/client/refresh/metal/`): of the harness checks only
  `check-require-guards` runs, with no mutants. That is about 30% of its 628 s median, about
  190 s. The longest pole becomes `check-ios` (421 s) or `check-ref-metal` (363 s), and the
  builds and unit suite follow. Expected: about 8 minutes, down from about 19.
- **A merge that touches none of the harness inputs** (box 2): the same, and so 10 minutes or
  less.
- **A change to the four checks' mutated files:** the check runs whole, as before.
  `scripts/bench/core/*` (not the lock) runs every harness check, and the mutants of
  `check-bench`, `check-bounded-run` and `check-metalfx-report`.
- **A change to `scripts/lib/supervise*`, the lock or the scheduler:** everything, as before
  this card.

Measured: measured by the orchestrator in the merge gate (decision 0014: timing is information
only, so this card times nothing).

## Limits

- **`check-ios` is not path-triggered.** The rubric places it in tier 2, but it is the ios group:
  its own job of the CI matrix, which `scripts/ci-checks.sh` refuses to leave empty. Making it
  path-triggered needs that job and the ruleset to accept an empty run, a workflow change that
  is outside this card's files. It runs on every gate, as before. For a renderer-only change it
  ran anyway: `src/client` is one of the rubric's triggers for it.
- **`check-gate-parallel` has no switch.** The rubric places it in tier 2 (whole, path-triggered),
  so only its globs changed.
- **`check-require-guards`' plain cases** run whenever one of its `harness` globs matches. Those
  reach every path but the product ones, and a change of product paths alone runs every check
  until the docs-only gate (TASK248). So in practice they run on every gate.
- **The switch reaches every check's environment.** `scripts/gate-checks.sh` runs every check
  with the same environment. Only the named check reads its own variable.
- **TASK248** (#881, the docs-only gate) changes the same selector and was not yet merged when
  this branch was cut. The two need to be merged in sequence.
- **Accepted risk (the card's):** a guard that rots with no edit to a file its mutants change or
  read is caught by main's push run or the nightly run, not before the merge.
- **`MFX_MUTANTS` from the environment** (correctness N4 of review round 1, there before this
  card): `check-metalfx-report` runs only the mutants it names, and still passes. A push to main
  with it set would run fewer mutants, as the switch is meant not to. Not changed here.

## Review round 1

The three passes (correctness, security, spec) on `4adf943df`.

- **B1, all three.** `tests/check-ci-map.sh` stopped on `$4: unbound variable` before its `ok`
  line: the `tmut gate-mut-stranger-trusted` call had lost the blank after its case name, so
  `tmut` got three arguments. The blank is back, and the whole check was run in the foreground
  after each edit to it.
- **I1 (correctness, security) and N1 (spec).** The `mutants` globs named only the files the
  mutants edit, not those their runs read. Added `scripts/bench/adapters/*` and
  `scripts/bench/cases/*` to `check-bench`, and `scripts/pins.sh` and `scripts/pins/*` to
  `check-metalfx-report`. The read set of every mutant of the four checks is traced in the
  table below. All four new globs are under a `harness` glob of their check (`scripts/bench/*`;
  `scripts/pins.sh`, `scripts/pins/*`), so no harness glob had to widen.
- **N2 (correctness).** `tests/check-ci-map.sh` refuses a `mutants` glob that is not textually
  under a `harness` glob of the same check, an `all` or a `full` glob: equal to one, or starting
  with the text before the one trailing `*` of one, letter case ignored. Inclusion of two globs
  is not judged beyond that, so a glob that is not textually under one is refused. Two mutants:
  `mutants-wider` (`scripts/*` for `check-bench`) and `mutants-other-check` (`scripts/pins/*`,
  under `check-metalfx-report`'s glob only). A `full` glob counts too: it runs every check.
- **N3 (correctness).** The clearing loops of `scripts/test.sh` and `scripts/ci-checks.sh` no
  longer run `env` and `sed` from `PATH`. The brief asked for bash's `${!CHECK_@}`, but both
  scripts are `#!/bin/sh` with no bashism, and `/bin/dash` (which macOS can make `/bin/sh`)
  stops on it with `Bad substitution`. So the loops read the shell's own `set` through a
  here-document, a builtin only, cut each line at its first `=`, and unset only a whole name of
  the shape `CHECK_*_MUTANTS` holding only `A-Z0-9_`. Run with `env -i PATH=/nonexistent` under
  `/bin/sh`, `/bin/dash` and `/bin/bash`, the loop unset `CHECK_BENCH_MUTANTS` and
  `CHECK_ZZ_MUTANTS` and kept `KEEP_ME` and a value with `KEEP_ME=x` and
  `CHECK_A=B_MUTANTS=0` on lines of their own. The `unset` lines are unchanged, so the mutants
  `env-kept` and `env-mutants-kept` still swap them, and `run-harness-env` still passes.
- **Security N1, N2 (require-guards' tree, bounded-run's sources).** Traced; nothing to add
  (the table).
- **Not changed:** correctness N4 (`MFX_MUTANTS`, in Limits).

### The read set of each check's mutants

A file belongs in a `mutants` glob when a change to it can turn a mutant's verdict while every
plain case of the check still passes. A file whose change can turn a verdict only together with
a plain case's needs only a `harness` glob, since the plain cases run on those.

| Check | The mutants edit | Their runs read | Globs |
|---|---|---|---|
| `check-bench` | `bench.sh`, `core/*`, `../lib/supervise.sh` | a copy of all of `scripts/bench/` (`bench.sh` sources `core/*`; `t_drift` runs `null-sleep.case` through `adapters/null.sh`), a copy of `scripts/lib/` (`supervise.sh`, `supervise.c`), the check | own file, `bench.sh`, `core/*`, `adapters/*` and `cases/*` (new); `full`: `supervise*`, `lock.sh` |
| `check-metalfx-report` | `mfx.py`, `ssim.c`, `scripts/lib/bounded.py` | each tree: `mfx.py`, `options.tsv`, `ssim.c`, `bounded.py`, a copy of `scripts/pins/scenarios/`, the real `scripts/pins.sh` (its stub runs it for `scenario-args`, which reads the scenario alone); `scripts/pins/framediff.c` (built once, used by every mutant), `scripts/pins/text/` (`plan-every`); the lock trees copy `scripts/bench/` (the lock path sources `core/*` only) and `supervise.*`; `tests/metalfx-report-helper.py`; the two copies of the check itself run on the real code | own file, the helper, `scripts/metalfx-report/*`, `bounded.py`, `bench.sh`, `core/*`, `scripts/pins.sh` and `scripts/pins/*` (new); `full`: `supervise*`. `.gitignore` is read by the plain part only |
| `check-bounded-run` | the files of its `mutant`, `pymutant` and `sv_stage` lines and its two tables | guard mutants: a copy of `scripts/`, every file scanned, but each finding is made from one file (`scan_file` and `copies_sv` read that file alone; the source rule is textual and does not follow the sourced file), and a verdict needs a finding in the mutated file for its rule, so it reads the mutated file and the check (`MARKED`). Supervisor-case mutants: `bench.sh`, `core/*`, `supervise.*`, `tests/lib/proc.sh`. Python mutants: the mutated `bounded.py` and the check's own stand-ins | unchanged: every file read is in its `mutants` lines or a `full` glob |
| `check-require-guards` | the eight checks of its case table | a tree of links to the whole repository, in which each mutant run is its case's forced-skip run of the mutated check. Before their guards: `check-ios`, `check-evidence`, `check-autorelease-pool`, `check-static-modules` and `check-ref-metal` (its uname says Linux, and its guard probe stops at the guard) read nothing of the tree; `check-cvar-docs-selftest` runs `check-cvar-docs.sh --selftest` and reads `tests/baselines/upstream-names.txt`; `check-metal-shim` builds `tests/metal/mgl_host_test.c` with `src/client/refresh/gl1/metal/` and `metal/common/`; `check-bench`'s four tests read `scripts/bench/` and `scripts/lib/`. The accounting mutants (always run) read `macos.yml`, `scripts/test.sh` and `tests/check-*.sh` | unchanged: the mutated checks, the check and `scripts/test.sh` |

Why nothing is added for `check-require-guards`: a mutant survives only when its run fails with
the guard's message. Its mutants either take the message out (print-only, inverted,
next-line-if), and then no file but the check can put it back, or keep it and lose the failure
(bench-round1, piped-while), and then the run fails only through another failure on the same
skip path. The case's unset run of the real check takes that path too, and fails on it. So the
files read before a guard can turn a mutant's verdict only together with a plain case's, and
the plain cases run on the check's `harness` globs, which hold every one of them.

### Proofs

`tests/check-ci-map.sh`, the whole check in the foreground after each edit to it:

- after B1: `check-ci-map: ok (64 checks in the map, 50 mutants refused)`;
- after N2 (52 with the two new mutants), and after N3:

```
check-ci-map: mutant mutants-wider: refused (the line "mutants check-bench.sh scripts/*" of tests/ci-map.txt is under no "harness check-bench.sh", "all" or "full" glob: a path it matches would run check-bench.sh by that line alone)
check-ci-map: mutant mutants-other-check: refused (the line "mutants check-bench.sh scripts/pins/*" of tests/ci-map.txt is under no "harness check-bench.sh", "all" or "full" glob: a path it matches would run check-bench.sh by that line alone)
check-ci-map: ok (64 checks in the map, 52 mutants refused)
```

The selector's `mutants` mode, one changed path at a time, the six harness checks as
candidates, with the reviewed head's map and this one (the checks whose mutants are left out):

```
scripts/bench/adapters/null.sh [before]: left out: [check-metalfx-report.sh check-bench.sh check-bounded-run.sh check-require-guards.sh]
scripts/bench/adapters/null.sh [after]: left out: [check-metalfx-report.sh check-bounded-run.sh check-require-guards.sh]
scripts/bench/cases/null-sleep.case [before]: left out: [check-metalfx-report.sh check-bench.sh check-bounded-run.sh check-require-guards.sh]
scripts/bench/cases/null-sleep.case [after]: left out: [check-metalfx-report.sh check-bounded-run.sh check-require-guards.sh]
scripts/pins.sh [before]: left out: [check-metalfx-report.sh check-bench.sh check-require-guards.sh]
scripts/pins.sh [after]: left out: [check-bench.sh check-require-guards.sh]
scripts/pins/scenarios/world.cfg [before]: left out: [check-metalfx-report.sh check-bench.sh check-bounded-run.sh check-require-guards.sh]
scripts/pins/scenarios/world.cfg [after]: left out: [check-bench.sh check-bounded-run.sh check-require-guards.sh]
```

`tests/check-bounded-run.sh guard` on the tree and `tests/check-ci-parity.sh` pass after N3
(`check-ci-parity: ok (64 checks in CI, 2 local only, 9 allowed skips; 49 mutants refused)`).
`bash -n` and `dash -n` pass on `scripts/test.sh` and `scripts/ci-checks.sh`, and `bash -n` on
`tests/check-ci-map.sh`. The four slow checks were not run here: the merge gate runs them.
