# TASK221: the gate's check runner and the bounded path go through the supervisor
<!-- index: slice 1, the gate's check runner under the native supervisor (the killgrace case, the no-supervisor and supervise.c mutants); slice 2, bench_bounded through sv_run (the spawned, #726 and #741 cases, the 126 lock record and its mutants, sv_safe's ACL and parent checks); slice 3, the lock run through the supervisor (the lock run term and int cases and their mutants, the parent-gone watch), ios-sim.sh's launch client, and the deletions -->

TASK221 (#758) moves the bench core and the gate's check runner onto the native
process supervisor (TASK218, `scripts/lib/supervise.c`), and then deletes the
shell supervision and the ps identity layer. Slice 1 moved the gate's check
runner. Slice 2 (below, "Slice 2: the bounded path") moves `bench_bounded`. The
lock run and the deletions are left for slice 3 (see "What remains").

`scripts/test.sh` had a comment-only edit in slice 1: its note on job control now says
that the scheduler's group holds the supervisors too, and that each check gets every signal
at its default from its supervisor. No code in it changed.

## The check runner

`scripts/gate-checks.sh` starts each check under a supervisor of its own:

```sh
"$gate_sv" --grace "$gate_grace" --name "${_gsc##*/}" -- "$_gsc" < /dev/null > "$_gd/$1.log" 2>&1 &
```

- **The start.** The supervisor puts the check into a new process group, with every signal at
  its default, and owns its reap. The `set -m` job, its `trap - TTOU` and `trap '' TTOU` dance,
  and the `bench_spawn_id` record are gone. The supervisor is a background job in the
  scheduler's own process group, with SIGTTOU ignored as in the scheduler, so no write of the
  fork can stop it on a `tostop` terminal.
- **The reap.** `gate_reap` waits for a check's supervisor. The supervisor returns only once the
  check's group is empty: what a check leaves behind gets TERM and CONT, and KILL after
  `gate_grace` (10 s). So the reap no longer calls `gate_end`, and waits no grace of its own.
  A group that cannot be emptied makes the supervisor exit 126, and the check is reported as
  failed (it was ignored before).
- **The stop.** `gate_end` sends SIGTERM to each running supervisor and waits for each. The
  shell reaps a background job as soon as it exits, before any `wait`, so the pid of a
  supervisor that ended after the reap's last poll is already back with the system while its
  entry is still in `_grun`. `gate_end` sends no TERM to a supervisor that `bench_pid_alive`
  says is gone, which spares a `kill` that would fail. The test does not narrow the window in
  which the pid could be another process's (slice 2 corrected this sentence): a pid given out
  again answers `kill -0` too, so the window still runs from the supervisor's reap to the
  `kill`. What keeps it small is that the system hands pids out in turn. The `wait` stays: it gives a
  reaped job's status, or fails at once for a pid that is no job. A signal that arrives between
  the fork and the pid's entry in `_grun` finds the pid as `$!`: `gate_start` marks the window
  (`_gss`, `_gsb`), and `gate_cleanup` adds that pid.
- **The supervisor's build.** `sv_path` builds the supervisor into the tool cache on first use.
  If the build fails, the run fails with status 2 before any check starts.
- **SIGTERM ignored.** A signal ignored at entry cannot be trapped, and each supervisor would
  inherit the ignore and never begin a stop, so a stop would wait with no bound. The scheduler
  therefore refuses to start, with status 2 and one `gate:` line, when SIGTERM is ignored. The
  test runs before any TERM trap: a child shell sends itself TERM and says whether it lived on.
  The trap listing is no test. bash 3.2 as `sh` lists no trap that did not take, but dash lists
  a trap on a signal ignored at entry that it never runs. The child-shell probe gives the right
  answer under `/bin/sh` (bash 3.2), bash and dash, with TERM ignored, INT ignored or neither.

The scheduler still sources `bench/core/common.sh`, for `bench_pid_alive` only.

### Behaviour that changed

- A stop that has begun now ends even when the scheduler is killed during it. The supervisor,
  not the scheduler, runs the grace and the KILL. This is the new `killgrace` case.
- A check now gets SIGINT at its default even when the scheduler has SIGINT ignored, as the
  merge gate starts it. The supervisor's contract is that the command gets every signal at its
  default. The `sigs` case now compares a check run by `test.sh` with a direct start that has
  every signal at its default.
- A supervisor's 126 (a group it cannot empty) is shown as `FAILED (status 126)`. This is the
  new `sv126` case.
- A scheduler started with SIGTERM ignored refuses to start (status 2). This is the new
  `termign` case.

### Limits

- **The gate is now Darwin-only.** Every gate run needs the supervisor, which uses kqueue and
  libproc and is built with `cc`. The repository builds and tests on Apple platforms only.
- **A SIGKILL to the scheduler alone** (no TERM first, `test.sh` alive) leaves the supervisors
  and their checks running. Nothing tells them the scheduler is gone: `supervise.c` does not
  watch its parent. This is unchanged from main, where the checks also ran on in process groups
  of their own. A supervisor that treated its parent's exit as a stop would close it.
- **The `sv_safe` gap is now reachable from every gate run.** The gap is the ACL and parent-path
  hole in the cache directory check, noted in the TASK218 review. Each run calls `sv_path`
  against the default tool cache and runs the cached binary. That binary was a test-time tool
  before. The gap stayed inside the local, same-user threat model, and slice 2 closed it (see
  "`sv_run`" under "Slice 2").

## The check

`tests/check-gate-parallel.sh` copies `scripts/lib/supervise.sh` and `supervise.c` into each
staged tree. It builds the supervisor once up front and exports that tool cache as
`SUPERVISE_CACHE`, so a case that sets `HOME` elsewhere (`ttymsg`) still finds it.

`tests/check-ci-map.sh` and `tests/check-bench-entry.sh` also stage `gate-checks.sh` in trees of
their own, so they copy `scripts/lib/supervise.{sh,c}` there too. Each one builds the supervisor
once, with the real `cc`, into a `SUPERVISE_CACHE` of its own. `check-bench-entry` does this
before any of its stubs is on `PATH`. Its `t_nested` fake check walks one parent further,
because its parent is now its supervisor, whose parent is the scheduler.

- **`killgrace` (new).** The scheduler gets SIGTERM while its one check ignores it. Once the
  check has said it got the TERM, the scheduler gets SIGKILL, and the check must still end
  within the failure bound. The check writes its lines to a FIFO and holds its write end, so
  end of file there means it has exited. The case waits only on those lines and on that end of
  file (`tests/lib/proc.sh`), with no sleep and no ps. On main it fails: the check outlived the
  60 s bound. After the change it passes in about 11 s (the 10 s grace). It passes under
  `sh -c "trap '' INT; exec ..."` too.
- **`drop`.** The case now asserts that the scheduler asks `ps` nothing about a check, before
  the SIGTERM or after it. Its `drop-emptied` mutant is gone: the reap waits no grace any more,
  so no signal can arrive in one.
- **`ttyfork`.** The case looks for the trace line `+ gate_start 1` in place of `+ set -m`.
- **`intskip`.** `sigs` no longer skips its assertion that SIGINT is delivered when the
  self-test runs with SIGINT ignored. That skip is now impossible by design: the supervisor
  spawns each check with every signal at its default (`POSIX_SPAWN_SETSIGDEF`), so a check gets
  SIGINT however the scheduler was started. `intskip` now asserts the new contract: `interrupt`
  and `testsh` each still say what they skip, `sigs` says it skips nothing, and all three pass.
  With SIGINT ignored, `sigs` passing means its unconditional `sig a INT delivered` check held.

### Mutants

| Mutant | Case | What it shows |
|---|---|---|
| `no-supervisor` | `interrupt` | the check run without its supervisor: the deleted `set -m` job and the stop are needed |
| `no-supervisor-leave` | `leave` | the same: the deleted `gate_end` at the reap is now the supervisor's |
| `no-supervisor-killgrace` | `killgrace` | the same: a scheduler that stops its checks itself leaves one running when it is killed |
| `no-supervisor-sigs` | `sigs` | the same: the deleted `trap - TTOU` is now the supervisor's default dispositions |
| `grace-unpassed` | `interrupt` | the supervisor gets `--grace 3600` in place of `gate_grace`: check `b` ignores SIGTERM and its sleep is now 60 s, longer than the case's 30 s bound (it was 30 s, so it ended by itself inside the bound and the mutant survived). Leaving the flag out would be an equivalent mutant, since the supervisor's own default is also 10 s |
| `term-ignored-starts` | `termign` | the refusal of an ignored SIGTERM is dropped: the scheduler runs its check, which outlives the case's bound |
| `sv126-ok` | `sv126` | a supervisor's 126 is taken for success |
| `stderr-closed-unguarded-sched` | `stopnoerr` | the scheduler leaves a closed standard error closed. The stops no longer copy fd 2 (the supervisor opens a closed descriptor on `/dev/null` itself), so the case now also starts the scheduler with its standard error closed and a bad `GATE_JOBS`: status 2 and no check run. Without the guard, the write of the error line fails under `set -e` and the status is 1 |
| `no-own-group` | `kgrp` (was `sigs`) | `test.sh` starts the scheduler without job control. The SIGINT and SIGQUIT a check gets no longer depend on that: its supervisor resets every signal, so `sigs` passes with this mutant (`no-supervisor-sigs` covers the dispositions). What the scheduler's own group still does is keep it and the supervisors, its background jobs, out of `test.sh`'s group: without it, `kgrp`'s SIGKILL to that group kills them all, and the check, in a group of its own, outlives the run. It is no longer SIGINT-only, so it also runs when SIGINT is ignored |
| `no-stop` | `stop` | `gate_end` sends no TERM |
| `no-stop-wait` | `interrupt` | `gate_end` does not wait for the supervisors |
| `group-kill-dropped`, `no-kill-after-grace`, `no-kill-after-grace-stop`, `no-cont` | `interrupt`, `stop` | `cmutant` builds a supervisor from a changed `supervise.c` into a cache of its own: the signal goes to the leader alone, the KILL is signal 0, the CONT is dropped |

The mutants `no-process-group`, `no-end-at-exit`, `ttou-to-checks`, `ttou-after-start` and
`start-stderr-on-tty` named lines that are gone. `drop-emptied` went for the reason in the
`drop` bullet above: its line is still there, but the reap waits no grace any more, so no
signal can arrive in one. `ttou-scheduler` now names the one `trap '' TTOU` left, with no
prefix to tell it from a second one.

## Review notes carried from TASK218

- `sv_safe`'s ACL and parent-path gap in the cache directory check: closed in slice 2 (see
  "`sv_run`" under "Slice 2").
- `sv_count`'s relisting is unbounded and ignores the deadline: this is in `supervise.c`, which
  is outside this card's files.
- The invariants job has no `timeout-minutes`: this is in `.github/workflows/`, which is outside
  this card's files.

## Slice 2: the bounded path

### `sv_run` (scripts/lib/supervise.sh)

- **`sv_run <options> -- cmd...`** starts the supervisor in the background (`sv_start`) and
  waits for it (`sv_wait`). `sv_wait` waits again when a trap ended the wait while the
  supervisor is still there, and collects its status once it is not. `sv_term` sends the
  supervisor TERM, and `sv_stop` is `sv_term` and then `sv_wait`. These are the only shell
  lines that signal the supervisor.
- **Every stop is a TERM.** The supervisor is a background job without job control, so it
  starts with SIGINT and SIGQUIT ignored, and it keeps them ignored. So an INT is never
  forwarded as an INT.
- **`sv_run` sets no trap.** The card asked for its own INT, TERM and HUP traps. A trap set
  there replaces the caller's, and the core uses no `eval`, so the caller's trap could not
  be put back. Instead, the caller's own trap runs at once in `sv_wait`'s `wait`, and it
  calls `sv_stop` (through `bench_stop_group`).
- **The fork window.** A trap that runs between the fork and the store of `SV_PID` finds
  the supervisor as `$!` (`sv_pid`, by `SV_FORK` and `SV_LAST`).
- **`sv_safe`.** It now also refuses a cache directory or a binary that has an ACL (an
  entry line in `ls -lden`), and every parent of the cache directory that is writable by
  group or others and not sticky, or that is owned by neither this user nor root. This
  closes the TASK218 review's ACL and parent-path gap. A deny ACL on a parent (macOS home
  directories have one) is allowed, because parents are judged by mode and owner only.
- **The physical path.** `sv_path` resolves the cache to its physical path (`pwd -P`)
  first. It checks that path, makes its temporary files and builds there, and prints it.
  So no symbolic link on the way can be swapped once it was checked, and `BENCH_SV` holds
  that physical path (review round 1, security I1).

### `bench_bounded` (scripts/bench/core/common.sh)

- **The command runs under the supervisor:** `--timeout <wall>` (a wall time of 0 is
  `0.001`, since `--timeout 0` means no deadline), `--grace BENCH_STOP_GRACE` and
  `--events 9`.
  - A first word `bench_to <out> <err>` becomes the redirections of the supervisor's start,
    because the supervisor cannot run a shell function.
  - `BENCH_BOUNDED_PID` is the supervisor's pid. It is set to `starting` from the events
    file's `mktemp` onwards, so a caller's trap in the fork window still calls
    `bench_stop_group`.
- **The library** is found beside `common.sh` (bash names a sourced file), else beside
  `BENCH_ROOT`, else in `BENCH_SV_LIB`. Some tests run a copy of `scripts/bench` alone:
  `check-bench`'s mutants, `check-bench-quake2`'s mutants and the `ios-device.sh` self-test.
  Those tests export `BENCH_SV_LIB` (and a `SUPERVISE_CACHE` of their own).
- **Status contracts kept:**
  - the command's own status, `HOW=exit`. This holds for its own 124, 125 and 126 too:
    the supervisor passes the command's status through, so `bench_bounded_ours` tells the
    supervisor's own by its events. 124 is the wall time only with a `deadline` event, 125
    is "cannot run" only with no `spawned` event, and 126 is "cannot empty the group" only
    with no `reaped` event, because the group may then still have a member;
  - 124 past the wall time, `HOW=wall`, with the supervisor's events appended to standard
    error;
  - 124 with `HOW=until`;
  - 2 for an until test that is missing or gone;
  - 127 for a command that cannot be run (the supervisor's 125). A supervisor that cannot
    be run (`sv_wait` gives 127 with no events) leaves a hand record and returns 125.
- **126 keeps the lock and says so.** The supervisor's 126 (a group it cannot empty) becomes
  125 with `HOW=untold`. The command's group (its `spawned` event) is recorded in the lock
  state as a group record: `untold.<pgid>` with `group=<pgid>`. `bench_lock_untold_live`
  takes such a record as live while `kill -0 -- -<pgid>` succeeds, because no process
  takes a group's id while the group has a member. A record whose id a later group has
  taken holds nothing: that is when ps shows a process with the pid `<pgid>` that started
  after `written=` (`bench_lock_untold_reused`, the pid records' rule; review round 1,
  security I2). A ps that gives no answer keeps the lock. The lock shell's release then
  keeps the lock and says so.
  - **A 126 that has a `spawned` line** (the supervisor's "cannot watch the command"
    included: `supervise.c` writes `spawned` before `sv_peek` can fail) is a group record.
  - **A 126 with no group named** (no `spawned` event: a failed events write) writes a hand
    record instead:
    `untold.<id>` with `hand=<id>`, under the supervisor's pid (the bounding shell's when
    there is none). It holds the lock until a person removes it, with
    `rm -f '<state>/lock/untold.<id>'` (review round 2, security I1). Every line that shows
    the lock names a hand record as one, with that `rm -f`, because the record's own line
    goes to the bounded caller's standard error, which `snap.sh` and `host.sh` send to
    `/dev/null`: the line `bench_lock_record` prints, the lock shell's keep note, the
    waiters' line, and `lock status` (`hand=<ids>` on the lock line, then
    `hand=<id> rm -f '<path>'` for each). The path is in single quotes, a `'` in it written
    `'\''` (`bench_lock_hand_rm`), so a copied line cannot break (review round 3).
  - **A trap after the 126 is collected.** `bench_bounded` empties `SV_STATUS` before the
    supervisor starts. Once `sv_wait` has collected the status, `bench_bounded_stop` acts on
    `SV_STATUS` rather than on `sv_stop`'s 0, so a trap that comes before `bench_bounded`
    has recorded the group records it itself (review round 2, correctness I1).
- **The shims.**
  - `bench_stop_group` on `BENCH_BOUNDED_PID` stops the supervisor (`bench_bounded_stop`:
    `sv_stop`, then the 126 record) and returns 0. Other pids still go to the shell stop,
    for the lock run and `ios-sim.sh`'s `bench_spawn`.
  - `bench_deferred` is unchanged. `bench_bounded` sets no `BENCH_DEFER`.
  - Both become two-line shims in slice 3, once nothing else uses the shell stop.
- **`BENCH_BOUNDED_UNTIL` and `BENCH_BOUNDED_QUIT`** are read at a 1 s poll (`bench_nap 1`)
  while the supervisor runs, and the poll sends it TERM.
- **The events file.** It is `bench-sv.<pid>.XXXXXX` under TMPDIR. Its name comes from
  `mktemp -u` and is set before the file is made (noclobber, mode 0600). It is removed
  before the bound returns and by `bench_bounded_stop`. `bench_poll_end`, which every trap
  path calls first, removes that one file by its name while no bounded pid is set, never
  `bench-sv.<pid>.*`, which a sibling subshell shares (review round 1, N3).
- **`BENCH_BOUNDED_TAP`** (a test's FIFO) gets the events as well as the file. The
  supervisor writes to a FIFO of the run's own (`<events file>.tap`), and `tee` copies it
  into both. `tee` opens that FIFO before the supervisor's start does. `bench_bounded_tee`
  waits for `tee` once the supervisor is gone. A read-write open of the FIFO first ends a
  `tee` that no supervisor opened (review round 1, N2).
- **`bench.sh`'s signal path** stops the bounded command through the shim. Its FIX181 hold
  for a bounded command it "could not tell" about is gone, because nothing returns that
  status any more.

### Behaviour that changed

- **A group record and a reuse of its id.** Once the recorded group has emptied, a new
  process could take its id as pid and lead a new group with it. The record holds nothing
  then, by the `written=` rule (round 1, security I2). It still keeps the lock when ps
  gives no answer for that pid, or when the new group's leader has gone and its members
  remain.
- **A stopped command** (a stop signal, or the terminal) is no longer told apart: 74 and
  `HOW=stopped` are gone. The supervisor's CONT ends the stop at the wall time (124).
- **What a command leaves in its group** gets TERM at once, not after 1 to 2 s.
- **After a quit time,** the command has `BENCH_STOP_GRACE` seconds to end, not the rest of
  the wall time. Its status is the `reaped` event's.
- **A trap's stop of the bounded command** sends TERM to the supervisor and waits. The
  supervisor runs the grace and the KILL, so the stop ends even when the caller is killed
  during it.

### The cases (tests/check-bounded-run.sh, 2c)

Each case waits on the supervisor's events (`BENCH_BOUNDED_TAP`) and on end of file
(`tests/lib/proc.sh`), with no sleep and no ps, and a 10 s failure bound:

| Case | What it shows | On main (28ebd7aa) | On this branch |
|---|---|---|---|
| `spawned` | an INT at `spawned`: exit 130, the command's group gone, TMPDIR empty | FAIL: no spawned event within 10 s | ok, 0 s |
| `endgroup` (#726) | an INT once the command exited and left a member that ignores TERM: the caller's `trap 130` line and then the supervisor's `signal name=TERM` both come before the supervisor's own stop ends, with a grace of the bound plus 2 s (12 s); then the member is killed and nothing is left | FAIL: no spawned event within 10 s | ok, 12 s |
| `pollint` (#741) | an INT while the until poll waits: exit 130, nothing running, no scratch file in TMPDIR | FAIL: no spawned event within 10 s | ok, 1 s |
| `126` | a stand-in supervisor that exits 126: `caller bounded 125 untold` (round 2: the caller's lines start with `caller`), lock status shows `untold=<pgid>`, and the lock shell says it keeps the lock, then frees it only after the command has said it ended | (added with the change) | ok |
| `126 term` | the same stand-in. An `awk` stand-in first on the caller's PATH sends its parent TERM when it is asked for the `reaped` event, the first fork after `sv_wait` has collected 126. The caller's trap stops the run as `bench.sh`'s does, and the lock is kept for the group until the command has ended | (round 2) FAIL on 0e03a682: lock status shows no `untold=` | ok |
| `126 nospawn` | a stand-in that writes no `spawned` event: a line names the hand release, lock status shows `untold=<stand-in pid>`, the lock is still held after the command has ended, and it is freed once the case removes the record | (round 2) FAIL on 0e03a682: no line names a release by hand (nothing recorded) | ok |
| `lock note` | a lock run with ps silent: the watch says a stop goes to the command's group, and a TERM to the lock shell stops it and frees the lock | (round 1) | ok |
| `group reuse` | a group record written before its group started holds nothing; one written after holds the lock | (round 1) FAIL: the first held the lock | ok |
| `own 124`, `own 125`, `own 126` | `sh -c 'exit N'`: status N, `HOW=exit`, and nothing said of a wall time or of an untold stop | (round 1) FAIL: `124 how wall`, `127 how exit`, `125 how untold` | ok |
| `tap` | with `BENCH_BOUNDED_TAP`, a wall time is still `124 how wall`, the tap has the `deadline` line, and TMPDIR is empty | (round 1) FAIL: `124 how exit` | ok |
| `poll-end` | `bench_poll_end` leaves a sibling's `bench-sv.<pid>.*` file | (round 1) FAIL: removed | ok |
| `sv window` | under `/bin/sh`, the state a trap sees just after `sv_wait`'s `wait` collected a 126 (`wait`: `SV_STATUS` empty; `status`: just after `SV_STATUS=`; `done`: just after `SV_PID=`), with `bench_bounded_stop` called there and the record printed: a group record after `spawned`, a hand record with no events, none after `reaped`, and a TERM to the collected pid only at `wait` | (round 3) FAIL on adeee98e: `wait` and `status` gave no record | ok |
| `hand quote` | the printed `rm -f` of a hand record reads back, through `sh`, as its path, a `'` in the lock directory included | (round 3) | ok |
| `sv endgroup order` | on the four line streams a `sv-no-term` run can give (`trap 130` before and after `group-empty`), the mutant's verdict is the one refusal | (round 3) the in-order read gave "no line trap 130" on two | ok |

The 126 stand-in is planted in a tool cache of its own, under the name `sv_path` gives the
real binary, as slice 1's `sv126` case does.

| Mutant | Case | Refused because |
|---|---|---|
| `sv-no-term` | `spawned`, `endgroup` | `sv_stop` sends no TERM: the caller outlives the INT by the bound, and in `endgroup` no `signal name=TERM` comes before end of file, in any order (round 3; it was "before the stop's end", which an early `group-empty` could cut) |
| `lock-freed-on-126` | `126` | no group record on a 126: lock status shows no `untold=` |
| `record-not-written` | `126` | the record's `mv` fails (moved from `check-bench`) |
| `release-no-wait` | `126` | the release does not wait: "freeing the lock" comes before `command-ended` (moved from `check-bench`) |
| `watch-leader-note` | `lock note` | the watch's leader note is never said (round 1: restored) |
| `group-reuse-unchecked` | `group reuse` | a group record is live by `kill -0` alone (round 1) |
| `status-only` | `own 124` to `own 126` | the status alone decides again: each is taken for the supervisor's (round 1) |
| `trap-status-dropped` | `sv window` (round 3; was `126 term`) | the trap's stop takes `sv_stop`'s status again: at `done` with no events nothing is recorded (round 2). The `126 term` case no longer refuses it, since its `spawned` event now records the group without the collected status |
| `hand-not-recorded` | `126 nospawn` | a 126 with no group named records nothing again: no line names a release by hand (round 2) |
| `events-unchecked` | `sv window` | the trap's status decided by the wait alone: at `wait`, no record (round 3) |
| `status-after-pid` | `sv window` | `SV_STATUS` used only once `SV_PID` is clear (round 2's order): at `status`, the collected pid is sent TERM and waited for again (round 3) |
| `status-hand-unmarked` | `126 nospawn` | lock status does not mark the hand record: no `hand=` and no `rm -f` there (round 3) |

In `tests/check-supervise.sh` (round 1), `sv_refusals` runs five cases. Each has a cache of
its own under the check's TMPDIR, seeded with the built binary, and ACLs are set with
`chmod +a` there only:

| Case | Verdict |
|---|---|
| `parent-0777` | refused |
| `parent-1777` | accepted, in the physical directory |
| `acl-cache` (an allow ACL on the cache) | refused |
| `acl-binary` (an allow ACL on the binary) | refused |
| `symlink-parent` (the cache through a link in a 0777, not sticky directory) | accepted, in the physical directory, never through the link |

The two helper mutants are one-line `sed` changes to a copy of `supervise.sh`.
`parents-ok` (`sv_parents` returns 0) fails `parent-0777`. `acl-unread` (the ACL line count
dropped) fails `acl-cache`. On the round's first head, `parent-1777` and `symlink-parent`
failed: the printed path was the logical one.

### What went with the shell path

These cases drove the shell watch and stop through `bench_bounded`, which no longer runs them:

- `check-bench`'s `t_core_id`: the ps-silent bounded case, the FIX184 window, the no-group
  125 case, the two FIX181 holds, the FIX184 lock shell TERM, the 125-under-the-lock case,
  and the identity table's 2000 bounded runs.
- Their mutants: `watch-leader-note`, `bounded-says-stopped`, `bounded-no-hold`,
  `bounded-hold-lock-grace` and `forget-before-clear`. `record-not-written` and
  `release-no-wait` moved to the 126 case.
  - `watch-leader-note`'s line is still live, in `bench_lock_run`'s watch. Round 1
    restored it: `check-bounded-run`'s `lock note` case asserts it, and the mutant is
    back. Both go with `bench_watch` in slice 3.
- `t_bounded`'s stopped command now wants 124 within a wall time of 2 s.
- `check-bounded-run`'s `int-window` and `int-spawn` probes and their mutants
  (`watch-foreground-ps`, `spawn-foreground-ps`).
- The `ios-device.sh` self-test's staged copy, and its `sign-int-window`, `install-int-window`
  and `sign-hup-spawn` cases. The self-test now runs 65 cases.

### Checks run

| Check | Result |
|---|---|
| `tests/check-bounded-run.sh` | ok, on the branch; on main, only the three new cases fail. After round 1: "ok (guard, 65 mutants refused, probe, the supervisor cases and their 7 mutants, pyprobe and its 10 mutants)", with 13 supervisor cases (`spawned`, `endgroup`, `pollint`, `126`, `group reuse`, `lock note`, `own 124` to `own 126`, `tap`, `poll-end`) |
| `tests/check-supervise.sh` | round 1: ok, with the 5 refusal cases, the 7 supervise.c mutants and the 2 helper mutants |
| `tests/check-bench-entry.sh` | ok (also after round 1) |
| `tests/check-gate-parallel.sh` | round 1: "ok (37 cases, 104 mutants caught)", in 10 min 38 s (a run capped at 590 s passed all 37 cases and ran out in the mutants) |
| `scripts/ios-device.sh --selftest` | ok, 65 cases (also after round 1) |
| `tests/check-doc-links.sh`, `tests/check-runbook-index.sh` | round 1: ok |
| `tests/check-bench.sh` | not run here: the host lock had a queue, so it goes to the hold script (see below) |

**The one-time measurement.** `check-bench`'s wall time, on main and on this branch, is
taken once each by the hold run (`hold-T221s2.sh`), and is recorded here from its output.

### Files outside the card's list

- **`tests/check-bench-quake2.sh`** exports `BENCH_SV_LIB` (and a `SUPERVISE_CACHE` of its
  own) for its mutants, which run a copy of `scripts/bench` alone. That copy has no
  `scripts/lib`, so `bench_bounded` would find no supervisor. No behaviour changes.
- **`scripts/ios-device.sh`** is in the card's list "only if its self-test names a deleted
  function", which it does not. Its self-test needs the supervisor cache
  (`BENCH_SV_LIB`), for the same reason as above, and its dead `stopped)` branch went in
  round 1.
- **`scripts/pins.sh` and `scripts/ios-sim.sh`** (round 1): their dead `stopped` branches
  and comment went, because nothing sets `HOW=stopped` any more.
- **`tests/check-supervise.sh`** (round 1): the refusal cases and helper mutants of
  security I1 and I3, which test `scripts/lib/supervise.sh`.
- **`scripts/gate-checks.sh`** (in the slice's first commit, named in round 2): a comment only. The
  `gate_end` comment claimed that the `bench_pid_alive` test before the TERM narrows the
  window in which the reaped supervisor's pid could be another process's. It does not
  (a pid given out again answers `kill -0` too); the test only spares a kill that would
  fail. The comment now says so. It is kept, not reverted, because the old text was wrong
  about the code this slice's stop relies on. No behaviour changes.

### Review round 1

Each finding was reproduced first, and its case was red before the fix:

- **Correctness B1** (a command's own 124, 125 and 126). Reproduced: `own 124 -> 124
  wall`, `own 125 -> 127 exit`, `own 126 -> 125 untold`. Fixed by `bench_bounded_ours`,
  which decides by the events. Cases `own 124` to `own 126`; mutant `status-only`.
- **Correctness I1** (`endgroup` passed with no TERM). Fixed: the caller's trap writes
  `trap <status>`, and the case waits for it and then for `signal name=TERM`, each before
  `grace-end` or `group-empty`, with a grace above the bound. `sv-no-term` now runs
  against `endgroup` too and is refused ("no line signal name=TERM").
- **Correctness I2** (`watch-leader-note` untested). The branch is reachable: a lock run
  whose ps gives no answer, with a command that leads its group. Restored as the `lock
  note` case with its mutant; the branch is kept.
- **Security I1** (the symbolic link swap). Reproduced by `symlink-parent` and
  `parent-1777`: the printed path was the logical one. Fixed: `sv_path` checks, builds in
  and prints the physical path, and `BENCH_SV` keeps it.
- **Security I2** (a group record's identity). Reproduced by `group reuse`: a record
  written before its group started held the lock. Fixed by `bench_lock_untold_reused` on
  group records; mutant `group-reuse-unchecked`. The lock.sh header now describes group
  records.
- **Security I3** (refusals with no test). Added the five `sv_refusals` cases and the
  `parents-ok` and `acl-unread` mutants. Each mutant fails its own case.
- **Spec I1.** `docs/plans/bench-harness.md`'s adapter bullet no longer says status 74 or 1
  to 2 s, and describes the supervisor's bounded run.
- **Spec I2.** The files outside the card's list are named above, each with its reason.
- **Notes.**
  - N1: the dead `stopped` branches are gone. `git grep -e 'HOW=stopped' -e 'stopped)'
    -e 'exit|stopped' -e 'wall, stopped' -- scripts` finds one line only, a lock.sh
    comment ("command stopped)") about the lock run's own 74.
  - N2: the tap tees into the events file; case `tap`.
  - N3: `bench_poll_end` removes only its own file; case `poll-end`.

**The disposition probe** (for the `tee` background job, which is the only new `&` in
the core; no `trap`, `set -m` or process-group change was made). A background job
started as `tee` is, with no job control, under `/bin/bash` 3.2 (3.2.57) and `/bin/sh`,
directly and under `sh -c "trap '' INT; exec ..."`, prints its own dispositions:

```
bash 3.2: INT ignored, TERM default, HUP default
/bin/sh: INT ignored, TERM default, HUP default
bash 3.2 under INT ignored: INT ignored, TERM default, HUP default
/bin/sh under INT ignored: INT ignored, TERM default, HUP default
```

So `tee` ends only at the end of its FIFO's input, which comes once the supervisor has
exited, or at the read-write open in `bench_bounded_tee`.

### Review round 2

The property: after a supervisor's 126 the lock is freed only on positive evidence. That
evidence is the supervisor's `reaped` event (the 126 was the command's own), or a recorded
group seen to be gone. Each finding's case was red on 0e03a682 first:

- **Security I1, and the correctness and spec notes on a 126 before `spawned`** (a 126
  with no group named freed the lock). Fixed: a hand record (`hand=<id>`, a new kind,
  described in the lock.sh header) holds the lock until it is removed by hand, and
  `bench_lock_record` prints one line with the `rm -f` that does it. Case `126 nospawn`;
  mutant `hand-not-recorded`.
- **Correctness I1** (a TERM after `sv_wait` collected 126, before the record, freed the
  lock). Fixed by the trap path using the collected status (`SV_STATUS`), so the tee wait
  and the `awk` forks between the collect and the record no longer matter. Case
  `126 term`; mutant `trap-status-dropped`.
  - What was left (corrected in round 3): inside `sv_wait`, the window runs from its
    `wait` returning up to `SV_PID=`, so it takes in `SV_STATUS=` too, not only the three
    builtins before it. A trap there found `SV_PID` still set, so `sv_stop` sent the
    collected supervisor's pid a TERM and waited for it again; a trap just after
    `SV_STATUS=` overwrote the collected 126 with that wait's status. Under `/bin/bash`
    3.2 the second wait gives the remembered 126. Under `/bin/sh` (bench.sh's shell, so
    its main path) it gives 127 ("not a child of this shell"), which was not taken as the
    supervisor's, so nothing was recorded and the lock was freed while the group might
    still run. Round 3 closes it (see below).
- **Spec I1.** `scripts/gate-checks.sh` is kept and now named, with its reason, under
  "Files outside the card's list".
- **Spec N1.** `tests/check-bench.sh`'s header says 124 with `HOW=wall` for a stopped
  command at its wall time, and so does the same stale comment over its `t_bounded`
  case. Both are comments only.
- **Correctness note 4 (the two graces).** Nothing changed: the outer grace is always at
  least the supervisor's grace plus its after-KILL time.
  - The lock shell does not use `BENCH_STOP_GRACE` itself. It uses `bench_lock_grace`,
    which is `max(2g, g + 5)` for `BENCH_STOP_GRACE` g.
  - The supervisor takes g, then its KILL, then up to its after-KILL time.
    `bench_bounded` passes no `--after-kill`, so that is the 2 s default (`sv_ms` in
    `supervise.c`).
  - So the outer grace is at least g + 5, and the supervisor's stop is at most g + 2:
    at least 3 s of margin for every g, 0 included (5 against 2).
  - The other outer stops (the traps of `pins.sh`, `ios-sim.sh` and `ios-device.sh`, and
    `bench.sh`'s) go through `bench_bounded_stop`, which waits for the supervisor with no
    grace of its own.
- **Not addressed.** Security N1 to N5 and correctness notes 2 and 3 were notes, and
  nothing changed for them.

The counts: 15 supervisor cases (two new, `126 term` and `126 nospawn`) and 9 supervisor
mutants (two new, `trap-status-dropped` and `hand-not-recorded`). The summary line is
"ok (guard, 65 mutants refused, probe, the supervisor cases and their 9 mutants, pyprobe
and its 10 mutants)".

**The disposition probe** (round 2; no `trap`, `set -m` or process-group change in
`scripts/`, but the new `126 term` case relies on a caller's TERM trap under `lock run`).
A Python child under `bench.sh lock run`, as the case's caller runs, prints the
dispositions it inherited. The outer shell is `/bin/bash` 3.2 (3.2.57) or `/bin/sh`,
directly and under `sh -c "trap '' INT; exec ..."`. "handler" is Python's own INT
handler, which it installs only for an INT inherited at its default:

```
/bin/bash plain: INT=handler TERM=default HUP=default
/bin/bash int-ignored: INT=ignored TERM=default HUP=default
/bin/sh plain: INT=handler TERM=default HUP=default
/bin/sh int-ignored: INT=ignored TERM=default HUP=default
```

So TERM reaches the caller's trap in every shape, the merge gate's SIGINT-ignored one
included. The case sends TERM, not INT.

### Review round 3

The last round. Each finding's case or demonstration was red on adeee98e first:

- **Correctness I1 and security I2** (the re-wait under `/bin/sh`). A trap that lands
  after `sv_wait`'s `wait` has reaped the supervisor and before `SV_PID=` waited again,
  and under `/bin/sh` that wait gives 127, so the 126 was lost and the lock freed. The
  window ran up to `SV_PID=`, `SV_STATUS=` included (round 2's note, corrected above).
  Fixed in `bench_bounded_stop`:
  - `SV_STATUS` is tested first. `sv_wait` sets it before it clears `SV_PID`, and
    `bench_bounded` empties it before each run, so from `SV_STATUS=` on the collected
    status is used, and the collected supervisor is not sent a TERM or waited for again.
    A trap anywhere in `sv_wait` sees a consistent pair.
  - Before `SV_STATUS=`, a status the shell cannot attribute is decided by the
    supervisor's events, never by the wait alone. With no `reaped` event, a 127, or any
    status after a `spawned` event, is taken as the supervisor's 126: a group record when
    `spawned` names one, else a hand record. The supervisor never returns 127 itself, and
    a command's own status always comes with `reaped`.
  - Case `sv window` (red: `wait` and `status` with `spawned`, and `wait` with no events,
    gave no record). Mutants `events-unchecked`, `status-after-pid`, and
    `trap-status-dropped` (moved from `126 term`).
  - What is left: a trap before `SV_STATUS=` still sends the collected supervisor's pid a
    TERM (security N3), since nothing tells the shell it was collected there. The window
    is a few builtins with no fork, and the status no longer depends on it.
  - Under `/bin/sh`, a trap in the window between `sv_wait`'s `wait` and `SV_STATUS=`
    turns any status with no events (the supervisor's own 125, or a command's status
    after a failed events write) into a hand record. That fails closed, and it is the
    price of the 127 rule.
- **Spec I1 and security I1** (a hand record's `rm -f` printed once). Fixed:
  `bench_lock_untold_live` sets `BENCH_LOCK_HAND`, and the keep note, the waiters' line
  and `lock status` name each hand record with its `rm -f` (see `bench_bounded` above).
  `bench_lock_hand_rm` writes a `'` in the path as `'\''` (security N2 and correctness
  N3). Case `126 nospawn`, extended (red: neither `lock status` nor a waiter's line named
  it); mutant `status-hand-unmarked`. Case `hand quote`.
- **The `endgroup` flake** (security N4 and correctness N4). By trace: the member set its
  TERM ignore itself, `(trap "" TERM; exec sleep 30) &`, racing the supervisor's TERM to
  the group at `exited`. A member that lost the race ended at once, so `group-empty` came
  before the caller's `trap 130`, and the in-order read stopped there with the line the
  reviewers saw. Fixed:
  - The member ignores TERM from its fork on: `trap "" TERM; sleep 30 & exit 0`, the ignore
    set before the `&` and inherited.
  - The mutant is judged only by what it changes: whether the supervisor got a TERM. With
    `sv_any`, `sv_case` reads every line to end of file (`sv_seen`, bound plus grace) and
    wants `signal name=TERM` among them, in any order; no line ends the read early.
  - By construction: in the mutant `sv_term` sends nothing, the case's INT goes to the
    caller's pid alone and its KILLs come after the verdict, so no `signal name=TERM`
    line can be written, and `sv_seen`'s verdict is a function of the set of lines read,
    not their order. Case `sv endgroup order` runs `sv_seen` on the four streams a mutant
    run can give, `trap 130` before and after `group-empty`: one refusal on each. Round
    1's in-order read gave "no line trap 130 (the last line read: group-empty)" on the
    two with `group-empty` first, which is the reviewers' line.
  - The real case keeps its in-order check (FIX195: the trap runs at once, before the
    supervisor's stop ends). With the ignore inherited, `group-empty` can come only after
    the 12 s grace.
  - Runs, with no added load: the case and its mutant 10 times in a row, alternating.
    `endgroup` passed 10 of 10 ("exit 130 in 12 s, nothing left" each time), and
    `sv-no-term` was refused by it 10 of 10, each for "no line signal name=TERM after the
    INT, in any order, before end of file".
- **Final review** (correctness I1 and N1, at `fd301302`).
  - I1: case `sv endgroup order` could not tell `sv_seen` from a reader that reads in
    order and stops at `grace-end` or `group-empty`, since no stream held `signal
    name=TERM`. Four positive streams are added (`P:`), with `signal name=TERM` after
    `group-empty`, after `trap 130` and after `grace-end`, each wanting an empty
    `sv_why`; the four old streams (`N:`) still want the one refusal. The ok line and the
    case's comment say both. The extracted case, run standalone:
    ```
    early-stopping reader: FAIL: sv endgroup order: ... [P:term-sent name=TERM|group-empty|signal name=TERM|trap 130|reaped status=0] gave "no line signal name=TERM after the INT, in any order, before end of file"; [P:trap 130|term-sent name=TERM|grace-end|kill-sent|group-empty|signal name=TERM|reaped status=137] gave "no line signal ..."; [P:trap 130|term-sent name=TERM|grace-end|signal name=TERM|kill-sent|group-empty|reaped status=137] gave "no line signal ..."
    real sv_seen: ok   sv endgroup order: no TERM line, in any order of trap 130 and group-empty, gives the one refusal; a TERM line after group-empty, trap 130 or grace-end gives none
    ```
    The fourth positive stream (`signal name=TERM` right after `trap 130`, before
    `group-empty`) passes both readers, as an in-order reader finds it.
  - N1: the `/bin/sh` window line is added under "What is left" of the re-wait item above.
- **Not addressed.** Correctness N2 and spec N4 (a reused id replacing a hand record
  through `mv -f`), security N1 (lost events taking a command's own 126 for the
  supervisor's; fails closed) and the confirmations were notes.

**The disposition probe** (round 3; the `endgroup` command's `trap "" TERM` moved from the
member's subshell to the command's shell, and no `trap`, `set -m` or process-group change
in `scripts/`). A member started as each form starts it is sent TERM as soon as its pid is
read, as the supervisor sends its group TERM at `exited`, and is alive 0.3 s later only if
it ignored TERM by then; 20 runs each, under `/bin/bash` 3.2 and `/bin/sh`, directly and
under `sh -c "trap '' INT; exec ..."`:

```
bash-plain old: member alive after an immediate TERM in 20 of 20 runs
bash-plain new: member alive after an immediate TERM in 20 of 20 runs
sh-plain old: member alive after an immediate TERM in 20 of 20 runs
sh-plain new: member alive after an immediate TERM in 20 of 20 runs
bash-int-ignored old: member alive after an immediate TERM in 20 of 20 runs
bash-int-ignored new: member alive after an immediate TERM in 20 of 20 runs
sh-int-ignored old: member alive after an immediate TERM in 20 of 20 runs
sh-int-ignored new: member alive after an immediate TERM in 20 of 20 runs
```

The new form ignores TERM in every shape. The old form did too on this quiet host,
because the probe reads the pid only after the command's shell has exited, which gives the
subshell time to set its ignore; under the supervisor, `exited` comes at once, so the old
form's ignore depended on the subshell being scheduled first. The new form's does not.

The counts: 18 supervisor cases (three new: `sv window`, `hand quote`, `sv endgroup order`)
and 12 supervisor mutants (three new: `events-unchecked`, `status-after-pid`,
`status-hand-unmarked`). The summary line is "ok (guard, 65 mutants refused, probe, the
supervisor cases and their 12 mutants, pyprobe and its 10 mutants)".

Checks run in round 3, standalone from the worktree: `sh -n` and `bash -n` on
`common.sh`, `lock.sh`, `supervise.sh` and `check-bounded-run.sh` (clean);
`tests/check-bounded-run.sh` (the summary line above); `tests/check-supervise.sh` ("ok
(5 s)"); `tests/check-bench-entry.sh` (ok); `scripts/ios-device.sh --selftest` ("ok (65
cases)"); `tests/check-doc-links.sh` and `tests/check-runbook-index.sh` (ok).
`tests/check-bench.sh` and the gate go to the orchestrator's hold.

### Hold: two `check-bench` cases (#758)

- **The failure.** The orchestrator's hold ran `tests/check-bench.sh` on the branch at
  `fd301302` (main `94901377` was "ok"). It failed `t_inputs` ("with no shasum the hash
  is not cksum") and `t_probe_first` ("the put failed:" with an empty reason, then "the
  run file does not name its readers"). No earlier branch head had run the check to its
  end, and both reproduce standalone on `486f3c81` with no lock
  (`tests/check-bench.sh t_inputs`, `tests/check-bench.sh t_probe_first`).
- **The cause, by trace.** Slice 2 moved `bench_bounded` onto the supervisor, so every
  bounded command first needs `sv_path`, and `sv_path` refused:
  - `t_inputs` runs `bench.sh host --facts` with a `PATH` of the system directories
    without `shasum`. `sv_path` required `shasum` for its cache key ("supervise: shasum is
    not on PATH"), where main's bounded path needed no tool and `bench_hash` falls back to
    `cksum`. So `bench_host_init`'s bounded `system_profiler` exited 2.
  - `t_probe_first` puts a stub `cc` first on `PATH` to stand in for the frequency probe's
    build. The stub printed nothing for `cc --version`, so `sv_path` refused it ("cc
    --version printed nothing"). That is no regression for a real caller: a compiler
    always prints its version line.
  - **The lost reason.** `bench_bounded` calls `bench_sv`, whose `bench_die` writes to the
    standard error of the bounded call. `host.sh` and `snap.sh` send that to `/dev/null`
    (or to the probe's build log), so the exit 2 came with no line at all.
- **The fix.**
  - `sv_path` keys the cache with two POSIX `cksum` CRCs of the same text (the second with
    a prefix, as `bench_hash` does) when `shasum` is not on `PATH`, under the name
    `supervise-crc-<16 hex digits>`, so a `cksum` key never names a `shasum` key's
    binary. A `cksum` that fails or answers anything but two CRCs of at most 10 digits is
    refused ("neither shasum nor cksum gave a digest"). With `shasum`, the key and the
    name are unchanged. With no `cc` the supervisor is still refused, with its reason:
    there is no shell fallback (the one bounded primitive).
  - The six core calls that send a bounded command's standard error away call `bench_sv`
    first: `bench_host_init`, `bench_snap_system`, `bench_snap`'s reader,
    `bench_freq_init`, `bench_freq_dump` and `bench_freq_window`. A refusal then exits 2
    with both lines, "supervise: <reason>" and "bench: cannot build the process
    supervisor". The adapters' bounded calls come after `bench_host_init` in the same
    shell, so the supervisor is there by then.
  - `t_probe_first`'s stub passes `cc --version` and the build of `supervise.c` to the
    real `cc`, unlogged, so its log still starts with the probe's build. The case's
    assertions are main's and unchanged; `probe-after-gate` still fails it.
- **The case.** `t_sv_path` (in `check-bench.sh`'s list after `t_inputs`): with no
  `shasum` on `PATH`, `sv_path` and its supervisor run `true`, and `bench.sh host --facts`
  reads the stub GPU through the bounded path; with a refused supervisor
  (`SUPERVISE_CACHE` not absolute), each of the six calls above exits 2 and says both
  lines. On `486f3c81` it fails every part. Two mutants, `sv-reason-host` and
  `sv-reason-snap`, take the `bench_sv` lines out, and each of the six sites taken out
  alone fails its own part (checked once with a copy of `scripts/bench`).
- **No signal handling changed:** no `trap`, `set -m` or process-group line is touched, so
  no disposition probe was needed.
- **Checks run,** from the worktree: `sh -n` and `bash -n` on every file touched;
  `tests/check-bench.sh t_inputs t_probe_first t_sv_path` ("ok (t_inputs t_probe_first
  t_sv_path; no mutants)"); `tests/check-supervise.sh` ("ok (5 s)");
  `tests/check-bench-entry.sh` (ok); `scripts/ios-device.sh --selftest` ("ok (65
  cases)"); `tests/check-bounded-run.sh` ("ok (guard, 65 mutants refused, probe, the supervisor cases
  and their 12 mutants, pyprobe and its 10 mutants)"); `tests/check-doc-links.sh` and
  `tests/check-runbook-index.sh` (ok).
- **The whole `tests/check-bench.sh`, under the host lock, at `7dbee4ae`:** every case
  passed (no "failed:" line), and 86 mutants were caught, `sv-reason-host` and
  `sv-reason-snap` among them. It still exits 1 on two mutants, which no earlier branch
  run reached, since the cases failed first:
  ```
  check-bench: mutant forget-none passed t_core_id; the test does not catch it
  check-bench: mutant record-no-written passed t_core_id; the test does not catch it
  ```
  Neither is touched by this hold. They target `bench_spawn_forget`'s
  `BENCH_SPAWNED=$_sf_h$_sf_t` and `bench_lock_record`'s `_lk_w=$(bench_lock_now)`, and
  `t_core_id` lost the cases that reached them through the old bounded path in `ebb35264`
  ("bench_bounded runs its command under the supervisor"). Each needs a case on today's
  path (the lock run's spawn table; the 126 record's `written=`), or the mutant moved to
  the check that covers it.
- **The two mutants, caught again.** Both lines are still reached on today's path, so
  neither is removed, and both mutants stay in `check-bench.sh` under `t_core_id`:
  - **`forget-none`.** `bench_spawn_forget` is called by `bench_spawn_id` (to replace an
    entry), by the lock run
    (`bench_lock_stop_child`, and `bench_lock_run` once its child is reaped), by
    `bench_await` and by `scripts/ios-sim.sh`'s `stop_spawned`, as `git grep -n
    bench_spawn_forget scripts` shows. `t_core_id`'s "own" part now puts an entry before
    the lock's child and one after it in the spawn table (pids above any the system gives,
    never signalled), and after `bench_lock_stop_child` checks that `bench_spawned` no
    longer knows the child and that the table is exactly the two other entries. Under the
    mutant it fails with "lock: own: the stopped child's entry was left in the spawn
    table".
  - **`record-no-written`.** `bench_lock_record` is called only through
    `bench_record_untold`, which only `bench_bounded_untold` calls, after a supervisor's
    126 (`git grep -n 'bench_record_untold\|bench_lock_record' scripts`). A new "record:
    written" part of `t_core_id` gives `bench_bounded_untold` an events file whose
    "spawned" line names the first decoy's group, under this shell's own lock, and checks
    the group record it writes: `group=` names the group, `written=` is in a start time's
    form and not before the call, and the reader (`bench_lock_untold_live`) holds the live
    group. Then, with `bench_lock_now` giving 2000 in a subshell, the record must carry
    that time, and the reader must take the group's leader, which started later, as
    another group under the id, so the record holds nothing. Under the mutant it fails
    with "record: written: the group record holds no written time in the form of a start
    time: ''".
  - Each was proved by hand on a scratch copy of `scripts` and `tests`:
    `tests/check-bench.sh t_core_id` fails under each mutant with the lines above (and no
    other part fails), and passes on the real code ("ok (t_core_id; no mutants)").
  - No `trap`, `set -m` or process-group line is touched, so no disposition probe was
    needed.
  - **The whole `tests/check-bench.sh`, under the host lock, at `f2ed198c`:** every case
    passed, 88 mutants were caught (`forget-none` and `record-no-written` among them, with
    the lines above), and it ended "check-bench: ok", with the INT tests run. A first
    attempt started under `nohup` failed `t_lock_tokens` ("release: wanted exit 129 on
    HUP, got 0") and skipped the INT tests: `nohup` and a background start ignore HUP and
    INT for the whole run, which the case needs at their defaults. Standalone,
    `tests/check-bench.sh t_lock_tokens` passes, and fails the same way under `nohup`. So
    a detached run of this check starts with HUP and INT at their defaults.
- **Review round 5: the cksum key tested and checked per CRC.** This item replaces what
  the fix and the case above say about the `cksum` answer check, `bench_snap_system`'s
  `bench_sv` and the `sv-reason-snap` mutant.
  - **The mutant helper.** `mutant` can change a file under `../lib/` (a copy of
    `scripts/lib`, which the test finds through `BENCH_SV_LIB`). `mutant_next <next>`
    changes only the one line followed by a line holding `<next>` (`lit`'s new fourth
    argument, which fails unless exactly one line matches).
  - **The fallback tested** (correctness I1). `t_sv_path` runs `sv_path` with a stub
    `cksum` first on a `PATH` without `shasum`: an empty answer must exit 1 with "neither
    shasum nor cksum gave a digest", and with `shasum` on `PATH` the name must be
    `supervise-` and 16 hex digits. The mutants `novalid` (the refusal never taken) and
    `alwayscrc` (`if command -v shasum` made `if false`) were not caught at `48275ba7`;
    each is now caught for its own reason: "a cksum answer [] was not refused: exit 0" (the
    name `supervise-crc-0000000000000000`), and "with shasum on PATH the supervisor is not
    named supervise- and 16 hex digits".
  - **Each CRC a 32-bit number** (security N2, correctness N4). `sv_crc` checks one CRC:
    digits only, no leading zero, at most 10 digits (`bench_is_uint_max`'s rule, which
    `supervise.sh` cannot source) and at most 4294967295. The answers `1:2 5` and
    `4294967296 5` passed the old joined check (the first with "printf: 1:2: invalid
    number", the second naming `supervise-crc-100000000100000000`); both are refused now,
    and `4294967295 5` still names `supervise-crc-ffffffffffffffff`. The mutant
    `crc-no-range` drops the range test and fails on the second answer.
  - **`bench_snap_system`** (correctness N2, security N3). `bench_sv` runs inside the
    `command -v top` and `command -v ioreg` branches. `t_sv_path` adds two runs of the
    system snapshot with a refused supervisor: `notop` (no `top` on `PATH`: the `ioreg`
    call's `bench_sv` must say why) and `neither` (no `top`, no `ioreg`: exit 0, readings
    `cpu.busy=unknown` and `gpu.device=unknown`, no "supervise:" line). `neither` failed
    before the move (exit 2).
  - **One mutant per call site** (correctness N3). `sv-reason-snap` changed every
    `snap.sh` line holding a tab and `bench_sv`, so all of them at once. It is replaced by
    `sv-reason-top`, `-ioreg`, `-reader`, `-freqinit`, `-freqdump` and `-freqwindow`, each
    taking out the one `bench_sv` before its bounded call; each fails `t_sv_path` with
    "<site> with a refused supervisor did not say why: []" (the site `system` for `top`,
    `notop` for `ioreg`).
  - **The key's comment** (correctness N1, security N1). `sv_path` says the `cksum` key
    detects a change and is not a 64-bit identity: the two CRCs of one text are not
    independent. The scheme is unchanged.
  - Each new mutant was also applied by hand to a `git archive` copy of the branch, and
    `tests/check-bench.sh t_sv_path` failed with the line above. No `trap`, `set -m` or
    process-group line is touched, so no disposition probe was needed.
  - **Checks run:** `tests/check-bench.sh t_sv_path t_core_id t_inputs t_probe_first`
    ("ok (t_sv_path t_core_id t_inputs t_probe_first; no mutants)"); the whole
    `tests/check-bench.sh` under the host lock, at `cd128334`: every case passed, 96
    mutants were caught (88 before, less `sv-reason-snap`, plus the nine above), and it
    ended "check-bench: ok"; `tests/check-bounded-run.sh` ("ok (guard, 65 mutants
    refused, probe, the supervisor cases and their 12 mutants, pyprobe and its 10
    mutants)"); `tests/check-supervise.sh` ("ok (6 s)"); `tests/check-bench-entry.sh`,
    `tests/check-doc-links.sh` and `tests/check-runbook-index.sh` (ok).
- **The evidence for #741 (FIX199), at `5e595b92`.** Light proofs, no added load:
  - `pollint` extracted from `tests/check-bounded-run.sh` (the setup lines and the
    `sv_*` helpers, then the one case) and run 10 times in a row: 10 of 10 gave "sv
    pollint: exit 130 in 1 s, nothing left", so no run left a scratch file in TMPDIR.
  - `scripts/ios-device.sh --selftest` once: "ok (65 cases)", with "ok sign-int-hang".
  - A mutant of a scratch copy that drops the events file's `rm -f` in the stop
    (`bench_bounded`'s line `if [ -n "$BENCH_BOUNDED_EV" ]; then rm -f ...`) fails
    `pollint`: "scratch files: bench-sv.<pid>.<id> bench-sv.<pid>.<id>.tap". It is not a
    committed mutant of the check.

### Gate, round 1

The orchestrator's merge gate (`scripts/test.sh`) ran on `45c78346` (main merged in): 55
of 59 checks passed. Each of the four failures was reproduced standalone on the branch,
and each passed on main (`740c5791`, a `git archive` copy: check-ci-parity "ok",
check-rt-variations "0 failed", ios-sim's selftest "ok (211 cases)"; for
check-require-guards, main's `check-bench.sh` reads `CHECK_BENCH_REQUIRE` on 3 lines, the
3 cases, counted rather than run, since the copy has no `.git` for the check's git stub),
so each is this slice's:

- **`tests/check-ci-parity.sh`:** "tests/check-bench.sh:2799: ... the shasum key part
  skipped: no shasum (a skip with no <NAME>_REQUIRE guard that fails it ...)". Cause:
  `t_sv_path`'s no-shasum guard, added in `5c59de21`, was `|| bad "..."`, which only
  counts; check-ci-parity accepts a guard that exits or returns (its `benchbad` case).
  Fix: `|| { bad "..."; return 1; }`, as the not-macOS guard after it. No entry in
  `tests/ci-skip-allow.txt`.
- **`tests/check-require-guards.sh`:** "tests/check-bench.sh reads CHECK_BENCH_REQUIRE on
  5 lines; the cases prove 3". Cause: `0d0c6980` (not macOS) and `5c59de21` (no shasum)
  added two guards to `t_sv_path`, and no case forced them. Fix: two cases,
  `check-bench.sh|noshasum|1|t_sv_path` (a new force: the stripped PATH of `/usr/bin` and
  `/bin` without `shasum`) and `check-bench.sh|linux|1|t_sv_path`. Each was run by hand
  first: with the variable set, status 1 and the guard's line; unset, status 0 and the
  skip's line.
- **`tests/check-rt-variations.sh`:** 20 failures, each "pins.sh record ... failed: pins:
  the host lock is off: BENCH_LOCK=0", then "bench: cannot find the process supervisor,
  scripts/lib/supervise.sh". `pins.sh` does not refuse `BENCH_LOCK=0`: "the host lock is
  off" is its notice (`lock_self`) before the record runs, unchanged from main. Cause:
  `ebb35264` moved `bench_bounded` onto the supervisor, found beside the copy of
  `scripts/bench` (`BENCH_SV_DIR`), and the selftest's stub tree
  (`scripts/pins/rtvar.py`) copied `common.sh` and `bounded.py` but not
  `scripts/lib/supervise.sh` and `supervise.c`. Fix: the tree copies both. The case: a
  rule in `tests/check-bounded-run.sh`'s guard, a file under `scripts/` that copies
  `common.sh` into a tree (a `cp` or `copy` line naming it) must name `supervise.sh` or
  `BENCH_SV_LIB`, with the mutant `rtvar-no-supervisor`. It was red on the pre-fix
  `rtvar.py` ("scripts/pins/rtvar.py:558: a tree copy of the bounded-run primitive
  without its supervisor"). The other tree copies (`ios-device.sh`'s selftest, and in
  `tests/` check-bench-entry, check-gate-parallel and check-ci-map) already carried it.
- **`tests/check-ios.sh`:** `scripts/ios-sim.sh` selftest, "FAIL lost-device-listed-before:
  its output does not hold "not deleting 55555555-..."". Cause: `ebb35264` too. The fake
  `xcrun`'s `samename` scenario names the device it lists before the run
  `yq2-ios-sim-$PPID`, taking its parent for the `ios-sim.sh` under test (whose device
  is `yq2-ios-sim-$$`). Under the supervisor the parent is the supervisor (by probe:
  `bench_bounded 5 sh -c 'echo $PPID'` printed the shell's pid on main, the
  supervisor's on the branch), so the listed device had another name, `lost_device`
  found only this run's own, and the case's line was never printed. `ios-sim.sh`'s own
  logic is unchanged and right. Fix: the fake walks up to the first ancestor whose
  command runs `ios-sim.sh` (five steps at most), and fails the call, saying so, when
  there is none, so the fake can no longer fall back silently to a wrong name.
- **Which review could have seen them.** All four come from slice 2's own commits, and
  each check is outside the list the slice's lanes ran standalone (check-bench,
  check-bounded-run, check-supervise, check-bench-entry, ios-device's selftest):
  check-ci-parity and check-require-guards read every check, and the review of
  `0d0c6980` and `5c59de21` (the hold, review round 5) could have run them on a new
  `_REQUIRE` line; check-rt-variations and ios-sim's selftest copy or run
  `bench_bounded`, and the review of `ebb35264` (round 1) could have found them with
  `git grep -n 'bench/core/common.sh'`.
- **No signal handling changed:** no `trap`, `set -m` or process-group line is touched,
  so no disposition probe was needed.
- **Checks run,** standalone from the worktree, after the fixes: `tests/check-ci-parity.sh`
  ("ok (57 checks in CI, 2 local only, 7 allowed skips; 49 mutants refused)");
  `tests/check-require-guards.sh` ("ok (8 variables, 13 cases, 4 unforced guards, 25
  mutants refused, 589s)"); `tests/check-rt-variations.sh` ("rt-variations selftest: 0
  failed"); `scripts/ios-sim.sh selftest`, stubbed (a fake `xcrun` and `make`, no
  simulator; "ok (211 cases)"); the whole `tests/check-bench.sh` under the host lock
  ("check-bench: ok", 96 mutants caught); `tests/check-bounded-run.sh` ("ok (guard, 66
  mutants refused, probe, the supervisor cases and their 12 mutants, pyprobe and its 10
  mutants)"); `tests/check-supervise.sh` ("ok (6 s)"); `tests/check-bench-entry.sh`
  ("ok"); `scripts/ios-device.sh --selftest` ("ok (65 cases)"); check-doc-links,
  check-runbook-index and check-runbook-dedupe ("ok"). `tests/check-ios.sh` as a whole
  was not run here, since it builds with make; its failing part is ios-sim's selftest
  above.

## Slice 3: the lock run, the deletions, and the last callers

### The lock run (scripts/bench/core/lock.sh)

- **`bench_lock_run` runs its command through `bench_bounded_run`**, the run that
  `bench_bounded` now calls too (`bench_bounded <s>` is the uint check and
  `bench_bounded_run <s> BENCH_STOP_GRACE /dev/null`). For the lock run: no wall time
  (no `--timeout`), the lock's grace (`bench_lock_grace`, twice `BENCH_STOP_GRACE` and
  at least `BENCH_STOP_GRACE` + 5, clamped to 999999999 s), and the caller's standard input unless it is a
  terminal. An asynchronous list without job control reads `/dev/null`, so `sv_start`
  takes `SV_STDIN3`: the supervisor reads fd 3, which `bench_bounded_run` opens on its
  standard input (a closed one is `/dev/null`).
- **The holder names the supervisor** as `child=`, through `BENCH_BOUNDED_STARTED`
  (`bench_lock_started`), once it has started. The supervisor shares the lock shell's
  process group, so neither pid stands for the command's group (review round 1,
  security B1, correctness I2, spec I4). The command's group is named in the lock
  directory instead: the lock run keeps the supervisor's events file there
  (`BENCH_BOUNDED_EVDIR`, `<state>/lock/bench-sv.<pid>.<random>`), and the waiters read
  the group from its `spawned ... pgid=<pgid>` line (`bench_lock_group_live`), which
  the supervisor writes just after the spawn, before it watches the group (review
  round 2). The window left is from `posix_spawnp`'s return to that write: a KILL of
  the lock shell's whole group that lands there leaves the command running with no
  group named, and the lock reclaimable. A KILL of the supervisor alone has the same
  window: 137 with no `spawned` and no `reaped`, the events file removed and the lock
  freed while the command runs. A holder an older harness wrote
  (`child=` the command, its group's leader) is still read as before, through
  `kill -0 -- -<child>`.
- **The status contract.** The command's own status; 75 for the wait; 127 for a command
  that cannot be run; on the supervisor's 126 ("could not stop") the group is recorded
  (`bench_bounded_untold`), the lock is kept while it has a member (the release waits,
  and says so), and `lock run` exits 125 and says "a command, or what it left running,
  could not be stopped: it may still run". A supervisor that ends after its `spawned`
  event with no `reaped` one (KILLed alone), or with a 127, is read the same way
  (`bench_bounded_lost`, review round 2), and the line is "the process supervisor ended
  with status <s> before the command's group was empty: it may still run".
  The lock's grace is clamped to 999999999 s, the supervisor's largest `--grace` (9
  digits; round 5): every `BENCH_STOP_GRACE` that `bench_is_uint` accepts runs the
  command, where from 500000000 s on twice it was 10 digits and `lock run` exited 127
  on the supervisor's usage refusal. The other values a shell passes to the supervisor
  are each one accepted setting with no sum or product: `bench_bounded`'s wall time
  (`bench_is_uint`, or `0.001` for 0) and its grace (`BENCH_STOP_GRACE`, or 5 from
  pins.sh, ios-sim.sh and ios-device.sh), ios-sim.sh's `--grace 5` launch and the gate
  runner's `--grace 10`. No caller passes `--after-kill`.
- **Decided from the events, never from a `wait` alone:** the run's status goes through
  `bench_bounded_ours`, and a trap's stop through `bench_bounded_stop`, as slice 2's
  `bench_bounded` does, the `/bin/sh` re-wait's 127 included.
- **bench.sh's `bench_on_signal`** is `trap '' INT TERM HUP`, `bench_stop_group
  "$BENCH_BOUNDED_PID"` (the shim: TERM to the supervisor and a wait for it), and the
  exit. The EXIT trap's release comes after that wait, so the lock is never freed
  before the supervisor's `reaped` event. `bench_poll_end`, `bench_lock_stop_child`,
  the fd 8 hand-back and the `BENCH_DEFER` window are gone.

### The parent-death watch (scripts/lib/supervise.c)

`supervise.c` had none: a KILLed lock shell left the supervisor running its command.
The smallest change that works, outside the card's file list because the card's
"What remains" names the watch: the supervisor reads `getppid()` before the spawn
and watches that pid's exit on its kqueue (`EVFILT_PROC`, `NOTE_EXIT`). A caller
gone before the supervisor reads it (re-parented: `getppid()` is 1) runs nothing
(125, "the caller is gone already"; review round 1, security I1, correctness I1,
spec I5: the first form skipped the watch for a ppid of 1 and ran the command
unwatched). A caller gone between that read and the watch (`getppid()` no longer
that pid, or the `kevent` fails) runs nothing too (125, "the caller <pid> is gone,
or cannot be watched"). The
parent's exit emits `parent-gone pid=<pid>` and starts a stop as a TERM does
(status 143). Case `parent-gone` in `tests/supervise/supervise_test.c` (a caller
shell that runs the supervisor in the background, KILLed; a probe on the test
clock after the shell is reaped): red on main ("the caller's death stopped
nothing (events: spawned ... probe)"), ok on the branch. Mutants
`no-parent-watch` (the watch set disabled) and `parent-no-stop` (the event seen, no
stop) each fail it with a line of its own since round 1 ("the caller's death was
not seen", "the caller's death sent the group no TERM"; security N4). Round 1's
cases: `orphan` (the caller shell exits and is reaped, then its subshell execs the
supervisor, re-parented) and `parent-race` (the test build holds between its read of
the caller and the watch, `SUPERVISE_TEST_PARENT_HOLD`, while the case KILLs and
reaps the caller; correctness N1). Each wants no `spawned` event, end of file on the
events and the 125 line; on `0d5ae74c` orphan ran its command ("a supervisor whose
caller is gone ran its command"), and parent-race had no hold. Mutants
`orphan-runs` (`sv_parent < 1`: a ppid of 1 is watched as launchd and run, as the
round's `> 1` ran it) and `parent-race-runs` (that `return 125` dropped) each fail
their case with "a supervisor whose caller is gone ran its command". The watch covers every supervisor caller: the
gate's checks (slice 1), `bench_bounded`, the lock run and ios-sim's launch client.

### ios-sim.sh's launch client

The simulator launch (`launch_app`) and the smoke's launch run under the supervisor
in the background (`spawn_launch <log> <command>...`, `--grace 5`): `lpid` is the
supervisor's pid, which lives while anything of the client's group runs.
`bench_spawn_running` became `bench_pid_alive` on that pid, `bench_await` became
`await_launch <seconds>` (a 1 s poll by the clock, then a `wait`), and
`stop_spawned` sets `SV_PID` and calls `sv_stop` (TERM to the supervisor and a wait
for it; its 126 is said). A signal before `lpid` is stored leaves the supervisor to
its parent watch. Only those call sites changed; the selftest passes
(see "Checks run").

### The shims (scripts/bench/core/common.sh)

- `bench_stop_group <pid>`: two lines; the bounded pid (`BENCH_BOUNDED_PID`, also
  `starting` in the fork window) is stopped by `bench_bounded_stop`, any other pid
  gets nothing, and it returns 0.
- `bench_deferred <status>`: false (`return 1`). Nothing is deferred: the fork window
  is `sv_pid`'s. `BENCH_BOUNDED_PID=starting` and an empty `SV_STATUS` now come before
  the events file is made, so a trap there removes that file through the shim.
- `bench_nap` and `bench_now` stay, for `snap.sh` and the release's wait: the nap
  backgrounds its `sleep` and waits for it with the `wait` builtin; `bench_now` is
  `date +%s`.

### Deleted

From `common.sh`: `bench_poll`, `bench_poll_done`, `bench_poll_line`,
`bench_poll_to`, `bench_poll_end`, `BENCH_POLL_PID`, `BENCH_POLL_DIR`,
`BENCH_POLL_LINE`, `BENCH_POLL_SEQ`, `bench_sleep_quiet`, `bench_past`,
`bench_proc_read`, `bench_proc_same`, `bench_spawn_id`, `bench_spawn_read`,
`bench_spawn_forget`, `bench_spawned`, `bench_spawn`, `bench_undefer`,
`bench_group_alive`, `bench_signal_group`, `bench_untold`, `bench_stop_groups`,
`bench_groups_alive`, `bench_watch`, `bench_watch_read`, `bench_end_group`,
`bench_spawn_running`, `bench_await`, `BENCH_AWAIT_STATUS`, `BENCH_SPAWNED`,
`BENCH_SPAWN_PID`, `BENCH_SPAWN_SAID`, `BENCH_SPAWN_START`, `BENCH_SPAWN_GROUP`,
`BENCH_DEFER`, `BENCH_DEFERRED` and `bench_record_untold`
(`bench_bounded_untold` calls `bench_lock_record` when lock.sh is there). From
`lock.sh`: `bench_lock_stop_child`, `bench_lock_hold_untold`, `BENCH_LOCK_CHILD`,
`BENCH_LOCK_REAPED`, and the start-time half of `bench_lock_untold_*` (a pid record's
`bench_proc_same`; `bench_lock_untold_reused` reads its one `ps -o lstart=` itself,
in UTC and the C locale). `bench_lock_record` writes group and hand records only. The
dash and no-job-control paths went with `bench_spawn` (its `set -m` and its "no job
control" note) and with `t_poll_end_reaped`'s dash run. The dead `bench_on_signal`
functions of `pins.sh`, `ios-device.sh` and `ios-sim.sh` (only `bench_undefer` called
them) went too.

Kept, against the card's list (review round 1, spec I2): `bench_lock_untold_live` and
`bench_lock_untold_reused` stay. They hold the group and hand records slice 2 added
(a 126's group, held while it has a member and no later group has its id; a record
with no group, held until it is removed by hand), which the lock still needs; only
their start-time half went. The rest of the stale-reclaim and holder-identity code
(the reclaim's holder checks, the queue's pid tests) is #760's, which is parked.

`git grep -n -w <name>` for each deleted name, on the branch, prints nothing outside
`docs/runbook/` (the card files' history), `docs/decisions/0016-harness-supervision.md`
and `docs/reviews/` (dated records), and this list. The exceptions: comments in
`scripts/test.sh` (lines 25 and 110, "as bench_spawn does" and "after bench_spawn's
fork"), left because `scripts/test.sh` is not this card's to touch (#761);
`scripts/lib/bounded.py`'s comments naming `bench_stop_groups` (TASK225's file); and
`CLAUDE.md`'s freeze rule (line 70), which names `bench_poll`, `bench_spawn`,
`bench_watch` and `bench_stop_groups` as the primitives being replaced, an
instructions file outside this card, for the owner to retire.

### Behaviour that changed

- **74 is gone.** A stopped command (a stop signal, or the terminal) is not told apart:
  it holds the lock until a signal stops the lock shell, whose supervisor sends the
  group TERM and CONT.
- **What a command leaves in its group gets TERM at once** at the leader's exit, not
  after 1 to 2 s, then KILL after the lock's grace.
- **The command's signals are at their defaults.** Under a caller that ignores INT (the
  merge gate), the command used to inherit the ignore; the supervisor resets it. Probed
  under `/bin/bash` 3.2.57, `/bin/bash -c "trap '' INT; exec sh bench.sh lock run probe
  -- /bin/bash -c 'kill -INT \$\$; echo survived'"`: on main "command survived its INT",
  exit 0; on the branch exit 130. With INT at its default in the caller both give 130.
  No other `trap`, `set -m` or process-group line changed: bench.sh's `trap '' INT
  TERM HUP` is unchanged, and `set -m` went with `bench_spawn`.
- **A KILLed lock shell** leaves no command running when its supervisor lives: the
  parent watch stops the group. A supervisor KILLed alone, the lock shell alive, is
  read as its 126 (round 2): the group is recorded, the release waits while it has a
  member, and `lock run` exits 125 (case `lock kill sv`, mutant `lost-unread`).
  Whatever kills the lock shell or the supervisor after the `spawned` line (a KILL of
  the lock shell's whole process group takes both; a supervisor that then cannot empty
  the group exits 126 with no shell left to record it), the waiters take the lock as
  alive while the group the supervisor named in the lock directory has a member, and
  reclaim it once the group is empty (round 1; cases `lock kill group` and `lock kill
  sv126` in check-bounded-run, mutant `group-unread`). Only the window from
  `posix_spawnp`'s return to that line is left. A pid that leads a new group under the
  same id before the reclaim keeps the lock until it ends, as `child=` did on main.
- **An older harness's pid record** (no `group=` or `hand=`) holds the lock while its
  pid answers `kill -0`: the start time no longer decides (fail closed).

### The cases

| Case | What it shows | On main (c687c5cc) | On this branch |
|---|---|---|---|
| `lock run term` (check-bounded-run) | a TERM to the lock shell while its command ignores TERM (set before it says `ready`): `signal name=TERM` and `term-sent` reach the tap, lock status shows the lock held at `term-sent` (the group ignores TERM and is KILLed only after the 10 s grace, so held by construction), then `reaped`, end of file, exit 143, the lock free | FAIL: "no spawned event from the lock run's supervisor within 60 s" | ok, 10 s |
| `lock run int` (check-bounded-run) | an INT to the lock shell at `spawned`: exit 130, the lock free, the command's group gone, TMPDIR empty | FAIL: "no spawned event from the lock run's supervisor within 60 s" | ok, 0 s |
| `parent-gone` (check-supervise) | above | FAIL | ok |
| `orphan`, `parent-race` (check-supervise, round 1) | a caller gone before the supervisor reads it (ppid 1), or between that read and the watch: no `spawned`, end of file on the events, the 125 line | on `0d5ae74c`: FAIL, "a supervisor whose caller is gone ran its command"; parent-race "no parent-hold event" | ok |
| `lock kill group`, `lock kill sv126` (check-bounded-run, round 1) | a KILL of the lock shell's whole group (the lock shell, the supervisor and its tee), or a KILLed lock shell whose supervisor (a stand-in) then exits 126 with the group left: while the command runs, lock status `alive=yes` and a second lock run with `BENCH_LOCK_WAIT=1` exits 75; once it ends, a lock run reclaims the lock (0) and the lock is free | on `0d5ae74c`: FAIL, "the lock was taken as gone while the command's group ran: ... alive=no; a second lock run exited 0 while the command ran, not 75" (both) | ok |
| `lock kill sv` (check-bounded-run, round 2) | the real supervisor alone (the holder's `child=`, the command's parent) is KILLed while the lock shell lives: the lock shell says "it may still run", while the command runs lock status `alive=yes` with that `child=` and a second lock run exits 75; once it ends, the lock shell exits 125, a lock run gets the lock (0) and the lock is free | on `88654c79`: FAIL, "the lock shell exited 137 at its supervisor's KILL with no untold note, the command's group running" | ok |
| `lock zero ids` (check-bounded-run, round 2) | an events file, a group record and a holder's `child=` naming `00`, `01`, `007`, `-1`, `0`, `1` or `x`: none is alive, and no `kill` names a group or sends a signal | on `88654c79`: FAIL, `00` and `01` alive, and `00`, `01` and `007` asked about as groups | ok |
| `probe <caller> kill` (check-bounded-run, its verdict changed) | after a KILL of pins.sh, ios-sim.sh or ios-device.sh, the stand-ins are gone within 10 s while the flag that would end them is still there: the parent watch stopped them | "child runs; grandchild runs" (the old wanted line) | "child gone; grandchild gone" |
| `stop shim` (check-bounded-run, replaces `poll-end`) | `bench_stop_group` on another pid sends nothing and returns 0; in the window before the start it removes its own events file and leaves a sibling's | ok (as today) | ok (as today) |
| `t_lock_defer` (check-bench) | a TERM in `sv_start`'s fork window (a `sleep 1` before `SV_PID=$!` in a copy of scripts/lib) stops the command; exit 143, the lock free | (the stall applied to `bench_spawn`) | ok (as today) |
| `t_spawn_stderr` (check-bench) | adds: with standard input closed the command reads `/dev/null` | ok | ok |
| `t_lock_tokens` (check-bench) | unchanged: the command gets the caller's standard input | ok | ok (failed before `SV_STDIN3`) |
| `t_core_id` (check-bench, rewritten) | the lock state's records: pid records held by `kill -0` (same, unknown, unwritten, ps silent, another start, a written time before it), a live group record, lock status, stale records (pid gone, group gone, a later group under the id) reclaimed, group records across three TZ pairs, the release over a stale record, `bench_bounded_untold`'s `written=` | (the old identity cases) | ok |

Both new lock run cases wait on the supervisor's events through `BENCH_BOUNDED_TAP` and
`tests/lib/proc.sh`, with a 60 s failure bound; neither has a `sleep N` wait or a
`ps` poll.

| Mutant | File and rule | Refused by its line |
|---|---|---|
| `lock-freed-before-reaped` | bench.sh: the trap releases the lock before its stop | lock run term: "the lock was freed before reaped: at term-sent, lock=free" |
| `lock-freed-on-126` | common.sh: no group record on a 126 (`*) return 0 ;;`) | sv 126: "the lock was not kept for the group the supervisor could not empty" |
| `sv-run-no-term` | supervise.sh: `sv_term` sends no TERM | lock run term: "sv_run did not forward TERM: no signal name=TERM within 60 s" |
| `no-parent-watch` | supervise.c | parent-gone: "the caller's death was not seen" (round 1) |
| `parent-no-stop` | supervise.c | parent-gone: "the caller's death sent the group no TERM" (round 1) |
| `orphan-runs` | supervise.c | orphan: "a supervisor whose caller is gone ran its command" (round 1) |
| `parent-race-runs` | supervise.c | parent-race: "a supervisor whose caller is gone ran its command" (round 1) |
| `group-unread` | lock.sh | check-bounded-run lock kill group: "the lock was taken as gone while the command's group ran" (round 1) |
| `lost-unread` | common.sh: `bench_bounded_run` drops the lost rule after `sv_wait` | check-bounded-run lock kill sv: "the lock shell exited 137 at its supervisor's KILL with no untold note" (round 2) |
| `start-read-local` (moved) | lock.sh: `bench_lock_untold_reused` reads ps in the local zone | t_core_id: "record: TZ UTC then Asia/Tokyo: a live group record did not keep the lock alive" |
| `nap-quiet-wait` (moved) | common.sh: a group around the nap's `wait` with standard error on /dev/null (on the `wait` alone the mutant passed: bash runs the trap after the builtin's redirection is undone) | nap trap: "nap trap: exit 143; stderr []" |
| `hand-not-recorded` (retargeted) | common.sh: `_bu_k=hand` made `return 0` | sv 126 nospawn: "the lock was not kept" |
| `ios-sim-kill9`, `sim-pkill-9` (retargeted) | ios-sim.sh: a KILL before `SV_PID=$1` in `stop_spawned` | the guard: "a KILL outside" |

The 126 case's stand-in supervisor now stands in for the bounded call's supervisor
only (`SUPERVISE_CACHE` on the inner command): the lock run's own is the real one.

**Removed with the deleted code** (case: its mutants):

- check-bench `t_poll_end_reaped` (dash, bash and sh): `poll-end-kill-fails`.
- check-bench `t_core_id`'s identity cases (the spawn record, the watch, the stops, the
  end of a group, the lock's stop and hold, the ps-silent and dash lock runs):
  `spawn-no-id`, `watch-no-id`, `signal-no-id`, `stop-term-untold`,
  `stop-kill-untold`, `alive-slot-taken`, `end-group-any`, `spawn-gone-group`,
  `signal-leader-untold`, `forget-none`, `lock-no-hold`, `hold-ends-early`,
  `trap-no-fd8`. Its record mutants stay (`alive-no-record`,
  `record-ignores-written`, `record-no-written`, `written-local`,
  `status-unwritten-no-record`, `start-read-local` moved).
- check-bench `t_spawn_stderr`'s xtrace part: `fork-stderr`, `fork-stderr-nostdin`,
  `fork-stderr-closed`.
- check-bench `t_lock_defer`'s `BENCH_DEFER` window: `defer-signal-lost`, `defer-off`.
- check-bench `t_lock_stop`'s process-group check of the spawn: `spawn-no-group`; its
  74 parts (a STOP, the terminal) now end by a TERM (exit 143).
- check-bounded-run `lock note`: `watch-leader-note`; `poll-end` (replaced by `stop
  shim`); `stage_root` (the ps-read stage); the until case's `bench_watch` half.

check-bench now runs 76 mutants, its 75 mutant lines and the `gc-notice` fixture
mutant: 96 before, less the 20 above (`start-read-local` moved, not removed). Its
header names the count. `t_cant_tell` stays: it tests the check's own helpers, not
the core.

### Checks run

On `34b13b2c` unless said:

| Check | Result |
|---|---|
| `tests/check-supervise.sh` | ok (5 s), 9 supervise.c mutants (on `459ac197`; supervise.c unchanged since) |
| `tests/check-bench.sh t_lock_stop t_lock_tokens t_spawn_stderr t_lock_defer t_core_id t_cant_tell` | ok (on `6dbc96d6`) |
| check-bench's six `t_core_id` mutants, alone on a scratch copy | each caught, by the lines above |
| `tests/check-bench-entry.sh` | ok |
| `tests/check-ci-map.sh`, `tests/check-runbook-index.sh` | ok |
| `scripts/ios-device.sh --selftest` | ok (65 cases) |
| the lock run cases and their two mutants, extracted | ok; on main both cases fail as above |
| `tests/check-bounded-run.sh`, `scripts/ios-sim.sh selftest`, `tests/check-ci-parity.sh` | see the report |
| `tests/check-gate-parallel.sh`, `tests/check-require-guards.sh`, the whole `tests/check-bench.sh` (with its time on main and on the branch, `uptime` each) | the hold script, `hold-TASK221s3.sh` |

Review round 1, from the worktree:

| Check | Result |
|---|---|
| check-bounded-run's `lock kill group` and `lock kill sv126`, extracted, private state | FAIL on `78d0f74b` (the cases on `0d5ae74c`'s code, lines above); ok on `791ab865`; `group-unread` refused there |
| check-bounded-run's `sv pollint` and `events-kept`, extracted | ok, and refused, on `60dbb0c3` |
| `tests/check-bounded-run.sh guard <root>` | ok on `60dbb0c3` (the new marker listed) |
| supervise_test `orphan`, `parent-race` (both shells) | FAIL on `8dd195f3` (lines above); ok on `4c0b63d2` |
| `tests/check-supervise.sh` | ok (6 s), 11 supervise.c mutants, each by its own line, on `649a2a71` |
| `tests/check-ci-parity.sh`, `tests/check-runbook-index.sh` | ok on `649a2a71` |
| the whole `tests/check-bounded-run.sh` and `tests/check-bench.sh` (branch only), `check-bench-entry`, the lock's single `check-bench` cases, `check-gate-parallel`, `check-require-guards`, `check-doc-links` and both iOS selftests | the hold script `hold-TASK221s3r1.sh`, on the final commit |

Review round 2, from the worktree:

| Check | Result |
|---|---|
| check-bounded-run's `lock kill group`, `lock kill sv`, `lock kill sv126`, `lock zero ids`, extracted, private state | `lock kill sv` and `lock zero ids` FAIL on `9a39b939` (the cases on `88654c79`'s code, lines above); all ok on `b49cc5c2`, its supervisor built into a private cache; `group-unread` and `lost-unread` refused there |
| `tests/check-bounded-run.sh guard <root>` | ok on `b49cc5c2` |
| `supervise.c`, `cc -fsyntax-only -O2 -Wall -Wextra -Werror`, with and without `-DSUPERVISE_TEST` | ok on `b49cc5c2` |
| `tests/check-supervise.sh`, the whole `tests/check-bounded-run.sh`, `tests/check-bench.sh t_lock_stop t_lock_tokens t_lock_defer t_core_id` and the round 1 hold's other checks | the hold script `hold-TASK221s3r2.sh`, on the final commit |
| round 4: `tests/check-bench.sh t_quiet_marker`, whose stopped command now holds the lock until a TERM to its lock shell (the whole check-bench hung on its old wait for 74); `doc/085_unittests.md` no longer promises 74 | `check-doc-links` and `check-runbook-index` ok from the worktree; the case itself, with the round 3 hold's checks, in the hold script `hold-TASK221s3r4.sh`, on the final commit |
| round 5: `tests/check-bench.sh t_digit_cap`, which now runs `lock run` with `BENCH_STOP_GRACE` 999999999 and 999999995 and wants the command run (both exited 127 on `e68e4944`), and the `lock-grace-unclamped` mutant | ok, in about 2 s, from the worktree; the whole `check-bench`, with the round 4 hold's checks, in the hold script `hold-TASK221s3r5.sh`, on the final commit |

### Review round 1: #726 and #741

- **#741** (the `bench-poll` scratch directory left in TMPDIR) goes with `bench_poll`,
  which this slice deletes; what is left of the class is the supervisor's events file.
  Its cleanup is now held by a committed mutant: `events-kept` (check-bounded-run)
  drops the events file's `rm -f` from `bench_bounded_end`, which `bench_bounded_stop`
  ends with, and `sv pollint` refuses it by its line "scratch files:
  bench-sv.<pid>.<random> bench-sv.<pid>.<random>.tap".
- **#726** (a failed clock read in the shell stop loop must lead to KILL): the shell stop
  loop, `bench_stop_groups`, is deleted, and the supervisor times its grace itself on its
  kqueue (`EVFILT_TIMER`, `T_GRACE`, then `kill-sent`). The case that shows KILL after
  the grace to a member that ignores TERM is check-supervise's `term-ignored` (a member
  set to ignore TERM is alive at `term-sent`, gets KILL at `grace-end` and `kill-sent`,
  and is gone: "a member that ignores TERM was alive after kill-sent" otherwise), held by
  the mutant `drop-kill`; check-bounded-run's `sv endgroup` shows the same through
  `bench_bounded` (a member that ignores TERM, KILLed at the grace's end, nothing left).
  No shell code left in the bounded or the lock path reads a clock for the stop: `git
  grep -n -w -e date -e bench_now -e bench_past -e BENCH_NOW` over `common.sh`,
  `lock.sh`, `bench.sh` and `supervise.sh` finds only the bounded run's quit-time poll
  (`_bb_t0`, `BENCH_BOUNDED_QUIT`, which sends TERM and leaves the grace to the
  supervisor), the lock's wait for the lock (`bench_lock_acquire`), the queue's key, the
  quiet marker's time, `bench_lock_now` (a record's `written=`), `bench_utc`, and
  `bench_now`, which nothing calls. `bench_stop_group`, `bench_bounded_stop`, `sv_term`,
  `sv_stop` and `sv_wait` read no clock.

### The one-time measurement (review round 1, spec I1)

One run of the whole `sh tests/check-bench.sh` on each tree, each inside the bench lock (the orchestrator's holds, through `heavy.sh`), right after an `uptime`. Other lanes' agents were working on the host, so this is not a quiet-window timing; the load averages are given for that reason.

| Tree | `check-bench` wall time | `uptime` load averages (1, 5, 15 min) |
|---|---|---|
| main `c687c5cc` | 664 s, `check-bench: ok` | 3.76 3.97 3.83 |
| branch `4eb90562` (review round 5) | 561 s, `check-bench: ok`, 77 mutants caught | 3.36 3.60 4.22 |

The round 0 hold's branch run, on `0d5ae74c`, never finished. `t_quiet_marker` still expected the removed exit 74, and the orchestrator stopped the run after 46 minutes. Round 4 fixed that case.

### Round 6: the gate's two checks

The merge gate on `01a1214f` failed two checks that no hold had run. Both failed the same way with the lock on and with `BENCH_LOCK=0`, and both checks pass on main.

**`tests/check-metalfx-report.sh`, `e2e-lock`, `e2e-lock-wait` and `e2e-lock-off`.** Each case builds a throwaway tree with `mktree` and copies `scripts/bench` into it alone. Since this slice the lock runs its command under the process supervisor, and `common.sh` looks for `scripts/lib/supervise.sh` beside the core, then beside `BENCH_ROOT`, then in `BENCH_SV_LIB`. The tree had none of these, so every `bench.sh lock run` in it exited 2 before running anything. A tree holding `scripts/bench` alone, with a private `BENCH_STATE`, reproduces it:

```
$ BENCH_STATE=<scratch> sh <tree>/scripts/bench/bench.sh lock run gate -- echo ran
bench: cannot find the process supervisor, scripts/lib/supervise.sh
(status 2)
```

With `scripts/lib` copied beside the core, the same call prints `ran` and exits 0. The stub `pins.sh` never started under the lock (`e2e-lock`), the holder never took it (`e2e-lock-wait`), and the last `e2e-lock-off` run, which has the lock on and expects the generator's own 3, got the lock's 2. The four off reasons passed, since none of them calls `bench.sh`. The dependency is deliberate. Decision 0016 withdrew moving the core to other repositories, and the core now needs `scripts/lib`, as every real tree has it. So the check was wrong, not the code. Its two lock trees now get `scripts/lib/supervise.sh` and `supervise.c` beside the core (the trees already had `scripts/lib/bounded.py`), and a comment says why.

**`tests/check-image-decoder-selftest.sh`, case (l).** Case (l) pinned FIX201's accepted behaviour: a TERM to the check's pid ends the check, and the supervised run goes on until its 4 s deadline. This slice's parent watch changed that. The check's supervisor is the check's child, so when the check dies the supervisor sees `parent-gone`, sends the group TERM and the run ends at once, which is the "0 s after it started" in the gate. The supervisor's events for the run, linked out of the check's scratch directory before the TERM, prove it:

```
spawned pid=<P> pgid=<P>
parent-gone pid=<check>
term-sent name=TERM
exited status=0
group-empty
reaped status=0
```

The events show `parent-gone` and then `term-sent`, with no `deadline`. Case (l) now requires the run to end at the check's TERM: the stub sees the stop less than 3 s after it starts, and the events, which the stub hard-links to the self-test's scratch before it says `start` (the check's EXIT trap removes the check's own directory), show `parent-gone` and no `deadline`. Its other guarantees stay: the check exits 143, and the fifo every member holds reaches end of file, so nothing outlives the run. `docs/runbook/FIX201.md` describes the new behaviour.

On `6e7207a9` (the two fixes; the commit after it changes this runbook alone), from the worktree, `BENCH_LOCK=0`:

| Check | Final line |
|---|---|
| `tests/check-metalfx-report.sh` (40-minute bound) | `check-metalfx-report: ok (123 mutants killed)`, status 0, 1749 s |
| `tests/check-image-decoder-selftest.sh` | `check-image-decoder-selftest: ok (12 cases: ... a TERM to the check's pid ending its run through the supervisor's parent watch)`, 62 s |
| `tests/check-bounded-run.sh` | `check-bounded-run: ok (guard, 66 mutants refused, probe, the supervisor cases and their 14 mutants, pyprobe and its 10 mutants)` |
| `tests/check-supervise.sh` | `check-supervise: ok (8 s)` |

### Round 7: the CI runner's EPERM

The merge gate passed on this host, but on PR #849 the CI job `invariants_macos (harness)`, which runs on a GitHub-hosted macOS runner, failed `tests/check-bench.sh`'s `t_lock_stop`:

```
check-bench:   stopped.out: supervise: sh: cannot signal the group <G>: Operation not permitted
check-bench:   term.out: supervise: sh: cannot signal the group <G>: Operation not permitted
check-bench: stop: the lock shell printed a line that is not its own (a job notice), above
```

**The cause, traced.** Both lines come from `sv_group` in `scripts/lib/supervise.c`, which is the only place that says "cannot signal the group". When a TERM reaches the lock shell's supervisor, `sv_stop` sends the group TERM and then, at once, CONT. `t_lock_stop` hits this twice. In `term.out` the members are `gc.sh`, its `sh -c` and that shell's `sleep`. In `stopped.out` the test first stops the whole group with STOP. `man 2 kill` says EPERM is returned for a group "if any members of the group could not be signaled". A probe on this host (macOS 27.2.1, a throwaway C program, not committed) shows what that means for zombies:

| Group at the `kill(-pgid, sig)` | Answer |
|---|---|
| the unreaped leader alone, a zombie | `EPERM` (CONT and TERM alike) |
| a zombie leader and a running member | 0 |
| the zombie leader, its member reaped by launchd | `EPERM` |
| the leader reaped, nothing left | `ESRCH` |
| TERM then CONT at once to a running group, 300 runs | 297 ok, 3 `EPERM` |
| the same to a stopped group, 300 runs | 298 ok, 2 `EPERM` |
| a stopped process sent TERM, 200 ms later | it has exited, with no CONT |

So the CONT of a stop gets EPERM whenever the TERM has ended every member before the CONT is sent. A stopped group does not prevent that, since on macOS a TERM with its default action ends a stopped process at once. At that moment the supervisor has not yet read the leader's exit from its kqueue, so `sv_exited` is 0. The old test, `sv_scan() > 0 || !sv_exited`, therefore said the line: `sv_scan` counts a watched member whose exit is unread even after it has exited. The leader-alone case its comment named was only one form of the zombie group. The other two candidates do not fit. A member that is setuid or belongs to another user would make every run fail, not about 1 run in 100. And the members are the check's own `sh` and `sleep`. The runner's session setup is the same for every check in the job, and `check-supervise` and `check-bounded-run` passed there. This host is fast enough that the CONT usually lands before the members finish exiting, so the race is rare here. The hosted runner is a small virtual machine, and there the signalled members more often run before the supervisor's next system call.

**The red, made deterministic.** The test build has a new clock byte, S. It makes the next stop say `held-stop` between its signal and its CONT and wait there for L. The new case `term-race` in `tests/supervise/supervise_test.c` runs a leader with one member. It sends S and a probe, sends the supervisor TERM, waits for `held-stop`, and reads both processes' `sig=TERM`. It then waits on its own kqueue until both have exited, so the group holds only zombies, and only then lets the CONT go. On `7109f966` it fails 50 runs out of 50:

```
FAIL term-race (/bin/bash): the supervisor said something of a group whose members had all exited: supervise: fake: cannot signal the group <G>: Operation not permitted
```

**The fix.** `sv_group` excuses an EPERM only when the new `sv_zombies` finds every listed member of the group, the leader included, a zombie or gone. It reads their state from the process table: `sysctl` `KERN_PROC_PID`, with `p_stat` `SZOMB`, or an entry of length 0 once the member is reaped. Any other answer, a process it cannot read, or a listing it cannot make counts as running, so a member that truly cannot be signalled is still said. `proc_pidinfo`, which `sv_alive` uses, would not do here: on this host it fails with EPERM for a running process of another user (pid 1) exactly as it fails for a zombie, so a check built on it would hide a real refusal. Only the message changed. The counting that decides when the group is empty and the lock is free (`sv_count`, `sv_finish`) is the same, so a member that may still run still holds the lock. No signal disposition or process group changed. On `fe47ec97` it passes 50 runs out of 50 (`ok term-race (/bin/bash)`), and the whole runner passes.

**The mutant.** `zombie-runs` in `tests/check-supervise.sh` takes a zombie to run (`if (len != 0 && kp.kp_proc.p_stat != SZOMB)` becomes `if (len != 0)`). Its pattern occurs once in `supervise.c`, and the mutant helper checks that it changes exactly one line. It is refused by its own line:

```
check-supervise: mutant zombie-runs fails term-race: the supervisor said something of a group whose members had all exited
```

The other eleven mutants are refused as before, each changing one line.

On `fe47ec97` (the fix; the commit after it changes this runbook alone), from the worktree, `BENCH_LOCK=0`, each check with a 40-minute bound:

| Check | Final line |
|---|---|
| `tests/check-supervise.sh` | `check-supervise: ok (8 s)`, with `term-race` and the twelve mutants |
| `tests/check-bounded-run.sh` | `check-bounded-run: ok (guard, 66 mutants refused, probe, the supervisor cases and their 14 mutants, pyprobe and its 10 mutants)` |
| `tests/check-bench.sh` | `check-bench: ok`, `t_lock_stop` and the mutant `gc-notice` included |
| `tests/check-metalfx-report.sh` | `check-metalfx-report: ok (123 mutants killed)`, status 0, 1733 s |
| `tests/check-image-decoder-selftest.sh` | `check-image-decoder-selftest: ok (12 cases: ... a TERM to the check's pid ending its run through the supervisor's parent watch)` |

The runner's own verdict comes when the CI job runs again. On this host the race is rare, but `term-race` produces it on every run.

**Round 8: the fail-closed side.** Review round 7 (I1) found that nothing tested the other direction: a mutant that excuses every EPERM passed all 24 cases. The test build has a new clock byte, E. It makes the next signal `sv_group` sends go out as ever, but its result is taken as -1 with `errno` EPERM. The seam is under `#ifdef SUPERVISE_TEST` only; `unifdef -USUPERVISE_TEST scripts/lib/supervise.c` leaves just the comment that names the byte. The new case `eperm-live` starts `exec` with a forked member, and both ignore TERM. It sends E and a probe, then sends the supervisor TERM. Once `term-sent` arrives, both processes have said `sig=TERM ignored` and still answer a ping. Standard error must then already hold `cannot signal the group ... Operation not permitted`, because the line is written before `term-sent`, so a read that cannot block finds it. G then ends the grace, and KILL empties the group with status 143. It needs the clock, like `term-race`, and it passes against the test build with both caller shells, the table of 8, the held fake and the sanitizer build. With the seam in place, against the mutant that excuses every EPERM, it is red:

```
FAIL eperm-live (/bin/bash): a refused signal to a group that runs was not said:
```

Two mutants in `tests/check-supervise.sh` now pin it. `eperm-excused` uses the card's sed, `if (e != EPERM || !sv_zombies())` becomes `if (e != EPERM)`. It leaves `sv_zombies` uncalled, so it is built with `-Wno-unused-function`. `zombies-true` makes `sv_zombies` return 1 at once. Its sed is limited to the body of `sv_zombies`, because `sv_scan` makes the same `proc_listpgrppids` call. Each pattern changes exactly one line, and each mutant is refused by its own line:

```
check-supervise: mutant eperm-excused fails eperm-live: a refused signal to a group that runs was not said
check-supervise: mutant zombies-true fails eperm-live: a refused signal to a group that runs was not said
```

The header now counts fourteen mutants, as many as there are `^mutant ` lines. The review's optional N1 was not taken: it is a leader that leaves its group for another group in the session while every member left behind is a zombie. The change to `sv_zombies` would be small, but a case for it needs a fake that moves itself into its caller's group, and only the diagnostic is at stake: `sv_step` still reports `group-left` and returns 126.

On `6e97c266` (the round's last code commit; the commit after it changes this runbook alone), from the worktree, `BENCH_LOCK=0`:

| Check | Bound | Final line |
|---|---|---|
| `tests/check-supervise.sh` | 10 min | `check-supervise: ok (5 s)`, with `eperm-live` and the fourteen mutants |
| `tests/check-bounded-run.sh` | 40 min | `check-bounded-run: ok (guard, 66 mutants refused, probe, the supervisor cases and their 14 mutants, pyprobe and its 10 mutants)`, 490 s |
| `tests/check-bench.sh` | 40 min | `check-bench: ok`, 592 s |

The first `check-bench` run was started under `nohup`, which leaves HUP ignored, so the lock shell could not trap it. `t_lock_tokens` then failed with `release: wanted exit 129 on HUP, got 0`. That was the launch, not the change: the run above was started with HUP at its default, and it passed.

**Round 10: the runner's EPERM again.** On `270bdc5f` the CI job `invariants_macos (harness)` failed `t_lock_stop` once more:

```
check-bench:   term.out: supervise: sh: cannot signal the group <G>: Operation not permitted
check-bench:   left.err: supervise: sh: cannot signal the group <G>: Operation not permitted
check-bench: stop: the lock shell printed a line that is not its own (a job notice), above
```

Round 7's `sv_zombies` excuses an EPERM only when every listed member is a zombie or gone, so on the runner the group kill was refused while at least one member read as neither. This never happens on this host, and the line said nothing about the members, so the cause is not proven. Review round 7's correctness pass named the likely one: a member that is exiting but not yet a zombie, whose `kinfo_proc` shows `p_stat` `SRUN` or `SSTOP` with `P_WEXIT` set in `p_flag` (or a process in the middle of an exec).

The fix has three parts, all in `sv_group`'s error path, so a stop whose signal is not refused takes no longer and the lock's timing is unchanged:

- `sv_zombies` takes a member with `P_WEXIT` as exiting, like a zombie (`sv_exiting`).
- On an EPERM, the new `sv_recheck` reads the group again every 5 ms for at most 100 ms. It excuses the refusal as soon as every member is a zombie, exiting or gone. If one still runs at the end of the bound, the line is said. The time comes from `sv_now` and the wait from `sv_pause`; with the test clock, the 100 ms pass at once, a poll at a time, so no case waits on time.
- A line that is said names each member as last read, for example `(members: 38122 stat=2 wexit=0 flag=0x4 38121 stat=2 wexit=0 flag=0x4004)`. That is the pid, `p_stat`, whether `P_WEXIT` is set and the whole `p_flag`, or `gone` or `unread`. If CI fails again, the line says why.

The test build has one more clock byte, R. It makes the next re-check say `held-recheck` after its first read and wait there for L. `unifdef -USUPERVISE_TEST scripts/lib/supervise.c` again leaves only the comment that names the byte. The new case `eperm-exiting` runs a leader with a member that ignores TERM. It sends E, R and G, then a probe, and sends the supervisor TERM. The TERM ends the leader, and the re-check's first read finds the member running. In the hold the member exits. After L the next read finds a zombie leader and a gone member, so nothing may be said, and the status is 143. Against `acdff262` (round 9's `supervise.c`) it is red:

```
FAIL eperm-exiting (/bin/bash): no held-recheck event: the refusal was not read again (events: ...; stderr: supervise: fake: cannot signal the group <G>: Operation not permitted
```

`eperm-live` now also checks that the line names both running members, each with `stat=` and `wexit=0`. Against round 9's `supervise.c` it is red:

```
FAIL eperm-live (/bin/bash): the refusal's line does not name the running members: supervise: fake: cannot signal the group <G>: Operation not permitted
```

Both pass on `a68156a5`, with the whole runner.

`tests/check-supervise.sh` now has sixteen mutants. Three round 7 and round 8 patterns no longer fit and were retargeted. `zombie-runs` makes `sv_exiting` return 0. `eperm-excused` drops the `sv_recheck` call. `zombies-true` keeps its sed, now limited to `sv_zombies(char *desc, size_t size)`. Two are new:

- `wexit-live` makes `sv_exiting` return 1, so every member is taken as exiting.
- `recheck-once` cuts the bound to the first read (`end = sv_now()`).

`zombie-runs` and `wexit-live` leave `kp` unused, so they are built with `-Wno-unused-parameter`. Each is refused by its own line:

```
check-supervise: mutant zombie-runs fails term-race: the supervisor said something of a group whose members had all exited
check-supervise: mutant eperm-excused fails eperm-live: a refused signal to a group that runs was not said
check-supervise: mutant zombies-true fails eperm-live: a refused signal to a group that runs was not said
check-supervise: mutant wexit-live fails eperm-live: a refused signal to a group that runs was not said
check-supervise: mutant recheck-once fails eperm-exiting: a refused signal to a group whose members had exited within the bound was said
```

Seven checks build or mutate `supervise.c`. Only `check-gate-parallel` mutates it. Its four `cmutant` targets (`kill(-sv_leader, sig) :`, `sv_group(SIGKILL, "kill-sent");` twice and `sv_group(SIGCONT, NULL);`) are lines this round did not change, and each still occurs once. On `bc474f60` (the round's last code commit; the commit after it changes this runbook alone), from the worktree, `BENCH_LOCK=0`, each run in the foreground with HUP at its default:

| Check | Bound | Final line |
|---|---|---|
| `tests/check-supervise.sh` | 10 min | `check-supervise: ok (6 s)`, with `eperm-exiting` and the sixteen mutants |
| `tests/check-bench.sh` | 40 min | `check-bench: ok`, `t_lock_stop` and the mutant `gc-notice` included |
| `tests/check-bounded-run.sh` | 40 min | `check-bounded-run: ok (guard, 66 mutants refused, probe, the supervisor cases and their 14 mutants, pyprobe and its 10 mutants)` |
| `tests/check-gate-parallel.sh` | 40 min | `check-gate-parallel: ok (37 cases, 104 mutants caught)`, 638 s |
| `tests/check-bench-entry.sh` | 40 min | `check-bench-entry: ok`, 123 s |
| `tests/check-metalfx-report.sh` | 40 min | `check-metalfx-report: ok (123 mutants killed)`, 1725 s |
| `tests/check-ci-map.sh` | none | `check-ci-map: ok (60 checks in the map, 32 mutants refused)`, 46 s |

The first runs of `check-gate-parallel` and `check-metalfx-report` were given a 590-second bound, too short for either, and were ended by it before their last line. That was the bound, not the change: the runs above had the 40-minute bound.

### Files outside the card's list

- **`scripts/lib/supervise.c`, `tests/supervise/supervise_test.c`,
  `tests/check-supervise.sh`**: the parent-death watch the card's "What remains" names,
  its cases (`parent-gone`; round 1's `orphan` and `parent-race`) and its four mutants;
  round 7's `sv_zombies`, the test clock's byte S, the case `term-race` and the mutant
  `zombie-runs`; round 8's byte E, the case `eperm-live` and the mutants `eperm-excused`
  and `zombies-true`.
- **`scripts/ios-sim.sh`**: the slice 3 caller "What remains" named (only the launch call sites,
  their helpers and a dead `bench_on_signal`).
- **`scripts/pins.sh`**: its dead `bench_on_signal` and the comment naming
  `bench_undefer` (two lines), so no deleted name is left in `scripts/`.
- **`tests/check-metalfx-report.sh`, `tests/check-image-decoder-selftest.sh`,
  `docs/runbook/FIX201.md`**: round 6, the two gate checks above.

## What remains

- **The stale comments in `scripts/test.sh`** (lines 25 and 110 name `bench_spawn`),
  for the card that may touch it (#761), and `CLAUDE.md`'s freeze rule, whose
  primitives are now deleted.
- **The once-only measurement** of `check-bench` (before and after) and the whole
  `check-bench`, `check-gate-parallel` and `check-require-guards` runs: the hold
  script `hold-TASK221s3.sh`; their results are recorded here from its log.
