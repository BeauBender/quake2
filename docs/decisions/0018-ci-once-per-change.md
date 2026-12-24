# 0018. CI runs the full macOS suite once per landed change

Status: accepted. The owner approved the policy on 2026-12-20 (TASK355,
#1440). The bound of the wait in decision 3 and the rule of decision 4 were
set in that card on 2026-12-21. Decision 6, the lookup for a pull request, is
TASK365 (#1504), 2026-12-22. Decision 7, releases, is TASK356 (#1441), of the
same day, on the owner's word of 2026-12-20. Decision 8, texts, is PERF16
(#1572), on the owner's word of 2026-12-22.
Amends [record 0008](0008-apple-platforms-only.md) in two of its decisions. In
decision 2, a pull request no longer runs CodeQL, and Cppcheck is no longer a
job of `codeql.yml` but the workflow `cppcheck.yml`, still on a Linux runner.
In decision 3, CodeQL no longer triggers on a push to `main`: it runs nightly
only.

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
   Cppcheck and the selection of the harness checks run at once, the build job
   after the lookup of decision 6.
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
   macOS jobs are skipped. If it was cancelled or has not ended, and that is
   its first attempt, that commit must have been tested in the same way, and so
   on back. Anything else runs them all: a push run that failed or does not
   exist, a later attempt that was cancelled or has not ended (the lookup reads
   the latest attempt alone, not how an earlier one ended), a change that no
   run tested, an error, or more than 4 runs to look at. The job makes at most
   31 API calls, and 9 for the usual push. It looks on the first attempt alone:
   "Re-run all jobs" on a push run runs the macOS jobs.
5. **CodeQL runs nightly only,** both analyses, on `main`'s tip, as the job
   `codeql` of the nightly run of `macos.yml`, which stays the one that runs
   every check and every mutant. So one commit gets every verdict. A
   workflow with a schedule of its own can start hours before or after that
   run, on another commit (`docs/runbook/TASK356.md`).
6. **A pull request does not repeat it either.** On a pull request `same_tree`
   asks whether an earlier run passed the suite on the same tree and the same
   base. If one did, every macOS job is skipped, `gated` with them, so nothing
   waits for a gated ref, and `full_suite_passed` ends as passed and names that
   run. The rule is in "A pull request whose tree already passed" below.
7. **A release tag goes only on a commit that a nightly run verified in
   full.** `scripts/release-tag.sh` refuses every other commit and names the
   newest one that is releasable. The rule is in "Making a release" in
   `doc/070_packaging.md`.
8. **A change of texts only gets the checks that read a text, in one macOS
   job.** That holds for a pull request into `main` and for the push that
   lands it, when `scripts/text-select.sh` of the commit before finds nothing
   but texts in the change. `full_suite_passed` is skipped then, since no suite
   ran, and on `main` the push run of the commit before must have passed, or
   its change must have been tested, as in decision 4. So a push run that
   passed means that every change up to its commit had a full suite or was of
   texts only (`docs/runbook/PERF16.md`).

The queue reads `merge.gatedRef` from the configuration committed on `main`,
never from a lane, and once for each lane, after it has fetched `main` and
before it pushes. So the setting works from the first lane that the queue takes
up after the merge of TASK355. The merge of TASK355 itself still reads a `main`
without it: that head gets its ref by hand, or its suite after the wait.

A pull request's jobs test GitHub's merge commit, not the head. So after a
suite of its own a run passes `full_suite_passed` only when that commit has the
head's own tree, which is the case when the lane holds the tip of its base.
When it does not, no run of the lane counts, and `main` runs the suite. If the
next push cancels that suite, its own `same_tree` finds the change that nothing
tested, and the next push runs the suite.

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

## A pull request whose tree already passed

After the lane ahead has landed as a squash, GitHub often calls the lane behind
it CONFLICTING: it does not use the `merge=union` rule of `.gitattributes`, and
two lanes that change neighbouring lines conflict as well. `main` is then merged
into the lane. The new head has the tree that was tested, and so has its merge
commit, but it is a new commit. Decision 6 is for that run.

**What must be equal.** The tree of the merge commit that GitHub made for this
run, not that of the head, and the tree of its first parent, the tip of the
base. The earlier run's merge commit must have both. The first tree holds the
workflow, the scripts and the checks, and the two trees together are all that
the selection of the harness checks and of the mutants reads (`HEAD^1..HEAD`,
`scripts/ci-checks.sh`), so an equal pair is the same suite, but for the image.
On an even attempt a job of such a run asks for `macos-15`
([PERF15](../runbook/PERF15.md)), where `tests/check-upscale-vt.sh` leaves out
its fake cases and their mutants and still ends ok, and the lookup accepts a run
that passed so. A head that skipped the suite on such a run has no pass of those
cases from it; what that asks of a change to their files is in
[`.claude/rules/upscale-vt.md`](../../.claude/rules/upscale-vt.md). What the base
was called when the earlier run started does not matter. A pull request can skip
the suite while its own head has another tree than the merge commit, which is
safe: the jobs would have tested the merge commit, and the lookup on `main`
does not accept such a run, because it selects runs by the tree of their head.

**Which run counts.** The rules are those of decision 4: a completed,
successful `pull_request` run of `macos.yml` that passed `full_suite_passed`,
from this repository (a fork's run never counts), whose head branch has exactly
one pull request, opened before the run and now into the base of the one that
asks. One rule is wider. On a push that pull request must still have the head
that the run tested. Here a run of the same pull request counts on an older head
too, because a new head is what makes it ask; for a run of another pull request
the rule stays. Every doubt runs the suite: another tree or base, a failed,
cancelled or unfinished run, an error or a timeout of the API, more than 4 runs
to look at. "Re-run all jobs" does not look either, so it runs the suite.

**The chain has one link.** `full_suite_passed` says in the name of its step
which run ran the suite: "The suite ran in run ID", its own run or the earlier
one. A run that relied on another tested nothing, so the lookup takes from it
only the name of the run that did, and asks every rule of that run again. A
third head therefore names the first run, not the second. The lookup on `main`
does the same: from the run of the landed head to the run it names, which must
have tested the landed tree against the tree of the commit before. If that run
is no longer there, was run again and failed, or has lost its artifact, `main`
runs the suite. This takes 11 API calls on `main` instead of 9. A pull request
takes 3 when no run tested its tree, 8 when one did, 2 more for a run in
between, and never more than 23; each call ends after 15 seconds, and the job
after 10 minutes. A run in between counts as one of the 4 runs to look at.

**When `main` moves** between that run and the merge, the landed commit has a
tree that no run tested, and the push to `main` runs the suite, as it does after
any other run. A merge of the new `main` into the lane makes another tree, so
the suite runs on the pull request.

**What the pull request can change.** The script is read from the first parent
of the tested commit, so a change that breaks it is judged by the script of the
base, and the suite runs. For a stacked pull request the base is the branch of
another lane, perhaps not reviewed yet, whose script then decides. That reaches
no further than the checks of this pull request: the lookup on `main` reads the
script on `main`, that of the commit before, and asks every rule again. The
workflow file cannot be read from the base: GitHub takes it from the merge
commit. A pull request that edits the workflow could always make its own
checks pass; this rule gives it nothing new. The merge gate runs
`tests/check-ci-map.sh`, which holds the lines of the workflow, everyone with
push rights is trusted, and a fork's run never counts.

**When it does not help:**

- The lane is pushed while its older run still goes. The push cancels that run,
  and a cancelled run proves nothing. Merge `main` after the run has ended.
- The pull request was opened into `main` while the lane ahead was still open.
  Its run tested the change of both lanes, against another base, so the suite
  runs again. Open it into the branch of the lane ahead.
- The lane ahead landed with another tree than its branch had in that run.
- The new head does not hold the tip of its base, and only its merge commit has
  the known tree. The pull request skips the suite, and `main` runs it once
  after the merge.

Where only the base of the pull request is set to `main`, no run starts and none
is needed: the finished run stays on the head, and decision 4 reads it.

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

| Context | Push the gate has not passed | Gated head | Head whose tree already passed | Push to `main`, known tree | Push to `main`, new tree |
|---|---|---|---|---|---|
| `build_macos_aarch64 (macos)` | its result | its result | skipped, same name | skipped, same name | its result |
| `invariants_macos (fast)`, `(fast2)`, `(ios)` | missing while `gated` waits, then the result | its result | skipped, once, as `invariants_macos` | skipped, once, as `invariants_macos` | its result |
| `invariants_macos (harness)` | missing while `gated` waits, then as on a gated head | its result, or skipped when the change selects no harness check | skipped, same name | skipped, same name | its result |

For a change of texts only (decision 8) all five report, on the pull request and
on the push: the build and the harness job skipped, `fast` with its result, and
`fast2` and `ios` as passed, on a Linux runner, with no check run. A push whose
tree already passed is the exception: it is the column "known tree", with no
macOS job.

The build now reports under its required name whenever it is skipped, also in a
run that was cancelled early. So the three names of the matrix, which are
missing after a skip, are what keeps such a run from counting as passed.

So nothing on the server blocks a merge while a context is missing. What holds
a merge back is the client: `gated` is itself a check in progress, so a merge
queue or a merge guard that reads the checks of the head sees them pending. A
merge by hand during the wait is not refused.

A matrix job skipped by its `if:` reports once, under the job's plain name, so
on a head whose tree already passed the contexts `(fast)`, `(fast2)` and `(ios)`
do not exist. The rules of `main` require none of them. If the
committed file were applied as it is, such a pull request would wait for them
for ever: decision 6 would have to go first, or the file would have to require
one context that every pull request run reports. `full_suite_passed` is not that
context as it stands: it is skipped when the suite fails, and GitHub counts a
skipped job as passed. A person or a merge guard reads `full_suite_passed` as
success or not at all.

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
  `ci-capacity-rerun.yml` runs the lost jobs of such a run again, the CodeQL
  ones included. Decision 7 keeps a tree that no nightly run verified from
  being released.
- Nobody can start CodeQL on the tip of `main` by hand; the next one is the
  nightly run. The whole suite can be started there: "Re-run all jobs" on the
  push run. An even attempt asks for `macos-15`, which leaves out the fake
  cases of `tests/check-upscale-vt.sh`, and an odd one for `macos-latest`. So
  the first re-run of a run that passed at once, attempt 2, leaves them out and
  a second one has them; where `ci-capacity-rerun.yml` had made attempt 2
  already, the first one by hand has them.
- A head whose tree already passed is not tested again. What only a second run
  would show, a failure from chance or from a new runner image or Xcode, waits
  for the nightly run. That head has no test build artifact; the run it names
  has one.
- The build job of a pull request starts after the lookup, one short Linux job.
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
  cancels that suite, the next push runs it. The same gap is there between the
  end of `same_tree` and the creation of `gated`.

## How to reverse it

Give `gated` a `GATE_WAIT_MINUTES` of 0 to start the suite on every push again.
Let `same_tree` run on a push alone to end decision 6, and remove its call of
`ci-same-tree.sh` to run the suite on every push to `main` too. Take the output
`text` from `same_tree` to end decision 8.
`tests/check-ci-map.sh` holds the shape of the jobs and
`tests/check-full-suite.sh` the two scripts.
