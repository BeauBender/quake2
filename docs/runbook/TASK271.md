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
  is not the one the mode prints (`MUTANT_EDITS`, `MUTANT_TREES` plus the
  checks of the case table).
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
`core/`, 63 cases), `scripts/lib/supervise.c` and `supervise.sh`, and
`scripts/lib/grant.c` (a mutant edits it since the merge of main).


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
