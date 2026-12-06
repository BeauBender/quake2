# TASK258: declared resource needs on the heavy-job lock

Card: #897. Record: [0017](../decisions/0017-declared-lock-needs.md), which amends
[0016](../decisions/0016-harness-supervision.md) for the bench lock.

## Status

Slices 1 and 2 of 6: the decision record, and the grant primitive with its self-test.
Nothing calls the grant yet: the lock still works as `scripts/bench/core/lock.sh`
describes, one global hold for every heavy job, until slice 3.

| Slice | What | State |
|---|---|---|
| 1 | record 0017, the "amended by" line in 0016, this runbook | stamped, queued |
| 2 | the native grant primitive, `scripts/lib/grant.c`, with its self-test `tests/check-grant.sh` | this branch (stacked on slice 1) |
| 3 | `bench.sh lock run --needs` on the grant; the old holder, queue and reclaim code go | not started |
| 4 | the declarations: bench `requires=`, the pins scenario field, the `tests/ci-map.txt` field | not started |
| 5 | the wrapper's `--needs` | not started |
| 6 | the mean lock wait per heavy job, before and after | not started |

## Acceptance

| Criterion | Where |
|---|---|
| a record states the resources, the declarations and the grant rules | record 0017, sections 1 to 3 (slice 1) |
| the self-test cases (two `cpu` together, `timing` drains and blocks, two `display` serialized, undeclared takes `cpu`) | slice 2: `tests/check-grant.sh`, cases cpu-together, timing-drains, display-serial and undeclared-cpu |
| a timing run that was not quiet is still refused | slice 3 |
| the mean lock wait, before and after | slice 6 |

## Checks run for slice 1

The doc checks the brief names, on the slice's head; their closing lines are in the
pull request.

## Slice 2: the grant

`scripts/lib/grant.c` is one program, `grant --dir STATE [--needs WORDS] [--cpu N]
[--wait S] [--label L] [--events FD] -- cmd args...`; its header is the contract.

- **The units.** Each unit of a resource is a file in the state directory, held by
  `flock` on a descriptor of the grant process only. Every descriptor is opened
  close-on-exec and the command is started with `posix_spawn`, so neither the command
  nor anything that escapes from it holds the grant, and the kernel frees it when the
  grant process ends, KILL included.
- **The guard.** One file, `guard`, is locked for each whole decision: the read of the
  queue, the non-blocking try of every unit the set needs, and the grant or the release
  of all of them. No other decision sees part of a set, and nothing is held while
  waiting. Units are never taken one by one outside it.
- **The order.** A waiter holds a locked ticket naming its set. It is granted when its
  units are free and no earlier live ticket wants any resource it wants. Between
  decisions it blocks on the lock of what holds it back, and a 200 ms timer wakes it
  too. That timer is in the primitive only; no test waits on it.
- **Nested calls.** The holder puts `GRANT_TOKEN` in its command's environment, naming
  a holder file it keeps locked. A call whose token names a live holder in the same
  state runs its command at once (`passthrough`) when its set lies inside the holder's.
  Otherwise it is refused at once with status 69, naming the missing resource.

What slice 2 leaves to the next slices:

- Nothing builds or calls it yet. A build-on-first-use helper like
  `scripts/lib/supervise.sh`, the bench lock, `--quiet`, the quiet marker, `lock status`
  (the holder files carry the set and the label for it) and the 126 rule (record 0017,
  rule 4) come with slice 3.
- Every call on one state must pass the same `--cpu`.
- A child that drops `GRANT_TOKEN` from its environment asks as a stranger and waits
  behind its own parent until `--wait`, as with the lock's token today.

### The self-test

`tests/check-grant.sh` (in the fast group of `tests/ci-map.txt`) builds the grant with
`-Wall -Wextra -Werror`. It runs the eight cases of record 0017, section 5, slice 2,
then runs them again under `-fsanitize=address,undefined`. The cases synchronise on the
grant's event lines and on fifos, never on sleep, wall time or ps, and every read is
bounded. Each case has one one-line mutant that it must refuse for its own reason:

| Case | What it shows | Mutant it refuses |
|---|---|---|
| cpu-together | two `cpu` jobs are granted together | cpu-one: one cpu unit |
| timing-drains | `timing` waits for both `cpu` jobs; a `cpu` job asked after it waits behind it | timing-partial: timing does not want cpu |
| display-serial | two `display` jobs are serialized | display-shared: two display units |
| undeclared-cpu | no `--needs` takes `cpu`: a third waits while two hold it | no-default: no declaration takes nothing |
| nested-pass | a nested call inside its grant passes through | no-pass: the subset test always fails |
| nested-refused | a nested call that needs more is refused at once (69) | refuse-waits: it asks for the grant instead |
| kill-frees | a holder ended with KILL frees its grant while its command still runs | no-cloexec: descriptors not close-on-exec |
| order | an earlier `display cpu` waiter on a busy display holds back a later `cpu` job | no-order: earlier tickets ignored |

The closing lines of the checks run for slice 2 are in the pull request.
