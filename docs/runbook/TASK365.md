# TASK365: a pull request's run ends at once when its tree already passed the full suite

Card: TASK365 (#1504). The rule, what it gives up and what does not count are
in [record 0018](../decisions/0018-ci-once-per-change.md), decision 6 and "A
pull request whose tree already passed".

## What it does

The job `same_tree` of `.github/workflows/macos.yml` runs on a pull request too.
It asks `.github/scripts/ci-same-tree.sh --pull <number>`, read from the base of
the tested merge commit, for an earlier run that passed the suite on the same
tree and the same base. If there is one:

- `gated`, `build_macos_aarch64`, `invariants_macos` and
  `invariants_macos (harness)` are skipped: no macOS runner, no wait for a gated
  ref;
- `full_suite_passed` succeeds. Its step is called "The suite ran in run ID" and
  its notice links to that run. After a suite of its own a run names itself.

The build and its unit tests are part of the suite that passed, so they are
skipped as well. Cppcheck is a workflow of its own on a Linux runner and runs on
every push as before.

Also from the reviews of TASK355: `same_tree` looks on the first attempt alone,
so "Re-run all jobs" runs the suite.

## The case that asked for it

On #1499 (2026-12-22) `main` was merged into the lane after #1495 had landed.
The two merge commits have the same tree, and their bases have the same tree.
The push cancelled the older run (50981994219) while its `fast2` job still ran,
so that run proves nothing, and this rule would have run the suite again. The
rule helps only when the older run has ended: merge `main` into a lane after its
run has passed, not before.

## The proof on a real pull request

The lookup uses the script of the base, so the pull request of TASK365 itself
runs the suite: `main` has no `--pull` yet. The proof needs a second pull
request whose base is the branch `task365`. The next lane that stands on
`task365` will do, and costs no extra suite; else use a branch with one changed
line in a file under `docs/`, which selects no harness check. Do it while
nothing is pushed to `task365`: a new commit there is another base.

1. Push `task365` and open its pull request into `main`.
2. Push the second branch, from the head of `task365`, and open its pull request
   into `task365`. Its run is P1. To save the wait, push the gated ref by hand:
   `git push origin <head sha>:refs/maxine-agents/gated/TASK365-proof`.
3. In P1 the log of `same_tree` ends with "run the suite: ... no successful pull
   request run of macos.yml on tree ...". Wait until P1 has ended green, all of
   it. Its `full_suite_passed` has the step "The suite ran in run P1".
4. Push an empty commit to the second branch
   (`git commit --allow-empty -m "<card>: same tree"`). Its run is P2. It must
   end within a few minutes. In
   `gh api repos/{owner}/{repo}/actions/runs/<P2>/jobs --jq '.jobs[] | [.name, .conclusion, ([.steps[].name] | join(", "))] | @tsv'`:
   `same_tree`, `harness_select` and `full_suite_passed` are `success`; `gated`,
   `build_macos_aarch64 (macos)`, `invariants_macos` and
   `invariants_macos (harness)` are `skipped`; the step of `full_suite_passed` is "The suite ran in run P1".
   The log of `same_tree` ends with "run P1 of macos.yml passed job
   full_suite_passed on the tree and the base of ...".
5. `gh pr checks <number>` shows nothing pending once Cppcheck has ended.
6. Push a second empty commit. Its run P3 must name P1, not P2.
7. Put the links of P1, P2 and P3 on the card. Close a pull request that was
   opened for the proof alone, delete its branch, and delete the ref:
   `git push origin :refs/maxine-agents/gated/TASK365-proof`.

After the merge of TASK365, the first lane that lands with such a run shows the
other half: the log of `same_tree` on the push to `main` ends with "pull request
runs P1 of macos.yml passed job full_suite_passed on every change since ...".

## Read against the real API

A copy of the script with the step name of the old workflow ("Report") put in,
run by hand on the merge commit of #1516 with `--pull 1516`, answered "run
51021496390 of macos.yml passed job full_suite_passed on the tree and the base
of 142ad6cf..." in 8 calls. With another base name it refused in 5. The
unchanged script refused in 4, because that run names no run. GitHub gives a
step's name with its expressions filled in: a run of `actions/setup-python`
lists "setup-python 3.12.16" for `setup-python ${{ matrix.python }}`.

## Tests

`tests/check-full-suite.sh` had 114 cases and 33 mutants, and now has 172 cases
and 59 mutants: 48 s for 34 s, one after the other on the same host at load 8.
With the new cases and the old script 29 cases failed: every one of a pull request that asks, the two
on the name of the run, and five of the seven where the landed head's run relied
on another. Each new mutant fails the case it names:

| Rule | Case | Mutant |
|---|---|---|
| the tree is the merge commit's | `pull-tree-differs` | any run is looked at |
| same base, so same selection of checks | `pull-selection-differs` | the base is compared on a push alone |
| same tree, so same workflow | `pull-workflow-differs` | the tree of the run's merge commit is not compared |
| the run did not fail | `pull-run-failed` | no condition on the conclusion |
| the run was not cancelled | `pull-run-cancelled` | only "failure" is refused |
| the run has ended | `pull-run-going` | no condition on the status |
| no fork | `pull-fork` | the head repository is not compared |
| the job passed, not only the run | `job-left-out` (a push), `pull-job-left-out` | any conclusion of the job |
| an API error runs the suite | `pull-gone-artifacts` | an error is an empty answer |
| an older head of the same pull request counts | `pull` | only the head of the run counts |
| the run's branch has one pull request | `pull-two-pulls` | one or more will do |
| into the base of the one that asks | `pull-other-base` | the base's name is not compared |
| another pull request must still have the head | `pull-from-other-moved` | any head counts once a pull request asks |
| another pull request that has it counts | `pull-from-other` | only the asking pull request counts |
| a third head names the first run | `pull-again` | a run that relied on another counts as proof |
| `main` follows the name | `relied` | the number of the pull request is not kept |
| only the named run is looked at | `relied-twice` | every run on the tree is |
| the named run must have passed | `relied-failed` | the name is ignored |
| the named run ran the suite itself | `relied-loop` | the name is followed once and then ignored |
| it is of the same pull request, or of one that still has its head | `relied-other-pull` | any pull request counts for it |
| the landed head's run is what leads there | `relied-old-head` | pull request 5 always counts |
| it has the base that landed | `relied-base` | the base of a named run is not compared |
| a later attempt that passed counts | `run-again` | the first attempt alone counts |
| the job names one run | `no-run-named`, `two-runs-named` | none, or two, are accepted |

`tests/check-ci-map.sh` holds the workflow's lines. New mutants: the lookup in
the nightly run (`lookup-nightly`), by the pull request's own script
(`lookup-own-script`), on a re-run (`lookup-again`), without the number
(`lookup-no-pull`), the wait beside a skipped suite (`wait-beside-skip`), and a
`full_suite_passed` that names no run (`passed-names-none`). They add about 25 s
to its run with mutants.

Two header comments are still narrower than the code. In
`tests/check-ci-map.sh`, "on a push whose same_tree wrote run=false" is true of
a pull request too. In `.github/scripts/ci-same-tree.sh`, the named run counts
"as a run of the same pull request", and also as one of another pull request
that still has its head.
