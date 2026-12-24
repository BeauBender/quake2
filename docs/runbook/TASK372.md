# TASK372: one rule for the stop of a process group

Card #1584. Two programs own a command's process group: the process supervisor (`scripts/lib/supervise.c`) and the
heavy-job lock's grant (`scripts/lib/grant.c`). Each stopped it in its own way, and each lacked something the other
had. Both now include `scripts/lib/supervise_group.h`, whose header comment states the rule.

## What was wrong

- A QUIT ended the supervisor and left its command running: only INT, TERM and HUP were forwarded.
- The grant took EPERM for "the group is gone". macOS answers `kill(-pgid)` with EPERM for a group of zombies, and
  also for one with a live member that this user may not signal (kill(2): "When signaling a process group, this error
  is returned if any members of the group could not be signaled."), so the units could be freed beside a live process.
- The grant freed its units after the KILL and 2 s, whatever was left of the group, and said nothing.
- The supervisor took a listing that failed for an empty group: `proc_listpgrppids` gives 0 with `errno` set then, and
  it looked for a negative count. So it said `group-empty` and gave the command's status beside a running member.

## Decisions

- **Gone** means that no member of the group can still run its program, as the kernel's process table says
  (`sg_left`): a zombie and a process past the start of its exit (`P_WEXIT`) cannot. What cannot be read or listed
  counts as running, in both programs (`sg_list`).
- **A listing is not enough by itself.** It is read one member at a time, so a member may fork and exit between the
  listing and its read. The group is gone only when every process of a listing had ended before that listing was
  made; else it is listed again. In 200 of 200 tries a process whose `NOTE_EXIT` had been read was a zombie.
- **A process being torn down** (`P_WEXIT`, no zombie yet) is waited for within the `--grace` and the wait after the
  KILL, since the kernel still frees what it had, and does not hold the units past them: no signal ends it. No case
  and no mutant forces that window: it is the kernel's, a few steps long, and only load makes it longer. Without the
  wait 2 of 80 runs of the signal rows saw a member that still answered a signal after `freed`; with it none of 480
  did.
- **A member that outlives the KILL** keeps the grant alive with its units held (record 0017, section 3, rule 4). The
  grant says so once for a hold (and once more when only then it finds that the process table cannot be read), sends
  the KILL again every 200 ms, and ends with the command's own status once the group is gone. The KILL is repeated
  for a process forked as the first one was sent.
  - For it: older trees' grants on the same state respect the kernel's lock and would know no new record; the next
    grant has nothing to look up; a KILL of the grant ends the hold.
  - Against it: the wait has no bound of its own. A process that no KILL ends, or a process of another user left in
    the group, holds the host's lock and keeps the call from returning until it ends or a person KILLs the grant. A
    TERM to the grant does nothing meanwhile.
  - Not taken: a grant that ends and leaves a record of the group. The next grant would have to judge a group id that
    the kernel may have given to someone else.
- **Where the process table cannot be read at all** (a sandbox that denies `process-info`), nothing shows that a group
  is gone. The supervisor then ends every command with 126, after its two waits, and the grant holds its units until a
  person KILLs it: its line says that the table cannot be read, and gives its pid. Under
  `sandbox-exec -p '(version 1)(allow default)(deny process-info*)'`, with a command that exits 0 and leaves a member
  that ignores TERM:

      before: status 0    ... exited status=0;group-empty;reaped status=0;       and the member runs
      after:  status 126  ... exited status=0;term-sent name=TERM;grace-end;kill-sent;group-left count=1;

- **What stays different** is in the header's comment: the supervisor counts from kqueue events and forwards the
  signal it got; the grant polls, sends the command TERM first, and stays after a KILL that failed.
- The grant's stop now sends CONT to the group after its TERM, as the supervisor's does.

## What the lock's readers show while the grant stays

By trace, `scripts/bench/core/lock.sh` unchanged. The grant stops its group only once the lock shell has exited, and
the lock shell gives up its part first (`bench_lock_release`): it removes the quiet marker, the hold's records and
`<state>/lock`, and writes `freed` to `lock.log`. So while the grant stays:

- `bench.sh lock status` shows the hold as `lock=waiting`, not `lock=held`, since `<state>/lock` does not name it;
- `lock.log` says that the hold was freed;
- a `lock run` of a tree with the grant that needs what it holds waits, and names its label and pid as the holder;
- a tree older than the grant looks only at `<state>/lock`, so it is not held off and takes the lock.

The grant's own line on the caller's standard error is what tells. `lock run` hardly comes there: its command runs in
the supervisor's group, not in the grant's, which has only the lock shell and its helpers, and for a command that could
not be stopped the lock shell itself waits, before it gives anything up (FIX184: `lock=held` with `untold=`).

## Who reads the supervisor's status by number

A QUIT to the supervisor now gives 131, with the group stopped and a `reaped` event. Before, the QUIT ended it with no
`reaped` event, which its callers read as "the command may still run", as it did.

| Reader | What it does with 131 |
|---|---|
| `scripts/lib/bounded.py`, `_outcome` | with `reaped`, a status over 128 is `signal`, here number 3 (before: `Untold`) |
| `scripts/metalfx-report/mfx.py`, `scripts/pins/rtvar.py`, `scripts/upscale-report/report.py` | through `bounded.py`; they single out only `timeout` |
| `scripts/lib/supervise.sh`, `sv_wait` | a status over 128 may be a trap's end of the wait: it waits again while the supervisor is there, then keeps it |
| `scripts/bench/core/common.sh`, `bench_bounded_run`, `bench_bounded_stop` | judge 124, 125 and 126 by the events and pass any other on (before: a lost supervisor, 125 and a group record) |
| `scripts/gate-checks.sh`, `.claude/hooks/pins-prune-after-merge.sh` | anything but 0 is a failure |
| `scripts/test.sh`, its record | a last status over 128 is `signal` |
| `tests/check-bounded-run.sh`, the outcome table | a row of its own for 131 |
| `tests/check-bench.sh`, `tests/check-bounded-run.sh`, the lock runs | expect 143, 130 or 137: they send TERM, INT or KILL, whose statuses did not change; and 125 from a lock run whose supervisor was KILLed |

A caller that starts the supervisor with QUIT ignored (a background job of a shell without job control) keeps that:
the case `quit-ignored`. The grant's status after a QUIT is still 143, since it sends its command TERM.

## The table of cases

`tests/supervise/supervise_test.c` marks the rows that both programs must pass. `tests/check-supervise.sh` runs every
row against the supervisor and the marked ones against the grant (`--grant`): the test build, with both fakes and
under the sanitizers, and the release build for the rows that need no test clock. After a case that failed, or passed
its bound, the runner KILLs the program, the command's group and every fake, and waits for them. The check says at its
end whether a process that a case started still runs, each known by its pid and its start time; before that it leaves
one on purpose, to show that it would be found.

| Row | What must hold |
|---|---|
| `signal-int`, `signal-term`, `signal-hup`, `signal-quit` | the command and a second member have ended; 128 + n, or 143 from the grant |
| `eperm-member` | a refused TERM is said, and nothing is freed while a member runs |
| `kill-member` | a member outlives the KILL: `group-left` and a line; the supervisor exits 126; the grant holds the timing unit, KILLs again, then frees it |
| `kill-leader` | the same for the command itself, after a stop; a member that then outlives the KILL too is not said again |
| `leader-unread` | the same, and the process table cannot be read by the time the member is left: a second line says that, with the grant's pid; in the supervisor this row shows no more than `kill-leader`, and `unread` shows its rule for an unreadable member |
| `fork-late` | a process forked after the listing is seen |
| `stopped-member` | a member stopped between the stop's signal and its CONT goes on |
| `unlisted` | a group that cannot be listed is taken to run, and the line says that the process table cannot be read |
| `unread` | so is a member that cannot be read |

`stopped-member` stops the member only once every other process of the group has ended. In launchd's session (that of
CI's runner) the exit of the grant's watcher, whose parent is launchd, orphans the group, and the kernel then sends a
group with a stopped member HUP and CONT (XNU `fixjobc` and `orphanpg` in `bsd/kern/kern_proc.c`, called from
`proc_exit` in `bsd/kern/kern_exit.c`, tag xnu-11417.101.15), which stood in for the CONT that `g-no-cont` drops.

The rows against the programs as they were at 3629f62ec (the grant with the test clock added and nothing else):

    FAIL signal-quit (/bin/bash): QUIT to the supervisor was not forwarded (events: spawned pid=N pgid=N)
    FAIL eperm-member (/bin/bash): a refused signal was taken for the end of the group: a member still ran (it said alive)
    FAIL kill-member (/bin/bash): what outlived the KILL was not said (events: granted timing freed)
    FAIL kill-leader: not done within its bound

The first is the supervisor, the others the grant. The supervisor passed `eperm-member` before, and the grant the four
signal rows. `fork-late` tests a reading of the group that the old grant did not have; its mutant is red.

`unlisted` against the supervisor as it was, with the clock's byte that makes a listing fail and nothing else:

    FAIL unlisted (/bin/bash): a group that cannot be listed was taken to have ended (events: spawned pid=N pgid=N

## Mutants

Each rule that the header states has a mutant, but for two: the wait for a process that is being torn down
(Decisions), and, in the supervisor, a signal that was ignored when it started. That one has only its cases,
`int-ignored` and `quit-ignored`, which fail without it; the grant's half has the mutant `hup-caught` of
`tests/check-grant.sh`.

| Mutant | Row | What it drops |
|---|---|---|
| `no-forward-term`, `no-forward-quit`, `g-no-forward-quit` | `signal-term`, `signal-quit` | a signal of `sg_forward` (`g-`: in the grant) |
| `g-eperm-gone` | `eperm-member` | the second look after a refusal |
| `g-left-freed`, `g-leader-freed` | `kill-member`, `kill-leader` | the hold after a KILL that failed |
| `g-left-unsaid` | `kill-member` | the line and the event |
| `g-said-twice` | `kill-leader` | that it is said once for a hold |
| `g-blind-unsaid` | `leader-unread` | that a process table that cannot be read is said even then |
| `g-one-kill` | `kill-member` | the KILLs after the first |
| `g-one-listing` | `fork-late` | the second listing |
| `no-cont`, `g-no-cont` | `stopped-member` | the CONT |
| `unlisted-gone`, `g-unlisted-gone` | `unlisted` | that a listing can fail |
| `unread-gone`, `g-unread-gone` | `unread` | that a member that cannot be read counts |
| `g-zombie-holds` | `signal-term` | that a zombie holds nothing |

That a group id of 0 or 1, or the caller's own, is never signalled is tested apart, by a program of a few lines over the
header whose `kill` signals nothing, with a mutant for each half of the test. The mutants of the supervisor's own code
are as before, moved to the header where their line went.

## Cost

`tests/check-supervise.sh` takes about 10 s more: 17 and 19 s before, 26 to 36 s after, on a host at load 8 to 12. About
2 s of that is the process left on purpose, which is waited for twice. Under `scripts/gate-checks.sh` it takes no longer
(26 s and 27 s, run in turn), since nothing is left for the gate to stop. `tests/check-grant.sh` has two more builds of
the grant.
