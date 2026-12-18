# TASK271: each harness check names the files its mutants use (slice 1 of 2)

This is slice 1 of 2 (issue 951; the pull request says `Refs`, not `Closes`).
Two of the four harness checks, `check-bounded-run` and `check-metalfx-report`,
are being changed by other lanes, so this slice covers `check-require-guards`
and `check-bench` only. Slice 2 gives the other two the same mode, after those
lanes merge.

## What changed

- `tests/check-require-guards.sh --mutant-inputs` and
  `tests/check-bench.sh --mutant-inputs` print, one repo-relative path per
  line, sorted, every file their mutants edit and every file they read. The
  mode builds and runs nothing: it only prints paths (the first creates and
  removes its scratch directory, as every run does; the second exits before
  it makes one).
- The list cannot drift from the mutants. Each check records, in its normal
  run, the file every mutant helper (`mutant` in `check-bench`, `tree` in
  `check-require-guards`) is given, and fails at the end when the recorded set
  is not the one the mode prints (`MUTANT_EDITS`; for `check-require-guards`,
  `MUTANT_TREES`, the checks the mutants after the case table copy).
- `tests/check-ci-map.sh` reads these two lists in place of its awk scrape and
  fails on any listed file that no `mutants <check>` glob of
  `tests/ci-map.txt`, no `full` glob and none of the selector's fixed paths
  (the map, the two lists, `scripts/ci-checks.sh`, `scripts/ci-select.sh`,
  `.github/`) matches. The scrape stays for `check-bounded-run` and
  `check-metalfx-report`, with a comment saying slice 2 replaces it.
- Three mutants: a read-only file of `check-bench` (the cases) with its glob
  dropped, `scripts/test.sh` of `check-require-guards` with its glob dropped,
  and a check added to `MUTANT_TREES` that no glob names, each refused.

## The lists

`check-require-guards`: `.github/workflows/macos.yml`, `scripts/test.sh`,
and `tests/check-{autorelease-pool,bench,cvar-docs-selftest,evidence,ios,
metal-shim,ref-metal,require-guards,static-modules}.sh`.

`check-bench`: every file of `scripts/bench/` (the adapters, `bench.sh`,
`core/`, 63 cases) as git tracks it, `scripts/lib/supervise.c` and
`supervise.sh`, `scripts/lib/grant.c` (a mutant edits it since the merge of
main) and `scripts/lib/grant.sh` (read, review round).


## Globs

No glob was added: every file of both lists was already covered
(`scripts/lib/supervise*` by a `full` line, `scripts/lib/grant*` by a
`mutants check-bench.sh` line, `.github/workflows/macos.yml` by the
selector's fixed `.github/` path).

## Not listed

The accounting mutants of `check-require-guards` scan every `tests/check-*.sh`
for its `_REQUIRE` variables; that read is of the whole directory, and any
change under `tests/` already runs the check (a `harness` glob), so only the
files its mutants edit or rewrite are listed.

## Merge of main

Main was merged into the branch (not rebased). What changed because of it:

- `tests/check-bench.sh`: a mutant added on main edits `scripts/lib/grant.c`,
  so `MUTANT_EDITS` gained `../lib/grant.c`; the check's end-of-run
  self-comparison failed until it did. `scripts/lib/grant*` was already a
  `mutants check-bench.sh` glob.
- `tests/check-ci-map.sh`: main moved the file-by-file comparison into
  `mutfiles_reached` and added `mutfiles` cases for `check-gate-parallel`,
  `check-bench-entry`, `check-grant` and `check-ios`. The merge keeps those
  and drops main's awk case for `check-require-guards`, which this slice
  replaces with `--mutant-inputs`. The refusal message of `mutfiles_reached`
  reads "change or read", the wording the three mutants expect.
- `tests/ci-map.txt`: no change.

## Review round

The correctness pass at `35aa610` found three Important items and a note.

- I1, a stray file. `check-bench --mutant-inputs` listed `find scripts/bench
  -type f`, so an untracked `.DS_Store` or `bench.sh.orig` in a worktree made
  `check-ci-map` fail. It now lists what `git ls-files` tracks, and uses
  `find` and `ls` only where git tracks none of the files (a copy outside the
  repository, as `check-ci-map`'s mutant trees are). The proof:
  - In a scratch extract made a git repository, with `scripts/bench/.DS_Store`
    and `scripts/bench/bench.sh.orig` added, the list is byte-identical to the
    live checkout's. `CHECK_CI_MAP_MUTANTS=0 tests/check-ci-map.sh` there ends
    `check-ci-map: ok (79 checks in the map, ...)`.
  - In a git-less extract, the fallback's list is byte-identical to the live
    one.
- I2, `scripts/lib/grant.sh`. `core/lock.sh`'s `bench_grant` sources it in the
  lock mutants, so the list names it (`scripts/lib/grant.*`). A new
  `check-ci-map` mutant, `grant-sh-read`, narrows the map's
  `mutants check-bench.sh scripts/lib/grant*` to `grant.c`, and it is refused
  with "the mutants of check-bench.sh change or read scripts/lib/grant.sh".
- I3, the self-comparison untested. Each check's end-of-run comparison is now
  a function (`edits_listed` in `check-bench`, `trees_listed` in
  `check-require-guards`). Right after the real comparison, a mutant of its own
  passes the function the list without one entry and expects its message:
  - `edits-dropped` removes `core/freq.c` from `MUTANT_EDITS`;
  - `trees-dropped` removes `check-metal-shim.sh` from `MUTANT_TREES`.

  A comparison replaced by `:` or `return 0` now fails the check. Both mutants
  run with the mutants switched off too (`CHECK_BENCH_MUTANTS=0`,
  `CHECK_REQUIRE_GUARDS_MUTANTS=0`), because each mutant is still made and
  recorded, so the cheapest run proves them.

  In `check-require-guards`, `MUTANT_TREES` was a subset of the case table's
  checks. The old comparison took the union of the two, so it could not see a
  dropped entry. The case loop's trees copy the case table by construction.
  So the record is cleared after that loop, and what follows is compared with
  `MUTANT_TREES` alone. `check-ref-metal.sh`, which the `probe-any` mutant
  copies, joined the list. The printed list is unchanged, since it was already
  a case check.

  For `check-bench`, no run short of the whole suite reaches the comparison.
  Even with `CHECK_BENCH_MUTANTS=0`, every test runs first. So the proof used
  a scratch extract with `all=` (no test) under `CHECK_BENCH_MUTANTS=0`:
  - as committed, it prints `mutant edits-dropped: caught by the list's
    comparison` and ends `ok`;
  - with `core/freq.c` taken out of `MUTANT_EDITS`, it exits 1 with
    "MUTANT_EDITS (--mutant-inputs) is not the set of files the mutants edit";
  - with the function's comparison replaced by `return 0`, it exits 1 with
    "mutant edits-dropped: MUTANT_EDITS without core/freq.c is accepted".
- N1, the supervisor. `check-require-guards --mutant-inputs` now runs before
  `scripts/lib/supervise.sh` is sourced. The proof: with a `PATH` holding no
  `cc` and an empty `SUPERVISE_CACHE`, the mode exits 0. It prints the same 12
  paths as with the full `PATH` and leaves the cache empty. The previous head
  printed "supervise: cc is not on PATH" there.
