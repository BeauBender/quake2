# TASK232: the supervisor checks itself on every run, and a readiness check says when it has earned promotion

The native supervisor (`scripts/lib/supervise.c`, TASK218) is proven in this repository before it is
promoted to the loop tooling (#768). Every run now records whether the supervisor kept its own
invariants, and `scripts/supervise-ready.sh` counts those records. This card only observes: the
supervisor's process behaviour and its status contract are unchanged.

## What is checked

When a run that was spawned ends, the supervisor checks its own record and appends one line to the run
ledger. A run that never spawns (a usage error, a command that cannot be run, a caller already gone)
leaves no line.

| Kind | The invariant |
|---|---|
| `order` | the events came as `spawned`, at most one stop sequence (`term-sent`, `grace-end`, `kill-sent`), `group-empty`, `reaped`, each no earlier than the one before, and a run that ends normally reached `reaped` |
| `status` | the exit status is the one the events call for: the command's own, 124 after a deadline, 128+n after a forwarded signal |
| `left` | no member of the group runs after the reap, and the run did not end with `group-left` (status 126) |
| `escaped` | no member that was named `escaped` was in the group when a signal was sent to it |
| `fatal` | the run ended 126 for another cause: it could not go on watching, or could not read the leader's status |

The line is `<utc> <label> ok` or `<utc> <label> anomaly:<kind>`, with the time as
`2026-12-05T14:03:09Z`. The label is `--name`, or `unnamed`, with every byte outside `A-Z a-z 0-9 . _ -`
written as `_`. (The label in the supervisor's own `supervise:` lines on standard error is unchanged.)

## The ledger

- **Path.** `$SUPERVISE_LEDGER`, else `supervise-ledger` in the directory the supervisor binary runs
  from: the tool cache (`scripts/lib/supervise.sh`: `$SUPERVISE_CACHE`, else `$XDG_CACHE_HOME/quake2-tools`,
  else `$HOME/.cache/quake2-tools`) for the cached one. That directory is outside the tree, and
  `supervise-ledger` and `supervise-ledger.ready` are in `.gitignore` as well. A test that runs a
  supervisor it does not want counted sets `SUPERVISE_LEDGER`, or runs a copy of the binary elsewhere.
- **Writes.** One `write` of one line, under `PIPE_BUF`, to a file opened `O_APPEND | O_CREAT |
  O_WRONLY | O_CLOEXEC | O_NOFOLLOW` with mode 0600, so concurrent runs cannot interleave a line and a
  symbolic link in place of the ledger is refused.
- **Failure.** A write that fails (no directory, a link, a full disk) is said once, as one `supervise:`
  line on standard error. It never changes the run's exit status.

## The readiness check

`scripts/supervise-ready.sh` reads the ledger and prints one line. Its thresholds are variables at the
top (`MIN_OK=500`, `MIN_CALLERS=3`, `MIN_DAYS=7`).

- `READY`, exit 0: at least 500 `ok` runs, from at least 3 distinct labels, on at least 7 distinct UTC
  dates (the dates of the `ok` lines, never their number), and no anomaly.
- `NOT-READY <ok>/500 callers <n>/3 days <n>/7 anomalies <n>`, exit 1. With an anomaly it adds
  `kinds <k,k> latest <the last such line>`.
- A line that is not in the format above (blank, a fourth word, a bad date, a label with a blank) is an
  anomaly of kind `malformed`: a damaged ledger fails closed. A missing or empty ledger is `NOT-READY
  0/500 callers 0/3 days 0/7 anomalies 0`.
- `--mark` also writes the one-time marker `<ledger>.ready` on the first `READY` (the line and the
  time, with `noclobber`, never through a link) and leaves it alone afterwards. `--path` prints the
  ledger's path.

## How the alert reaches the loop

`scripts/test.sh` runs `scripts/supervise-ready.sh --mark` at the end of a green gate and prints
`test.sh: supervisor readiness: <line>`. The line is a report: the result is dropped, and the gate's
exit status is its own. The gate makes no network call.

The orchestrator's loop does the posting, once. At a step-1 check, on a host that has run the gate:

1. `ledger=$(scripts/supervise-ready.sh --path)`; if `$ledger.ready` does not exist, stop.
2. If `$ledger.ready.posted` exists, stop.
3. Post one comment on #769: the supervisor is ready for promotion (#768), quoting the marker's first
   line and the ledger's counts (`wc -l`), then `touch "$ledger.ready.posted"`.

The ledger is per host, so the counts are one host's; the marker is the first host to reach the bar.

## Checks

- `tests/check-supervise.sh`: the ledger cases (`ok`, the exit status kept, the label sanitized,
  `anomaly:status`, `anomaly:order` and `anomaly:escaped` through the test build's
  `SUPERVISE_TEST_FAULT` switch, `anomaly:left` through the existing `stuck` case, 24 concurrent
  appends, the path override, the default path, a failed write, a symbolic link) and a mutant.
- `tests/check-supervise-ready.sh` (in `tests/ci-checks.txt`): fixture ledgers at the bar and just
  under each threshold, with one anomaly, with a malformed line, empty and missing, the marker, and
  two mutants.

Mutants, each refused by its own case:

| Mutant | Case that catches it |
|---|---|
| an anomaly ignored by the readiness check | `one-anomaly` (`check-supervise-ready.sh`) |
| the day count taken from the line count | `under-days` (`check-supervise-ready.sh`) |
| a ledger write failure that changes the exit status | `write-fails` (`check-supervise.sh`) |
