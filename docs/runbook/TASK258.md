# TASK258: declared resource needs on the heavy-job lock

Card: #897. Record: [0017](../decisions/0017-declared-lock-needs.md), which amends
[0016](../decisions/0016-harness-supervision.md) for the bench lock.

## Status

Slice 1 of 6: the decision record only. No code changes. The lock still works as
`scripts/bench/core/lock.sh` describes: one global hold for every heavy job.

| Slice | What | State |
|---|---|---|
| 1 | record 0017, the "amended by" line in 0016, this runbook | this branch |
| 2 | the native grant primitive beside `scripts/lib/supervise.c`, with its self-test | not started |
| 3 | `bench.sh lock run --needs` on the grant; the old holder, queue and reclaim code go | not started |
| 4 | the declarations: bench `requires=`, the pins scenario field, the `tests/ci-map.txt` field | not started |
| 5 | the wrapper's `--needs` | not started |
| 6 | the mean lock wait per heavy job, before and after | not started |

## Acceptance

| Criterion | Where |
|---|---|
| a record states the resources, the declarations and the grant rules | record 0017, sections 1 to 3 (slice 1) |
| the self-test cases (two `cpu` together, `timing` drains and blocks, two `display` serialized, undeclared takes `cpu`) | slice 2 |
| a timing run that was not quiet is still refused | slice 3 |
| the mean lock wait, before and after | slice 6 |

## Checks run for slice 1

The doc checks the brief names, on the slice's head; their closing lines are in the
pull request.
