# TASK356: a release tag goes only on a commit that a nightly run verified in full

Card: TASK356 (#1441). The rule for the person who releases is "Making a
release" in [the packaging guide](../../doc/070_packaging.md); the policy is
decision 7 of [record 0018](../decisions/0018-ci-once-per-change.md). No release
was made from this repository before, and no tool made a tag.

## 1. Both nightly verdicts on one commit

Before this card `macos.yml` had the schedule `17 9 * * *` and `codeql.yml`
`47 9 * * *`. GitHub starts a scheduled run late, on the tip that `main` has at
that moment. The fourteen scheduled runs of `macos.yml` from 2026-12-08 to
2026-12-21 started 5.7 to 21.3 hours after 09:17 UTC. `main` got 109 commits in
the week to 2026-12-22. After nine of the fourteen starts it moved within four
hours, after three within 30 minutes. `codeql.yml` had its schedule since
2026-12-22, 11:30 UTC, only and had not started by it yet, so there is no pair to
compare. But two runs whose delays differ by hours are seldom on one commit, and the rule
would have made most nights worthless.

So CodeQL is now a job of the nightly run: `codeql` in `macos.yml`, the steps,
pins and permissions unchanged, with `if: github.event_name == 'schedule'`, and
`codeql.yml` is gone. One run has one commit, however late it starts.

- The same minute for both schedules does not help, because the delays differ.
- `workflow_dispatch` starts a run on a branch or a tag, not on a commit id.
- A reusable workflow would have kept the file, but the job that calls it needs
  `security-events: write`, and whether GitHub then still starts the run of a
  pull request from a fork, whose token cannot have it, could not be tried here.

What else changes: a CodeQL job that no runner took is run again by
`ci-capacity-rerun.yml`, as the other nightly jobs are. A pull request and a push
to `main` show one more skipped job, `codeql`. The nightly run now has six macOS
jobs, one more than run at a time ([PERF13](PERF13.md)), so one waits. Code
scanning gets the same categories (`/language:c-cpp`, `/language:actions`) from
another workflow file; it may list the old file as a configuration of its own
until someone with access to the alerts removes that.

## 2. How the script knows that everything ran

- A scheduled run makes no selection: `scripts/ci-checks.sh` runs every check and
  every mutant of its group. `tests/check-ci-map.sh` holds that, and the `if:` of
  each job, and is itself one of the checks of the run.
- `scripts/release-tag.sh` has the list of the jobs with the result of each. Eight
  must have passed: `build_macos_aarch64 (macos)`, `invariants_macos` for `fast`,
  `fast2`, `ios` and `harness`, `harness_select`, and `codeql` for `actions` and
  `c-cpp`. Three do not belong to the night and must be skipped: `same_tree`,
  `gated` and `full_suite_passed`. The jobs of the run must be this list exactly.
  A job that failed, was cancelled or skipped, was never taken by a runner, is
  missing, has another name, is there twice or is not on the list makes the run
  partial, and the message names it.
- One of the eight is held to its image too ([FIX498](FIX498.md)):
  `invariants_macos (fast)` must have passed on `macos-latest`. On `macos-15`,
  which an even attempt asks for, a part of one of its checks does not run
  ([PERF15](PERF15.md), "An even attempt proves less").
- `tests/check-release-tag.sh` makes its good answer from `macos.yml` itself. A
  change that adds, renames or drops a job without the same change of the list
  fails that check on the pull request.
- To release a commit from before such a change, check that commit out and run
  its own script. A name with a tab or a line end in it is still one line of
  the comparison, so one job cannot stand for two.
- A green `codeql` says that the analysis ran and was uploaded, not that it found
  nothing. The procedure has a step for the open alerts.
- **A second attempt that passed is a pass,** but for `fast` on `macos-15`.
  GitHub gives the latest result of each job, all of them on the same commit.
  Four of the twelve nights up to 2026-12-21 lost a job that no runner took, and without this rule each such
  night would be lost for releases. The script prints the attempt. An attempt that is
  still running, or that failed after one that passed, is no pass.
- Two nights on one commit: one full pass is enough.
- **A run that a person started never counts.** `macos.yml` offers no start by
  hand, and "Re-run all jobs" on a push run stays a push run, without CodeQL. The
  script takes the event `schedule` alone.

## 3. What it refuses

A commit that is not on `origin/main` as the clone has it (a pull request's head
and an unknown id are not), an id that is not 40 hex digits, a tag that exists in
the clone or on `origin`, a name that is not a tag name or that a shell would
read, and every failed lookup. An answer of `gh` that is empty, cut off, an error,
or that has fewer jobs than it says is a failed lookup. Each refusal ends with exit
1 and a line that names the newest releasable commit, says that there is none, or
says that a lookup failed and it is not known. That line names only a commit that
the script would accept: a night whose commit is not on `origin/main` as the clone
has it is passed over, and the line says so, since `git fetch origin` may be all it
needs. It looks at the newest 100 scheduled runs, about three months.

It asks the remote `origin` for everything. `gh` alone would choose the remote
`upstream`, which `FORK.md` tells people to add, or what `GH_REPO` or `GH_HOST`
names, and would then find no nightly run on any commit. A `GIT_DIR` of the caller
would have put the tag into another clone. So the script sets `GH_REPO` from
`origin` and drops `GH_HOST` and the `GIT_*` variables that
`scripts/dedupe-runbook-index.sh` drops.

The script guards those who use it. It cannot stop `git tag` and `git push` by
hand; only a tag ruleset on GitHub could, which is a setting of the owner's.

## 4. When all is well

It prints the run, the attempt and the `git tag -a` command, and makes nothing.
With `--create` it makes the annotated tag in the clone. It never pushes.

## Against the real run list, 2026-12-22, 15:50 UTC

`origin/main` was at 777f1ff9c. A commit without a nightly run, and the commit of
the last green one:

```
$ scripts/release-tag.sh v0-test 777f1ff9c619b972f1cc994486ed6542a32852b2
release-tag: refused: no nightly run on 777f1ff9c619b972f1cc994486ed6542a32852b2 passed
release-tag: no commit is releasable: none of the newest 100 nightly runs is a full pass
$ scripts/release-tag.sh v0-test fa3c68452851c5110bf8eaa0c2df67d0566358c1
release-tag: refused: nightly run 50874559558 on fa3c68452851c5110bf8eaa0c2df67d0566358c1 is not a full pass: wanted codeql (actions, none, ubuntu-latest): success; wanted codeql (c-cpp, manual, macos-latest): success; wanted full_suite_passed: skipped; wanted gated: skipped; wanted same_tree: skipped
release-tag: no commit is releasable: none of the newest 100 nightly runs is a full pass
```

Both ended with exit 1. With `GH_REPO` or `GH_HOST` set to another place the answer
for fa3c68452 was the same, later that day. No commit is releasable yet, because no nightly run had a
CodeQL job. The first one can be that of the first nightly run after this card has
landed.

To see the real answers accepted too, a scratch copy of the script had the job
list of that older run (without `codeql`, `full_suite_passed`, `gated` and
`same_tree`):

```
$ oldlist.sh v0-test fa3c68452851c5110bf8eaa0c2df67d0566358c1
release-tag: fa3c68452851c5110bf8eaa0c2df67d0566358c1 is releasable: nightly run 50874559558, attempt 2
git tag -a v0-test -m v0-test fa3c68452851c5110bf8eaa0c2df67d0566358c1
$ oldlist.sh v0-test 777f1ff9c619b972f1cc994486ed6542a32852b2
release-tag: refused: no nightly run on 777f1ff9c619b972f1cc994486ed6542a32852b2 passed
release-tag: the newest releasable commit is fa3c68452851c5110bf8eaa0c2df67d0566358c1 (nightly run 50874559558)
```

That shows the lookup, not the rule. The script as committed can accept a real
commit only after the first full night: run it then on that run's commit.

## The self-test

`tests/check-release-tag.sh` runs the script in a scratch clone against a stub `gh`
that applies the script's own `--jq` programs: 56 cases, then 57 mutants, each
refused by the case it names, in about 30 seconds. Before `codeql` was a job of
`macos.yml` the good case was red: "wanted codeql (actions, none, ubuntu-latest):
success; wanted codeql (c-cpp, manual, macos-latest): success".
