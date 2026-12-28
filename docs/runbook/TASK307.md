# TASK307: the image-decoder self-test runs on the supervisor

Card #1072. Slice b moved the self-test's process control onto `scripts/lib/supervise.c`
([record 0016](../decisions/0016-harness-supervision.md)). Slice a, below it, was the interim bound on two
helpers; `leader.pl` and `anchor.pl`, which it names, are gone since slice b.

## Slice b: no supervisor made by hand

`run` (each case but (l)) starts the check as the command of `supervise --timeout 120 --events 9`. The check
leads a group of its own there, and the events say how it ended. When the leader exits and a member of its
group still runs, the supervisor says `term-sent` after `exited`; with none left, `group-empty` follows
`exited`. The function `left` reads that. Cases (b) and (c) demand that nothing was left, and (h), the check
with a plain bound in place of its supervisor, demands that something was.

The stopped target is a stand-in that ignores SIGHUP and reads a fifo that never ends. The kernel sends SIGHUP
and SIGCONT to a group that is orphaned with a stopped member, and those would end the check's own small
programs before the supervisor looks. With the stand-in (h) needs no process to hold the group, and it has no
inconclusive result any more. The switch that made such a result a failure, `IMGDEC_SELFTEST_STRICT`, is gone
from the self-test and from the keep list of `scripts/lib/gate-env.sh`; it had no `_REQUIRE` name and no entry in
`tests/ci-skip-allow.txt`.

| Case | Now | The fault it was for | Found by |
|---|---|---|---|
| (h) | stays, on events | the check bounds a run without ending its group | (h), and (b) and (c) for the check itself |
| (n) | gone | the end of a group signals a number that another process has now | `tests/check-supervise.sh`: `leader-first`, mutants `reap-early` and `no-wnowait` |
| (o) | gone | the caller is KILLed and a stopped target stays | `parent-gone`, mutants `no-parent-watch` and `parent-no-stop`; `stopped-member`, mutant `no-cont` |
| (p) | gone | told to end while the check runs, the group stays | `signal-term`, mutant `no-forward-term`; `term-ignored`, mutant `drop-kill` |
| (q) | gone | at the bound the group stays | `deadline`, mutant `timeout-zero`; `term-ignored`, mutant `drop-kill` |

Cases (n) to (q) tested `anchor.pl` alone, on a stand-in for the check, so none could find a fault of the
check.

The card named three needs. No line of `supervise.c` changed for them:

- a leader that holds the group until told: not needed, since `left` is read from the events after the end;
- an end-now control: a signal to the supervisor is one (`signal-term`), and its caller's end is another
  (`parent-gone`); no case of the self-test uses a descriptor for it;
- a group-empty event: it was there (`group-empty`; mutants `no-forget`, `no-relist` and `unlisted-gone`).

Three more waits went with the anchor. The unrelated process of (c) runs under a supervisor until its input
ends, and its events must be `exited status=0`, `group-empty`, `reaped status=0`: a KILL of the self-test's
pid in case (c) left no process of its scratch directory 1 s later (`pgrep -f`). (k) reads its fifo in the
foreground, for 30 s at most, where `escape.pl` ends itself after 120 s, so a helper that the cleanup missed
is still there when the read's time ends (the break of the cleanup below). (l) reads the check's status as a
line on its fifo and demands `parent-gone` and no `deadline`, where it also counted seconds. (l) runs the
check with no supervisor of the self-test's own: that one would stop the check's supervisor, a member of the
check's group, when the check ends.

### The guard

`tests/check-wallclock-selftests.sh` counts `setpgrp`, `waitpid` and a group's KILL in each harness self-test, and
refuses a count above its line in `tests/baselines/wallclock-selftests.txt` or a line of these three without a
reason. This self-test has no line for them, so the first one that the check sees is refused. The mutants `group-heredoc`, `group-kill`,
`wait-by-hand`, `date-bound` and `group-no-reason` show it on a planted check. The card asked for the guard in
`tests/check-bounded-run.sh`, before this check existed. What it misses, the shell's `wait "$pid"` among it, is in
[FIX350](FIX350.md).

### The faults, before and after

One break at a time in a copy of the tree, with the self-test before and after this slice:

| Break | Red before | Red after |
|---|---|---|
| a plain bound in place of the supervisor | (a) (b) (m) (c) (f) (g) (l), 15 lines | the same cases, 15 lines; (b) and (c) say "the check left a process in its own group" where they said that the stopped target is still there |
| `--events 9` dropped | (f) (g) (l) | the same |
| the scan for `escaped` dropped | (g) | the same |
| the probe not run | (a) (b) (m) (f) (h) | (a) (b) (m) (f) |
| the skip ends with status 1 | (m) | the same |
| a bad probe bound not refused | (e) | the same |
| every process named `imgdecode_plain` KILLed | (c) | (c) (h) |
| the good run ends with status 1 | (d) | the same |
| the supervisor started by a shell in between | (l) | the same |

A break that touches the line that mutant (h), (i) or (j) changes fails that mutant too, "the mutation did not
change the check". Two breaks of the self-test itself: `left` that never finds a process fails (h), and a
cleanup that forgets `esc.pids` fails (k), as it did before.

## Slice a: a killed self-test leaves no orphan group leader

### The orphan

`tests/check-image-decoder-selftest.sh`, case (n), starts `leader.pl`: a perl process that puts itself in a
group of its own, detaches, writes its pid to `n.ready` and blocks on a fifo that nothing writes. Case (n)
ends it by pid (`end_own`). A self-test killed with SIGKILL before that point never runs `end_own`, so the
leader waited for ever.

### The bound

`leader.pl` now sets `$SIG{ALRM} = 'DEFAULT'` and then `alarm 120` after `setpgrp`, so SIGALRM ends it when nobody
releases it, even if the self-test was started with SIGALRM ignored (an ignored disposition survives exec).
`escape.pl`, the helper of cases (g) and (k), has the same two lines before `setsid`; the alarm survives its
exec into `sh -c 'read x < ...'`, so a self-test killed in (g) leaves no helper either. The whole self-test
runs in about 80 s and each helper lives seconds at most. 120 s is also far
above case (n)'s normal run (a few seconds; the self-test reads the pid under a 20 s alarm and the case then
runs `end_apart`, `end_groups` and `end_own`), so the alarm never fires in a normal run. `anchor.pl` has the
shape's other half already: its `alarm 2 * $secs` backstop ends its group. Nothing else was added: no loop, no
ps poll, no timing assertion.

The wall-clock baseline line `tests/check-image-decoder-selftest.sh alarm` is raised from 11 to 13 for these two alarms.

### Proof

In scratch copies of `origin/main` and of this branch, with one line added to each copy to write the leader's
pid (read from `n.ready`) and SIGKILL the self-test right after case (n) starts the leader:

```
after:  self-test SIGKILLed in case (n); leader pid 85825; 14:34:53 alive: yes (perl 00:00)
before: self-test SIGKILLed in case (n); leader pid 86033; 14:34:54 alive: yes (perl 00:01)
after:  14:36:58 leader 85825 GONE
before: 14:36:59 leader 86033 ALIVE (perl 02:06)
```

On main the leader is alive 2 minutes 6 seconds after the kill, past the bound; with the change it is gone at
the bound. The one process left over from the run on main was killed by its pid.

#### Case (g), two helpers

TMPDIR in scratch, copies of `origin/main` and of this branch run side by side; once `esc.pids` held two pids
the self-test's pid was SIGKILLed, and the two pids were looked at after the 120 s bound:

```
main killed 45981 at 14:58:21   (helpers 4213 4214)
mine killed 45988 at 14:58:21   (helpers 4154 4153)
main helper 4213 ALIVE 02:01
main helper 4214 ALIVE 02:01
mine helper 4154 GONE
mine helper 4153 GONE
```

The two helpers left on main were killed by their pids.

#### Leader under an ignored SIGALRM

A 3 s copy of `leader.pl`, with and without the `$SIG{ALRM} = 'DEFAULT'` line, started with SIGALRM ignored:

```
old: 82523 ALIVE at 14:59:56 (ignored SIGALRM, 3 s alarm)
new: 82859 GONE at 14:59:56
```

The old leader was killed by its pid.
