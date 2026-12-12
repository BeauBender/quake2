# TASK312: the gate records its own wall time, outcome, selection and load

The card (#1106): every gate time a card needed was grepped from a session transcript. The
loop's own `test_run` telemetry records a backgrounded gate's launch, not its end
(`duration_s: 0`, `outcome: pass` on every row). This card makes `scripts/test.sh` append one
JSON line per run to a file of its own, and adds a reader, `scripts/gate-times.sh`.

## The trace

Written before any edit. Lines are cited at commit `7fea2dc2b` (origin/main when the card was
pulled). The shell is `/bin/sh`, bash 3.2 in POSIX mode; the probes below ran on it.

**How the gate ends on a pass.** `scripts/test.sh:452-453` run the two makes and `:454` prints
`test.sh: the gate passed in N s` on standard output. The script then ends with status 0, the
status of that echo. Under the lock (`lock_entry=gate` with a token, `:158-172`) the EXIT trap
`gate_unwatch` (`:164`, defined at `:151-157`) runs after the last command, in this process (the
inner run that bench.sh started), and stops the watcher. It does not change the status: the
shell exits with the status it had before the trap unless the trap calls `exit`. Without the
lock there is no EXIT trap.

**How the gate ends on a fail.** The script runs under `set -eu` (`:25`). `wait "$gate_sched"`
(`:449`) returns the scheduler's status. A non-zero status ends the shell at once with that
status (errexit, as if by `exit`), before `trap - HUP INT TERM` (`:450`). A make that fails
(`:452` or `:453`) ends it the same way with make's status. Under the lock the EXIT trap
`gate_unwatch` runs then, in the same process, and the status is unchanged. test.sh prints no
line of its own on a fail. The scheduler has printed `gate: checks: N of M FAILED ...` itself
(`scripts/gate-checks.sh:367` for the quick stage, `:383` for the others).

**How the gate ends on TERM, INT or HUP.** The traps `gate_stop 129`, `gate_stop 130` and
`gate_stop 143` (`:442-444`) are set only while the scheduler runs: from just before its start
(`:446`) until just after it ends (`:450` resets them). In that window the trap runs `gate_stop`
(`:426-441`) in the test.sh process that started the scheduler (the inner run, under the lock).
Its order:

1. `gate_unwatch` (`:427`);
2. under the lock, when this run's parent is no longer the lock shell, SIGPIPE ignored and one
   line, `the lock shell ... is gone` (`:428-435`);
3. TERM to the scheduler and `wait` for every child (`:436-439`);
4. `exit N` (`:440`).

The exit then runs the EXIT trap (under the lock, `gate_unwatch`, a no-op by then since
`gate_watch` is empty), and the status is N. bash runs the trap when the signal interrupts the
`wait` at `:449`. A second signal of another kind during `gate_stop` runs `gate_stop` again,
nested, and the nested `exit` ends the run: the outer call never resumes, and the status is the
nested one. A second signal of the same kind does not re-enter its own trap. (Probe on bash 3.2:
a TERM trap that sends itself INT runs the INT trap inside it and exits with the INT trap's
status; one that sends itself TERM runs no second TERM trap.)

Outside that window, during the selection before `:442` and the makes after `:450`, the three
signals are at their default. Without an EXIT trap the shell dies by the signal, with status
128+N, and runs nothing. With an EXIT trap (under the lock) bash runs that trap before it dies.
The status is still 128+N, but `$?` inside the trap is the last command's status (0 in the
probe), not 128+N. (Probe: `sh -c 'trap "echo exittrap \$?" EXIT; sleep 3'` sent TERM after
1 s printed `exittrap 0`, ended at 1 s, status 143; the same without the trap ended at 1 s,
status 143.)

Before all of this, the caller's own process (`:80-112`) execs
`bench.sh lock run gate -- env ... sh scripts/test.sh` (`:109`) and becomes the lock shell. The
gate is the inner run. On TERM, INT or HUP the lock shell gives the inner run its grace, then
KILLs it (`:74-79`). A run whose lock shell is gone at its start exits 143 at `:160-163`, before
it starts anything.

**The selection line.** `:380-391` print exactly one of four lines on standard error:

- `test.sh: every check runs: <why>` (`:381`);
- `test.sh: no harness check runs, as in CI: ...; left out: <checks>` (`:383`);
- `test.sh: harness checks left out, as CI leaves them out: ...: <checks>` (`:385`);
- `test.sh: no harness check is left out: the change reaches every one` (`:387`).

When the mutant switches are set, a second line follows:
`test.sh: mutants not run, as in CI: ...: <checks>` (`:390`).

**A run that merge-gate.sh started.** The installed plugin's `scripts/merge-gate.sh` (dev-loop
0.8.0) makes `mktemp -d "${TMPDIR:-/tmp}/devloop-merge-gate.XXXXXX"` (its line 97) and a
detached worktree `$tmpd/wt` of the head (lines 98 and 109). It runs the gate command through
`devloop_scrubbed_run "$wt" "${MERGE_GATE_TIMEOUT:-3600}" "$suite"` (line 129). That function
(`lib/committed-config.sh:497-519`) runs
`cd "$dir" && exec env -u _DEVLOOP_... perl -e "$_DL_BOX_PERL" "$secs" sh -c "$cmd" </dev/null`
(line 511). It exports no variable that names merge-gate.sh and passes no argument, so nothing
marks the run: the marker is **unknown**. Only side effects tell it apart: the working tree's
path ends in `/devloop-merge-gate.XXXXXX/wt`, HEAD is detached, standard input is `/dev/null`
and the parent is the perl watcher.

**Where the fail line can be written.** A fail ends the run by errexit at `wait "$gate_sched"`
(`:449`). `tests/check-gate-parallel.sh`'s `wiring` case pins that line exactly
(`tests/check-gate-parallel.sh:644-652`: the three lines after the scheduler's start must be
`gate_sched=$!`, `set +m` and `wait "$gate_sched"`). Its `wiring-ignored` mutant (`:1931`) turns
the line into `wait "$gate_sched" || :`, and the case must refuse that. So the fail line cannot be
written after that `wait` without changing the line. The only place that sees that exit is an
EXIT trap.

## What changed

As of review round 1 (the round-0 design and why it changed are in "Review round 1" below):

- `scripts/test.sh`: one EXIT trap, `gate_exit`, set right after the clock starts, is the one
  writer. It calls `gate_unwatch` first, as the lock's `trap gate_unwatch EXIT` that it takes over
  did, then `gate_record`, which runs `scripts/gate-times.sh record`; `|| :` keeps a failed write
  from changing the status. bash runs the EXIT trap once, so a run writes one line. `gate_step`
  marks the steps where errexit is how a fail ends the run: `checks`, set just before the stop
  traps, then `make server game` and `make test`. The trap writes:
  - a pass line when `gate_passed` is set (after the last echo);
  - inside a step, a fail line for a status from 1 to 128, and a signal line with the status for
    one above 128 (`gate_stop`'s `exit 129`, `130` or `143`, or the scheduler or a make that a
    signal killed);
  - a signal line with status `null` for anything else: status 0 with no pass, or any status
    outside a step (a signal with no trap of its own, in the selection or during a make).

  `gate_stop` writes nothing itself; its `exit` runs the trap. No signal trap, `set -m` or process
  group changed. The selection lines go through `gate_say`.
- `scripts/gate-checks.sh`: after each status line it appends `ok|fail <seconds> <check>` to
  `GATE_TIMES` (a `mktemp` file of test.sh) and ignores a failed write. It takes `GATE_TIMES`
  only when it names a regular file that is not a symbolic link, and unsets it before any check
  runs. `scripts/ci-checks.sh` unsets it with `GATE_PRE_PUSH_IN_IDENTITY_ENV`.
- `scripts/gate-times.sh`: the writer (`record`) and the reader (`--since`). It is POSIX sh, and
  uses only awk, git, date and sysctl. The writer refuses what would give a line the reader skips
  (no wall seconds, no UTC time). Its messages name the record as "gate-times.jsonl in the git
  common directory", never by its path.
- The fields and the file are described in [doc/085](../../doc/085_unittests.md), "The gate's
  record".

Accepted limits:

- The file is checked and then opened, so a FIFO swapped in between would block the writer. The
  git directory is the owner's own, so this is accepted.
- A line over the stdio buffer (about 4 KiB) can take more than one `write(2)`. A gate's line with
  about 70 checks is about 3 KiB.
- A second signal while the line is written (the stop path's TERM, then HUP) runs the stop path
  again: the line keeps the first status (143) and the gate exits with the second (129). A second
  signal earlier in the stop path, while it waits for the scheduler, gives a line with the status
  the gate exits with.
- A signal while the EXIT trap writes a pass or a fail line changes the gate's exit status to the
  signal's, and the line keeps the old one (0, 1 or 2). During a failed check's line the stop
  traps are still set, so `gate_stop`'s `exit` gives 129, 130 or 143. After the checks (a pass, a
  failed make) no trap is set, and bash dies by the signal while the writer finishes its line.
  Either way `gate_record`'s `rm` does not run, so the per-check-times file (`gate-times.XXXXXX`,
  mode 0600) can stay in TMPDIR. The window is the writer's run, about 0.1 s (98 ms on average
  over 10 runs at a load of 6 to 9, measured in review round 2). Every caller maps any non-zero
  status to a fail (`merge-gate.sh` among them), so no caller's decision changes. The trap is
  left as it is: `trap '' HUP INT TERM` at its top would close the window, but would change the
  stop path that `rterm`'s SIGHUP-during-the-write sub-case pins.
- An errexit outside a step would be recorded as a signal with status `null`. None is expected:
  every command there is guarded or is a condition. After the makes the only one is the
  `the gate passed` line, which fails only on a closed standard output.
- A run that ends before the trap is set writes nothing: the lock shell gone at the start
  (`exit 143`), or a signal or errexit in the milliseconds between the lock's entry and the trap.
  The lock's own `trap gate_unwatch EXIT` still covers that window.

## Proofs

At the implementation commit (`ac59a70a1`), on the 6-core build VM at a 1-minute load of 6 to 7.

`tests/check-gate-quick.sh`: 11 cases ok, 19 mutants caught. The new mutants are the fail,
signal and pass lines dropped, the second-line guard dropped, a failed write that changes the
status, `GATE_TIMES` passed to the checks or not written, a link followed, a FIFO written, a quote
or a control byte left raw, a malformed `--since` taken, and the reader stopped by a bad line.

The disposition probe: test.sh on a copy of the gate's layout, `BENCH_LOCK=0`, TERM sent while a
check runs and while a make runs, before (origin/main `7fea2dc2b`) and after:

```
before TERM during checks: exit 143; record lines 0
after TERM during checks: exit 143; record lines 1 (signal status=143)
before TERM during make: exit 143; record lines 0
after TERM during make: exit 143; record lines 1 (signal status=null)
```

The reader's output for the first day after the merge is added when that day is over.

## Review round 1

The panel at `9a12183f5` found one Important and several Notes. Each claim was checked against
the code before it was acted on.

- **Correctness I1: a signal with no trap was recorded as a fail.** On bash 3.2 a signal with no
  trap of its own runs the EXIT trap with `$?` set to the status of the command before it, not
  128+N. The trace above saw 0 after a `sleep`; in the selection the command before is usually a
  failed test, so the trap saw 1. Probe: `set -eu; trap 'echo "exit-trap sees $?" >&2' EXIT; !
  true; sleep 3` with TERM during the sleep printed `exit-trap sees 1`, status 143. The round-0
  trap took any non-zero status for a fail, so TERM in the selection wrote `fail` with status 1.
  A make that a signal killed also wrote `fail` (errexit with 143), and a group TERM during a
  make was a race between the two. The rule now is `gate_step`'s (see "What changed"). Under that
  rule, `gate_stop`'s own write gave the same line as the trap (the `term-line-dropped` mutant
  was no longer caught). So the trap is the one writer, and `gate_rec` went with the second
  writer: bash runs the EXIT trap once. A nested stop now records the status the gate exits with.
- **Correctness N3: the writer could emit what the reader skips.** That was `"wall_s":null` for
  a start that is not whole seconds, and `"ts":null` for a clock with no UTC time. The writer
  now refuses both with one warning line (status 1, ignored by test.sh), as it refuses an
  unwritable record. A start with a leading zero is refused too: shell arithmetic reads it as
  octal.
- **Correctness N4: no mutant dropped `gate_unwatch` from the trap.** The new case `rwatch` runs
  a passing gate under a faked lock (`BENCH_LOCK_ENTRY=gate` with a token, the case's shell
  standing for the lock shell) with a `ps` on `PATH` that logs what it printed. Every process
  that saw test.sh as its parent must be gone at once, and none may ever have seen another
  parent. Without `gate_unwatch` the watcher sees launchd as its parent on its next poll and
  exits; the case caught that mutant in 5 of 5 runs at a load of 11.
- **Security N1: `GATE_TIMES` on the CI path.** It is unset in `scripts/ci-checks.sh`, and the
  scheduler takes it only as a regular file that is not a link.
- **Security N2: two test commands ran with the caller's `GIT_DIR`.** These were the direct write
  in `rjson` and the `git init` in `rreader`. They now run under rlay's
  `env -u GIT_DIR -u GIT_WORK_TREE -u GIT_INDEX_FILE -u GIT_COMMON_DIR`, and so do the reader runs
  of `rreader` and `rjs`'s `rev-parse`.
- **Security N3: the messages printed the record's absolute path.** They now name it as
  "gate-times.jsonl in the git common directory".
- **Spec I1: no gate evidence for the head.** Met by the plain gate run at the final commit.
- **Correctness N2: bytes above 126 read back as Latin-1.** Not changed: the line parses, the
  mapping can be undone, and every value written today is ASCII.

### Round 1 proofs

On the 6-core build VM, at a 1-minute load of 12 to 23 (other lanes).

`tests/check-gate-quick.sh`: 14 cases ok, 28 mutants caught. The new cases are `rsig`, `rwatch`
and `rtimes`. `rfail` adds a scheduler that refuses its arguments (`failed: ["checks"]`).
`rrefuse` and `rreader` add that no message names a path. `rreader` adds the writer-to-reader
round trip. The new mutants are the step guard dropped, a killed step counted as a fail, the
checks step not marked, a second writer in the stop path, `gate_unwatch` dropped, `GATE_TIMES`
taken when it is a link or a FIFO, the wall and ts refusals dropped, and a warning and the
reader's refusal that print the path. `term-line-dropped` now drops the trap's signal line, and
`second-line` went with its guard.

`rsig` before the fix (at `1dfa32ad5`):

```
check-gate-quick: record: outcome is 'fail', not 'signal'
check-gate-quick: rsig: the line of a gate ended by SIGTERM in the selection is wrong
check-gate-quick: record: outcome is 'fail', not 'signal'
check-gate-quick: rsig: the line of a gate whose make SIGTERM killed is wrong
  FAIL rsig
```

The disposition probe, extended: test.sh on a copy of the gate's layout, `BENCH_LOCK=0`,
started with job control on so that it leads a process group of its own, for origin/main
(`base`), the round-0 head (`9a12183f5`) and this head. The exit status is the same on every
path below; only the record changes (a signal during the line's write is an accepted limit):

```
base   pass           exit   0; record lines 0
round0 pass           exit   0; record lines 1 (pass status=0 failed=[];)
head   pass           exit   0; record lines 1 (pass status=0 failed=[];)
base   failcheck      exit   1; record lines 0
round0 failcheck      exit   1; record lines 1 (fail status=1 failed=["check-zz.sh"];)
head   failcheck      exit   1; record lines 1 (fail status=1 failed=["check-zz.sh"];)
base   failmake       exit   2; record lines 0
round0 failmake       exit   2; record lines 1 (fail status=2 failed=["make server game"];)
head   failmake       exit   2; record lines 1 (fail status=2 failed=["make server game"];)
base   termchecks     exit 143; record lines 0
round0 termchecks     exit 143; record lines 1 (signal status=143 failed=[];)
head   termchecks     exit 143; record lines 1 (signal status=143 failed=[];)
base   hupchecks      exit 129; record lines 0
round0 hupchecks      exit 129; record lines 1 (signal status=129 failed=[];)
head   hupchecks      exit 129; record lines 1 (signal status=129 failed=[];)
base   intchecks      exit 130; record lines 0
round0 intchecks      exit 130; record lines 1 (signal status=130 failed=[];)
head   intchecks      exit 130; record lines 1 (signal status=130 failed=[];)
base   termsel        exit 143; record lines 0
round0 termsel        exit 143; record lines 1 (fail status=1 failed=[];)
head   termsel        exit 143; record lines 1 (signal status=null failed=[];)
base   termmake       exit 143; record lines 0
round0 termmake       exit 143; record lines 1 (signal status=null failed=[];)
head   termmake       exit 143; record lines 1 (signal status=null failed=[];)
base   hupmake        exit 129; record lines 0
round0 hupmake        exit 129; record lines 1 (signal status=null failed=[];)
head   hupmake        exit 129; record lines 1 (signal status=null failed=[];)
base   grouptermmake  exit 143; record lines 0
round0 grouptermmake  exit 143; record lines 1 (signal status=null failed=[];)
head   grouptermmake  exit 143; record lines 1 (signal status=null failed=[];)
base   killedmake     exit 143; record lines 0
round0 killedmake     exit 143; record lines 1 (fail status=143 failed=["make server game"];)
head   killedmake     exit 143; record lines 1 (signal status=143 failed=[];)
```

(`termsel`: TERM while the selector runs; `grouptermmake`: TERM to the run's process group
during a make; `killedmake`: a make that sends itself TERM.)

The GIT_* scrub: with `GIT_DIR` exported to a decoy repository, the cases `rpass`, `rjson`,
`rreader` and `rwatch` pass and leave the decoy untouched. The same cases at `6f2f686c1`, before
the scrub, fail and append a line to the decoy's `gate-times.jsonl`.

## Review round 2

The delta panel at `268c27ec7` found one Important and three Notes (one note found by both
passes). Two were fixed and two accepted; each claim was checked against the code first.

- **Correctness I1: the doc said `failed` is empty on a signal line.** The writer puts every
  `fail` line of `GATE_TIMES` into `failed`, whatever the outcome, so a signal after a failed
  check names that check (someone sees a FAILED line and presses Ctrl-C). That data is useful, so
  the code stays. [doc/085](../../doc/085_unittests.md) now says: empty on a pass; on a signal,
  the checks that had failed before it, if any. No other text made the claim (a grep of doc/085,
  this runbook, test.sh, gate-checks.sh and gate-times.sh). Proof: a third `rterm` sub-case. The
  first check of the first list fails at once. `check-zz.sh` logs the event that the TERM waits
  for only once the scheduler has written that fail to `GATE_TIMES`, then sleeps. The line must
  be `signal`, status 143, `failed` exactly that check. The `signal-drops-failed` mutant (a fail
  counted only when the outcome is not `signal`) is caught by it.
- **Correctness N2 and Security N1: a colon in the start time reached the arithmetic.** The one
  pattern over `<t0>:<clock>` let a `:` in `<t0>` through as the separator. The writer then died
  with a shell error that printed its own path, not the one warning. The start and the clock now
  have a `case` each, and only digits with no leading zero, or `0`, reach `$(( ))`. test.sh
  cannot reach this, since it passes `$(date +%s)`. Proof: `rreader` adds a start of `1:2` and
  one of `0123`, each refused with status 1 and one warning, and every refusal there must hold no
  `/`. The `t0-one-pattern` mutant puts the old pattern back, and the colon case catches it.
- **Correctness N1: a signal during the trap's write of a pass or fail line.** Accepted, and
  added to the accepted limits above. The trap is unchanged. The reviewer's probe, a TERM during
  a failed check's write: the line is `fail` with status 1, the gate exits 143, and the
  per-check-times file stays in TMPDIR. A probe of the trap-less case (a sleeping child in the
  EXIT trap, with `/bin/sh`): TERM gave 143 and HUP 129, the child's line was written, and the
  command after it did not run.
- **Correctness N3: `GATE_TIMES` is checked and then opened.** Not changed. This is the same
  check-then-open as the first accepted limit, and the file is test.sh's own `mktemp` file.

### Round 2 proofs

On the 6-core build VM, at a 1-minute load of 3 to 6.

`tests/check-gate-quick.sh`: 14 cases ok and 30 mutants caught, status 0 in about 60 s. Before the
writer fix (at `67b7a480f`, the new cases on the old writer) it failed with status 1:

```
check-gate-quick: rreader: the writer (colon start) gave status 1, not 1 with one warning that names no path
  FAIL rreader
check-gate-quick: mutant t0-one-pattern does not apply
check-gate-quick: FAILED
```

The new mutants, caught on the final head:

```
  caught signal-drops-failed (rterm): record: failed is [], not ['check-metalfx-report.sh']
  caught t0-one-pattern (rreader): rreader: the writer (colon start) gave status 1, not 1 with one warning that names no path
```
