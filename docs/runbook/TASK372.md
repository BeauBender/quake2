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

## Decisions

- **Gone** means that no member of the group can still run its program, as the kernel's process table says
  (`sg_left`): a zombie and a process past the start of its exit (`P_WEXIT`) cannot. What cannot be read or listed
  counts as running.
- **A listing is not enough by itself.** It is read one member at a time, so a member may fork and exit between the
  listing and its read. The group is gone only when every process of a listing had ended before that listing was
  made; else it is listed again. In 200 of 200 tries a process whose `NOTE_EXIT` had been read was a zombie.
- **A process being torn down** (`P_WEXIT`, no zombie yet) is waited for within the `--grace` and the wait after the
  KILL, since the kernel still frees what it had, and does not hold the units past them: no signal ends it. No case
  forces that window. Without the wait 2 of 80 runs of the signal rows saw a member that still answered a signal
  after `freed`; with it none of 480 did.
- **A member that outlives the KILL** keeps the grant alive with its units held (record 0017, section 3, rule 4). The
  grant says so once, sends the KILL again every 200 ms, and ends with the command's own status once the group is
  gone. The KILL is repeated for a process forked as the first one was sent.
  - For it: older trees' grants on the same state respect the kernel's lock and would know no new record; the next
    grant has nothing to look up; a KILL of the grant ends the hold.
  - Against it: the wait has no bound of its own. A process that no KILL ends, or a process of another user left in
    the group, holds the host's lock and keeps the call from returning until it ends or a person KILLs the grant. A
    TERM to the grant does nothing meanwhile. If the process table cannot be read, the group counts as running.
  - Not taken: a grant that ends and leaves a record of the group. The next grant would have to judge a group id that
    the kernel may have given to someone else.
- **What stays different** is in the header's comment: the supervisor counts from kqueue events and forwards the
  signal it got; the grant polls, sends the command TERM first, and stays after a KILL that failed.
- The grant's stop now sends CONT to the group after its TERM, as the supervisor's does.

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
| `tests/check-bench.sh`, `tests/check-bounded-run.sh`, the lock runs | expect 143, 130 or 137: they send TERM, INT or KILL, whose statuses did not change |

A caller that starts the supervisor with QUIT ignored (a background job of a shell without job control) keeps that:
the case `quit-ignored`. The grant's status after a QUIT is still 143, since it sends its command TERM.

## The table of cases

`tests/supervise/supervise_test.c` marks the rows that both programs must pass. `tests/check-supervise.sh` runs every
row against the supervisor and the marked ones against the grant (`--grant`): the test build, with both fakes and
under the sanitizers, and the release build for the rows that need no test clock.

| Row | What must hold |
|---|---|
| `signal-int`, `signal-term`, `signal-hup`, `signal-quit` | the command and a second member have ended; 128 + n, or 143 from the grant |
| `eperm-member` | a refused TERM is said, and nothing is freed while a member runs |
| `kill-member` | a member outlives the KILL: `group-left` and a line; the supervisor exits 126; the grant holds the timing unit, KILLs again, then frees it |
| `kill-leader` | the same for the command itself, after a stop |
| `fork-late` | a process forked after the listing is seen |

The rows against the programs as they were at 3629f62ec (the grant with the test clock added and nothing else):

    FAIL signal-quit (/bin/bash): QUIT to the supervisor was not forwarded (events: spawned pid=N pgid=N)
    FAIL eperm-member (/bin/bash): a refused signal was taken for the end of the group: a member still ran (it said alive)
    FAIL kill-member (/bin/bash): what outlived the KILL was not said (events: granted timing freed)
    FAIL kill-leader: not done within its bound

The first is the supervisor, the others the grant. The supervisor passed `eperm-member` before, and the grant the four
signal rows. `fork-late` tests a reading of the group that the old grant did not have; its mutant is red.

## Mutants

| Mutant | Row | What it drops |
|---|---|---|
| `no-forward-term`, `no-forward-quit`, `g-no-forward-quit` | `signal-term`, `signal-quit` | a signal of `sg_forward` (`g-`: in the grant) |
| `g-eperm-gone` | `eperm-member` | the second look after a refusal |
| `g-left-freed`, `g-leader-freed` | `kill-member`, `kill-leader` | the hold after a KILL that failed |
| `g-left-unsaid` | `kill-member` | the line and the event |
| `g-one-kill` | `kill-member` | the KILLs after the first |
| `g-one-listing` | `fork-late` | the second listing |
| `g-zombie-holds` | `signal-term` | that a zombie holds nothing |

The mutants of the supervisor's own code are as before, moved to the header where their line went.

## Cost

`tests/check-supervise.sh` takes 11 to 14 s more: 17 and 19 s before, 28 and 33 s after, run in turn on a host at load
10 to 12. About 2 s of that is `g-zombie-holds`, which ends only at its bound. `tests/check-grant.sh` has one more
build of the grant.
