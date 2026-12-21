# TASK313: a doc lint for names and exit codes the scripts no longer define

The architecture review of window 3870daf..5dee6bb (drift-1, drift-6) found the lock's contract
written in three places, `doc/085_unittests.md`, the `scripts/bench/bench.sh` header and the
`scripts/bench/core/lock.sh` header, plus a plan anchor, with no check that compared any of them
with the code.

## What changed

`tests/check-doc-names.sh`, in the `fast` group, with two rules:

- **Names.** `docs/plans/*.md`, `docs/README.md` and `doc/085_unittests.md` name no `BENCH_*`
  variable and no `bench_*` function that nothing under `scripts/` defines. A variable is defined
  when its name appears anywhere under `scripts/` (assigned, defaulted or read); a name ending in
  `_` is a prefix. A function is defined by a shell definition `bench_x() {` at the start of a
  line (a quoted record key such as `"bench_lock":` also counts). A line that says the name is
  gone, removed or superseded is exempt.
- **Exit codes.** The grant's codes 69, 70, 75, 78 and 125 are in the exit-status passage of all
  three files, each with its meaning word after it (nested, state, wait, `BENCH_LOCK_CPU`,
  supervisor), and no other code from 64 to 125 appears there. The passages are found by anchor
  phrases; if one moves, the check says so by name.

The three lists really differ outside that range on purpose (0 to 3 only in `bench.sh`, 127, 130
and 143 only in some), so only 64 to 125 is compared. On the tree as it was, the check found no
stale name and no disagreement.

## Limits

It cannot see a name built at run time, a name in a comment only (counted as defined), a name
defined outside `scripts/` (a variable only `tests/` defines, such as `BENCH_MUTANTS`, is not credited), a doc outside the three sets, or a meaning changed with its keyword
kept. `DOCNAMES_ROOT` points it at a scratch copy of the tree.

## Proof

Mutants, made in a scratch copy and refused: `BENCH_NOSUCH` added to a doc; code 75 removed from the
`bench.sh` header; code 75 given another meaning there; `BENCH_NOPE_X and BENCH_OTHER_Y; BENCH_LOCK is
removed.` (both names refused); `BENCH_ZZZ_* is used.` (an undefined prefix); `# 99 x;` added before code 75 in the `bench.sh` header (code 99 named by one list only); `BENCH_OLD_THING is removed.` passes. These now run as self-cases at
the end of the check itself (about 1 s), through `DOCNAMES_ROOT`; `DOCNAMES_NOSELF=1` skips them.

## Allowed drift

The merge gate at `b3c0b72e5` (main merged in) failed its quick stage on `tests/check-allowed-drift.sh`:

    check-allowed-drift: the list matches doc/085_unittests.md, which tests/check-doc-names.sh names
    check-allowed-drift: the list matches docs/README.md, which tests/check-doc-names.sh names

`merge.allowedDrift` covers the two files and, through `docs/plans/[!mM]*.md` and `docs/plans/metal-[!sS]*.md`, the
`docs/plans/*.md` the check reads by glob (which check-allowed-drift cannot see). Choice: an exemption, not a change
to `.claude/dev-loop.json`. The two files are exempt one file and one path each in `exempt()` of
`tests/check-allowed-drift.sh`, and the glob read is recorded in the row for `tests/check-doc-names.sh` in the
"Readers of an allowed path" table of [FIX377](FIX377.md). Reason: taking the paths off the list would send every green
lane behind a doc-only merge through a second gate, the cost FIX377 removed, to guard a break that needs a lane to remove
a `scripts/` name that main's doc names, and a push to `main` runs the check (`tests/ci-checks.txt`,
`tests/ci-map.txt` `fast`) on the merged tree as the backstop.

Review round 3, security I1: `tests/check-doc-names.sh` took its doc list from `ls` split on whitespace and ran the scan on the left of a pipe, so a doc it could not open ended the scan with status 0; the list is now a glob, each doc is checked readable (a missing doc, `docs/README.md` or `doc/085_unittests.md` included, fails by name) and an awk failure fails the check, with two self-cases (a spaced and an unreadable doc before a stale name).
