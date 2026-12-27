# PERF18: `fast` and `fast2` divided again

Card: PERF18 (#1705). [PERF13](PERF13.md) made the two jobs even; since then `fast` had grown to 42 minutes on
average, beside 23 for `fast2`. `check-pins` and `check-unit-sanitizers` went to `fast2`. By calculation the longer job
now ends after 33 minutes. No check changed, and none runs more or less often.

## The times before

From the lines `gate: check-X.sh: ok, N s` of the newest ten (51959935931 to 52089900055) of the 20 pull request runs of
2026-12-26 and 27 that passed both whole jobs. In these ten the mutants of `check-ref-metal` and `check-ci-map` ran.

| Check | Mean, s | Least to most | Group before | Group now |
| --- | --- | --- | --- | --- |
| `check-ci-map` | 1,235 | 970 to 1,341 | `fast2` | `fast2` |
| `check-ref-metal` | 896 | 635 to 1,034 | `fast` | `fast` |
| `check-bench-quake2` | 650 | 561 to 680 | `fast2` | `fast2` |
| `check-unit-sanitizers` | 558 | 427 to 616 | `fast` | `fast2` |
| `check-scenario-parsers` | 503 | 382 to 579 | `fast2` | `fast2` |
| `check-pins` | 388 | 256 to 476 | `fast` | `fast2` |
| `check-ci-parity` | 323 | 216 to 391 | `fast` | `fast` |
| `check-gate-quick` | 312 | 257 to 353 | `fast` | `fast` |
| `check-grant` | 230 | 151 to 409 | `fast` | `fast` |
| `check-image-decoder-selftest` | 208 | 194 to 222 | `fast2` | `fast2` |
| `check-video-menu` | 163 | 70 to 224 | `fast` | `fast` |

## The division

A job runs two checks at a time, so it ends near half the sum of its checks, or later when a long one starts late. No
check alone sets the end: the longest takes 1,235 s. The rest of a job, the checkout included, takes 16 to 23 s in either.

The scheduler's order was simulated with each run's own times; for the old division the result is within 12 s of the
total that each job printed. It takes a check's time as fixed, though what runs beside it changes it a little.

| Seconds to the end | `fast` | `fast2` | The longer one, mean |
| --- | --- | --- | --- |
| before, mean of ten runs | 2,510 | 1,408 | 2,510 |
| after | 1,938 | 1,884 | 1,978 |
| after, run 52089900055 (the newest) | 2,240 | 1,858 | |
| after, if `check-ref-metal` took 220 s, without its mutants | 1,601 | 1,884 | 1,884 |

After the move the two differ by 0.6 to 9.3 % of their sum in the ten runs. If `check-ref-metal` took 220 s in them,
without its mutants, they would differ by up to 16 %.

In the ten older runs, simulated the same way, two would differ by more than a tenth: 51924208013 by 13.0 %, and
51891097506, which ran without the mutants of `check-ref-metal`, by 17.7 %. The longer job's mean falls there too, from
2,311 s to 1,897 s.

Moving `check-ref-metal` alone keeps the newest ten below a tenth too, but the longer job ends 3 minutes later, and
without its mutants `fast2` would be the short one by minutes. `check-unit-sanitizers` also starts among the long checks now (`scripts/ci-checks.sh`); late in the list it would end `fast2` 3 minutes later.

`check-ci-parity` stays in `fast`: it is the check that sees `fast2` missing. The two that moved share no build with
another check: each writes below its own `mktemp` directory.

## To divide again

The comment above the `fast` lines of `tests/ci-map.txt` has the command and the rule. `check-release-mac` (116 s) and
`check-mac-download` (55 s) were new in the last runs, so `fast` is the job that grows.
