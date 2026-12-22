# 0018. CI runs the full macOS suite once per landed change

Status: accepted. Approved by the owner on 2026-12-20 (TASK355, #1440).
Amends [record 0008](0008-apple-platforms-only.md) on one point: Cppcheck is
no longer a job of `codeql.yml` but the workflow `cppcheck.yml`, still on a
Linux runner. The rule for releases is a card of its own.

## Context

The free plan's pool of macOS runners is the limit. In the six days to
2026-12-21, 95 pull requests merged. They took 9,785 macOS job-minutes on
pull requests and 8,932 on pushes to `main`, which ran every check again on
trees that a pull request had just passed. Cancelled jobs that had already
started took 1,471 minutes, and a `fast` job waited up to 53 minutes for a
runner.

## Decision

1. **A pull request gets a quick verdict on every push.** The build job
   (`build_macos_aarch64`, about two minutes: build, unit tests, coverage),
   Cppcheck and the selection of the harness checks run at once.
2. **The rest of the suite waits for the merge gate.** The `invariants_macos`
   jobs need the job `gated`, which ends when a ref under
   `refs/maxine-agents/gated/` names the pull request's head. The merge queue
   pushes that ref when its gate has passed the head, because
   `merge.gatedRef` is `true` in `.claude/dev-loop.json`. `gated` reads the
   refs every minute, since a ref pushed to a head that is already there
   starts no run.
3. **The wait always ends in a full suite, after at most 60 minutes.** Then,
   for a pull request from a fork, and when the refs cannot be read, `gated`
   ends and the suite runs. The gate takes about 48 minutes on a quiet host.
   A lane whose gate takes longer has its suite start before the gate ends,
   as every lane had before this record. A lane merged by a queue that pushes
   no ref (an older version of the queue) gets its suite an hour late, not
   never. To start it at once, push the ref by hand after the gate:
   `git push origin <head sha>:refs/maxine-agents/gated/<card id>`.
4. **A push to `main` does not repeat it.** The job `same_tree` (Linux) looks
   for a successful pull request run on the pushed tree whose job
   `full_suite_passed` succeeded. If there is one, the macOS jobs are skipped.
   Anything else, an error included, runs them all.
5. **CodeQL runs nightly only,** both analyses, on `main`'s tip. The nightly
   run of `macos.yml` stays the one that runs every check and every mutant.

The queue reads `merge.gatedRef` from the configuration committed on `main`,
never from a lane, and once for each lane, after it has fetched `main` and
before it pushes. So the setting works from the first lane that the queue takes
up after the merge of TASK355. The merge of TASK355 itself still reads a `main`
without it: that head gets its ref by hand, or its suite after the wait.

A pull request's jobs test GitHub's merge commit, not the head. So
`full_suite_passed` runs only when that commit has the head's own tree, which
is the case when the lane holds `main`'s tip. When it does not, `main` runs
the suite.

## How each required context reports

The contexts are those of `.github/rulesets/main-protect.json`.

| Context | Push the gate has not passed | Gated head | Push to `main`, known tree | Push to `main`, new tree |
|---|---|---|---|---|
| `build_macos_aarch64 (macos)` | its result | its result | skipped, as `build_macos_aarch64` | its result |
| `invariants_macos (fast)`, `(fast2)`, `(ios)` | missing while `gated` waits, then the result | its result | skipped, once, as `invariants_macos` | its result |
| `invariants_macos (harness)` | missing while `gated` waits, then as on a gated head | its result, or skipped when the change selects no harness check | skipped, same name | its result |

A missing required context blocks the merge, and `gated` is itself a check in
progress, so a queue that reads the checks of the head sees them pending. A
matrix job skipped by its `if:` reports once, under the job's plain name.
That would leave a pull request waiting for ever, so no `if:` skips a matrix
job there; on `main` no context is required.

## What it gives up

- A regression outside a pull request's selected checks, or a CodeQL finding,
  is caught by the nightly run, within 24 hours, where the push to `main`
  caught it in about 40 minutes. The release rule keeps a tree that the
  nightly run has not verified from being released.
- The full suite starts after the merge gate, or after 60 minutes, instead of
  beside the gate, so a lane waits longer from its last push to its merge.
- A lane whose queue pushes no ref loses up to 60 minutes on each push that is
  to be merged, although its gate has passed.
- A head that is pushed again after more than 60 minutes without a passed gate
  has started a full suite that is then cancelled.
- A waiting pull request holds one Linux runner, for at most 60 minutes.
- The skip on `main` trusts everyone with push rights: someone who can write
  to the repository could make a run look like the merged pull request's own.
- Between the end of `gated` and the creation of the jobs that need it, no
  check of the head is pending. In nine earlier runs that gap, measured on
  the harness job and the job it needs, was 0 seconds eight times and 1 second
  once. The required contexts of the ruleset cover it. Where they are not
  enforced, a merge in that moment finds no passed run for its tree, so `main`
  runs the suite.

## How to reverse it

Give `gated` a `GATE_WAIT_MINUTES` of 0 to start the suite on every push
again, and remove the call of `ci-same-tree.sh` to run it on every push to
`main`. `tests/check-ci-map.sh` holds the shape of the jobs and
`tests/check-full-suite.sh` the two scripts.
