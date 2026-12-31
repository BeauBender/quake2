# TASK413: the gate notices that the graphics of the Mac have stopped

Card #1783. On a Mac whose graphics have stopped the shell goes on, but a program that waits for the graphics chip
does not end, and a signal may not end it either. A gate there waited without a word. Now it asks the chip for one
result, and with no answer it ends red, starts nothing more, and says what to do first.

## The question

- **One program.** The gate already asked the chip once, for ray tracing ([FIX438](FIX438.md)):
  `tests/metal/rt_device.m`. That program only read the device's properties. It now also has the chip fill a buffer of
  4096 bytes, waits for the end, and reads the last byte back. So there is no second program and no second rule.
- **The bound is 45 s** (`rt_ask_s` in `scripts/lib/rt-device.sh`). A chip that is busy answers late, and a wrong
  "stopped" costs a restart, while a right one that comes late costs a minute. It is below the program's own limit of
  60 s, so that the supervisor's status alone says what happened.
- **A program that cannot be stopped.** The question runs under the process supervisor
  ([record 0016](../decisions/0016-harness-supervision.md)): TERM at 45 s, KILL 2 s later, and 2 s after that the
  supervisor ends with 126 and leaves the program behind. So the question ends within 49 s. Its output goes to files:
  whoever reads a pipe waits until each program that holds it has ended.
- **Read from a status.** 124 (the bound) and 126 (KILL did not end it) mean "stopped". Any other failure does not: no
  compiler, a crash, a chip that reports an error. Before the first check these end the gate with the message they had
  before. Later ones change nothing.
- **No Metal device** is an answer, as before.

## When it is asked

- Before the first check, in place of the old question, which stood before the gate had chosen its checks. The short
  check of a change of text starts nothing that draws, so it no longer asks.
- Again as soon as a check that draws has failed, before the next check starts. The reason of the failure does not
  matter: the answer tells the two cases apart, and no log is searched for words.
- Again after every 1500 polls of the scheduler in which such a check runs, five minutes or somewhat more. The
  programs of `tests/check-ref-metal.sh` have no bound of their own, so a check that hangs there would never fail. A
  bound for the whole check would be a guess about the slowest Mac; the question is not.

With no answer the scheduler ends every check as it does on a signal (TERM, KILL 10 s later, given up 2 s after that).
`gate_exit` in `scripts/test.sh` holds the one message, puts it into the gate's record, and prints it as the last line:

```
test.sh: FAILED: the graphics of this Mac have stopped: the graphics chip gave a small program no answer. FIRST push all work, then restart this Mac in the normal way, before its screen is woken. Until then start nothing that draws.
```

## What draws in a gate

Found by reading, at commit 40975c151:

| What | Program | Its own bound |
|---|---|---|
| `scripts/test.sh` | `tests/metal/rt_device.m` | 45 s, new here |
| `tests/check-ref-metal.sh` | `rmb_cs_probe.m`, `rmb_light_probe.m` and `rmb_look_probe.m` in `tests/metal/`, and their mutants | none |
| `tests/check-upscale-metalfx.sh` | `tests/metal/upscale_metalfx_test.m`, with `src/client/cl_upscale_metalfx.m` | 120 s, by SIGALRM |
| `tests/check-gate-quick.sh` | `tests/metal/rt_device.m` itself, in one row of the case `rhdr` | 45 s, new here |

`make test` links no Metal. The three checks are the list `gate_draws` in `scripts/test.sh`. The case `draws` of
`tests/check-gate-quick.sh` is red when that list is not equal to the checks that have `-framework Metal` on a line that
is no comment. It does not see a check that starts a program which draws in another way: the game itself, or a script
that builds such a program. No check of today was found to do that; a new one is added to the list by hand.

## The tests

The cases `draws` and `rgone` in `tests/check-gate-quick.sh` run the real `scripts/test.sh` and scheduler in a scratch
tree, with a stand-in for the program and the bound cut to 2 s, so `rgone` does not use the real graphics. A row that
does not end inside 60 s fails; the program and the temporary files have to be gone at its end.

- `hangs`, `deaf`: no answer at the first question; `deaf` also ignores each signal that can be ignored.
- `stuck`: the supervisor's 126. A program that KILL does not end cannot be staged, so the status is put in its place;
  that the program writes to files is read in the other rows.
- `fails`, `runs`: one answer and then none, after a check that draws has failed, and while one runs.
- `nodevice`, `nosource`, `other`, `breaks`: no device; a program that does not compile; a check that fails for another
  reason on a chip that answers; a later question that fails. None of these says that the graphics have stopped.

`tests/check-text-only.sh` shows that the short check does not ask. The mutants are named `gone-*` and `draws-*`.

## Measured

Not measured yet. To be filled in: the time of the question over several runs, alone and beside other checks, and what
the new cases add to `tests/check-gate-quick.sh`.

## Limits

- A hang in the middle of `tests/check-ref-metal.sh` is noticed only at the next question, so after five minutes or
  somewhat more, and the end of the checks and of the question come on top.
- CI (`scripts/ci-checks.sh`) and `scripts/lane-checks.sh` start the scheduler without `scripts/test.sh`: there nothing
  is asked, as before. A hosted runner is thrown away after its job.
- A check that KILL had to end leaves its scratch folder behind.
- What makes the graphics stop is not known, and nothing here changes it.
