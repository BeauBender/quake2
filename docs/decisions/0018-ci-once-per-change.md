# 0018. CI runs the full macOS suite once per landed change

Status: accepted. The owner approved the policy on 2026-12-20 (TASK355,
#1440). The bound of the wait in decision 3 and the rule of decision 4 were
set in that card on 2026-12-21.
Amends [record 0008](0008-apple-platforms-only.md) in two of its decisions. In
decision 2, a pull request no longer runs CodeQL, and Cppcheck is no longer a
job of `codeql.yml` but the workflow `cppcheck.yml`, still on a Linux runner.
In decision 3, CodeQL no longer triggers on a push to `main`: it runs nightly
only. The rule for releases is a card of its own.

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
   `git push origin <head sha>:refs/maxine-agents/gated/<card id>`. The queue
   deletes only the ref of a lane that it merged itself, so delete a ref that
   was pushed by hand once the lane has landed:
   `git push origin :refs/maxine-agents/gated/<card id>`.
4. **A push to `main` does not repeat it.** The job `same_tree` (Linux) skips
   the macOS jobs when pull requests tested every change since the last commit
   of `main` whose push run passed. A change was tested when a successful pull
   request run from this repository passed its job `full_suite_passed` on the
   tree that landed, against a base that has the tree of the commit before it
   on `main`. The job starts at the pushed commit and then reads the push run
   of the commit before. If that run passed, a skip by this rule included, the
   macOS jobs are skipped. If it was cancelled or has not ended, that commit
   must have been tested in the same way, and so on back, but only on the run's
   first attempt: a later one means that an earlier one ended without success. Anything else runs
   them all: a push run that failed or does not exist, a change that no run
   tested, an error, or more than 4 runs to look at. The job makes at most 31
   API calls, and 9 for the usual push.
5. **CodeQL runs nightly only,** both analyses, on `main`'s tip. The nightly
   run of `macos.yml` stays the one that runs every check and every mutant.

The queue reads `merge.gatedRef` from the configuration committed on `main`,
never from a lane, and once for each lane, after it has fetched `main` and
before it pushes. So the setting works from the first lane that the queue takes
up after the merge of TASK355. The merge of TASK355 itself still reads a `main`
without it: that head gets its ref by hand, or its suite after the wait.

A pull request's jobs test GitHub's merge commit, not the head. So
`full_suite_passed` runs only when that commit has the head's own tree, which
is the case when the lane holds the tip of its base. When it does not, no run
of the lane counts, and `main` runs the suite. If the next push cancels that
suite, its own `same_tree` finds the change that nothing tested, and the next
push runs the suite.

## A lane stacked on another lane

1. The pull request is opened against the branch of the lane ahead while that
   lane still runs. Its jobs test the merge into that branch, so the change
   they test is the lane's own.
2. When the lane ahead has landed, the base is set to `main`. A change of base
   starts no run.
3. The run from before the change of base counts for decision 4 when the lane
   ahead landed with the tree its branch had in that run, and nothing landed
   between the two lanes. When the lane ahead changed after the run, or another
   change landed first, the lane needs a push that holds `main`'s tip, and the
   run of that push counts. Without one, `main` runs the suite.

Only the tree of the base counts, not its name. A base that made the tested
change smaller than the landed one never counts, because its tree is not that
of the commit before on `main`: the lane's own head, for example, or a branch
that already holds a part of the change.

## Two lanes that land close together

All pushes to `main` share one concurrency group, so the push of the second
lane cancels the run of the first, even while its `same_tree` still looks. The
`same_tree` of the second lane then asks whether pull requests tested both
changes. If they did, it skips the macOS jobs. If the first change was not
tested, or its push run ended red, the second push runs the whole suite, which
covers both. A third push before that suite ends cancels it and runs the suite
again, for the same reason. So while lanes land less than about 45 minutes
apart, one change that nothing tested costs a suite on each push, until one of
them ends.

## How each required context reports

The contexts are those of the committed file
`.github/rulesets/main-protect.json`. The live rules of `main` are only
`deletion` and `non_fast_forward` (read on 2026-12-21), so today GitHub itself
requires none of these contexts.

| Context | Push the gate has not passed | Gated head | Push to `main`, known tree | Push to `main`, new tree |
|---|---|---|---|---|
| `build_macos_aarch64 (macos)` | its result | its result | skipped, as `build_macos_aarch64` | its result |
| `invariants_macos (fast)`, `(fast2)`, `(ios)` | missing while `gated` waits, then the result | its result | skipped, once, as `invariants_macos` | its result |
| `invariants_macos (harness)` | missing while `gated` waits, then as on a gated head | its result, or skipped when the change selects no harness check | skipped, same name | its result |

So nothing on the server blocks a merge while a context is missing. What holds
a merge back is the client: `gated` is itself a check in progress, so a merge
queue or a merge guard that reads the checks of the head sees them pending. A
merge by hand during the wait is not refused. A matrix job skipped by its `if:`
reports once, under the job's plain name. Where the contexts are required, that
would leave a pull request waiting for ever, so no `if:` skips a matrix job
there; on `main` no context is required.

## What it gives up

- The nightly run has to catch what the push to `main` caught in about 40
  minutes before: a regression that only a check or a mutant outside the pull
  request's selection shows, a CodeQL finding, a failure that comes from the
  runner or from chance, and a failure in a suite on `main` that the next push
  cancelled. Two changes that break each other are not in this list, unless
  only an unselected check shows it: each change is tested on the tree that it
  lands on.
- That happens by the next complete nightly run, normally within about a day,
  but not always: of the twelve scheduled runs of `macos.yml` up to
  2026-12-21, two started more than 27 hours after the one before. On their
  first attempts, four lost jobs that no runner took (12-16, 12-17, 12-18 and
  12-21), and two more (12-13 and 12-20) ended red on a check.
  `ci-capacity-rerun.yml` runs such a
  `macos.yml` run again, but not a CodeQL run. TASK356 (#1441) will keep a tree
  that the nightly run has not verified from being released. Until it lands,
  nothing does.
- Nobody can start the whole suite or CodeQL on the tip of `main` by hand: a
  re-run of a push run that skipped the macOS jobs asks `same_tree` again and
  gets the same answer, so the next complete run is the nightly one.
- The full suite starts after the merge gate, or after 60 minutes, instead of
  beside the gate, so a lane waits longer from its last push to its merge.
- A lane whose queue pushes no ref loses up to 60 minutes on each push that is
  to be merged, although its gate has passed.
- After 60 minutes without a gated ref the full suite starts on a head that no
  gate has passed. A newer push cancels it only if it still runs, and the head
  that the gate then passes gets another full suite.
- A waiting pull request holds one Linux runner, for at most 60 minutes.
- The skip on `main` trusts everyone with push rights: someone who can write
  to the repository could make a run look like the merged pull request's own.
- Between the end of `gated` and the creation of the jobs that need it, no
  check of the head is pending. In six earlier runs that gap, measured on the
  harness job and the job it needs, was 0 seconds five times and 1 second once.
  No rule on the server covers it today (above). A merge in that moment has no
  passed run for its change, so `main` runs the suite, and if the next push
  cancels that suite, the next push runs it.

## How to reverse it

Give `gated` a `GATE_WAIT_MINUTES` of 0 to start the suite on every push
again, and remove the call of `ci-same-tree.sh` to run it on every push to
`main`. `tests/check-ci-map.sh` holds the shape of the jobs and
`tests/check-full-suite.sh` the two scripts.
