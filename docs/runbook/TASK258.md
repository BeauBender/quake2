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
  waiting. Units are never taken one by one outside it. The wait for the guard
  itself is bounded by `--wait` too: it is tried without blocking, then waited on
  with the same 200 ms timer, and a call still without it at the deadline says
  `timeout` and exits 75.
- **The order.** A waiter holds a locked ticket naming its set. It is granted when its
  units are free and no earlier live ticket wants any resource it wants. Between
  decisions it blocks on the lock of what holds it back, and a 200 ms timer wakes it
  too. That timer is in the primitive only; no test waits on it.
- **Nested calls.** The holder puts `GRANT_TOKEN` in its command's environment, naming
  a holder file it keeps locked. A call whose token names a live holder in the same
  state runs its command at once (`passthrough`) when its set lies inside the holder's.
  Otherwise it is refused at once with status 69, naming the missing resource. A
  token whose holder file is no longer locked (the holder is gone, KILL included)
  names no holder, and the call asks for the grant like any other. A pass-through
  marks cooperation between a holder and the commands it starts; it is not access
  control, since any process of this user that knows a live token can pass.
- **The cpu count.** The first call on a state records its `--cpu` (2 when it names
  none) in the file `cpu`. A later call that names another count is refused with
  status 78; one that names none takes the recorded count. So every call counts the
  same units, and a `timing` job takes all of them. The recorded count changes only
  by removing `<state>/cpu` while no grant is held, and the slice-3 wrapper always
  passes `--cpu`.

What slice 2 leaves to the next slices:

- Nothing builds or calls it yet. A build-on-first-use helper like
  `scripts/lib/supervise.sh`, the bench lock, `--quiet`, the quiet marker, `lock status`
  (the holder files carry the set and the label for it) and the 126 rule (record 0017,
  rule 4) come with slice 3.
- A child that drops `GRANT_TOKEN` from its environment asks as a stranger and waits
  behind its own parent until `--wait`, as with the lock's token today.

### The self-test

`tests/check-grant.sh` (in the fast group of `tests/ci-map.txt`) builds the grant with
`-Wall -Wextra -Werror`. It runs the eight cases of record 0017, section 5, slice 2,
then runs them again under `-fsanitize=address,undefined`, with four more cases from
the slice 2 review. The cases synchronise on the grant's event lines and on fifos,
never on sleep, wall time or ps, and every read is bounded. Every fifo is opened
read-write, which never blocks, so no open can hang. Each case has a one-line mutant
that it must refuse for its own reason (kill-frees and timing-drains have two):

| Case | What it shows | Mutant it refuses |
|---|---|---|
| cpu-together | two `cpu` jobs are granted together | cpu-one: one cpu unit |
| timing-drains | `timing`, asked while one of two `cpu` jobs still runs, waits for it ("2 ends" comes before "granted timing" on one stream); a `cpu` job asked after it waits behind it though a unit is free | timing-partial: timing does not want cpu; timing-one-cpu: timing takes one cpu unit (`int all = 0;`) |
| display-serial | two `display` jobs are serialized | display-shared: two display units |
| undeclared-cpu | no `--needs` takes `cpu`: a third waits while two hold it | no-default: no declaration takes nothing |
| nested-pass | a nested call inside its grant passes through | no-pass: the subset test always fails |
| nested-refused | a nested call that needs more is refused at once (69) | refuse-waits: it asks for the grant instead |
| kill-frees | a holder ended with KILL frees its grant while its command still runs, and that command's nested call with the dead token is granted like any other call | no-cloexec: descriptors not close-on-exec; stale-token: a dead holder's set is read (`m = read_set(fd);`) |
| order | an earlier `display cpu` waiter on a busy display holds back a later `cpu` job | no-order: earlier tickets ignored |
| dead-waiter | a waiter ended with KILL does not keep its place: a later `display` job is granted once the holder ends | dead-ticket: a dead ticket is kept (`if (0)` for `if (gone(fd))` in `behind()`) |
| burst | 10 rounds of 16 `cpu` calls with `--cpu 16`, started together by one write on a fifo and waited on only by process exit: every one exits 0 | no-guard: the guard is never taken |
| wait-bound | a `display` call with `--wait 1` behind a display holder says `timeout` and exits 75 | no-deadline: the deadline check is off |
| guard-bound | a call with `--wait 1` while a helper holds the guard says `timeout` and exits 75 | blocking-guard: the guard is waited on with no bound |
| cpu-mismatch | `--cpu 2` on a state that records 4 is refused (78); a call with no `--cpu` takes 4 | cpu-adopts: the refusal is off |

The flake in the first round (timing-drains, once in ten runs: "job 4 did not free its
grant", no event within 60 s) did not come back in 130 runs of the first-round check
on this host, so its cause is not proven. The grant's own path from "granted" to
"freed" has no wait but the command's end, so the line that ends job 4's command was
lost or never read. The check's fifo opens are the only place found that can lose it:
`: > fifo` blocks until the command opens its end, and bash 3.2 does not restart an
open that a signal interrupts (a probe: the open fails with "Interrupted system call"
when a background child exits meanwhile); the open's status was not checked. No
signal source was found inside timing-drains itself. Either way no blocking open is
left: every fifo is opened read-write, the end line stays in the fifo until it is
read, and a lost line now shows as a bounded read that names the job. The first
round's timing-drains did not prove that `timing` waits for both `cpu` jobs (the
review's all=0 mutant passed it), and the "2 ends" order alone, with the timing job
asked before job 1 ended, still let that mutant pass once here, since the timing
job's re-decision raced the end of job 2. The case now asks for the timing job after
job 1 has ended, so the decision is made at a known point.

The closing lines of the checks run for slice 2 are in the pull request.
