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
  60 s, so that this limit never ends the question first.
- **A program that cannot be stopped.** The question runs under the process supervisor
  ([record 0016](../decisions/0016-harness-supervision.md)): TERM at 45 s, KILL 2 s later, and 2 s after that the
  supervisor ends with 126 and leaves the program behind. So the question ends within 49 s. Its output goes to files:
  whoever reads a pipe waits until each program that holds it has ended.
- **Read from a status.** 124 (the bound) and 126 (KILL did not end it) mean "stopped". Any other failure does not: no
  compiler, a crash, a chip that reports an error, an answer with a line more than the one that is expected. Before the
  first check these end the gate with the message they had before. Later ones change nothing.
- **"Stopped" travels as a status too**, so no file has to be made for it. `rt_question` gives 2. `scripts/test.sh`
  sees that itself at the first question; at a later one the scheduler ends with 3, which it gives for nothing else (a
  check that ends with 3 makes the scheduler end with 1). The gate ends with 3 both times, since its status is the
  scheduler's. The message is tied to the step at which that status came, and a gate that passed is at no step, so it
  cannot print it.
- **No Metal device** is an answer, as before.

## When it is asked

- Before the first check, in place of the old question, which stood before the gate had chosen its checks. The short
  check of a change of text starts nothing that draws, so it no longer asks.
- Again as soon as a check that draws has failed, before the next check starts. The reason of the failure does not
  matter: the answer tells the two cases apart, and no log is searched for words.
- Again after every 1500 polls of the scheduler in which such a check runs, five minutes or somewhat more. The
  programs of `tests/check-ref-metal.sh` have no bound of their own, so a check that hangs there would never fail. A
  bound for the whole check would be a guess about the slowest Mac; the question is not.

With no answer the scheduler first prints the log of each check seen to have failed before the question, where that log
still waited for its turn, since it may show what the chip was asked to do. Then it ends every check as it does on a
signal (TERM, KILL 10 s later, given up 2 s after that). `gate_exit` in `scripts/test.sh` holds the one message, puts it
into the gate's record, and prints it as the last line:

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
| `tests/check-upscale-vt.sh` | `tests/metal/upscale_vt_test.m`, with `src/client/cl_upscale_vt.m` | 120 s, by SIGALRM |
| `tests/check-gate-quick.sh`, one row of the case `rhdr` | `tests/metal/rt_device.m` itself | 45 s, new here |
| `tests/check-gate-quick.sh`, the case `rfill` | `tests/metal/rt_device.m` with one change, without the supervisor | 60 s, the program's own, by SIGALRM |

`tests/check-upscale-vt.sh` links no Metal. On real hardware its default run starts a session of VideoToolbox with
buffers that Metal can use; on a virtual Mac it leaves that out. Whether VideoToolbox uses the graphics chip there was
not looked into: the check is on the list to be safe, which costs a question only when it fails or runs for long.

`make test` links no Metal. The four checks are the list `gate_draws` in `scripts/test.sh`. The case `draws` of
`tests/check-gate-quick.sh` is red when a check that has `-framework Metal` on a line that is no comment is not on that
list, or when a name on it is no check. It does not see a check that uses the chip in another way: through another
framework, the game itself, or a script that builds such a program. Such a check is added to the list by hand.

## The tests

The cases `draws` and `rgone` in `tests/check-gate-quick.sh` run the real `scripts/test.sh` and scheduler in a scratch
tree, with a stand-in for the program, so `rgone` does not use the real graphics. The bound is cut to 2 s where no
answer is to come, and to 10 s where one is, so that a busy Mac does not make an answer late. A row that does not end
inside 60 s fails; the program and the temporary files have to be gone at its end. A stand-in that nothing stops ends by
itself after 90 s (15 s in the mutants), and the last look at all of them comes after the mutants.

- `hangs`, `deaf`: no answer at the first question; `deaf` also ignores each signal that can be ignored.
- `stuck`: the supervisor's 126. A program that KILL does not end cannot be staged, so the status is put in its place;
  that the program writes to files is read in the other rows.
- `fails`, `runs`: one answer and then none, after a check that draws has failed, and while one runs.
- `log`: as `fails`, while a check that comes before the failed one still runs: the log of the failed one is printed all
  the same, and the gate's record names it.
- `stops`: SIGTERM to the gate while a later question is out, to a program that ignores it: status 143, no word of the
  graphics, and the program is ended with the gate and not at its bound (30 s there).
- `nodevice`, `nosource`, `other`, `breaks`: no device; a program that does not compile; a check that fails for another
  reason, with the status 3, on a chip that answers; a later question that fails. None of these says that the graphics
  have stopped.

The case `rfill` runs the real `rt_device.m` with one change at a time. With the wrong byte filled in it has to fail,
and with an end put in the place of the wait it has to get there. So a program that no longer asks the chip, or no
longer waits for it, is red. Without a Metal device the case says that it is left out, and its mutant is too.

`tests/check-text-only.sh` shows that the short check does not ask. The mutants are named `gone-*` and `draws-*`.

The row `real` of the case `rhdr` runs the real program, so on a hosted runner it now needs that runner's virtual
graphics to fill a buffer. This is not seen yet. A red row there, with the program's own words `the GPU did not fill a
buffer` or with the message above, means that such a runner cannot answer the question as it is asked, and that the row
needs another answer there. It says nothing about the gate on a Mac, and CI itself does not ask.

`tests/check-gate-parallel.sh` was red twice while this was made. Once the reason was not the code: it was started with
`nohup`, which leaves SIGHUP ignored, and its cases that send SIGHUP to a gate wait for the status 129; with the signals
at their defaults the same commit was green. Once it was the code: `scripts/test.sh` turned the scheduler's 3 into a 1,
and the case `nostderr` wants the scheduler's status. Commit 8b26e50d2 repaired that, and the check is green there.

What no test shows is the time between two later questions. The row `runs` shows that the first of them comes, not that
the count starts again after it, nor that a check which does not draw is not counted. Both were left out for their cost:
the row and its mutant would each need a check that runs over several intervals. The first was seen in one run by hand,
with the 1500 polls cut to 10: beside a check of 12 s the chip was asked 5 times, and the run went on. The second is
only read from the code.

## Measured

On 2026-12-31, on a virtual Mac with 8 processors and Apple's paravirtual graphics, with the code of commit aef2ccbad.
Other work ran on the host the whole time, so these are times under load, not the best ones.

| What | Runs | Seconds | Load average |
|---|---|---|---|
| The question alone | 10 | 0.08 to 0.10 | 3 |
| The question with the compile, as the gate's first one | 6 | 0.33 to 0.40 | 3 |
| The question beside `tests/check-ref-metal.sh`, `check-upscale-metalfx.sh` and `check-upscale-vt.sh`, every 3 s | 133 | 0.07 to 0.28, median 0.08 | 4.5 to 5.7 |
| A stand-in that ignores each signal that can be ignored, with the real bound of 45 s | 1 | 47.1, status 2, and the program gone | not noted |
| 100 polls of the scheduler beside four checks that only wait, so 1500 are a little over five minutes | 4 | 20 to 22 | 4 |

In most of the 133 runs those checks compiled or did other work; in four of them a program of `rmb_cs_probe.m` ran or was
built at that moment. So the answer of a chip that is busy for long is not measured.

`tests/check-gate-quick.sh` took 338 s in one run of the code of commit d00908083, at a load average of 5 to 6, against
206 to 247 s in seven gates before this ticket that started at a load average under 7: the new cases and mutants cost a
gate one and a half to somewhat over two minutes when it runs this check.

## Limits

- A hang in the middle of `tests/check-ref-metal.sh` is noticed only at the next question, so after five minutes or
  somewhat more, and the end of the checks and of the question come on top.
- CI (`scripts/ci-checks.sh`) and `scripts/lane-checks.sh` start the scheduler without `scripts/test.sh`: there nothing
  is asked, as before. A hosted runner is thrown away after its job.
- Nothing is remembered from one gate to the next. On a Mac whose graphics have stopped, each further gate asks again
  and can leave one more program behind that nothing ends, until the restart. So can each run of `scripts/setup.sh`,
  which asks the same question for its line on the Metal compiler: it does not say that the graphics have stopped.
- 126 is also the supervisor's status when it cannot watch or wait for the program, and so kills it. The gate then says
  "stopped" wrongly. This was never seen.
- A check that fails while a later question is out is not seen to have failed: with no answer its log is not printed.
- After a KILL of `scripts/test.sh` while a later question is out, the checks that run go on until that question has
  ended, up to 49 s, and are ended then. A signal that can be caught ends the question at once; the row `stops` shows
  it for SIGTERM.
- A gate that SIGTERM ends while its first question is out does not print its last lines: bash 3.2 runs the EXIT trap
  with the output of the question still in force. The status is 143, and the gate's record holds the lines.
- A check that KILL had to end leaves its scratch folder behind.
- What makes the graphics stop is not known, and nothing here changes it.
