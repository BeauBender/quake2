# PERF15: a re-run of a macOS job asks for a second image

Card: PERF15 (#1551). Every macOS job of `.github/workflows/macos.yml` asked for `macos-latest`. A job that
no machine took is cancelled, and its re-run asked for the same image that had none.

## The rule

On a push and on a pull request an odd attempt of a run (1, 3, 5) asks for `macos-latest`, an even one (2, 4, 6) for
`macos-15`. So each automatic re-run of PERF9, and each re-run a person starts, asks the other image: a second pool
of machines on every other attempt, not a free one ("What was measured"). The nightly run asks for `macos-latest` at
every attempt ("The nightly run keeps one image"). The three jobs
(`build_macos_aarch64`, the matrix `invariants_macos`, `invariants_macos_harness`) have the same `runs-on:` line, which
in the matrix comes after one more choice, a Linux runner for two groups of a change of texts ([PERF16](PERF16.md)):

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

A fourth macOS job, the C analysis of `codeql` ([TASK356](TASK356.md)), is no part of the suite: it runs on the
nightly schedule alone and asks for `macos-latest` on every attempt.

A run still cannot repeat without end: PERF9 stops after 10 restarts ([PERF17](PERF17.md)).

A re-run of a job that failed for a reason of its own also changes the image, but for a nightly run. So a pass on
attempt 2 does not show that the failure of attempt 1 was chance: it can be the image or its Xcode. Attempt 3 asks the
first image again.

## The nightly run keeps one image

A release tag rests on a nightly run that passed ([TASK356](TASK356.md)), whichever attempt passed, and an even attempt
on `macos-15` proves less (below). PERF9 re-runs a nightly run too, as it did with runs 50874559558 and 51113225429. So
the line begins with `github.event_name != 'schedule'`; a re-run keeps the event of its run.

This costs nights: the re-run of a nightly run that got no runner asks for the image that had none, so the night can
stay without a result. The last verified commit, the newest one a release can be made from, is then an older one.

## The Xcode on macos-15

The image's default is Xcode 16.4. With it the build stops at `VTSuperResolutionScalerConfiguration` in
`src/client/cl_upscale_vt.m`, a class of the macOS 26 SDK (run 51105158628). The step `Xcode`, right after the
checkout of each of the three jobs, runs `.github/scripts/macos-xcode.sh`. On macOS 15 it sets `DEVELOPER_DIR` to
Xcode 26.3 for the later steps, or fails with one line that names the missing Xcode and those the image has (run
51156325746 shows both). On any other image it chooses nothing. On both it prints the image, the Xcode and the SDK, and
fails when it cannot read the Xcode or the SDK.

To move it forward when the image drops 26.3:

1. Take a path from the Xcode table of the
   [image's list](https://github.com/actions/runner-images/blob/main/images/macos/macos-15-arm64-Readme.md), or from
   the failed step's own line.
2. Write it in the line `XCODE=` of `.github/scripts/macos-xcode.sh`. `tests/check-ci-map.sh` accepts an Xcode 26 there.
3. Re-run a run of the pull request once, so that its macOS jobs pass on attempt 2.

GitHub ends the image itself: deprecation from 2 August 2027, no support after 29 November 2027
([notice](https://github.com/actions/runner-images/issues/15456)). The notice also names windows from 1 November 2027
in which jobs on the image fail, so the label moves before that date. The next second image is then a new label in the
three `runs-on:` lines and in `RUNS` of `tests/check-ci-map.sh` and `tests/check-ci-parity.sh`, and a new `15.*)` in the script.

## The sed on macos-15

When the text of an `a\`, `i\` or `c\` ends the script with no newline, as `$(...)` leaves it, the `sed` of macOS 15
joins it to the next line; later ones do not. So the eleven mutants that `check-card-acceptance.sh` made with `addline`
were broken YAML in run 51124942905, attempt 2, and the check failed on five, refused for another reason than their own.
`addline` now ends the script with a comment: with a stand-in for that `sed` the old check gives the log's five errors
and the new one none. In `tests/`, `scripts/` and `.github/` only `check-include-edges.sh` (five `1i\`) and the
self-test of `scripts/pins.sh` (one `a\`) have more such texts; the checks that run them passed on `macos-15`.

## An even attempt proves less

This is about pushes and pull requests: no attempt of a nightly run asks for `macos-15`. A check can leave a part out
because of macOS 15 or its Xcode and still end ok, so a real defect can be red on attempt 1 and green on attempt 2:

- **macOS 15:** `tests/check-upscale-vt.sh` (group `fast`) runs the fake cases of `tests/metal/upscale_vt_test.m`, and
  their mutants, on macOS 26 or later only. On macOS 15 it prints "the fake cases skipped: the backend needs macOS 26".
  The full gate that every merge needs, on a Mac with macOS 26 or later, always covers them, and a nightly run that
  passed does too, whichever attempt passed. **The rule: a pull request that changes a file listed in
  [`.claude/rules/upscale-vt.md`](../../.claude/rules/upscale-vt.md) needs a pass of
  `invariants_macos (fast)` on an odd attempt.** After a pass on an even one, re-run that job alone,
  twice when the new attempt is even too. The job's label or the `image:` line of its step `Xcode` shows on which image
  a pass ran, not the attempt number: a re-run carries passed jobs over with the new number and their old label.
- **No Metal compiler:** three checks then leave a build out. The image has the compiler for Xcode 26.3:
  `fast` (run 51124942905, attempt 2) and `fast2` (run 51153277858) printed the texts of the last column. After a move to
  another Xcode, look for them in the log again:

  | Check | Group | Left out | Built |
  | --- | --- | --- | --- |
  | `check-ref-metal.sh` | `fast` | `build skipped: no Metal compiler` | `ref_metal built` |
  | `check-metal-shim.sh` | `fast` | `build skipped: no Metal compiler` | `shim built` |
  | `check-macos-app.sh` | `fast2` | `(b) skipped: no Metal compiler` | `shader library: yes` |

- **An SDK before 27.0:** `check-tvos.sh` and `check-visionos.sh` (`fast2`) print "does not declare
  kCGImageSourceAllowableTypes" and hold the type check alone; `check-image-decoder.sh` (`fast`) tests that one alone too,
  with no such line. This is no difference between the images: `macos-latest` has Xcode 26.6 with the 26.5 SDKs, and
  its `fast2` prints those lines too.

The logs of the five jobs on `macos-15`, compared with their passes on `macos-latest` in run 51091851929, show no other
part left out.

## What was measured

How long a macOS job of `macos.yml` waited for a machine, by the time it was queued (UTC; `created_at` and `started_at` of
the API, each attempt of a job counted by itself):

| Queued | Jobs | Within 1 minute | 1 to 5 minutes | Later | Never |
| --- | --- | --- | --- | --- | --- |
| 2026-12-21, the whole day | 123 | 68 | 10 | 39 | 6 |
| 2026-12-22, 00:00 to 06:00 | 77 | 19 | 4 | 38 | 16 |
| 2026-12-22, 06:00 to 12:00 | 70 | 14 | 6 | 25 | 25 |
| 2026-12-22, 12:00 to 18:00 | 69 | 4 | 3 | 9 | 53 |

Five jobs that a newer push cancelled while they waited are left out. GitHub's status page had no incident about runners,
but each of 37 jobs looked at, of both days and one of them on `macos-15`, has GitHub's own note: "Due to capacity
constraints, jobs targeting macOS arm64 runners may experience longer queue times." #1543 was held up with nothing wrong
in it: in its run 51091851929 the job `fast2` was cancelled without a machine 12 times in a row, attempts 1 to 12, from
15:10 to 20:10 UTC on 2026-12-22. Attempt 13 got one at 20:11 and passed.

Jobs that asked for `macos-15` on three throwaway branches that day, all of them (UTC; a job with
no start had no machine and no step):

| Run | Job | Xcode | Queued | Started | Ended |
| --- | --- | --- | --- | --- | --- |
| 51105158628 | build | 16.4 | 16:08:32 | 16:13:39 | 16:14:14 failed: the class above |
| 51108419022 | `harness` | 26.3 | 16:22:36 | 16:27:40 | 17:00:09 [passed](https://github.com/BeauBender/quake2/actions/runs/51108419022/job/157821946453), every check and every mutant |
| 51108419022 | `fast2` | 26.3 | 16:22:36 | none | 16:45:22 cancelled |
| 51124942905 | build, static modules, unit tests, coverage | 26.3 | 17:36:15 | 17:37:30 | 17:38:59 [passed](https://github.com/BeauBender/quake2/actions/runs/51124942905/job/157880112083) |
| 51124942905 | `fast` | 26.3 | 17:38:59 | none | 18:02:39 cancelled |
| 51124942905 | `ios` | 26.3 | 17:38:59 | none | 18:07:05 cancelled |
| 51124942905 | `fast2` | 26.3 | 17:38:59 | none | 18:18:02 cancelled |
| 51124942905, attempt 2 | `ios` | 26.3 | 18:44:58 | 18:57:53 | 19:11:09 [passed](https://github.com/BeauBender/quake2/actions/runs/51124942905/job/157932305245), with its mutants |
| 51124942905, attempt 2 | `fast` | 26.3 | 18:44:58 | 19:07:55 | 19:32:04 [failed](https://github.com/BeauBender/quake2/actions/runs/51124942905/job/157932305812): one check of 76, "The sed on macos-15" |
| 51124942905, attempt 2 | `fast2` | 26.3 | 18:44:58 | none | 19:34:15 cancelled by hand |
| 51153277858 | `fast2` | 26.3 | 19:47:36 | 20:19:28 | 20:33:51 [passed](https://github.com/BeauBender/quake2/actions/runs/51153277858/job/157979138776) |
| 51153277858 | `fast` | 26.3 | 19:47:36 | none | 20:28:01 cancelled |
| 51156325746 | the script of the step `Xcode`, then `make -j3` | 16.4, then 26.3 | 20:02:06 | 20:22:16 | 20:23:00 [passed](https://github.com/BeauBender/quake2/actions/runs/51156325746/job/157989727903) |
| 51153277858, attempt 2 | `fast` | 26.3 | 20:34:50 | none | 21:04:23 cancelled |
| 51153277858, attempt 3 | `fast` | 26.3 | 21:05:07 | none | 21:26:24 cancelled |
| 51153277858, attempt 4 | `fast` | 26.3 | 21:26:53 | 21:33:21 | 21:57:26 [passed](https://github.com/BeauBender/quake2/actions/runs/51153277858/job/158051497698), all 76 checks |

So `macos-15` was short of machines too: of the sixteen jobs, eight got none. Five of the other
eight got one in hours when the `fast2` of #1543 got none on `macos-latest`. These are too few jobs for a rate, and they
do not show that one image is less busy than the other.

## What is open or not shown

- That a re-run finds a machine. Both images can be short at once, as they were on 2026-12-22, and an idle image today
  says nothing about tomorrow.
- An even attempt of `macos.yml` itself, before this card landed: the probes were a workflow of their own. The
  last two commits, b48a92d39 and bcca58a51, had the final `macos-xcode.sh` and a `macos.yml` that differs from the
  one this card landed in the comment above `jobs:` alone; build, `harness` and `ios` passed on commits before the
  step existed. After the step itself only `make -j3` has run: the checks had `DEVELOPER_DIR` set for the whole run.
  On 2026-12-23 each job passed on `macos-15` in an even attempt of `macos.yml`: `harness` and `fast` (run 51213803115,
  attempts 2 and 4), `ios` and `fast2` (51274019448, attempt 2), and the build with its packaging steps (51248753189,
  attempt 2).

## Tests

`tests/check-ci-map.sh` holds the `runs-on:` line and the place of the step `Xcode` in the three jobs, and the
`runs-on:` line and the matrix of `codeql`. It runs the script on stub tools: the named Xcode there and missing on
macOS 15, another macOS, and an `xcrun` that fails. Its mutants: the second image switched off and the step missing,
each in each job; the images swapped; a third image; a larger runner; the second image for the nightly run; for
`codeql` a larger runner in its matrix and in its `runs-on:`, a self-hosted one there, an axis beside `include:` and the
two languages swapped; the step after the build; the step with an `if:`; and five of the script.
`tests/check-ci-parity.sh` holds the `runs-on:` line of the two jobs that run the checks, with a mutant for each and
one for the nightly run.
