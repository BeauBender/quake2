# TASK307: a killed image-decoder self-test leaves no orphan group leader (slice a)

Card #1072, slice a: the card's interim criterion only. The migration of the check's process control onto
`supervise.c` is not in this slice, and record 0016 (`docs/decisions/0016-harness-supervision.md`) freezes
every other change to that machinery.

## The orphan

`tests/check-image-decoder-selftest.sh`, case (n), starts `leader.pl`: a perl process that puts itself in a
group of its own, detaches, writes its pid to `n.ready` and blocks on a fifo that nothing writes. Case (n)
ends it by pid (`end_own`). A self-test killed with SIGKILL before that point never runs `end_own`, so the
leader waited for ever.

## The bound

`leader.pl` now sets `alarm 120` after `setpgrp`, so SIGALRM ends it when nobody releases it. 120 s is far
above case (n)'s normal run (a few seconds; the self-test reads the pid under a 20 s alarm and the case then
runs `end_apart`, `end_groups` and `end_own`), so the alarm never fires in a normal run. `anchor.pl` has the
shape's other half already: its `alarm 2 * $secs` backstop ends its group. Nothing else was added: no loop, no
ps poll, no timing assertion.

## Proof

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
