# PERF13: the `fast` group of the invariants as two jobs

Card: PERF13 (#1243). A pull request waited about 25 minutes for one CI job,
`invariants_macos (fast)`. Its 68 checks now run in two jobs, `fast` (61) and `fast2` (7).

## The division

`tests/ci-map.txt` has a second group name, `fast2`, beside `fast`. The four longest checks of the
old group went to it, with the app bundle, tvOS and visionOS builds to even the sums. Everything
else stays in `fast`, and so does a check that the map does not name. The job name
`invariants_macos (fast)` is kept for that half.

Seconds of each check that took 50 s or more, from the lines `gate: check-X.sh: ok, N s` of three
pull request runs on the hosted runner (#1241: 49068226944, #1240: 49064533304, #1239: 49060629747):

| Check | #1241 | #1240 | #1239 | Median | Group |
| --- | --- | --- | --- | --- | --- |
| `check-ci-map` | 418 | 418 | 436 | 418 | `fast2` |
| `check-scenario-parsers` | 344 | 345 | 355 | 345 | `fast2` |
| `check-pins` | 300 | 317 | 316 | 316 | `fast` |
| `check-bench-quake2` | 282 | 273 | 302 | 282 | `fast2` |
| `check-image-decoder-selftest` | 215 | 222 | 229 | 222 | `fast2` |
| `check-ref-metal` | 164 | 186 | 884 | 186 | `fast` |
| `check-macos-app` | 113 | 127 | 211 | 127 | `fast2` |
| `check-ci-parity` | 106 | 105 | 109 | 106 | `fast` |
| `check-iqplan` | 100 | 88 | 178 | 100 | `fast` |
| `check-pre-push-hook` | 68 | 99 | 132 | 99 | `fast` |
| `check-pre-commit-hook` | 48 | 72 | 96 | 72 | `fast` |
| `check-tvos` | 64 | 67 | 62 | 64 | `fast2` |
| `check-gate-quick` | 62 | 62 | 57 | 62 | `fast` |
| `check-visionos` | 50 | 57 | 50 | 50 | `fast2` |
| the 54 others | 521 | 525 | 691 | 543 | `fast` |

The medians add up to 1,484 s in `fast` and 1,508 s in `fast2`.

No build is shared between two of these checks, so none had to stay beside another: each writes below its own
`mktemp` directory (the comment at `gate_serial` in `scripts/test.sh`). The process supervisor, which
`scripts/gate-checks.sh` builds once for a job, is built in one more job.

## The ends

The scheduler's order (the long checks first, then the list's order, two at a time) was simulated.
On the three runs and on 49053610267 (#1235, every mutant on) the simulation of the old job ends
within 2 s of the total the job printed.

| Times used | Before | `fast` | `fast2` |
| --- | --- | --- | --- |
| the medians | 1,529 s | 745 s | 754 s |
| #1241 | 1,462 s | 689 s | 747 s |
| #1240 | 1,516 s | 730 s | 764 s |
| #1239, a renderer change (`check-ref-metal` with its mutants) | 2,081 s | 1,233 s | 868 s |
| #1235, every mutant | 1,971 s | 1,176 s | 799 s |

On a renderer change, and when every mutant runs, the two are not even: `check-ref-metal` takes 700 s more.
`scripts/ci-checks.sh` starts four more checks first (`check-ci-map`, `check-scenario-parsers`,
`check-bench-quake2`, `check-image-decoder-selftest`); without that `fast2` would end at 849 s.

To keep the halves even, read the last line of each job (`gate: checks: all N passed in T s`) and
move a check of about the difference in seconds. A move edits a line of the map, so that pull
request runs the harness group whole (`docs/runbook/PERF5.md`); an added `fast` or `fast2` line does not.

## The runners

The account has five macOS runners at a time, for all its runs together. On #1241 the harness job
waited two minutes with three macOS jobs of its own pull request running: the push run of the
merge before it held the other two.

- **A pull request alone, no C change.** Build, `fast`, `fast2`, `ios` and, when selected, harness:
  five, none waits.
- **A pull request alone, with a C change.** CodeQL's C analysis is the sixth. It can overlap only
  while the build runs, about two minutes. The last of the six to be ready, as a rule the harness job, waits for the
  build to end.
- **Beside a push run of `main`.** The push run takes one more runner too. In a model of five
  runners, first come first served, with these times, a pull request without a C change and with a
  short harness selection (215 s) ends at 919 s in place of 1,549 s when it starts ten minutes after the push, and at 1,459 s
  in place of 1,609 s one minute after it. Where both change C files and start a minute apart, it ends later
  than before: 2,016 s for 1,729 s. In each case
  of the model beside a push run the harness job starts later than before, so a pull request whose harness
  job is the longest (1,380 s) ends later too: 1,976 s for 1,549 s ten minutes after the push.

These are a model's numbers. The pull request of this card shows the real ones.

## The same checks

`scripts/ci-checks.sh --select` and `--mutants` ran in a clone of `main` and in one of this change,
on the merge commit of a one-line change under `src/game/`, for each group of each workflow:

| Event | Before | After |
| --- | --- | --- |
| `pull_request` | 70 checks (68, `ios` 1, harness 1), 5 mutant switches off | the same names and switches (61, 7, 1, 1) |
| `push` | 75 checks (68, 1, 6), no switch | the same names (61, 7, 1, 6), no switch |
| `schedule` | 75 checks, no switch | the same names, no switch |

No check is in two groups in either. The 75 are the names of `tests/ci-checks.txt`.
`scripts/test.sh`, run there with a scheduler that writes down what it is given, gave it the same 72
checks and the same switches. It reads the map for the harness group and the mutants only.

## The guard

`tests/check-ci-map.sh` holds the matrix `[fast, fast2, ios]`, the required context of each group,
and the choice of each half. New mutants: a `fast2` check in no group, a check in both halves, a
check in a group `fast3`, a check the map does not name dropped, `fast2` running the checks of
`fast`, an added `fast2` line refused, a group without a job, a job without a group, and the new
context not in `.github/rulesets/main-protect.json`.

## The ruleset

The live ruleset of `main` has no required status check (`gh api
repos/BeauBender/quake2/rules/branches/main` lists `deletion` and `non_fast_forward`), so the new
job name blocks no pull request. The committed file requires `invariants_macos (fast2)` beside the
other names. When the owner applies it (the command is in `docs/runbook/FIX115.md`), a pull request
last run before this change has no such check and needs a new run.
