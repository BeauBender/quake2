# TASK355: what one full CI run per landed change costs, before and after

Card: #1440. The measurement of `macos.yml` and `codeql.yml` on both sides of
the change, and the real push that ran the suite because its tree was new. How
CI decides is in [record 0018](../decisions/0018-ci-once-per-change.md).

## Method

- Every job of every attempt of the two workflows, for the runs created in the
  window. The copies that GitHub makes of jobs that a re-run does not repeat
  are dropped. A job's minutes are `completed_at` minus `started_at`, and jobs
  that got no runner do not count.
- The queue is `started_at` minus `created_at` of the pull requests' Mac jobs
  that got a runner. GitHub creates a gated job when `gated` ends, so the
  deliberate wait is not in it.
- Of the job requests that no runner took, only those that waited 10 minutes or
  more and were not replaced by a newer push count.
- Totals are divided by the pull requests merged to `main` in the window. A batch
  is one merge; tickets are the distinct ids at the start of its commit subjects,
  a lower bound where a subject names none.
- Before: 2026-12-15 22:57Z to 12-22 00:48Z. After: 2026-12-22 11:30Z to
  12-28 00:00Z. The scripts were scratch and are not in the tree.

## Before and after

| | before | after |
|---|---|---|
| merges / tickets | 95 / 92 | 69 / 209 |
| Mac minutes per merge, pull request runs | 104.4 | 97.3 |
| the same without CodeQL | 92.0 | 97.3, worse |
| Mac minutes per merge, push runs | 95.1 | 9.1 |
| both, per merge | 199.4 | 106.4 (47 % less) |
| push runs with Mac work | 92 of 95 | 6 of 69 |
| queue, median / p90 / longest, minutes | 10.0 / 36.3 / 78.5 | 5.0 / 10.1 / 25.5 |
| first request to first runner, no CodeQL, the same | 11.7 / 39.4 / 141.4 | 10.1 / 76.7 / 301.2, median better, p90 and longest worse |
| job requests that no runner took | 56 | 363, worse |
| cancelled `macos.yml` pull request runs per merge | 0.55 | 0.12 |
| attempts per `macos.yml` pull request run, mean / max | 1.18 / 5 | 3.89 / 17, worse |

The saving is nearly all on the push side; on the pull request side the gain is
CodeQL leaving. The queue row flatters the after side, since a request that was
never served is not in it. Other changes landed during the after window
(TASK365, PERF15 to PERF17, batches from 12-25, new checks, the three other
renderers removed), and their share was not split out. Why so many requests got
no runner is not known.

## A push whose own tree differs runs the suite

Push run 52074848531 (2026-12-27, commit 9408515ca, #1695) found no successful
pull request run on its tree, 341440f102f8. The pull request had tested tree
d5a58d4e4725, and #1697 and #1698 landed in between. Its Mac jobs ran and passed,
the last at attempt 3. The case `tree-differs` of `tests/check-full-suite.sh`
covers the same.

## A branch name used for a second pull request costs a full run

Push runs 51495078335 (#1621, `task358-line`, used by #1614 before) and
51879061783 (#1658, `batch-1225c`, used by #1643 before) ran the suite although a
pull request run had passed on their tree. The log says "is not from the one pull
request of its branch": the script accepts a branch that had exactly one pull
request. That is fail-closed as designed; a new branch name for each pull request
avoids it.
