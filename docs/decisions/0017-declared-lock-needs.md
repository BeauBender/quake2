# 0017. The heavy-job lock grants declared resources, not one global hold

Status: proposed by the loop; slices 1, 2, 3a, 3b-1 and 3b-2 are merged under
its default (slice 3a is #1083, 3b-1 is #1090, 3b-2 is #1113) while the owner
decision card INFORM21 (#1043) is open. Proposed for TASK258 (#897), on the
owner's direction in that card ("lock only when a job needs it"). Amends
[record 0016](0016-harness-supervision.md), point 3 ("The lock") and point 5
("The freeze"), for the bench lock only.
Card: #897. Plan: [the bench harness plan](../plans/bench-harness.md).

## Context

Every heavy job on the shared build host takes the same lock today
(2026-12-06, before slice 3b-2, which removed `bench_lock_acquire`,
`bench_lock_enqueue`, `bench_lock_head` and `bench_lock_mine`):

- The lock is one directory, `<state>/lock`, made with `mkdir`; of two
  callers exactly one makes it (`bench_lock_acquire` in
  `scripts/bench/core/lock.sh`).
- Waiters queue in arrival order, and only the waiter at the head of the
  queue tries the `mkdir` (`bench_lock_enqueue`, `bench_lock_head`). A waiter
  polls every `BENCH_LOCK_POLL` seconds for at most `BENCH_LOCK_WAIT` (3600 by default),
  then exits 75 (`bench_lock_acquire`).
- The gate, the pin harness and the coverage check each run as one hold of
  `bench.sh lock run` (`lock_self` in `scripts/pins.sh`; `scripts/test.sh`
  and `scripts/coverage.sh` start themselves again under it). A timing
  run takes the same lock as a quiet lock shell, `lock run --quiet`
  (`need_lock` in `scripts/bench/bench.sh`). The host's own `heavy.sh` wrapper
  is not in this tree; the card reports that it always runs
  `bench.sh lock run`.
- The command runs under the native supervisor
  (`scripts/lib/supervise.c`, through `bench_bounded_run`, called by
  `bench_lock_run`). The lock is freed by the `EXIT`, `INT`, `TERM` and
  `HUP` traps of `bench.sh`, and never before the supervisor's `reaped`
  event (`bench_lock_release`).
- A `--quiet` hold writes the quiet marker `<state>/quiet` once the lock is
  held (`bench_quiet_mark`). Each timing run records
  `quiet=yes` or `quiet=no` from its own snapshots
  (`bench_quiet_flag` in `scripts/bench/core/snap.sh`), and `baseline put` and
  `drift` refuse to store a set with a run that was not quiet
  (`not_quiet`, asked by `cmd_baseline_put` and `cmd_drift` in bench.sh).
- A nested call passes straight through only when its `BENCH_LOCK_TOKEN`
  equals the holder's token (`bench_lock_mine`).

A 10-day reading of the host's logs (2026-11-19 to 11-29, in #897) found
the lock busy 45 % of the time, queues up to 6 deep, a mean wait of about
12 to 15 minutes per job, 27 % of an implementer lane's time, while two or
more heavy jobs ran at once only 16 % of the time on a load of about 3 on
12 cores. Most of the wait is behind work that contends for nothing.

## Decision

### 1. The resources

| Resource | Count | Meaning |
|---|---|---|
| `timing` | 1, alone | a measurement. Exclusive of every other grant: it waits for running work to drain and blocks new grants while it waits and while it runs. Its hold writes the quiet marker, as `lock run --quiet` does today |
| `display` | 1 | the screen: a window capture, a full-screen run, Game Mode, anything that must own the display |
| `simulator` | 1 | one booted iOS or tvOS simulator lane |
| `cpu` | N = 1 | a counting slot for builds, gates, pin replays and checks |
| `exclusive` | 1, alone | the host to itself, for a flaky-test investigation. It drains and blocks as `timing` does, but writes no quiet marker and makes no measurement |

N is a setting, `BENCH_LOCK_CPU`, and its default is 1: `bench_lock_run`
passes the grant `--cpu-default 1` when it is not set, so two `cpu` jobs run
together only under `BENCH_LOCK_CPU=2` or more. Changing it is not a new
record. *Amended 2026-12-23 (TASK320): this record said 2, which is what the
grant itself takes when it is given no count (`scripts/lib/grant.c`), as in the
cases of slice 2 below; `lock run` has asked for 1 since slice 3b-2.*
`timing` and `exclusive` each conflict with every grant. `display` and
`simulator` conflict only with a second grant of themselves (and with
`timing` and `exclusive`). A job that needs both the screen and a build
declares both, `display cpu`.

### 2. How a job declares its needs

The needs are written where the job is defined, never decided by the
orchestrator:

- **A bench case**: resource words on its `requires=` line. Today that line
  holds capabilities, and the adapter's preflight refuses an unknown word
  (`q2_check_requires` in `scripts/bench/adapters/quake2.sh`; the key is
  listed in `BENCH_CASE_KEYS` in `scripts/bench/core/case.sh`). The
  declaring slice splits the five resource words out before the preflight sees the line.
  A bench case always takes `timing`, declared or not.
- **A pins scenario**: one field in the scenario file of
  `scripts/pins/scenarios/`, read and dropped by the harness before the
  engine runs the file (a scenario is otherwise only `set <cvar> <value>`
  lines, "Scenarios" in `doc/100_renderpins.md`). Its exact form is written
  in `doc/100_renderpins.md` by that slice.
- **A check**: a field on its line in `tests/ci-map.txt` (the grammar is in
  that file's header and in `scripts/ci-select.sh`).
- **An ad hoc command**: a `--needs <words>` argument to the wrapper (and to
  `bench.sh lock run`).
- **No declaration means `cpu`.**

An entry point that runs several declared jobs in one hold (the gate,
`pins.sh`) asks once, at its start, for the union of their needs.

### 3. The grant rules

1. **One atomic grant.** A job asks for its whole set at once and gets all
   of it or none of it.
2. **No hold-and-wait.** A holder never asks for more. A nested call whose
   needs lie inside its holder's grant passes through, as the token
   pass-through does today; a nested call that needs more is refused at
   once (it exits with an error naming the missing resource); it never
   waits while its parent holds.
3. **Order.** Waiters keep their arrival order for what they share: a
   waiter is granted when its set is free and no earlier waiter wants any
   resource in that set. A waiter that shares nothing with an earlier one
   may go first. A waiting `timing` or `exclusive` request wants every
   resource, so nothing that arrives after it is granted until it has run.
4. **Freed on exit, crash included.** A grant is freed when its job ends,
   after the supervisor's `reaped` event, as the lock is today. A grant
   held by a process the kernel has ended is freed without any reading of
   pids or `ps`: the grant is tied to a kernel-held object (an advisory
   lock on an open descriptor) that the kernel drops with the process.
   A supervisor that cannot empty its group (its 126) keeps the grant while
   the group has a member, as the lock keeps it today (`bench_bounded_untold`
   records it, and `bench_lock_release` waits).
   The grant (`scripts/lib/grant.c`) runs its job in a process group of
   its own and frees the grant only once that group is gone: when the job
   has exited, it sends TERM to the group, then KILL after a grace
   (`--grace`, which `lock run` sets past its supervisor's own grace), and
   frees the grant after that (FIX314), so a process the job left behind
   in its group holds the grant until it ends. After a stop the job itself
   has the same `--grace` to end before a KILL, except under `--self-stop`
   (`lock run`), where the lock shell bounds the stop.
   *Amended 2026-12-23 (TASK372).* When a member of the group outlives that
   KILL (or cannot be signalled: EPERM is no proof that the group is gone),
   the grant says so once (and once more when only then the process table
   turns out to be unreadable), stays with its units held, KILLs the group
   again at every tick, and frees the units and exits with the job's own
   status once no member is left that can still run. A grant that ended instead
   would free the units beside a live process. The hold has no bound of its
   own, but it always has an end: the last member's exit, or a person's KILL
   of the grant. Where the process table cannot be read at all, nothing
   shows that exit, so there it is only the KILL, and the grant's line says
   so.
   *Amended 2026-12-23 (FIX425).* A granted `lock run` starts its command
   only when no process group that an earlier hold recorded has a member,
   the group that it was itself called from (its own or an ancestor's)
   excepted: the lock shell waits for any other such group within
   `BENCH_LOCK_WAIT`, then exits 75 ([the runbook](../runbook/FIX425.md)).
5. **Quiet.** A `timing` grant writes the quiet marker as `lock run
   --quiet` does, and the per-run `quiet=` flag and the refusal of a set
   that was not quiet stay as they are. The quiet check's thresholds are
   not changed.
6. **Unchanged.** `BENCH_LOCK=0` and a GitHub Actions runner take no lock
   (`lock_off` in `scripts/test.sh`), the wait bound and its exit 75
   stay, and `bench.sh lock status` shows every grant with its label and
   its set.

### 4. Where it is built, and record 0016

The grant is built as a native primitive beside the supervisor that record
0016 names (`scripts/lib/supervise.c`, built by `scripts/lib/supervise.sh`
on first use), on kernel locks, and the shell lock in
`scripts/bench/core/lock.sh` calls it. The frozen shell code (the lock's
identity and stale-reclaim code, `bench_poll`, `bench_spawn` and the rest
of 0016's point 5) is not hardened for it. The slices delete the lock's
`mkdir` holder, its queue tickets and its reclaim path once the grant
replaces them, and keep nothing of them as a fallback.

*Amended 2026-12-27 (TASK74).* The grant owns the process of its command:
`scripts/lib/grant.c` forks it into a process group of its own, stops that
group and reaps it, by the rule in `scripts/lib/supervise_group.h` that the
supervisor follows too. It does not run the command through `supervise`,
because the units may be freed only when the group is gone, and the process
that holds their locks has to see that itself. Under `lock run` its command is
the lock shell, which runs the job under the supervisor.

For record 0016 this means:

- **Point 3.** 0016 left any change to the lock's acquire and queue
  contract to a later amendment (#760). This record is that amendment for
  the contract: one global hold becomes a grant of a declared set. The
  kernel lock #760 proposes is the mechanism point 3 of this record
  requires, so #760 is re-planned as the grant primitive's slice, not as a
  separate change.
- **Point 5.** The freeze stands. The slices of this record are migration
  cards in 0016's sense: they replace frozen code; they do not harden it.
  Review notes and flakes on the old lock go to the grant's slice card.

### 5. The slices

Each ships alone and leaves the gate green.

1. **This record** (slice 1), with [its runbook](../runbook/TASK258.md).
2. **The grant primitive and its self-test.** A native grant over kernel
   locks, beside `supervise.c`, with the grant rules above, and a self-test
   that synchronises on events, not on wall time, `sleep` or `ps` (0016,
   point 4). Its cases, the card's acceptance:
   - two `cpu` jobs are granted together;
   - a `timing` job waits for both to end, and a third `cpu` job asked
     after it waits for the `timing` job;
   - two `display` jobs are serialized;
   - an undeclared job takes `cpu` (a third undeclared job waits while two
     `cpu` grants are held);
   - and, for the rules: a nested call inside its grant passes through, a
     nested call that needs more is refused at once; a holder ended with
     KILL frees its grant; an earlier waiter keeps its place against a
     later one that wants the same resource.
3. **The bench lock on the grant.** This slice ships in three parts: 3a (the
   grant hardened, with `--status`, and `scripts/lib/grant.sh`; merged,
   #1083), 3b-1 (the lock's records leave the lock directory) and 3b-2 (the
   lock on the grant). `bench.sh lock run` takes `--needs`
   and asks the grant for its set; `--quiet` asks for `timing`. The old
   holder, queue and reclaim code go. A case shows that a timing run that
   was not quiet is still refused.
4. **The declarations.** The resource words on bench cases' `requires=`
   lines (split out before the adapter's preflight), the pins scenario
   field, the `tests/ci-map.txt` field, and their documentation in
   `doc/100_renderpins.md` and the map's header. The gate and `pins.sh`
   ask for the union of what they run.
5. **The wrapper's `--needs`.** The ad hoc wrapper passes its `--needs`
   through; with none, `cpu`.
6. **The measurement.** The mean lock wait per heavy job on a normal day,
   before slice 3 and after slice 5, read from `<state>/lock.log` and the
   grant's log, written in [TASK258.md](../runbook/TASK258.md). Information only (record 0014).

## Rejected

- **Keep one global lock**: it is the 45 % busy, 12-to-15-minute wait the
  card measured.
- **A counting semaphore only**: it lets two jobs share the screen or a
  simulator, and gives timing no way to drain the host.
- **Per-resource locks taken one by one**: a job holding one while it
  waits on another can deadlock with a job that takes them the other way.

## What it costs

- One more native helper in the harness, with the memory-safety review
  class 0016 already accepts.
- A wrong declaration lets two jobs contend: a missed `display` can spoil
  a capture, a missed `timing` is refused by the run's own quiet check.
- The lock's state moves from directories to kernel locks, so a stale
  holder left by an older harness is not seen by the new one; the slice
  that switches says how to drain the old lock first.

## How to reverse it

Slices 3 to 5 are each reverted on their own; with slice 3 reverted every
job takes the one global lock again and the declarations are ignored.
Withdrawing the record means a new record that names this one.

## Amendment: the bridge (FIX324, #1117)

Slice 3b-2 kept one piece of the mkdir lock, the bridge
(`bench_lock_old_*` in `scripts/bench/core/lock.sh`; [TASK258](../runbook/TASK258.md),
"Slice 3b-2"): every lock shell also takes `<state>/lock` the way an older
tree does, so a tree on an older commit, which never looks at the grant, and
this one exclude each other on one host. It is process-control code that
record 0016's freeze (point 5) would refuse.

- **The carve-out.** The bridge is the lock-safety exception of 0016's point
  5, not hardening of frozen code: without it an older tree and the grant
  would run heavy jobs side by side. It is fixed in place for lock safety
  only (FIX324: `lock status` shows it, its reclaim fails closed against a
  tree older than 3b-1), gains no other feature, and the card that retires it
  is its removal, below.
- **What it costs while it lasts.** Every grant waits for `<state>/lock`, so
  two grants that point 3 would run together (two `cpu` units under
  `BENCH_LOCK_CPU=2`, `cpu` beside `display`) still run one after the other.
  The concurrency this record is for starts with the removal, and slice 6 measures after it, not before.
- **The trigger.** Each `lock run` or lock shell that meets an older tree's
  holder in `<state>/lock` (waits for it, or runs under it) appends one line,
  `<UTC> met an older tree's holder in <state>/lock`, to `<state>/bridge.log`
  (no holder, host or account name in it). `bench.sh lock status` prints the
  last date as `bridge-older=<UTC>`; no such line means no lock shell on that
  state has met one.
- **The 7-day rule.** Once `lock status` on the shared host has shown no
  older holder for 7 days (its `bridge-older=` older than 7 days, or no such
  line 7 days after FIX324 merged), a child card of FIX324 removes the bridge:
  the functions, lines, cases and mutants TASK258's "Removing the bridge" and
  [FIX324](../runbook/FIX324.md) name. An older holder met in that window
  restarts the 7 days. That clock is necessary, not sufficient (FIX324
  review round 1, security I2):
  - `bridge.log` records meetings only, not every use of the mkdir lock. No
    older tree writes it, and an older tree leaves no line when it takes and
    frees `<state>/lock` while no `lock run` of this tree starts, or when it
    comes while a lock shell of this tree holds `<state>/lock` (it then waits
    in its own code).
  - A missing, emptied or reset `bridge.log`, or one on another state
    directory than the shared one, is no evidence that no older tree runs: a
    failed append writes nothing, and a `bridge.log` that is not a regular
    file is not written at all.
  - So the removal also needs a positive check, made when the card is
    worked: no checkout, worktree or `git archive` extract on the host still
    runs a `lock.sh` from before slice 3b-2 (one that still defines
    `bench_lock_acquire`, the mkdir lock). Until that check passes, the
    bridge stays, whatever `bridge-older=` says.
