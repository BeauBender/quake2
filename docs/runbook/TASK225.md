# TASK225: the Python harness bounds its commands through the supervisor

TASK225 (#762) retires the Python bounded-run primitive's own process control,
as [record 0016](../decisions/0016-harness-supervision.md) planned, and closes
FIX194 (#723), whose signal holds it deletes.

## What changed

- **`scripts/lib/bounded.py` is a wrapper of the supervisor.** `run` keeps its
  signature and its `Result`. It starts `supervise --grace G --after-kill 2
  [--timeout T] --events FD -- cmd` (the binary `sv_path` of
  `scripts/lib/supervise.sh` builds on first use) and reads the output until
  the event pipe is at its end, which is the supervisor's exit, then for at
  most 2 s more. The status is told from the command's own by the
  supervisor's events (review round 1, below).
  `run` uses `Popen` and a `select` read, not `subprocess.run`, because
  `subprocess.run` KILLs its child, here the supervisor, on an exception, and
  a KILLed supervisor cannot stop the command's group TERM first.
  `spawn` returns a `Popen` of the supervisor, with `exit_fd`, the read end of
  that pipe. `stop` sends it TERM and waits. The `ps lstart` identity check,
  `signal_group`, `alive`, the signal holds and the KILL are gone: the
  supervisor owns the group, its reap and its stop.
- **`run_engine` in `scripts/metalfx-report/mfx.py`** keeps its pty, which it
  needs only for line buffering, and runs the engine under the supervisor
  (`bounded.spawn`, with `--timeout`). `take()` and its masks, `pump`, both
  `bounded.stop` calls and the leftover loop are gone. A SIGINT or SIGTERM
  only is noted and sends TERM to the supervisor. The console is read until
  the supervisor exits, and then drained once, without waiting, for at most
  `ENGINE_DRAIN` seconds. Once the log is written, the caller's own handlers
  are put back and the noted signal is raised to them.
- **Callers.** `report.py`, `rtvar.py` and `sh_group` are unchanged.

## The failing test first

The `engine-held-log` legs of `tests/check-metalfx-report.sh` now stage the
generator's TERM from a shim of `os`, so no leg waits on time. `hold` lands it
before the first read of the console, `read` between that read and the append,
and `free` after the engine has exited and the pty is closed, before the log
is written. On main (ef026dc21) the free leg fails as the CI runs 45415672331
and 45339726717 did:

```
  failed: engine-held-log (free: no log, or not the engine's line, after a TERM: exit 143)
check-metalfx-report: assertions failed on the real code: engine-held-log
```

`engine-exit-log` no longer polls `ps`. Its first read of the console waits
for the end of the supervisor's event pipe, and every read returns at most 5
bytes. So the engine has exited before its console is read, and the end of
its line is read only by the drain. The mutants `engine-drain-dropped` and
`engine-slave-closed-early` fail it.

## Tests

- `tests/check-metalfx-report.sh`: the tree copy carries `supervise.sh` and
  `supervise.c`. The mutants of deleted lines go: `engine-leftover-unbounded`,
  `engine-read-unheld`, `pins-not-in-group`, `pins-kill-first` and
  `stop-unheld`. `engine-signal-raised` (no handler of its own) is new.
- `tests/check-bounded-run.sh`: the `pyprobe` cases are `timeout`, `ignore`,
  `partial`, `kinds`, `caller-TERM` and `caller-INT`. `partial` blocks in the
  open of a FIFO no one writes until the deadline stops it, where it held
  `stop()` at its CONT and polled `alive()`. The cases of the deleted code
  (`recycled`, `reaped`, `spawnwin`, `nostart`, `pshang`) and their mutants
  go, and so does the `PARTIAL_DELAY` proof knob. The ten pymutants each fail
  their own case: `run-unbounded`, `grace-stretched`, `partial-unread` and
  `signal-unmapped`, then `own124-timeout`, `own126-untold`, `int-unmapped`,
  `missing-unraised` and `escaped-unbounded` (added in Review round 1, with the
  cases `exit124`, `exit126`, `int`, `missing` and `escaped`) and
  `caller-term-unhandled` (restored in Review round 2). [FIX440](FIX440.md)
  added seven more.

## Times

One run each of `tests/check-metalfx-report.sh`, every mutant included, in
the foreground under `timeout 1500`, on 2026-12-16. Another lane's gate was
running on the host the whole time, so the two loads differ and the two times
are not a measure of this change alone.

| Tree | Result | Real | User | Sys | 1-minute load, start to end |
|---|---|---|---|---|---|
| before: an extract of main at ef026dc21 | ok (149 mutants killed) | 881.1 s | 104.8 s | 62.0 s | 41.4 to 19.7 |
| after: this branch at 7f2cbfeac | ok (145 mutants killed) | 320.6 s | 95.7 s | 56.6 s | 20.1 to 14.7 |

The CPU time, which the other load affects less, fell by about 9 % (user)
and 9 % (sys). The four fewer mutants are the five of deleted lines less the
new `engine-signal-raised`.

## Review round 1

The correctness review of a9003e7 found two Importants and five notes.

- **I1, the status.** `_collect` keeps the supervisor's event lines, and
  `run` tells its statuses from the command's as `bench_bounded_ours`
  (`scripts/bench/core/common.sh`) does: 124 is a timeout only with a
  `deadline` event; 125 with no `spawned` event raises the `OSError` Popen
  raised on main (`FileNotFoundError` when the program is not found where
  `posix_spawnp` looks); 126 with no `reaped` event is `"timeout"` with a
  `deadline` event and otherwise the new `how == "untold"` (the group was not
  emptied: the command may still run; the callers take its 126 as a failure);
  any other status comes from `reaped status=`. An exit of 128+n by itself
  still reads as the signal n: the supervisor's events cannot tell the two
  apart. The review's status probe on the head after the fix:

  ```
  exit 124 gives exit 124 None
  exit 126 gives exit 126 None
  exit 130 gives signal -2 2
  missing cmd raises OSError [Errno 2] No such file or directory: '/nonexistent/quake2'
  ```

  New pyprobe cases, each with its pymutant: `exit124` (`own124-timeout`,
  the deadline event check dropped), `exit126` (`own126-untold`, the reaped
  event check dropped), `int`, a command that INT ends (`int-unmapped`, 130
  taken as the supervisor's own), and `missing` (`missing-unraised`).
- **I2, the bounds after the supervisor's exit.**
  - pyprobe `escaped`: a process that left the group by `setsid` holds the
    output pipe and waits on a pipe the probe closes only after the run, so
    `run` must end the read `AFTER_KILL` after the supervisor's exit. Its
    holder's own 30 s bound only ends a hang. The mutant `escaped-unbounded`
    (`end = None`) fails it.
  - `engine-escaped-log`: the escaped writer writes with no pause. A writer
    alone still races the drain's `select` with no wait (the restored mutant
    `engine-drain-unbounded`, the drain without its time bound, survived it
    in the first try), so the leg's shim of `select` makes that look wait for
    the writer's next line: the pty is never empty for the drain, and only
    its bound ends it. The probe runs under the supervisor with 40 s of its
    own. `engine-drain-unbounded` is killed.
- **N1.** `run_engine` puts its two handlers in inside its `try`, one at a
  time, each read with `signal.getsignal` before it is replaced, so the
  `finally` puts back every one. The new leg `engine-install-term` stages a
  TERM from a shim of `signal` just before the second handler goes in, with
  a caller's TERM handler that raises; both handlers must be as they were.
  The mutant `engine-install-outside-try` (main's dict before the `try`)
  fails it. `engine-signal-raised` now drops the handler's install.
- **N2** (an exception inside the supervisor's Popen leaves the command to
  the parent-gone watch) is not changed: it matters only to a caller that
  catches the exception and goes on, and none does.
- **N3.** The `sh_group` docstring (`scripts/lib/outpath.py`) no longer says
  a second signal is held during the stop: the supervisor carries the stop
  out, and a second signal can end only the caller's wait for it.
- **N4.** Each `engine-held-log` probe runs under the supervisor with a wall
  time of 60 s of its own; a status 124 fails the leg.
- **N5.** The FIX191 runbook's sentence now names the 10 s bound.

### FIX194 (#723), criterion by criterion

| #723 criterion | Verdict | Evidence |
|---|---|---|
| Each hold reads the current mask first and blocks inside the `try`; a probe shows the mask restored when the handler raises at the block | No longer applicable: the holds are deleted. Its one remaining analogue, `run_engine`'s handler install, now reads first and installs inside the `try`, pinned by `engine-install-term` | `git grep -n -E 'pthread_sigmask\|STOP_SIGNALS\|def take\(\|signal_group' -- scripts tests` prints nothing (status 1) |
| A pinned `left` leg (leftover `take()`), and the `finally` drain's | The leftover loop and `take()` are deleted (the grep above, and `git grep -n -i leftover -- scripts/metalfx-report/mfx.py` prints nothing). The drain that remains is pinned by `engine-exit-log` (`engine-drain-dropped`) and its bound by `engine-escaped-log` (`engine-drain-unbounded`) | the mutant lines below |
| Correct the FIX191 runbook sentence | Met | [FIX191](FIX191.md), The proof |
| `tests/check-metalfx-report.sh`, `tests/check-bounded-run.sh` and `scripts/test.sh` green | The two checks: met, below. `scripts/test.sh`: the orchestrator's gate | below |

### The checks on round 1's final commit

Each in the foreground under `timeout 1500`, one after another, every
mutant included, on bc17d34ed (the commit after it changes this runbook
alone), on 2026-12-16:

- `tests/check-bounded-run.sh`, 7 min 37 s: `check-bounded-run: ok (guard,
  66 mutants refused, probe, the supervisor cases and their 19 mutants,
  pyprobe and its 9 mutants)`. Its pyprobe lines include `py exit124: how
  exit, rc 124`, `py exit126: how exit, rc 126`, `py int: how signal, signal
  2`, `py missing: raised FileNotFoundError` and `py escaped: how exit,
  stdout 'done\n', took 2 s`; `escaped-unbounded` took 30 s, its holder's own
  bound.
- `tests/check-metalfx-report.sh`, 5 min 56 s (100.9 s user, 60.9 s sys):
  `check-metalfx-report: ok (147 mutants killed)`, the 145 of round 0 and
  `engine-install-outside-try` and `engine-drain-unbounded`.

## Review round 2

The spec review of 46f1d3b found four Importants; the correctness and
security reviews found notes only.

- **I1, `run`'s TERM handler.** The pymutant `caller-term-unhandled`
  (`old[s] = signal.signal(s, _raise_exit)` made `pass`) had gone with the
  deleted code, but its line is still in `run`, and the supervisor's
  parent-gone watch stops the group with or without it. What the handler
  gives is the unwind: a TERM raises `SystemExit(143)` through the caller's
  `finally` blocks instead of ending the process at once. The pyprobe
  `caller` case now prints `finally ran` from a `finally` around its
  `bounded.run`, and the `caller-TERM` and `caller-INT` lines must carry it
  with status 143 and 130. The mutant is back and fails `caller-TERM` with
  `py caller TERM: status 143, finally not run, ...`. The handler stays.
- **I2, the polls.** `engine-escaped-log` no longer polls. The check waits
  for the probe's exit under its 40 s supervisor bound, then makes the stop
  file. The stand-in engine exits once it has read a FIFO that the writer
  opens after its `setsid`. The writer stops after 15 s of its own, the time
  the check's poll gave it before, so under `engine-drain-unbounded` the
  drain's buffer grows no more than it did. The polls left in
  `tests/check-bounded-run.sh` decide no verdict. Each one only bounds a
  wait, and a wait that runs out fails its case:
  - `pyprobe_one`, for any case but `caller`: a `kill -0` loop of 60 s on
    the probe. The line comes from the probe's log once it has exited. Past
    60 s the line says `hung`, which every pyjudge pattern refuses.
  - `pyprobe_one`, for `caller`: a loop of 60 s for the stand-in's
    `child.pid`, which is the moment to send the signal. Then a `kill -0`
    loop of 60 s on the caller. The verdict is the caller's status and the
    stand-ins' records, and past 60 s the line says `hung`.
  - `pyend`: a loop of 10 s, after the line is printed, for the stand-ins to
    end once their flag is gone. It is cleanup only.

  Replacing them with waits is not a small change. The supervisor path
  (`sv_bin`) is built after the `pyprobe` subcommand dispatches. The hung
  branch reads the stand-ins' records before it removes their flag, and a
  supervisor's stop would change those records.
- **I3, files outside the touch set.** Each one is deliberate and changes
  no behaviour:
  - `docs/runbook/FIX191.md`: #723's third criterion, the sentence that
    names the 10 s bound.
  - `scripts/lib/outpath.py`: the `sh_group` docstring only (round 1, N3).
    The code is unchanged.
  - `tests/check-bounded-run.sh` beyond its Python probe part: the guard's
    `MARKED` entry for `bounded.py`'s KILL goes, since the guard fails on a
    listed reason that no line carries, and that line is deleted.
  - `docs/README.md`: the `scripts/lib/` row calls `bounded.py` a wrapper
    over the supervisor (round 2, N4).
- **I4, the risk tier.** `risk-tier.sh classify` gives tier H for
  `invariant-weakened(tests/check-bounded-run.sh)` and
  `invariant-touched(tests/check-metalfx-report.sh)`. The weakening is the
  removal of the cases and mutants of deleted code (`recycled`, `reaped`,
  `spawnwin`, `nostart`, `pshang`, `PARTIAL_DELAY`, and the metalfx mutants
  listed under Tests), which the card's Tests section asks for. The one
  dropped mutant that the spec review found whose line remains,
  `caller-term-unhandled`, is restored (I1). All three review passes run at
  tier H.
- **Notes.** N2 of the spec review: `run` reads through `Popen` and
  `select` (What changed). Security N1: `supervisor()` notes that its
  first-use build has the same unbounded wait as the shell callers of
  `sv_path`. Spec N3 (the `PARTIAL_DELAY` text in the FIX321 runbook) and the
  `CLAUDE.md` line that still lists `bounded.py` among the frozen primitives
  are left for after the merge: both are outside the touch set. Both were made
  later, by [DOCS2](DOCS2.md).

### The checks on round 2's final commit

Each in the foreground under `timeout 1500`, one after another, every
mutant included, on f1c2c0048 (the commit after it changes this runbook
alone), on 2026-12-16:

- `tests/check-bounded-run.sh`: `check-bounded-run: ok (guard, 66 mutants
  refused, probe, the supervisor cases and their 19 mutants, pyprobe and its
  10 mutants)`. Its caller lines are `py caller TERM: status 143, finally
  ran, ...` and `py caller INT: status 130, finally ran, ...`, and
  `caller-term-unhandled` is refused with `finally not run`.
- `tests/check-metalfx-report.sh`, 283 s: `check-metalfx-report: ok (147
  mutants killed)`.
