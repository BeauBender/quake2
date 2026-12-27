# PERF17: a macOS run that no hosted runner took is asked for again, with a limit

Card: PERF17 (#1647). [PERF9](PERF9.md) started such a run again once; most lost runs needed more, and a person or an
agent had to watch. What the workflow does now, its log lines and its permissions are in PERF9.md. This file has the
reasons and the proof.

## The rule

- **The limit** is `max_restarts=10` in `.github/scripts/capacity-rerun.sh`, the one place that decides. Texts repeat the
  number; `tests/check-capacity-rerun.sh` holds the header of the workflow to it.
- **The counter** is the run's attempt number, which GitHub keeps: attempt N had N - 1 restarts, whoever asked for them.
  Nothing is stored elsewhere.
- **Why 10:** of the 67 runs of `macos.yml` made from 2026-12-21 to 2026-12-26 that had more than one attempt, 62 ended by
  attempt 9; the others took 13, 15, 15, 15 and 17. GitHub's own limit is 50
  ([re-runs](https://docs.github.com/en/actions/how-tos/manage-workflow-runs/re-run-workflows-and-jobs)).
- **What stops it** is read from the latest attempt. A job that passed in an earlier attempt is listed there again, with
  its runner and its steps. A job whose latest result is a failure on a runner stops the restarts, on any attempt.
- **After a real failure, a person's restart counts.** An attempt after which the latest result of any job is a failure
  on a runner is never started again by the workflow. If a person restarts a run after such a failure and the job then
  finds no runner, the workflow asks again. This is a choice: the person already asked for a new result, and stopping
  there would leave every further restart to a person. Run 51399657592 is an example: a job failed on a runner in attempt
  4, attempt 5 was started from a person's account, and there the same job found no runner. The case `earlier` of the
  check holds the choice.
- **A cancel by a person** stops it too: the job then has the annotation "The run was canceled by", not the runner's.
- **Two restarts at once:** the script reads the attempt first and again just before its call, and does nothing when it
  changed. When somebody comes between that look and the call, GitHub has to refuse the second call; the script then
  finds a newer attempt, says so and ends with status 0. The words of GitHub's refusal were not seen here.
- **Images:** the restart changes nothing about them; the parity of the attempt chooses ([PERF15](PERF15.md)).
- **Cost:** the job is one short run on the free `ubuntu-latest`, with the limit of 5 minutes as before, and waits for
  nothing. It now also starts after a failed later attempt, to say why it does nothing.

## Does GitHub start the workflow for an attempt that the token made?

The documentation says no in general: "events triggered by the `GITHUB_TOKEN` will not create a new workflow run"
([GITHUB_TOKEN](https://docs.github.com/en/actions/concepts/security/github_token)). About `workflow_run` it says only
that `requested` "does not occur when a workflow is re-run"
([events](https://docs.github.com/en/actions/reference/workflows-and-actions/events-that-trigger-workflows)).

The runs say yes for the end of a second attempt. From 2026-12-21 to 2026-12-26, 24 runs have a second attempt as their
last one that `github-actions[bot]` started. For each of the 24, a run of `ci-capacity-rerun.yml` was made 1 to 4
seconds after that attempt ended (skipped, since the old condition wanted attempt 1). For example run 51843273848 ended
attempt 2 at 21:14:07Z, and run 51848923077 was made at 21:14:08Z.

**A third attempt, seen after the merge:** yes, see "A chain that nobody else touched" below. **Not shown:** a fourth
attempt when the token made every restart before it. The events page also says that `workflow_run` cannot "chain together
more than three levels of workflows"; whether restarts count as levels it does not say. If GitHub stops there, no run is
harmed: it stays as it is, for a person, as before.

## The proof

`tests/check-capacity-rerun.sh` runs one and two lost jobs, a failed job, a mix, a job that ran and carries the marker, a
missing annotation and an unreadable listing at attempts 1, 2 and 10; attempts 11 and 40; a restart by somebody else before
and at the call; a refused call; a run whose job failed on a runner in attempt 1 and found none in attempt 2; and, at
attempt 2, a failed read of the run, the annotations, the newer runs and the second look, each of which starts nothing.
Twelve new mutants: the first attempt only, no limit, a limit one lower or one higher, no second look, no look after a
refusal, no attempt in the line, the jobs of all attempts instead of the latest, and the failure of each of those four
reads ignored.

The script was also run, reading only, on all 293 attempts of the 67 runs above, with the listing of newer runs and
the restart itself replaced:

| Decision | Attempts |
|---|---|
| restart | 166 |
| limit reached | 10 |
| skip: a job got a runner | 27 |
| skip: no runner annotation (30 cancelled by a person, 3 by a newer run) | 33 |
| skip: nothing failed | 57 |

## The first ten pull requests

Card: TASK383 (#1660), counted on 2026-12-27. PERF17 (#1667) was merged at 2026-12-26T08:27:36Z. The ten are the first
merged into `main` after that, by `merged_at` of the API: #1669, #1670, #1671, #1675, #1677, #1682, #1683, #1684, #1691
and #1692. Their branches had 14 runs of `macos.yml`, with 17 restarts: **12 by the workflow** (`github-actions[bot]`)
and **5 by a person or an agent** (both use one account, so GitHub cannot tell which). "Seconds" is from the end of the
attempt before to the start of this one, from the `attempt` lines of the command below.

| Pull request | Run | Attempt | Started by | Why the attempt before ended | Seconds |
|---|---|---|---|---|---|
| #1669 | 51920661869 | 2 | a person or an agent | no runner (`ios`) | 3 |
| #1669 | 51920661869 | 3 | the workflow | no runner (`ios`) | 21 |
| #1669 | 51920661869 | 4 | a person or an agent | no runner (`ios`) | 7 |
| #1670 | 51924208013 | 2 | the workflow | no runner (build, `ios`, `fast`) | 17 |
| #1670 | 51924208013 | 3 | a person or an agent | no runner (`ios`) | 3 |
| #1671 | 51935688378 | 2 | a person or an agent | a red check (`harness`); also no runner (build, `fast`) | 62 |
| #1671 | 51935688378 | 3 | the workflow | no runner (`fast`) | 22 |
| #1671 | 51935688378 | 4 | the workflow | no runner (`fast`) | 17 |
| #1677 | 51959935931 | 2 | the workflow | no runner (build, `ios`, `harness`) | 16 |
| #1677 | 51959935931 | 3 | the workflow | no runner (build, `ios`) | 19 |
| #1682 | 51987222554 | 2 | the workflow | no runner (build, `ios`) | 17 |
| #1682 | 51987222554 | 3 | the workflow | no runner (build, `ios`) | 23 |
| #1683 | 52000563135 | 2 | the workflow | no runner (build, `fast2`) | 16 |
| #1683 | 52000563135 | 3 | the workflow | no runner (`fast2`) | 17 |
| #1691 | 52032367798 | 2 | a person or an agent | a red check (`fast`); also no runner (`fast2`) | 291 |
| #1691 | 52032367798 | 3 | the workflow | no runner (`fast`, `fast2`) | 20 |
| #1692 | 52049967097 | 2 | the workflow | no runner (build, `harness`, `fast2`) | 16 |

The last attempt of each of these eight runs passed. The other six runs had one attempt:

- #1675 (51947586427) and #1684 (52014763624) passed;
- #1671: 51927761786, 51929767700 and 51934554122 were cancelled: their waiting jobs ended within a second of the
  start of the next run of the branch. The build of the first two was red already;
- #1677: 51952862056 had two red jobs, and a new head followed.

Of the five restarts by a person or an agent, two followed a red check, where the workflow does nothing by its rule. The
other three came 3, 7 and 3 seconds after the attempt ended, before the workflow had looked: it then found the newer
attempt and did nothing (its runs 51924907301, 51928622173 and 51932328313). No attempt that found no runner, and had no
red job, was left without a restart.

The command. It writes one `attempt` line for each attempt (pull request, run, attempt, who, start, end, result) and one
`job` line for each macOS job that the attempt itself made (`lost`: no runner took it, by the runner's annotation; `mac`:
it got a runner; `none`: neither), with the seconds that it waited. A job that passed before is listed again in a later
attempt, with a start before its creation, and is left out.

```
#!/bin/bash
R=OWNER/REPO
gh api --paginate "repos/$R/pulls?state=closed&base=main&per_page=100" \
  --jq '.[] | select(.merged_at > "2026-12-26T08:27:36Z") | [.merged_at, .number, .head.ref] | @tsv' |
  sort | head -10 | while read -r at pr branch; do
  gh api --paginate "repos/$R/actions/workflows/macos.yml/runs?event=pull_request&branch=$branch&per_page=100" \
    --jq '.workflow_runs[] | [.id, .run_attempt] | @tsv' < /dev/null | sort | while read -r run n; do
    for a in $(seq 1 "$n"); do
      try=repos/$R/actions/runs/$run/attempts/$a
      who=$(gh api "$try" --jq '[.triggering_actor.login, .run_started_at, .updated_at, .conclusion] | @tsv' < /dev/null)
      printf 'attempt\t%s\t%s\t%s\t%s\n' "$pr" "$run" "$a" "$who"
      gh api --paginate "$try/jobs?per_page=100" --jq '.jobs[]
          | select((.name | test("macos")) and .conclusion != "skipped" and .started_at >= .created_at)
          | [.id, (if (.runner_name // "") == "" then "none" else "mac" end), .conclusion,
             ((if (.runner_name // "") == "" then .completed_at else .started_at end | fromdate) - (.created_at | fromdate)),
             .name] | @tsv' < /dev/null | while read -r job mac end wait name; do
        [ "$mac" = none ] && gh api "repos/$R/check-runs/$job/annotations" --jq '.[].message' < /dev/null |
          grep -q 'was not acquired by Runner' && mac=lost
        printf 'job\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' "$pr" "$run" "$a" "$mac" "$end" "$wait" "$name"
      done
    done
  done
done
```

With its output in `ten.txt`, this counts the restarts by who started them, then for each kind of job the number and the
shortest, median, longest and summed wait in seconds:

```
awk -F'\t' '$1 == "attempt" && $4 > 1 { print $5 }' ten.txt | sort | uniq -c
for k in lost mac none; do
  awk -F'\t' -v k=$k '$1 == "job" && $5 == k { print $7 }' ten.txt | sort -n |
    awk -v k=$k '{ w[NR] = $1; s += $1 } END { print k, NR, w[1], w[int((NR + 1) / 2)], w[NR], s }'
done
```

```
   5 (the one account of persons and agents)
  12 github-actions[bot]
lost 29 901 902 1452 27367
mac 61 2 303 905 18143
none 9 0 795 1099 6256
```

What the workflow decided is one line in the log of each of its runs:
`gh run view ID --log | grep 'capacity-rerun: run'`.

## A chain that nobody else touched

**The third attempt is started by the workflow.** In three of the ten, attempts 2 and 3 were both started by
`github-actions[bot]` and nobody else restarted the run: 51959935931 (#1677), 51987222554 (#1682) and 52000563135 (#1683).
The workflow's runs 51972793819, 51994644483 and 52007384653 each say "attempt 2: rerun: ... restart 2 of 10".

**A fourth or later attempt in such a chain: not seen, because none was needed.** All three passed in attempt 3, so it
is not known whether GitHub would let the workflow start the fourth. Two facts speak for it, and neither proves it:

- GitHub still made a run of the workflow after the end of each of these third attempts: 51975458283, 51997267826 and
  52011606232, 1 to 2 seconds later (matched by time). They were skipped, since the attempt had passed.
- Run 51935688378 (#1671) had its attempts 3 and 4 from the workflow, but a person or an agent had started attempt 2.

Further evidence, outside the ten: two more untouched chains reached attempt 3 and passed there, the nightly run
51969721743 on `main` and run 52055131388 of #1693, the eleventh pull request. The open #1695 (run 52065934955) was at
attempt 2, started by the workflow and still waiting for a Mac, on 2026-12-27 at 06:58Z. GitHub stopped no chain in any
run of `macos.yml` made between the merge and that time.

## What follows

The workflow does its work: it started all 12 restarts that were left to it, 16 to 23 seconds after the attempt ended,
and up to the third attempt nobody has to watch a run for a missing Mac. The waiting is GitHub's: a job that no Mac took was given up after 15
minutes in the median and 24 at most (29 jobs), and a job that got one had waited 5 minutes in the median and 15 at most
(61 jobs).
