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
