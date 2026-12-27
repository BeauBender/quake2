# TASK258: declared resource needs on the heavy-job lock

Card: #897. Record: [0017](../decisions/0017-declared-lock-needs.md), which amends
[0016](../decisions/0016-harness-supervision.md) for the bench lock.

## Status

Slices 1, 2, 3a, 3b-1 and 3b-2 of 6 are merged: the decision record, the grant primitive
with its self-test, the grant hardened with `scripts/lib/grant.sh` to build it, and
the per-hold records under `held/<token>`. Slice 3b-2 (merged, #1113) makes
`bench.sh lock run` ask the grant (`--needs`, with `lock status` and `lock.log` read
from it) and deletes the mkdir holder, the queue and the reclaim, all but the bridge
to the older tree's mkdir lock (Slice 3b-2, below). What remains: the card that
removes the bridge once no tree on the host runs the mkdir lock, and slices 4 to 6.

| Slice | What | State |
|---|---|---|
| 1 | record 0017, the "amended by" line in 0016, this runbook | merged (#1059) |
| 2 | the native grant primitive, `scripts/lib/grant.c`, with its self-test `tests/check-grant.sh` | merged (#1069) |
| 3 | `bench.sh lock run --needs` on the grant; the old holder, queue and reclaim code go | split into 3a, 3b-1 and 3b-2; 3a (#1083) and 3b-1 (#1090) and 3b-2 (#1113) merged |
| 4 | the declarations: bench `requires=`, the pins scenario field, the `tests/ci-map.txt` field | not started |
| 5 | the wrapper's `--needs` | not started |
| 6 | the mean lock wait per heavy job, before and after | not started |

## Acceptance

| Criterion | Where |
|---|---|
| a record states the resources, the declarations and the grant rules | record 0017, sections 1 to 3 (slice 1) |
| the self-test cases (two `cpu` together, `timing` drains and blocks, two `display` serialized, undeclared takes `cpu`) | slice 2: `tests/check-grant.sh`, cases cpu-together, timing-drains, display-serial and undeclared-cpu |
| a timing run that was not quiet is still refused | slice 3b-2: `tests/check-bench.sh` case `t_put_refused`, mutant `not-quiet-says-quiet` |
| the mean lock wait, before and after | slice 6 |

## Checks run for slice 1

The doc checks the brief names, on the slice's head; their closing lines are in the
pull request.

## Slice 2: the grant

`scripts/lib/grant.c` is one program, `grant --dir STATE [--needs WORDS] [--cpu N]
[--wait S] [--label L] [--events FD] -- cmd args...`; its header is the contract.

- **The units.** Each unit of a resource is a file in the state directory, held by
  `flock` on a descriptor of the grant process only. Every descriptor is opened
  close-on-exec and the command is started with `fork` and `execvp`, so neither the command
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
  control, since any process of this user that knows a live token can pass. So the
  token is not a secret: it may be logged and shown, and `grant --status` shows it.
- **The cpu count.** The first call on a state records its `--cpu` (2 when it names
  none) in the file `cpu`. A later call that names another count is refused with
  status 78; one that names none takes the recorded count. So every call counts the
  same units, and a `timing` job takes all of them. The recorded count changes only
  by removing `<state>/cpu` while no grant is held, and the slice-3 wrapper always
  passes `--cpu`. FIX323 replaced this permanent record: the count is in force only
  while cpu units are held or an older tree's call waits for them, and the wrapper
  passes `--cpu` only when `BENCH_LOCK_CPU` is set ([FIX323.md](FIX323.md)).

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
then runs them again under `-fsanitize=address,undefined`, with five more cases from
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

## Slice 3: plan

The bench lock on the grant (record 0017, section 5, item 3). A migration card in
record 0016's sense: it replaces the frozen lock code and does not harden it.

### What goes from `scripts/bench/core/lock.sh`, and what replaces it

| Function or setting | Fate | Replaced by |
|---|---|---|
| `bench_lock_enqueue`, `bench_lock_unqueue`, `bench_lock_head`, `bench_lock_waiter_running`, `BENCH_LOCK_QUEUE`, `BENCH_LOCK_KEY`, `BENCH_LOCK_TICKET*`, `BENCH_LOCK_AHEAD` | deleted | the grant's tickets `q.<seq>`, each locked by its waiter, so a dead waiter's ticket goes with its process; no `kill -0`, no `ps` |
| `bench_lock_acquire`, `BENCH_LOCK_POLL` | deleted | `grant --wait "$BENCH_LOCK_WAIT"`, the grant's own wait (a blocked `flock`, woken by the release); `BENCH_LOCK_POLL` is read no more |
| `bench_lock_holder`, `bench_lock_write`, `bench_lock_started`, `bench_dir_id`, the directory `<state>/lock` | deleted | the grant's holder file `h.<token>`, written and locked by the grant process |
| `bench_lock_mine` | deleted | the grant's pass-through on `GRANT_TOKEN`; `BENCH_LOCK_TOKEN` stays exported under a hold, equal to the grant's token, for `test.sh`, `pins.sh`, `coverage.sh` and `mfx.py` |
| `bench_lock_reclaim`, `BENCH_LOCK_GUARD`, `BENCH_LOCK_GRACE`, the `reclaim.*` guards | deleted | the kernel drops a dead holder's `flock`; nothing is reclaimed |
| `bench_lock_group_live`, `bench_lock_alive`, `BENCH_BOUNDED_EVDIR` for the lock run | deleted | the grant is held while the grant process lives; the lock run's supervisor events go to `TMPDIR` like any bounded run's |
| `bench_lock_record`, `bench_lock_untold_live`, `bench_lock_untold_reused`, `bench_lock_now`, `bench_lock_later`, `bench_lock_hand_rm`, `bench_lock_hand_note` | kept, moved | the records move from `<state>/lock/` to a per-hold directory `<state>/held/<token>/`, found by `BENCH_LOCK_TOKEN`; only the lock shell's release (which keeps the grant while it waits) and `lock status` read them |
| `bench_lock_release` | kept, shrunk | the quiet marker, the wait for live records, then the per-hold directory; no holder file, no `rmdir` of the lock |
| `bench_quiet_live`, `bench_quiet_mark`, `bench_quiet_release`, `bench_lock_grace` | kept | unchanged; the marker's `hold=` is the grant's token |
| `bench_lock_init` | kept | adds `<state>/grant` (the grant's state, mode 0700) and `<state>/held` |
| `bench_lock_run` | rewritten | `[--quiet] [--needs WORDS] <label> -- cmd`: `--quiet` adds `timing`; no `--needs` asks for `cpu`; it always passes `--cpu "${BENCH_LOCK_CPU:-2}"`; it runs `grant ... -- sh bench.sh lock held ...`, and that internal command writes the quiet marker, the `lock.log` rows and the records, and runs the command under the supervisor as today |
| `bench_lock_status` | rewritten | `grant --status`: one `lock=held` line per grant (label, pid, child, since, needs), then one `waiter=` line per live ticket in grant order, with `needs=` added |

### What the grant needs for this (slice 3a)

- `--wait 0`: one try, then 75 (callers and checks use `BENCH_LOCK_WAIT=0`); and a cap
  on `--wait` at 999999999 s, as `bench_is_uint` allows (carry-over: sec N3).
- `--status`: lists the live holder files and tickets (a `LOCK_SH|LOCK_NB` try fails on
  a live one); the holder file gains the grant's pid, the command's pid and the start.
- The carry-over notes from the slice-2 panel, each with its case or mutant:
  - every state file (`q.*`, `h.*`, the units, `guard`, `seq`, `cpu`) opened with
    `O_NONBLOCK` and checked with `fstat` to be a regular file (sec N1): a fifo planted
    as a ticket or holder file is skipped, and the call keeps its `--wait` bound;
  - a case for the `GRANT_TOKEN` hex check (sec N2): a live holder file under a non-hex
    name does not let a call pass through;
  - a mixed `display`, `cpu` and `timing` burst whose event stream shows no `timing`
    grant beside any other (corr N1; the mutant `close(fd); unguard();`, which frees
    the guard after the queue's counter and before the ticket is made, is not reliably
    failed by it: see "The plan's mixed burst" below for the result);
  - `SIGALRM` unblocked at start-up (corr N3), so an inherited mask cannot stop the tick;
    and the signal dispositions: `SIGCHLD` and `SIGALRM` set to their default or handler
    at start whatever was inherited, while an inherited `SIG_IGN` on INT is kept (the
    merge gate runs the gate with INT ignored);
  - the state directory opened once (`O_DIRECTORY|O_NOFOLLOW`), checked with `fstat`,
    and every file opened with `openat` on it, so a renamed or replaced path cannot
    redirect a later open;
  - one sentence in grant.c's header and here: the token is not a secret (it marks
    cooperation, as the pass-through note says), so it may be logged and shown.
- A build-on-first-use helper, `scripts/lib/grant.sh`, on `supervise.sh`'s cache rules.

### The callers touched

- `scripts/bench/bench.sh`: the usage and settings header (`--needs`, `BENCH_LOCK_CPU`;
  `BENCH_LOCK_POLL` and `BENCH_LOCK_GRACE` gone), the `lock held` internal command, the
  exit trap's `BENCH_LOCK_GUARD` line.
- `scripts/bench/core/common.sh`: the comments on `bench_lock_record` and
  `BENCH_BOUNDED_EVDIR`.
- `doc/085_unittests.md`: the lock paragraph.
- No code change in `scripts/test.sh`, `scripts/pins.sh`, `scripts/coverage.sh` or
  `scripts/metalfx-report/mfx.py`: they read only `BENCH_LOCK_TOKEN` and
  `BENCH_LOCK_ENTRY`, which keep their meaning. The gate and `pins.sh` keep asking for
  `cpu` until slice 4 gives them their union.
- Checks: `tests/check-bench.sh` (the lock cases), `tests/check-bounded-run.sh` (the
  record paths, the reclaim-after-group case, the `group-unread` and leading-zero
  stages), `tests/check-metalfx-report.sh` (its copy of the harness must carry
  `grant.c` and `grant.sh`), `tests/check-bench-entry.sh` (only where its lock calls
  change shape), `tests/check-grant.sh`.

### The contract: kept, and changed

Kept: the exit codes 75 (the wait ran out), 125 (a group that could not be stopped,
the lock kept while it has a member), 127, and 2 for a usage error; `BENCH_LOCK=0` and
a GitHub Actions runner take no lock (in `test.sh`, untouched); `BENCH_LOCK_WAIT`;
`BENCH_LOCK_TOKEN` under a hold; the quiet marker and its fields; the hand record's
`rm -f` line (its path changes, below).

Changed, each said again in the slice's pull request:

- New exit codes from the grant: 69 (a nested call that needs more than its holder
  holds, refused at once; today it waits), 70 (the grant's state cannot be used), 78
  (`BENCH_LOCK_CPU` differs from the count the state records).
- `lock status`: `alive=` is always `yes` (a listed grant is live by its lock), a
  `needs=` field is added, several `lock=held` lines can show (two `cpu` grants), and
  `holder=unwritten` is gone.
- `lock.log`: today lock.sh writes only reclaim rows to it (the 10-day reading in
  record 0017 came from the host's own logs). The reclaim rows go; the lock shell writes
  one row when granted (label, needs, seconds waited) and one when freed (label,
  seconds held), the rows slice 6 measures.
- The waiting lines: the grant's `timeout` replaces "the lock is still held by X after
  N s; giving up", and the first "waiting for the lock" line names the needs.
- A KILL of the lock shell alone frees the grant at once: the supervisor sees its
  parent go and stops the group, but that stop (TERM, the grace, KILL) can overlap the
  next grant. Today the waiters read the group from the supervisor's events file and
  wait for it. Record 0016 rests the lock's guarantee on each run's quiet evidence, so
  the overlap costs at most a measurement that refuses itself. If the panel wants the
  window closed, the fix is to hand the holder's descriptor to the supervisor, which
  closes it after `reaped`: a change to `supervise.c`, on a card of its own.
- The hand record's path in its `rm -f` line becomes `<state>/held/<token>/untold.<id>`.
- Draining the old lock: a `<state>/lock` directory left by an older harness is not
  seen by the grant. Before the switch merges, wait until `bench.sh lock status` says
  `lock=free` with no waiter; afterwards remove a leftover `<state>/lock` and
  `<state>/queue` by hand.

### The refusal case

"A timing run that was not quiet is still refused": a `baseline put` measured under
`lock run --quiet` (now a `timing` grant), whose quiet check reports `quiet=no`, stores
nothing. It cannot be red against slice 2's lock: the refusal is `not_quiet` in
`bench.sh` and the quiet check in `snap.sh`, which slice 3 does not change, so the case
guards that the move to the grant keeps that path. Its mutant (`not_quiet` that always
says quiet) shows the case can fail.

### Size, and the split

The whole slice is about 2,000 changed lines: about 650 written (grant.c and its cases
about 300, lock.sh's new glue and grant.sh about 200, the reworked lock cases and docs
about 150) and about 1,350 deleted (lock.sh's holder, queue, reclaim and group code
about 550, the check-bench cases and mutants for them about 700, the check-bounded-run
stages about 100). That is past the card's 1,000 lines, so it is split, each part
leaving the gate green:

| Part | What | Changed lines, about |
|---|---|---|
| 3a | grant.c: the carry-over notes, `--wait 0` and its cap, `--status`, the holder file's pid, child and start; `scripts/lib/grant.sh`; their cases and mutants in check-grant.sh. Nothing calls it yet | 450 |
| 3b-1 | the records leave the lock directory: the per-hold directory, the release as their only waiter, the lock run's supervisor events in `TMPDIR`; `bench_lock_group_live` and the waiters' record reads go, with their check-bench and check-bounded-run cases; the KILL-of-the-lock-shell change above | 450 |
| 3b-2 | `lock run --needs` on the grant, `lock status` and `lock.log` on it, the refusal case; the mkdir holder, the queue and the reclaim go, with their cases and mutants | 1,100, about 800 of it deleted |

## Slice 3a: the grant, hardened, with `--status`

Nothing calls the grant yet. What changed in `scripts/lib/grant.c`:

- The state directory is opened once (`O_DIRECTORY|O_NOFOLLOW`) and checked with
  `fstat`; every state file is opened with `openat` on it, with `O_NONBLOCK`, and must
  be a regular file. A fifo planted as a ticket or holder file is skipped. macOS can fail
  an `openat` with `O_CREAT` with `ENOENT` while another process creates or unlinks a
  file in the same directory. A scratch probe with 16 racers and 200 rounds failed 5
  times with `openat` and never with `open` on the whole path, and the burst case showed
  it as "cannot open the guard". So such an open is tried again, at most 100 times.
- `--wait` takes 0 to 999999999; 0 is one try.
- At start-up `SIGALRM` is unblocked and caught, and `SIGCHLD` is set to its default. An
  inherited ignore on INT is kept, both in the grant and in the command (and, since
  [FIX313](FIX313.md), on TERM, HUP and QUIT alike: cases `hup-kept`, `quit-kept` and
  `term-ignored`).
- The holder file holds the set, the grant's pid, the command's pid (0 until it is
  spawned), the time of the grant and the label. A ticket holds the set, the pid, the
  time it asked and the label. Labels are kept on one line, with control characters
  shown as `?`.
- `grant --dir STATE --status [--wait S]` takes the guard and prints
  `held token=T needs=A,B pid=P child=C since=S label=L` for each live holder. Then it
  prints `waiter=SEQ needs=A,B pid=P since=S label=L` for each live ticket, in queue
  order. It removes nothing, and it prints nothing when STATE does not exist.
- `scripts/lib/grant.sh` (`gr_path`) builds it on first use. It sources `supervise.sh`
  and uses the same cache, the same checks and the same key scheme, under the names
  `grant-<key>` and `grant-crc-<key>`.

The new cases in `tests/check-grant.sh`, each with the mutant it refuses:

| Case | What it shows | Mutant it refuses |
|---|---|---|
| fifo-planted | fifos planted as `q.0` and as the holder file of the call's `GRANT_TOKEN` are skipped: the call is granted, and the fifos stay | no-nonblock: no `O_NONBLOCK` (the open blocks); no-regular: no regular-file check (the fifo is read as a holder) |
| token-hex | a live holder file `h.zzzzzzzzzzzzzzzz` with every resource does not let a call with that token pass through | no-hex: the hex check is off |
| wait-zero | `--wait 0` behind a display holder says `timeout` and exits 75 at once | zero-refused: `--wait` must start with 1 to 9 |
| wait-cap | `--wait 1000000000` is refused (64); 999999999 is taken | uncapped: no upper bound |
| first-decision | while a call's `--wait 0` timeout waits on a full event fifo (the helper sees, through kqueue, its ticket made and gone), the guard is held ([FIX315](FIX315.md) changed this case, which now asserts the opposite, and `fifo-planted`, whose ticket is now `q.9`) | first-unguarded: `close(sfd); unguard();` |
| burst-mixed | 5 rounds of 16 timing, display and cpu calls at once: each one exits 0, and the commands' log shows no timing job beside another job and no two display jobs together | burst-no-guard: the guard is never taken |
| alarm-blocked | a call started with `SIGALRM` blocked still times out (75) | alrm-blocked: no unblock |
| alarm-ignored | a call started with `SIGALRM` ignored still times out | alrm-ignored: no handler |
| chld-ignored | a call started with `SIGCHLD` ignored returns its command's status | none: macOS stops auto-reaping an inherited `SIGCHLD` ignore at exec, so that mutant passes too; the reset is for kernels that keep it |
| int-kept | an inherited INT ignore is kept for the command, and a default INT stays default | int-caught: INT is always caught |
| dir-link | a state directory given as a symbolic link is refused (70) | dir-follow: no `O_NOFOLLOW` |
| status | `--status` lists the holder with its pid, its command's pid and its since, then two waiters in queue order. With no waiter left to scan, a planted dead ticket and a planted dead holder file do not show | status-dead: dead files are listed; no-child: the command's pid is never written |
| dir-dot | `--dir <link>/.` and `--dir <link>/..` are refused (64), and nothing is written in the link's target | dir-dot: no check of the last component |
| term-blocked | a holder started with `SIGTERM` blocked passes a TERM on to its command, which ends (143) | term-kept: TERM is not unblocked |
| label-c1 | a label carrying U+009B as UTF-8 (`\xc2\x9b`) and a stray `\x9b` byte shows as `a?b?c` in `--status`, and U+00E9 is kept | c1-utf8: U+0080 to U+009F as UTF-8 are kept; c1-stray: stray bytes 0x80 to 0x9f are kept |
| seq-hardlink | a hard link planted as `seq` makes the call exit 70, and the file it links to keeps its bytes | nlink-ok: no `st_nlink` check |

The last four rows came from the slice 3a review panel. The rules they hold:

- `--dir` must be an absolute path that ends in neither `/` nor a last component `.`
  or `..` (64). `O_NOFOLLOW` guards only the last component, so `<link>/.` reached the
  link's target while `<link>` was refused (70). Links in the components before the last
  are followed, as macOS's `/tmp` is one.
- At start-up `SIGINT`, `SIGTERM`, `SIGHUP` and `SIGQUIT` are unblocked beside
  `SIGALRM`, whatever was inherited, so an inherited mask cannot stop them being sent on
  to the command. One of them that was inherited as ignored gets no handler: the ignore
  is kept (`scripts/lib/grant.c`, `signal_stop`).
- A label shows the C0 and C1 controls as `?`: U+0080 to U+009F encoded as UTF-8 (one
  `?` each), and a byte 0x80 to 0x9f outside a valid UTF-8 sequence. Other valid UTF-8
  is kept.
- A state file opened to be written (the guard, `seq`, `cpu`, a unit, a ticket, a holder
  file) must have exactly one name (`st_nlink` 1) after the `fstat`, or it is refused
  (70), so a planted hard link cannot carry a write to a file elsewhere.

The plan's mixed burst cannot fail the `close(sfd); unguard();` mutant reliably. The
units' own locks keep a timing job apart from every other job even without the guard.
Without it, only a gap of a few microseconds between a ticket's creation and its lock
shows, and a scratch loop of 30 such rounds failed once. So the deterministic
first-decision case refuses that mutant. The burst keeps the exclusion and exit-status
checks, and the no-guard mutant fails it.

## Slice 3b-1: the records leave the lock directory

The lock still works as `scripts/bench/core/lock.sh` describes: the mkdir holder, the
queue and the reclaim stay until 3b-2. What moved and changed:

- The records (`untold.<id>`, group and hand) move from `<state>/lock/` to a per-hold
  directory `<state>/held/<token>/`, `<token>` the hold's `BENCH_LOCK_TOKEN`
  (`bench_lock_hold`, which takes only A-Z, a-z, 0-9 and `-`). `bench_lock_init` makes
  `<state>/held`, mode 0700; `bench_lock_record` makes the hold's directory, mode 0700,
  on its first record. `bench_lock_record`, `bench_lock_untold_live`,
  `bench_lock_untold_reused`, `bench_lock_now`, `bench_lock_later`, `bench_lock_hand_rm`
  and `bench_lock_hand_note` are kept; the readers take the directory from
  `BENCH_LOCK_HOLD`.
- The lock shell's release is the records' only waiter: it waits for this hold's live
  records (saying so, INT, TERM and HUP ignored), then removes the quiet marker, then
  the hold's directory, then the holder file and the lock directory. `lock status`
  shows the holder's live records (`untold=`, `hand=` and the `rm -f` lines), found by
  the holder file's token.
- The lock run's supervisor events go to `TMPDIR`, like any bounded run's.
  `BENCH_BOUNDED_EVDIR` is gone from `lock.sh` and `common.sh`.
- The hand record's `rm -f` line names `<state>/held/<token>/untold.<id>`.

Deleted: `bench_lock_group_live`; the records and the group from `bench_lock_alive`, so
the waiters, the reclaim of a lock with no holder file and `lock status`'s `alive=`
look at the holder's two pids (and an older harness's `child=` group) only; the waiter
lines that named a record ("held by a command under it that could not be stopped",
and the hand record in the waiting line); the records in the `holder=unwritten` line
of `lock status`. The cases and mutants that went with them:

| Check | Gone | Why |
|---|---|---|
| check-bench | mutant `alive-no-record` | `bench_lock_alive` reads no record |
| check-bench | mutant `status-unwritten-no-record` | a lock with no holder file has no token, so no records |
| check-bench | `t_core_id`'s waiter lines: `bench_lock_alive` and both reclaims under a live record, the `holder=unwritten untold=` status line, the reclaim of a lock kept by a stale record | the waiters read no record; the case now asks `bench_lock_untold_live` directly |
| check-bounded-run | `lock kill group`, `lock kill sv126` (the reclaim-after-group cases) and the `lkstand` stand-in | with the supervisor gone too (a KILL of the lock shell's whole group, or a supervisor's 126 with no lock shell left to record it) the lock is now freed while the command may still run, below |
| check-bounded-run | mutant `group-unread` | `bench_lock_group_live` is gone |
| check-bounded-run | `sv 126 nospawn`'s waiter-line check (the hand record named in a waiting line) | the waiters read no record |
| check-bounded-run | `lock zero ids`' `group_live` verdict | `bench_lock_group_live` is gone; the case keeps the record reader and `bench_lock_alive`, which still reads `child=` |

New or moved, each with the mutant that fails it:

| Case | Mutant | Why the case fails |
|---|---|---|
| check-bench `t_core_id`: the release removes `<state>/held/t-own` | `release-hold-kept`: the release's `rmdir` of the hold's directory becomes `:` | the empty directory is left, and the case checks it is gone |
| check-bench `t_core_id`: the record lands in `<state>/held/t-rec`, both directories mode 0700 | `record-not-written` (check-bounded-run) and `record-no-written` | the record is not in the hold's directory, or carries no `written=` |
| check-bounded-run `lock zero ids`: a group record under 00, 01, 007, -1, 0, 1 or x is not live and no `kill` names a group | `untold-zero-accepted`: the reader's `'' \| 0* \| 1 \| *[!0-9]*)` loses `0*` | 00 and 007 are taken as groups, and `kill -0 -- -00` (this shell's group) answers |
| check-bounded-run `lock zero ids`: a holder with `child=` 00, 01, 007, -1, 0, 1 or x is not alive and no `kill` names a group | `alive-zero-accepted`: `bench_lock_alive`'s `'' \| 0* \| 1 \| *[!0-9]*)` loses `0*` | `kill -0 -- -00` and `-01` (`kill(-1, 0)`) answer, so a stale holder naming them is never reclaimed |
| check-bounded-run `lock kill shell`: a KILL of the lock shell alone keeps the lock (`lock status` `alive=yes`, a waiter with a 1 s wait exits 75) while the supervisor stops a command that ignores TERM (`BENCH_STOP_GRACE=4`), and a lock run takes it once the supervisor has gone | `reclaim-ignores-child`: `bench_lock_alive` drops its `child=` test | the waiter reclaims the lock while the command runs and exits 0 |
| check-bench `t_core_id`: `bench_lock_hold` refuses the tokens empty, `.`, `..`, `../esc` and `a/b` (false, `BENCH_LOCK_HOLD` empty) | `hold-any-token`: its `'' \| *[!A-Za-z0-9-]*)` becomes `'')` | the four non-empty tokens are taken, `../esc` naming a directory outside `<state>/held` |
| check-bounded-run `sv 126`, `sv 126 term`, `sv 126 nospawn`, `lock kill sv`: unchanged but for the record's path | as before (`lock-freed-on-126`, `record-not-written`, `release-no-wait`, `hand-not-recorded`, `status-hand-unmarked`, `lost-unread`) | as before |

The plan listed the leading-zero stage for deletion. Its group verdict goes, but the
record and holder verdicts stay: the release still reads the records, and the waiters
still read the holder's `child=` (an older harness's group), so a forged record or
holder under `01` would hold the lock for ever (`kill -0 -- -01` is `kill(-1, 0)`).
3b-2 deletes `bench_lock_alive`, and the holder verdict with it.

Contract changes from the plan's list that this part makes:

- The hand record's path in its `rm -f` line is `<state>/held/<token>/untold.<id>`.
- A KILL of the lock shell alone keeps the lock while its supervisor (the holder's
  `child=`), which sees its parent go, stops the group (TERM, the grace, KILL); the lock
  is reclaimed once the supervisor has exited (`lock kill shell`). The lock is freed
  while the command may still run only when the supervisor is gone too: a KILL of the
  lock shell's whole group, or a supervisor's 126 with no lock shell left to record the
  group. Until 3b-1 the waiters read the group from the supervisor's events file in the
  lock directory and waited for it, which `lock kill group` and `lock kill sv126` pinned;
  those two cases went with that read. The trade-off is
  accepted: record 0016 rests the lock's guarantee on each run's quiet evidence, so the
  overlap costs at most a measurement that refuses itself. The window is closed only by
  a `supervise.c` change (the supervisor holds the hold's descriptor and closes it after
  `reaped`), on a card of its own.
- `lock status`: `alive=` and a `holder=unwritten` line no longer reflect the records;
  a lock held by a dead holder's records alone is no longer shown as held.
- A record left by a KILLed lock shell stays in `<state>/held/<token>/` with nobody to
  read it; remove such a directory by hand once its command is gone. (Since
  [FIX425](FIX425.md) the next lock shell reads it: "What a KILL does now", below.)
- `lock run` now needs a usable `TMPDIR`: its supervisor's events file is made there
  (it was in the lock directory), so with no usable `TMPDIR` `lock run` exits 2
  ("cannot make a temporary file"), and a command that empties its `TMPDIR` can remove
  the events file.
- A KILLed lock shell leaves its supervisor's events file, `bench-sv.<pid>.*`, in
  `TMPDIR` (mode 0600, read by nobody): litter, removed by hand. Before, the reclaim
  removed it with the lock directory.
- Trees on different commits must not share one `BENCH_STATE` across this switch: a
  3b-1 tree writes its records to `<state>/held/<token>/`, an older one to
  `<state>/lock/untold.*`, and neither release waits for the other's, which the no-holder
  reclaim then deletes. Drain the lock (no hold, no record) before upgrading.

## Slice 3b-2: the bench lock runs on the grant

`bench.sh lock run [--quiet] [--needs WORDS] <label> -- <command>` asks the grant for
its set: no `--needs` asks for `cpu`, `--quiet` adds `timing`, and every call passes
`--cpu "${BENCH_LOCK_CPU:-1}"` and `--wait "$BENCH_LOCK_WAIT"`. The grant's state is
`<state>/grant` (mode 0700, made by `bench_lock_init`; the path is built from the
state directory's physical path, so it never ends in `/`, `.` or `..`). `lock run`
becomes the grant (`exec`), and the grant runs the internal command
`bench.sh lock held`, the lock shell: it writes the `lock.log` row and the quiet
marker, runs the command under the supervisor as before, and its release writes the
freed row. `scripts/lib/grant.sh` is sourced (`bench_grant`) only in `lock run`,
`lock status` and `need_lock`'s probe, before any bounded run of that shell, and
`BENCH_SV` is cleared after it so `bench_sv` sources `supervise.sh` afresh.

- Re-entry: `lock run` gives the grant `GRANT_TOKEN=$BENCH_LOCK_TOKEN` and drops a
  caller's own `GRANT_TOKEN`. The lock shell of a pass-through (its `GRANT_TOKEN` is
  the caller's `BENCH_LOCK_TOKEN`) writes the quiet marker with `--quiet` when no live
  one is there and becomes the command. A nested `lock run` has no watcher.
- `need_lock` (a `baseline put` or `drift`) asks the grant whether its hold covers
  `timing` (`bench_lock_covers`: `--wait 0`, `true` as the command, the
  `passthrough` or `refused` event read back from a regular file): covered, it marks
  and goes on in place; not covered, 69; no hold, it becomes `lock run --quiet`.
  An older tree's hold of the caller's (`bench_lock_old_mine`) covers every
  resource without asking the grant: the old lock is the whole host (review
  round 3).
- The waiting line: the grant's events go to a file in `TMPDIR` that is unlinked at
  once; a watcher reads it as its standard input (no write of the grant's can stall
  on a regular file). At the first `waiting` it prints one line,
  `waiting for the lock (needs <words>) held by <label> (pid <grant>, since <UTC>)`,
  with `, behind <n> earlier waiter(s)` when there are any, and ends; it ends silently
  at any other first event, when the grant has exited, and at the latest the wait plus
  30 s after it started. It sends no signal. A grant that has exited but is not yet
  reaped (a zombie) counts as gone (`bench_pid_running`; a `ps` that gives no answer
  ends it too, which is safe since it only prints): the grant exits with no event on
  64, 70 and 78 and on an early signal, and a caller that reads the lock run's output
  to EOF before it reaps it (dash's `$(...)`, Python's `capture_output`) would wait
  for ever on a watcher that kept that output open (review round 1: security I2,
  correctness I1).
- `lock status` lists a records directory no live grant holds as `stale=` only when
  its name is of A-Z, a-z, 0-9 and `-` (the tokens `bench_lock_hold` takes); any other
  name is never printed, so a name with a newline cannot forge a status line (review
  round 1: security N2).
- The bridge to the mkdir lock, for the switch only (review round 1: security I1).
  An older tree on the host takes the lock by making `<state>/lock` with a holder
  file and never looks at the grant, so the two generations exclude each other through
  that directory while the bridge lasts. The lock shell, before its `granted` row,
  takes `<state>/lock` as the older tree does (mkdir, then a holder file written to a
  temporary name and linked into place): `label=`, `pid=` the lock shell, `child=` the
  grant, `start=`, `token=` the grant's token. A 3b-1 tree takes it as held while either
  pid lives and never reclaims it meanwhile; the release removes it, with the
  directory. Under an older tree's hold (`<state>/lock` holds a live holder whose
  `token=` is the caller's `BENCH_LOCK_TOKEN` and names no grant hold:
  `bench_lock_old_mine`), `lock run` passes straight through, as the older tree does
  (the quiet marker with `--quiet`, then `exec`), without asking the grant, so
  `BENCH_LOCK_TOKEN` keeps the outer token for every call nested under it, of either
  tree (review round 2). Otherwise, before it asks the grant, `lock run` waits, at
  most `BENCH_LOCK_WAIT` seconds, then 75, while `<state>/lock` holds a live holder
  that is neither its own (its `token=` is the caller's `BENCH_LOCK_TOKEN`) nor a lock shell's (its token names
  a live grant hold: those are waited for in the grant's queue), with one waiting line
  naming it. "Live" is the 3b-1 reader's rule, `bench_lock_alive` of
  `refs/remotes/origin/task258-lock3b1` (`bench_lock_old_live`): `pid=` or `child=`
  answers `kill -0`, or `child=` names a process group with a member; a directory with
  no holder file yet counts as held for 10 s from when it is first seen (3b-1's
  `BENCH_LOCK_GRACE` default). That wait starts the one bound: its start is the
  "asked" time, and the grant and its watcher get only what is left of
  `BENCH_LOCK_WAIT` (review round 2, N1). The lock shell then takes the directory,
  waiting for a live holder until the same bound (the older tree may take it in
  between; then 75), and removes a dead holder's directory as 3b-1 does (under `<state>/reclaim.<token>`,
  with its "reclaimed a stale lock" line and `lock.log` row). While the bridge lasts,
  two grants that could share the host (a `display` and a `cpu` one) run one after the
  other: the second lock shell waits for the first's holder. Removing the bridge (its
  functions `bench_lock_old_*` and `bench_lock_caller_holds`'s older arm,
  `BENCH_LOCK_GUARD` (the reclaim guard: its reset when `lock.sh` is sourced and its
  `rmdir` in `bench_lock_release`), the cases `t_lock_bridge` and `t_lock_bridge_zero`
  and their eleven mutants, the `MARKED` line in check-bounded-run) needs a card of its
  own, once no tree on the host runs the mkdir lock. [FIX324](FIX324.md) gives it a
  clock: each meeting with an older tree's holder (a `lock run` or lock shell of this
  tree that waits for it or runs under it) appends a dated line to
  `<state>/bridge.log`, `lock status` prints the last as `bridge-older=<UTC>` (no line:
  never), and the removal card is due once it shows no older holder for 7 days (record
  0017, "Amendment: the bridge"). The clock is necessary, not sufficient (FIX324 review
  round 1, security I2): `bridge.log` records meetings only, not every use (an older
  tree that takes and frees `<state>/lock` while no `lock run` of this tree starts, or
  while a lock shell of this tree holds it, leaves no line, and no older tree writes
  the file); a missing, emptied or reset `bridge.log` is no evidence that no older tree
  runs; and the removal also needs a positive check, when the card is worked, that no
  checkout, worktree or `git archive` extract on the host still runs a `lock.sh` from
  before 3b-2 (one that still defines `bench_lock_acquire`). The removal also takes
  FIX324's additions: `bench_lock_old_records`, `bench_lock_old_recs_live`,
  `bench_lock_old_where`, `bench_lock_old_met`, `bench_lock_status_bridge`,
  `bench_lock_word`, `bench_lock_old_holder` (the one reader of the holder file; since
  [FIX425](FIX425.md) `bench_lock_command` reads it too, before it starts a hold's
  command, and that check needs its replacement first: FIX425, "What stays open"),
  `bench_lock_hand_rm` as the bridge line uses it, the `bridge=held`, `lock=waiting`
  and `bridge-older=` lines of `lock status` (with their `alive=unknown
  holder=not-regular` form for a holder file that is not a regular file, and the
  `hand=<ids>` field with the `hand=<id> rm -f '<state>/lock/untold.<id>'` lines that
  follow it), `bridge_pre`, `bridge_unfifo` (once `t_lock_release_fifo`, which uses it
  too, has another), the cases `t_lock_bridge_status` and
  `t_lock_bridge_log`, FIX324's fourteen mutants (the thirteen of round 1 and
  `bridge-holder-read-any`), and the entry `check-bench.sh|CHECK_BENCH_REQUIRE` of the
  unforced list in `tests/check-require-guards.sh` (the pre-3b-1 guard of
  `t_lock_bridge`). And [FIX336](FIX336.md)'s: `bench_lock_old_kept`,
  `bench_lock_old_parse`, `bench_lock_old_eperm` with its `MARKED` line in
  check-bounded-run, `BENCH_LOCK_OLDKEEP`, `BENCH_LOCK_OLDGONE`, `BENCH_LOCK_OLDBAD`
  and `BENCH_LOCK_OLDNONE`, the case
  `t_lock_bridge_dead_records` with its helper `dead_records_lock` (its sub-cases
  `pidblank`, `pidtwo`, `dup2`, `svdupfield`, `nulfield`, `nullead`, `nulsplit`,
  `dup2b`, `grpother`, `svlead` and `start=?` included), and its fifteen mutants
  (`dead-records-refused`,
  `dead-records-unproven-gone`, `dead-records-empty-kept`, `dead-records-tmpname`,
  `dead-records-oddname`, `dead-records-eperm-gone`, `dead-records-last-spawned`,
  `dead-records-reclaim-unnamed`, `dead-records-untold-dup`, `dead-records-nul`,
  `dead-records-reread`, `dead-records-untold-pidcount`, `dead-records-untold-group`,
  `dead-records-unknown-line`, `dead-records-start-unknown`). And [FIX493](FIX493.md)'s:
  the case `t_lock_hold_ends` with its helpers `hold_ends`, `hold_mine`, `hold_where`,
  `hold_look` and `old_hold`, and its mutants `hold-one-look` and `hold-same-text`. And
  [FIX301](FIX301.md)'s mutant `bridge-any-token`, with the last lines of `t_lock_tokens`
  (the older tree's holder) that catches it.
- `lock status` parses `grant --status`: `label=` is the rest of the line, every other
  field its first match before it (labels may hold any byte but the controls and need
  not be valid UTF-8). One `lock=held label= pid= child= alive=yes since= needs=` line
  per grant (`pid` the grant, `child` the lock shell, `since` in UTC), with the hold's
  `untold=`, `hand=` and `rm -f` lines as before; then `waiter=<n> label= pid= since=
  needs=` per live ticket in grant order. `lock=free` when no grant is held. Since
  FIX324 it also reads the bridge: first a `bridge=held label= pid= child= since=
  alive=` line (with `records=<n> untold=<the recorded pids that may still run, or
  none>`, and the `rm -rf` only with `alive=no` and `untold=none`, for a pre-3b-1
  tree's records) while an older tree's holder in `<state>/lock` makes every `lock run`
  wait, and then no `lock=free`; a grant whose lock shell has not taken `<state>/lock`
  is `lock=waiting ...` (its command has not started); and last `bridge-older=<UTC>`
  once a lock shell on this state has met an older tree's holder.
- `lock.log`: `<UTC> granted label=L needs=a,b waited=S token=T` and
  `<UTC> freed label=L held=S token=T`.
- `BENCH_BOUNDED_STARTED` (its only user was `bench_lock_started`) is gone from
  `common.sh`.

Deleted from `lock.sh`: `bench_lock_enqueue`, `bench_lock_unqueue`, `bench_lock_head`,
`bench_lock_waiter_running`, `bench_lock_acquire`, `bench_lock_holder`,
`bench_lock_write`, `bench_lock_started`, `bench_dir_id`, `bench_lock_mine`,
`bench_lock_reclaim` (with its `rm` of `untold.*` and `bench-sv.*`),
`bench_lock_alive` (the older harness's `child=` group check), the directory
`<state>/lock`, `<state>/queue`, `BENCH_LOCK_POLL`, `BENCH_LOCK_GRACE`, and
`BENCH_LOCK_GUARD`'s line in `bench.sh`'s exit trap. `BENCH_LOCK_GUARD` itself stays
in `lock.sh` as the bridge's reclaim guard (`<state>/reclaim.<token>`, which
`bench_lock_old_reclaim` makes and removes and `bench_lock_release` removes), and goes
with `bench_lock_old_*` (Removing the bridge, above). The cases and mutants that went
with them:

| Check | Gone |
|---|---|
| check-bench | cases `t_lock_reclaim`, `t_lock_guard`, `t_lock_stall`, `t_lock_fifo`, `t_lock_order`, `t_lock_dead_waiter`, `t_lock_queue_reentry`, `t_lock_zombie_waiter`, `t_lock_stall_place`, `t_lock_ticket_back`, `t_lock_own_pid`, `t_lock_queue_fifo`, `t_lock_ps_fails`, `t_lock_ps_tmp`, `t_lock_queue_link`, and their helpers (`stall`, `tickets`, `ticket_of`, `order`, `serial`, `clockshim`, `unfifo`, `psshim`) |
| check-bench | mutants `lock-not-exclusive`, `holder-replaced`, `reentry-any-token`, `reclaim-guard`, `bare-no-grace`, `queue-no-ticket-check`, `queue-by-pid`, `queue-ticket-left`, `queue-dead-kept`, `queue-zombie-alive`, `queue-own-pid-kept`, `queue-fifo-head`, `queue-fifo-status`, `queue-ps-fail-dead`, `queue-ps-empty-dead`, `queue-ps-head`, `queue-ps-tmp`, `queue-zombie-status`, `queue-link-head`, `queue-link-status`, `queue-backoff-new-key`, `queue-back-new-key` |
| check-bench | `BENCH_LOCK_GRACE` in the leading-zero and digit-cap loops (no longer read) |
| check-bounded-run | the marked reason "the lock: its holder group still has a member" (its line went with `bench_lock_alive`); the lint mutants `marker-reason-twice`, `marker-one-less`, `marker-moved` and `marker-appended` now use the records' marked line; `lock kill sv`'s `child=` check (child= is the lock shell now) |
| check-bounded-run | from the 3b-1 rework: `lock zero ids`' `alive=` verdict and its mutant `alive-zero-accepted` (the record verdict and `untold-zero-accepted` stay) | `bench_lock_alive` is deleted; no holder's `child=` is read |
| check-bounded-run | from the 3b-1 rework: the case `lock kill shell` (the `shell` mode of `sv_lockkill`) and its mutant `reclaim-ignores-child` | it pinned the mkdir holder kept while its supervisor stops the group and then reclaimed; the grant frees the set once it reaps the lock shell, and nothing is reclaimed (What a KILL does now, below) |

The grant's own cases (`tests/check-grant.sh`) hold what the deleted queue cases held:
arrival order, a dead waiter's ticket, fifos and links in the state, the wait bound.

Reworked or new, each with the mutant that fails it:

| Case | Mutant | Why the case fails |
|---|---|---|
| check-bench `t_lock_exclusion` (one cpu unit): the waiter names its needs and the holder | `watch-silent`: the watcher's line is `:` | no waiting line |
| check-bench `t_lock_exclusion` | `grant-dir-slash`: `--dir` ends in `/` | the grant refuses it (64), nothing runs |
| check-bench `t_lock_tokens`: a token of 16 hex digits; a nested call passes through with one granted row; one that needs more is 69; a forged, stale or empty token and a caller's `GRANT_TOKEN` naming the live holder each wait (75) | `grant-token-kept`: `unset GRANT_TOKEN` is `:` | the `GRANT_TOKEN` intruder passes through and runs |
| check-bench `t_lock_tokens` | `passthrough-as-hold`: the lock shell's pass-through test is `false` | the nested call writes a second granted row |
| check-bench `t_lock_needs`: no `--needs` is cpu; `--quiet --needs display` is `timing,display`; a bad word and a bad `BENCH_LOCK_CPU` are 2 before anything runs; `BENCH_LOCK_CPU=3` on a state of 1 is 78; a label with blanks, ` pid=`, ` label=` and a byte 0xff, given to the grant directly, shows whole with the grant's pid | `quiet-no-timing`; `cpu-not-passed` (`--cpu 1`); `needs-unchecked` (the word passes on: the grant's 64); `status-label-last` (`label=` from its last match) | needs without timing; no 78; status 64, not 2; the label loses its head |
| check-bench `t_lock_needs` (round 1): that 78 reaches a `dash -c 'o=$(sh bench.sh lock run ...)'` caller, run bounded at 15 s, and a Python `subprocess.run(capture_output=True, timeout=10)` caller within 4 s | `watch-zombie-alive`: the watcher loops on `bench_pid_alive` (kill -0) again, with no bound | the zombie grant answers kill -0: the dash caller is still there at 15 s, and Python times out |
| check-bench `t_lock_needs` (round 1): a `held/` directory named `x<newline>lock=held label=forged` is not listed | `stale-raw-name`: the listing's `bench_lock_hold ... \|\| continue` becomes `\|\| :` | the forged line shows in `lock status` |
| check-bench `t_lock_stop` (round 1): an INT to the lock shell alone (`lock status`'s `child=`) under `lock run --quiet` exits 130, writes the `freed` row, removes the quiet marker, frees the lock and leaves no grandchild | `int-trap-gone`: `bench.sh`'s `trap 'bench_on_signal 130' INT` is `:` | the lock run exits 129, not 130 (on the host it was run on; the release then ran by another trap): without the case the mutant passed `t_lock_stop`, `t_lock_giveup` and `t_quiet_marker` (the group INT accepts 130 or 143), and check-bounded-run's `lock run int` sends INT to the grant, which sends TERM |
| check-bench `t_lock_bridge` (round 1): on one scratch `BENCH_STATE` beside the older tree (`git archive` of `refs/remotes/origin/task258-lock3b1` when git has it, else of the parent of the newest commit that took `bench_lock_acquire` out of `lock.sh`, found by `git log -S`; that ref went with 3b-1's squash-merge, so the `log -S` fallback is what resolves now: the parent of 3b-2's merge commit (#1113), a `lock.sh` with the mkdir lock; skipped where git gives neither, a failure under `CHECK_BENCH_REQUIRE=1`): the older tree holds, a lock run of this tree says it waits for that holder, holds no grant meanwhile and exits 75 without running, then runs once it is free; this tree holds a `display` grant, the older tree's lock run names it and gives up (75) without running, then `<state>/lock` is gone and the older tree's lock run runs | `bridge-no-prewait`: `lock run`'s `bench_lock_old_wait` is `:`; `bridge-no-holder`: the lock shell's `bench_lock_old_take` is `:` | `lock status` shows the waiter's grant held while the older tree holds; the older tree's lock run runs beside this tree's hold |
| check-bench `t_lock_giveup`: the waiting line with needs and holder, the grant's "the wait bound passed" and 75; a TERMed waiter exits 143, runs nothing and is not listed | `watch-silent` | as above |
| check-bench `t_lock_queue_status`: the holder and three waiters (timing, display, cpu) in grant order with `needs=`; `lock.log` one granted and one freed row per hold | `log-no-granted`, `log-no-freed` | the row counts are wrong |
| check-bench `t_put_refused` (the plan's refusal case): a `baseline put` under `lock run --quiet` whose run was not quiet stores nothing, ran under the timing grant, and passed through it | `not-quiet-says-quiet`: `not_quiet` ends in `false` | the set is stored |
| check-bench `t_quiet_marker`: an inner `--quiet` call under a `cpu` hold is 69; under a `timing` hold it writes the marker | `marker-not-written`, `marker-not-removed` (as before, on the new lines) | as before |
| check-bench `t_core_id`: lock status shows a live grant's records | `release-hold-kept` and the records' mutants, as before | as before |
| check-bounded-run `lock run int`: an INT to the lock run (the grant) exits 143 | as before | as before |
| check-bounded-run `lock kill sv`: the second and third lock runs ask for `exclusive` | `lost-unread`, as before | as before |

Contract changes, each to be said again in the pull request:

- New exit codes from the grant pass through: 69 (a nested call that needs more than
  its holder holds, refused at once; a `baseline put` or `drift` under a hold without
  `timing` too), 70 (the grant's state cannot be used), 78 (`BENCH_LOCK_CPU` differs
  from the count the state records; since FIX323, from the count of the holds of cpu
  units running now or of an older tree's call waiting for them, and only while they
  run or wait).
- `BENCH_LOCK_POLL` and `BENCH_LOCK_GRACE` are read no more; `BENCH_LOCK_CPU` is new
  (1 to 16, default 1). Until slice 4 every caller (`test.sh`, `pins.sh`,
  `coverage.sh`, `mfx.py`) asks only for `cpu`, so a default of 2 would let a gate
  share the host with metalfx-report's timed runs and two `pins.sh` runs share the
  display (review round 1, correctness N2). With 1, two `cpu` jobs never run at once,
  today's one holder; slice 4 raises the default to 2 once the callers declare
  `display` and `timing`. Since FIX323 that holds while no lock run sets
  `BENCH_LOCK_CPU`: one that sets it to N and is granted keeps N in force, and
  default lock runs share the host N at a time until no cpu unit is held
  ([FIX323.md](FIX323.md)).
- The bridge (above): while it lasts, `<state>/lock` holds the lock shell's
  old-format holder for each hold, `lock run` waits (75 past `BENCH_LOCK_WAIT`) for an
  older tree's live holder before it asks the grant, the lock shell can exit 75 when an
  older tree takes the directory first and keeps it past the wait, or 70 when it cannot
  make the directory or write its holder file, and `lock.log` gets 3b-1's "reclaimed a
  stale lock" row when it removes a dead older holder.
- A TERM, HUP or INT sent to the lock run's pid (the grant) reaches the lock shell as
  TERM: the lock run exits 143 (it was 129 for HUP and 130 for INT). An INT to the
  process group (Ctrl-C) reaches the lock shell twice, as its own INT and as the
  grant's TERM, and it exits 130 or 143 by whichever trap runs first (it was 130);
  check-bench `t_lock_stop` takes either.
- `lock status`: `alive=` is always `yes`, `needs=` is added, `child=` is the lock
  shell (it was the supervisor), several `lock=held` lines can show, `holder=unwritten`
  is gone, and a waiter line carries `needs=`.
- `lock.log`: the reclaim rows go; one granted and one freed row per hold.
- The waiting lines: the grant's "grant: the wait bound passed" replaces "the lock is
  still held by X after N s; giving up", and the one "waiting for the lock" line names
  the needs.
- A KILL of the lock shell frees the grant at once (the supervisor sees its parent go
  and stops the group, which can overlap the next grant). A KILL of the lock run's pid
  (the grant) alone frees it at once too, while the lock shell runs its command on.
  [FIX314](FIX314.md) changed both: see "What a KILL does now" below.
  Record 0016's quiet evidence covers both, as slice 3b-1 says.
- The tokens are the grant's, 16 hex digits (they were `t-<pid>-<time>-<random>`).

What a KILL does now. The grant holds the set by flocks of its own process and frees
it when that process ends or when it has reaped the lock shell, whichever comes
first; no supervisor and no record holds it. A KILL of the lock shell: the grant reaps
it (137) and, since [FIX314](FIX314.md), stops the lock shell's group before it frees the
set, so the supervisor finishes its stop of the command's group (TERM, the grace, KILL)
first and no next grant overlaps it. A KILL of the grant (the lock run's pid): the set is
free at once. Since FIX314 the grant's watcher then KILLs the lock shell and its
supervisor, nothing is released, and the command, in a group of its own, runs on; since
[FIX425](FIX425.md) its group is on record from before its start, and the lock shell of
the next `lock run` waits while that group, or any group in a KILLed hold's records, has
a member (the group that it was itself called from excepted). When a
TERM to the lock shell's group has ended the watcher before, the lock shell lives on,
finishes its stop of the command (KILL after the grace) and then releases (its lock.log
row, the quiet marker, its records). Where no lock shell is left to release, the hold's
records stay in `<state>/held/<token>/`, and the lock shell of each later `lock run`
waits, within its `BENCH_LOCK_WAIT`, while a group they name has a member, the group
that it was itself called from excepted. `lock status`
lists such a directory as `stale=<token> untold=<pids or none> rm -rf '<path>'` (case
`t_lock_needs`, mutant `stale-unlisted`). One that holds only the command's own record
(`cmd.<pgid>`) is listed while that command runs; once it has ended the line is left
out, and the next lock shell removes the record and the directory. One with an
`untold.*` record stays: remove it by hand once its commands are gone (`untold=none`).

Draining the old lock: the grant does not see a `<state>/lock` directory or a
`<state>/queue` left by an older harness, nor the records an older harness wrote in
`<state>/lock/untold.*`. Before this part merges, wait until `bench.sh lock status`
says `lock=free` with no waiter; afterwards remove a leftover `<state>/queue` by hand,
never `<state>/lock` while the bridge lasts (a dead holder's directory is reclaimed
by the next lock shell, a live one is a hold). A 3b-1 tree and this one exclude each
other through the bridge above, so they may share one `BENCH_STATE` across the
switch. A 3a-era nested
`bench.sh` still writes its records to `<state>/lock/untold.*`, which no release of
this code waits for, so a tree older than 3b-1 still gets a `BENCH_STATE` of its own.

Review round 2 (correctness I1 and I2, security I1, notes N1 and N3):

- A lock run nested under an older tree's hold no longer waits for its own ancestor.
  Before, the first lock run of this tree under it took a grant hold of its own, and
  its lock shell exported that grant's token as `BENCH_LOCK_TOKEN`, so the next level
  (of either tree) saw the older holder's token differ from its own and waited for it
  until `BENCH_LOCK_WAIT`, then 75. Now `lock run` passes straight through before it
  asks the grant (`bench_lock_old_mine`, above), and the token stays the outer one
  all the way down. The lock shell's own check of the caller's older holder
  (`bench_lock_old_take`'s `BENCH_LOCK_OLDOWN` line) stays for a nested call whose
  grant was KILLed, while `<state>/lock` still counts as held (the killed-grant row of
  the call-site table).
- One wait bound: the pre-wait's start is the "asked" time, and the grant and the
  watcher get `--wait` of what is left of `BENCH_LOCK_WAIT` (it was the whole wait
  again after the pre-wait). A pre-wait that did not wait leaves the whole wait, so a
  second that ticks over between the clock's reads (whole seconds) never turns a
  `BENCH_LOCK_WAIT=1` into the grant's `--wait 0`, which refuses with no waiting line
  (the first full run of round 2 failed `t_lock_tokens` so); one that did wait leaves
  at least 1 s.
- The bridge's directory is marked from the `mkdir` on (`BENCH_LOCK_BRIDGE=made`,
  with the holder's temporary file named in `BENCH_LOCK_OLDTMP`), so a signal
  between the `mkdir` and the holder file's `ln` still frees it: the release removes
  that temporary file by its name, then the directory when it is empty. A holder
  file is removed only when it carries this hold's token. A signal between the
  `mkdir`'s return and the assignment that follows it still leaves the directory,
  which the next taker reclaims after the 10 s grace.

New cases in check-bench `t_lock_bridge`, each with the mutant that fails it:

| Case | Mutant | Why the case fails |
|---|---|---|
| under the older tree's hold, old -> new -> new and old -> new -> old each end at once (under `BENCH_LOCK_WAIT=8`) with status 0, no `granted` row, and the outer token at every level | `bridge-token-replaced`: `lock run`'s `if bench_lock_old_mine; then` is `if false; then` | the call goes to the grant, which replaces the token: the innermost call waits for its own ancestor and exits 75 |
| one level of this tree under the older tree's hold runs at once, with the outer token | `bridge-no-oldown`: `bench_lock_old_busy`'s `BENCH_LOCK_OLDOWN=1` is `:` | the caller's own older holder is taken for a stranger's: even one level waits and exits 75. (The correctness report put this mutant on `bench_lock_old_take`'s `[ -z "$BENCH_LOCK_OLDOWN" ] \|\| return 0`; with the pass-through, `lock run` no longer reaches that line under an older hold, so the mutant moved to the line both read) |
| an older-format holder whose `pid=` and `child=` have exited is reclaimed by the next lock run: status 0, a `reclaimed a stale lock` row in `lock.log`, `<state>/lock` gone | `bridge-no-reclaim`: `bench_lock_old_take`'s `if bench_lock_old_reclaim ...; then continue; fi` is `:` | the lock run waits for the dead holder and exits 75, and the directory stays |
| a grant of the test's own holds the set and the older tree holds for 3 s: a lock run with `BENCH_LOCK_WAIT=4` waits for the older holder, then gives up (75) within 4 s and 2 | `bridge-wait-twice`: the grant's `--wait "$_ru_left"` is `--wait "$_ru_wait"` | it gives up after about 7 s |

The mutant `bridge-no-prewait` names the pre-wait's new line (`bench_lock_old_wait
"$_ru_set" "$_ru_wait" "$_ru_t0"`).

Known limits of the bridge, left as they are (review round 2):

- `bench_lock_old_reclaim` deleted the `untold.*` and `bench-sv.*` records a pre-3b-1
  tree keeps inside `<state>/lock` once `pid=` and `child=` are dead, as 3b-1's own
  reclaim does; a tree older than 3b-1 gets a `BENCH_STATE` of its own (security N4).
  Since FIX324 such records keep `<state>/lock` held and nothing removes them but a
  person ([FIX324](FIX324.md)).
- `bench_lock_old_take` does not check the directory's inode again after its `ln`, as
  the older maker does: a lock shell stalled over 10 s between `mkdir` and `ln` while
  an older caller reclaims and remakes the directory ends in a 70, never a double hold
  (security N5).
- The lock shell's wait in `bench_lock_old_take` prints no waiting line before its 75
  (the watcher ends at the first event, `granted`), so a display and a cpu hold
  serialized through the bridge wait silently (correctness N2).
- `bench_lock_old_busy`, `bench_lock_old_reclaim` and `bench_lock_old_free` follow a
  `<state>/lock` that is a symlink to a directory and `rm -f` inside it, as 3b-1's
  reclaim does (same user; correctness N5).

Review round 3 (correctness B1, I1 and I2, security I1, notes correctness N5 and
security N5). Every finding of rounds 1 to 3 is one class: this tree decides "does
the caller hold a lock" in several places, and each place had to be taught on its
own that an older tree's live hold carrying the caller's token is a hold. Round 2
taught `lock run`; `bench_lock_covers` and `bench_lock_record` were missed. The
class is now fixed in one place:

- `bench_lock_caller_holds`: true when the caller holds a lock of either
  generation, the grant hold `BENCH_LOCK_TOKEN` names (`bench_lock_token_held`) or
  an older tree's live hold in `<state>/lock` whose `token=` is the caller's
  (`bench_lock_old_mine`). An older hold covers every resource.
- `bench.sh drift` and `baseline put` under an older tree's hold no longer go
  round for ever (`need_lock` -> `lock run --quiet` -> the pass-through's `exec`
  -> `need_lock`): `bench_lock_covers` takes the older hold as covering `timing`
  (B1).
- After a supervisor 126 under old -> new, `bench_lock_record` writes
  `<state>/held/<the outer t- token>/untold.<id>`, the record 3b-1 writes and the
  older lock shell's release waits on; it refused the older token before (I1).
- Comments: lock.sh's resets of `BENCH_LOCK_BRIDGE` and `BENCH_LOCK_OLDTMP` are
  load-bearing (security N5), and `bench_lock_old_take`'s `BENCH_LOCK_OLDOWN` return
  is not reached from a normal flow (correctness N5).

Every place in `scripts/bench/` and in the scripts that call `bench.sh` that reads
`bench_lock_token_held`, `BENCH_LOCK_TOKEN` or `BENCH_LOCK_OWNED`, and what it means:

| Call site | Means | Decision |
|---|---|---|
| `bench_lock_covers` (`need_lock`'s probe) | the caller holds a lock that holds `<needs>` | the predicate; an older hold returns 0 without the grant, a grant hold asks the grant (changed, B1) |
| `bench_lock_covers` in a command whose grant was killed (FIX301) | the command runs on with the token of a hold that is gone, and the hold's `h.<token>` file is left, unlocked, until a call that asks the grant for units removes it. What follows depends on one thing, whether `<state>/lock` still counts as held: whether the lock shell's pid, the grant's pid or the process group that the grant led answers `kill -0` (`bench_lock_old_live`). As a rule none does once the killed grant is reaped, since its watcher KILLs the lock shell and its supervisor too ([FIX314](FIX314.md)); [FIX301](FIX301.md) lists the traces, with the ones in which one does | dead holder: each probe returns 1; `need_lock`'s `lock run` takes a grant hold of its own and reclaims `<state>/lock`; nothing keeps an outsider out, who is granted at once beside the command: the overlap that record 0016 leaves to the quiet evidence. Still held: a probe returns 1 while the file is there and 0 after that, through the older arm; `need_lock`'s `lock run` passes straight through with the old token; an outsider waits for the directory, and is told that the holder is in an older tree's; with no older tree running, `<state>/bridge.log` gets `met an older tree's holder` lines |
| `bench_lock_record`, its branch after `BENCH_LOCK_OWNED` | the caller holds a lock its records can keep | the predicate (changed, I1) |
| `bench_lock_record`, `[ -n "${BENCH_LOCK_TOKEN:-}" ] \|\| return 0` | a token to resolve the state directory for | kept: no token, no lock, nothing to record |
| `bench_lock_record`, `BENCH_LOCK_OWNED = 1` | this process is the lock shell | kept: its own hold, `BENCH_LOCK_MINE` |
| `bench_lock_run`, `if bench_lock_old_mine` | the older arm itself: pass straight through | kept: a grant hold must reach the grant, which passes it through or refuses it (69) |
| `bench_lock_run`, `GRANT_TOKEN=$BENCH_LOCK_TOKEN` | re-entry into this exact grant hold | kept |
| `bench_lock_run`, `if bench_lock_token_held` (no watcher) | this exact grant hold: the grant never waits | kept (an older hold has passed through above) |
| `bench_lock_held`, `GRANT_TOKEN = BENCH_LOCK_TOKEN` | the grant's pass-through of this exact hold | kept |
| `bench_lock_held`, `BENCH_LOCK_OWNED=1`, `BENCH_LOCK_TOKEN=$GRANT_TOKEN` | becoming the holder | kept |
| `bench_lock_old_busy`, `token=` against `BENCH_LOCK_TOKEN` | the definition of the older arm (after the liveness test) | kept |
| `bench_lock_old_other`, `bench_lock_token_held` of the holder's token | that holder is a lock shell of a grant hold | kept: the holder's token, not the caller's |
| `bench_lock_old_mine`, `! bench_lock_token_held` | the caller's token is not a grant hold | kept: part of the predicate |
| `bench_quiet_mark` and `bench_quiet_clear`, `BENCH_LOCK_OWNED`; the marker's `hold=$BENCH_LOCK_TOKEN` | this lock shell's own marker; the marker names the hold it was written under | kept: under an older hold the marker names the `t-` token, as 3b-1's does |
| `bench_lock_release`, `BENCH_LOCK_OWNED` | this process is the lock shell | kept |
| `scripts/test.sh`, `scripts/coverage.sh`, `scripts/pins.sh` `lock_self`, `scripts/metalfx-report/mfx.py` `lock_self`: `BENCH_LOCK_ENTRY=<label>` and a non-empty `BENCH_LOCK_TOKEN` | the return trip from its own `lock run` | kept: the pass-through under an older hold keeps both, as 3b-1's pass-through does. `test.sh`'s `gate_lock_shell=$PPID` is then the older tree's process, as in 3b-1; `test.sh` and `pins.sh` are not this card's |

New cases in check-bench `t_lock_bridge`, each with the mutant that fails it (each
mutant was run alone on `t_lock_bridge` and fails it, before the full runs):

| Case | Mutant | Why the case fails |
|---|---|---|
| `bench.sh drift <case> <commit>` under the older tree's `lock run` ends within 20 s with the adapter's status (2, `no adapter nosuchadapter`) and takes no grant | `covers-no-old-hold`: `bench_lock_covers`'s `bench_lock_token_held ... \|\| return 0` is `\|\| return 1` | the drift goes round through `lock run` until the case reaps it (143) |
| a record under old -> new (`lock run` of the older tree, then of this one) leaves `held/<the outer t- token>/untold.<id>` | `record-no-old-hold`: the record's `elif bench_lock_caller_holds` is `elif bench_lock_token_held "${BENCH_LOCK_TOKEN:-}"` | "cannot record pid ...: the lock BENCH_LOCK_TOKEN names is not held here", and no record |
| `bench_lock_old_take`, called alone with `mktemp` shadowed by a function that fails, dies 70 and `<state>/lock` is gone | `bridge-made-unmarked`: `BENCH_LOCK_BRIDGE=made` is `:` | the free returns at once and the directory stays |
| the dead-holder case again with `BENCH_LOCK_TOKEN` the dead holder's token (`t-1-2-3`): status 0, a `reclaimed a stale lock: label=deadmine` row, the command's token 16 hex digits, `<state>/lock` gone | `bridge-token-before-live`: `bench_lock_old_busy`'s `bench_lock_old_live ... \|\| return 1` also lets a matching token through (the token test before the liveness test) | the lock run passes through with the dead token: no reclaim row, the directory stays |

The panel on the lane once main, with 3b-1 squash-merged, was merged into it (round 1
of that panel): the bridge's leading-zero guard, which `lock zero ids`' `alive=`
verdict covered until `bench_lock_alive` went (above), has a case of its own again
(security I1), and `tests/ci-map.txt` selects check-bench, with its mutants, and
check-bench-entry for a change to `scripts/lib/grant*`, which both checks now build
and run (correctness I1). That adds `tests/ci-map.txt` to the lane's touch-set.

| Case | Mutant | Why the case fails |
|---|---|---|
| check-bench `t_lock_bridge_zero`: a holder text whose `pid=` is dead and whose `child=` is `00`, `01` or `007` is dead to `bench_lock_old_live`, and no `kill` names a group or sends a signal (`kill` is a function there that logs its arguments; signal 0 only). It needs no older tree, so it runs everywhere | `bridge-zero-accepted`: `bench_lock_old_live`'s `'' \| 0* \| 1 \| *[!0-9]*) return 1 ;;` arm loses its `0* \|` | `child=00` (the caller's own group) and `child=01` (`kill(-1, 0)`, every process) answer `kill -0`, so both holders are live for ever, and each of the three ids is sent to `kill -0 -- -<id>` as a group |

Older documents: `docs/plans/bench-harness.md` lines 39-46 and the card files
`docs/runbook/FIX78.md`, `FIX106.md` and `FIX184.md` describe the mkdir lock (its
holder, queue, reclaim, `BENCH_LOCK_POLL` and `BENCH_LOCK_GRACE`); record 0017 and this
runbook supersede them. They are left as written.

Size: the 3b-2 lane after review round 1 (the merged 3b-1 rework included) changes
about 2,800 lines against the 3b-1 tip it builds on,
`refs/remotes/origin/task258-lock3b1`: about 1,370 added and 1,420 deleted in 9 files.
Round 1 (the bridge, the watcher bound, the stale names, `BENCH_LOCK_CPU=1`, their
cases and this text) adds about 520 lines and deletes about 40. The plan said about
1,100; the excess is the deleted queue and reclaim cases, the split already made, and
the bridge. After review round 2 the lane changes about 3,000 lines against that tip:
about 1,590 added and 1,420 deleted in the same 9 files. Round 2 (the pass-through
under an older hold, the one wait bound, the directory freed from the `mkdir` on, four
cases, four mutants and this text) adds about 245 lines and deletes about 30, in
`lock.sh`, `check-bench.sh` and this runbook. After review round 3 the lane changes about
3,160 lines against that tip: about 1,740 added and 1,420 deleted in the same 9
files. Round 3 (the one predicate, its use in `bench_lock_covers` and
`bench_lock_record`, two comments, four cases, four mutants and this text) adds about
165 lines and deletes about 10, in the same three files.
