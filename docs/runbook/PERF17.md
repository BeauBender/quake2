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

**Not shown:** the end of a third or later attempt when the token made every restart, because the old workflow never
made one. The events page also says that `workflow_run` cannot "chain together more than three levels of workflows"; whether
restarts count as levels it does not say. If GitHub stops there, no run is harmed: it stays as it is, for a person, as
before. The first real case shows it: a run of `macos.yml` whose attempts 2, 3, 4 and 5 were all started by
`github-actions[bot]`.

```
gh api repos/OWNER/REPO/actions/runs/RUN/attempts/N --jq '[.run_attempt, .triggering_actor.login, .conclusion] | @tsv'
```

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

Open until ten pull requests ran after the merge: a list of each restart and who started it, made with the command above.
