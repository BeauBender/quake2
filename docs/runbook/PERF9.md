# PERF9: a macOS CI job that no hosted runner took is re-run once

Card: PERF9 (#1157). In a sample of 100 CI runs, `testbuild_macos` failed five
times on its first attempt and passed on the second. The failures read were
capacity failures: "The job was not acquired by Runner of type hosted even
after multiple attempts", after about an hour of queueing, with no step
started. Each one was re-run by hand.

## What it does

`.github/workflows/ci-capacity-rerun.yml` runs when a run of `Testbuild for
MacOS` (`.github/workflows/macos.yml`) completes, if that run was attempt 1
and failed or was cancelled. It calls `.github/scripts/capacity-rerun.sh` with
the run id, which reads the latest attempt's jobs and the annotations of each
failed or cancelled job through `gh api`, and decides:

- `rerun` when there is at least one job whose conclusion is not `success`,
  `skipped` or `neutral` (`failure`, `cancelled`, `timed_out`: every job that
  `gh run rerun --failed` re-runs; a job not yet completed counts as doubt)
  and every one of them was not acquired by a runner: it has no steps, its `runner_id` is 0
  and its `runner_name` is empty, and it carries an annotation at path
  `.github`, of level `failure`, whose message contains "was not acquired by
  Runner". Code a job runs can write that text into an annotation itself
  (`::error::`), but only a job that got a runner runs code, and such a job
  has a runner and steps. Before re-running, the script reads the run again:
  it must still be at attempt 1, and the listing of runs of the same workflow for
  the same branch and event must contain the run itself and no newer run (a re-run re-enters the concurrency
  group of `macos.yml`, which would cancel that newer run). It then calls
  `gh run rerun <id> --failed` once, so only the failed jobs run again. On a push
  or a pull request they ask for the other image, `macos-15`, as every even attempt
  does; a nightly run asks for `macos-latest` again (`docs/runbook/PERF15.md`).
- `skip` otherwise: a job that got a runner or has steps, a job without the
  annotation (or with it at another path or level), a mix, no failed job, a
  later attempt, a newer run ("superseded"), a listing that lacks the run itself (empty or partial), a branch name outside
  `[A-Za-z0-9._/-]` (the branch goes into the API URL, its `/` encoded), or
  any failure to read the API. It never re-runs on doubt.

A run id that is not digits only is refused. The workflow runs on attempt 1
only, so a run is re-run at most once by it: when the second attempt fails
too, that failure stays for a person to read.

## Permissions and trust

- Trigger: `workflow_run`, which always runs this file as it is on the default
  branch, never a pull request's copy. There is no `pull_request_target`.
- Code: the step checks out the default branch, with no credentials kept, to
  run the script. No code of the pull request is checked out or run. Only the
  run id comes from the event, passed through `env:`, and the script refuses
  it unless it is all digits.
- Token: `permissions: {}` at the top. The job has `actions: write`, to read the
  run's jobs and to re-run them, `checks: read`, to read a job's annotations,
  which live on its check run (the check run's id is the job's id), and
  `contents: read`, for the checkout. Nothing else.
- Runner: `ubuntu-latest`, the free one; the job has a 5-minute limit.

## Reading the log

The step prints one line, and adds the same line to the run's step summary:

```
capacity-rerun: run 48612686288: rerun: 1 job(s) not acquired by a hosted runner, no steps
capacity-rerun: run 48612686288: skip: job 42 got a runner or has steps
capacity-rerun: run 48612686288: skip: superseded by run 48612686300
capacity-rerun: run 48612686288: skip: the jobs could not be read
```

The id is the run of `Testbuild for MacOS` that was judged, and the job numbers
are its job ids. A `rerun` line means attempt 2 of that run was started; look
for it under the same run. A `skip` line names the first job that settled the
decision. When `gh run rerun` itself fails, the line is `skip: gh run rerun
failed` and the step fails, so the failure shows in the Actions list.

## Test

`tests/check-capacity-rerun.sh` (the fast group) runs the script against a stub
`gh` that serves the fixtures in `tests/fixtures/capacity-rerun/` through the
script's own `--jq` filters and records every call. It covers one and two
capacity jobs (one re-run call each), a failed step, a mix, a job that ran on
a runner and carries the marker, a failed job with no steps but a runner, a job with no conclusion, a `timed_out` job beside a capacity job, a marker at another path or level, a job
without the annotation, no failed job, a run at attempt 2, a newer run, an empty runs listing, a
refused branch name, an API read failure and run ids that are not digits.
Its mutants remove the runner clause or the conclusion clause of the job test, the runner and step test, the annotation test, both
(re-run any failure) the own-id test of the listing and the job filter narrowed to failure and cancelled; each must fail a case.
