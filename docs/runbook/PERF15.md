# PERF15: a re-run of a macOS job asks for a second image

Card: PERF15 (#1551). Every macOS job of `.github/workflows/macos.yml` asked for `macos-latest`. A job that
no machine took is cancelled, and its re-run asked for the same image that had none.

## The rule

An odd attempt of a run (1, 3, 5) asks for `macos-latest`, an even one (2, 4, 6) for `macos-15`. So the one
automatic re-run of PERF9, and each re-run a person starts, asks the other image. The three jobs
(`build_macos_aarch64`, the matrix `invariants_macos`, `invariants_macos_harness`) have the same `runs-on:` line:

- `runs-on:` may read the `github` context, and `github.run_attempt` is a string that "begins at 1 for the
  workflow run's first attempt, and increments with each re-run"
  ([contexts](https://docs.github.com/en/actions/reference/workflows-and-actions/contexts)).
- The operators have no modulo, so the line asks whether the last digit is 2, 4, 6, 8 or 0 with `endsWith`,
  which "casts values to a string"
  ([expressions](https://docs.github.com/en/actions/reference/workflows-and-actions/expressions)). A list of
  whole numbers would end somewhere: run 51048857573 needed 9 attempts, and GitHub allows 50 re-runs
  ([re-runs](https://docs.github.com/en/actions/how-tos/manage-workflow-runs/re-run-workflows-and-jobs)).
- Both labels are standard runners (3 CPUs, arm64), free on a public repository
  ([runners](https://docs.github.com/en/actions/reference/runners/github-hosted-runners)). The larger ones
  (`-large`, `-xlarge`) "are not free for public repositories"
  ([prices](https://docs.github.com/en/billing/reference/actions-runner-pricing)).

A run still cannot repeat without end: PERF9 acts on a first attempt only.

A re-run of a job that failed for a reason of its own also changes the image. So a pass on attempt 2 does not
show that the failure of attempt 1 was chance: it can be the image or its Xcode. Attempt 3 asks the first image again.

## The Xcode on macos-15

The image's default is Xcode 16.4. With it the build stops at `VTSuperResolutionScalerConfiguration` in
`src/client/cl_upscale_vt.m`, a class of the macOS 26 SDK (run 51105158628). The step `Xcode`, right after the
checkout of each macOS job, runs `.github/scripts/macos-xcode.sh`. On macOS 15 it sets `DEVELOPER_DIR` to
Xcode 26.3 for the later steps, or fails with one line that names the missing Xcode and those the image has. On
any other image it chooses nothing. On both it prints the image, the Xcode and the SDK.

To move it forward when the image drops 26.3:

1. Take a path from the Xcode table of the
   [image's list](https://github.com/actions/runner-images/blob/main/images/macos/macos-15-arm64-Readme.md), or from
   the failed step's own line.
2. Write it in the line `XCODE=` of `.github/scripts/macos-xcode.sh`. `tests/check-ci-map.sh` accepts an Xcode 26 there.
3. Re-run a run of the pull request once, so that its macOS jobs pass on attempt 2.

GitHub ends the image itself: deprecation from 2 August 2027, no support after 29 November 2027
([notice](https://github.com/actions/runner-images/issues/15456)). The next second image is then a new label in the
three `runs-on:` lines and in `RUNS` of `tests/check-ci-map.sh` and `tests/check-ci-parity.sh`, and a new `15.*)` in the script.

## What was measured

macOS jobs of the last 45 runs that got no machine, by the hour they started (GitHub's own times):

| 2026-12-22 | 04Z | 09Z | 12Z | 15Z |
| --- | --- | --- | --- | --- |
| no machine | 5 of 18 | 8 of 14 | 6 of 12 | 13 of 14 |

On 2026-12-21 nearly every job got one within seconds. #1543 was in its sixth attempt after two hours, with nothing
wrong in it. GitHub's status page reported no incident.

Jobs that asked for `macos-15`, on a throwaway branch in the same hours:

| Run | Job | Wait | Result |
| --- | --- | --- | --- |
| 51105158628 | build, Xcode 16.4 | 5 minutes | failed: the class above |
| 51108419022 | `harness`, Xcode 26.3 | 5 minutes | passed whole, every check and every mutant, 32 minutes |
| 51108419022 | `fast2`, Xcode 26.3 | none in 23 minutes | cancelled |
| 51124942905 | build, static modules, unit tests, coverage, Xcode 26.3 | 1 minute | passed, 89 seconds |

PROBE_RESULT: `fast`, `fast2` and `ios` of run 51124942905.

## What is not shown

- That one image is quicker. A few jobs show only that `macos-15` had machines at a time when `macos-latest` had
  none. An idle image today says nothing about tomorrow, and both can be full at once.
- A re-run of `macos.yml` itself on `macos-15`: the probes were a workflow of their own, with `DEVELOPER_DIR` set for
  the whole run. The first attempt 2 shows it, in the lines of its step `Xcode`.

## Tests

`tests/check-ci-map.sh` holds the `runs-on:` line and the place of the step `Xcode` in every macOS job, and runs the
script on stub tools: the named Xcode there and missing on macOS 15, and another macOS. Its mutants: the second image
switched off and the step missing, each in each job; the images swapped; a third image; a larger runner; the step after
the build; the step with an `if:`; and four of the script. `tests/check-ci-parity.sh` holds the `runs-on:` line of the
two jobs that run the checks, with a mutant for each.
