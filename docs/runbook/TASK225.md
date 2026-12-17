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
  most 2 s more. Status 124 is `how == "timeout"`, and 128+n is the signal n.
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
  go, and so does the `PARTIAL_DELAY` proof knob. The four pymutants
  `run-unbounded`, `grace-stretched`, `partial-unread` and `signal-unmapped`
  each fail their own case.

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
