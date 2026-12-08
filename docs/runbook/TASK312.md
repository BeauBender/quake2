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

- `scripts/test.sh`: `gate_record` runs `scripts/gate-times.sh record` once per run. The flag
  `gate_rec` is set before the write, so a nested or re-entered stop path writes no second line,
  and `|| :` keeps a failed write from changing the status. `gate_stop` writes the signal line
  just before its `exit`. One EXIT trap, `gate_exit`, set right after the clock starts, writes
  the pass line (`gate_passed`, set after the last echo), the fail line (a non-zero status), or a
  signal line with status `null` (status 0 and no pass: bash runs the EXIT trap when a signal with
  no trap of its own kills the shell). It takes over the lock's `trap gate_unwatch EXIT` and calls
  `gate_unwatch` first, as that trap did. No signal trap, `set -m` or process group changed. The
  selection lines go through `gate_say`, and the two makes set `gate_step`.
- `scripts/gate-checks.sh`: after each status line it appends `ok|fail <seconds> <check>` to
  `GATE_TIMES` (a `mktemp` file of test.sh) and ignores a failed write. It unsets `GATE_TIMES`
  before any check runs.
- `scripts/gate-times.sh`: the writer (`record`) and the reader (`--since`). It is POSIX sh, and
  uses only awk, git, date and sysctl.
- The fields and the file are described in [doc/085](../../doc/085_unittests.md), "The gate's
  record".

Accepted limits:

- The file is checked and then opened, so a FIFO swapped in between would block the writer. The
  git directory is the owner's own, so this is accepted.
- A second signal that lands between `gate_rec=1` and the write gives no line, never two.
- A line over the stdio buffer (about 4 KiB) can take more than one `write(2)`. A gate's line with
  about 70 checks is about 3 KiB.
- After a nested stop, the record keeps the first stop's status (143) and the gate exits with the
  nested one (129), as before this card.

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
