# TASK397: the quick checks and the slow ones that a rule names, in one command

Card: TASK397 (#1712). `scripts/lane-checks.sh [<base>]` runs before a review and the gate; `--list` only prints the
choice. The script's header says what it runs, its table `rules` holds the path rules. The gate and CI are unchanged.
The checks of `gate_quick` in `scripts/test.sh` always run, however long they took in the last gate.

The gate can still be red for a slow check that has no rule, as for `check-pins` below. Since [PERF20](PERF20.md) a line of its own names the left-out checks
that belong to a changed file.

## The replay

Each head was checked out in a scratch worktree with the script copied in. `--list` against the merge base with
`origin/main` chose the check on every head. Then only that check was run, not the whole command. The gate's record was
the one of 2026-12-27, not the one of the day of each red run.

| Red head | Red there | Chosen by | Here | Reason |
| --- | --- | --- | --- | --- |
| `3aa252e41`, gate | `check-scenario-parsers`, `check-pins` | rule | red, 36 s | the same: `t_fallback`, a renderer message in neither table |
| `ec63662ed`, gate | `check-call-sites` | time | red, 0 s | the same: the `#else` in `VID_CheckChanges` |
| `1a84fe6bb`, gate | `check-bounded-run` | rule | red, 140 s | the same: `kill -0` and KILL in `scripts/check-mac-download.sh` |
| `d9478b40c`, gate | `check-unit-sanitizers` | rule | red, 1 s | the same: `doc/020_installation.md` not in the scratch tree |
| `4b42a1f9a`, gate | `check-sdl-dynapi` | time, now a rule | red, 11 s | the same: the client did not reach SDL's load |
| `17162cc46`, GitHub, #1671 | `scripts/coverage.sh` | rule | red, 53 s | the same: `src/client` below its floor of 64 % |
| `fbedfc28e`, GitHub, #1677 | `check-static-modules --full` | rule | red, 17 s | the same: `ref_metal.metallib` beside the executable |
| `fbedfc28e`, GitHub, #1677 | `check-stop-invariants` | rule | green, 49 s | the hook took 34 s of processor time there, 17 s here; the limit is 30 s |

- `check-pins` is slow and has no rule: on `3aa252e41` it is listed as left out. `check-scenario-parsers` is red there.
- `check-stop-invariants` on #1677 is a limit that only the slower hosted Mac passed. The command runs the check, but
  its green on a fast Mac does not show that it is green on GitHub.

## The times

On the development Mac (8 cores), four checks at a time, no gate running, the load between 3 and 8:

| Change | Steps | Time |
| --- | --- | --- |
| a runbook: no rule matches | 66 | 138 s |
| `src/game/g_svcmds.c`: the unit suite with both sanitizers; three at a time beside a gate | 67 | 289 s |
| `src/client/vid/vid.c` and `tests/unit/test_runner.c`: four slow steps | 70 | 266 s |

- `check-pre-push-hook` takes 0 s in the record, because the gate leaves it to `check-identity-env`. Here it runs
  whole, 85 s beside three others.
- Where a rule matches, the command takes the host lock, so it waits for a gate that is running. That wait is not in
  the time that it prints.

## A new rule

When the gate or GitHub is red after this command was green, add a line to `rules`. `tests/check-lane-checks.sh` is red
when a rule names a step that is not there.
