# TASK232: a supervised run leaves a verdict, and a script says when the supervisor is ready

Card #769. The process supervisor (`scripts/lib/supervise.c`, [TASK218](TASK218.md)) is to move to the
loop tooling (#768) once it has run well here for a while. So at its end a run now judges itself and
adds one line to a ledger, and `scripts/supervise-ready.sh` counts the lines. What the command gets,
the signals, the events and the exit status are as before.

## What a run checks

The verdict goes by the event lines, read as a caller reads them (`sv_saw`), and not by the state that
the supervisor decided with. The first kind that applies is written.

| Kind | What was not so |
|---|---|
| `order` | `spawned`, at most one stop (`term-sent`, then `grace-end` and `kill-sent`), `group-empty`, `reaped` with the status that `exited` gave; or `group-left` after `kill-sent`, and the end there |
| `status` | the exit status is what the events call for: 124 after `deadline`, 128+n after a signal, 143 after `parent-gone` or `stopped`, 126 after `group-left`, else the command's own |
| `left` | just before the reap no member of the group could still run its program, by the kernel's process table (`sg_left`) |
| `escaped` | no signal went to anything but the command's group |

A run in which the supervisor could not go on watching (126 with no `group-left`) has no `reaped` and
is `order`. A run that started no command (125) writes no line: nothing was supervised.

## The ledger

- A line is `<utc> <label> ok` or `<utc> <label> anomaly:<kind>`. The label is `--name`, which is
  taken only from `A-Z a-z 0-9 . _ : @ + -`, 64 at most, else `unnamed`. Nothing else is in it.
- The file is `supervise-ledger` beside the supervisor's binary, so in the tool cache, outside the
  checkouts, with mode 0600. `SUPERVISE_LEDGER` names another file, by its absolute path; `/dev/null`
  there is no ledger.
- A line is one `write` to an `O_APPEND` descriptor, 102 bytes with the longest label. No lock is taken.
- **The bound.** An `ok` goes in while the file stays within 4 MiB (`SV_LEDGER_MAX`, about 89,000
  lines), an anomaly while it stays within 64 KiB more, so a full ledger still takes the bad news.
  Past that the run drops its line and says nothing; the script says that the ledger is full. Runs
  that end in the same moment can pass the bound by a line each.
- A ledger that is a link, a folder or a FIFO, that cannot be written, that is past the caller's file
  size limit, or whose name in `SUPERVISE_LEDGER` does not begin with `/` is left as it is: one line on
  standard error, with the anomaly if there is one and without the path, and the exit status stays.

## How self-tests stay out of it

A staged fault would stand as an anomaly for ever.

- The run of a check by `scripts/gate-checks.sh` is a real one and is in the machine's ledger. What the
  check starts itself is not: a check that can start the supervisor sets `SUPERVISE_LEDGER`, to
  `/dev/null` or to files of its own.
- `tests/check-supervise-ready.sh` follows the names from `supervise.sh` through `scripts/` and the
  hooks and refuses a check that names one of these scripts and does not set the variable. Sixteen
  name one and start no supervisor; they are listed there.
- A self-test that a person starts has no check around it. `scripts/pins.sh selftest`, `scripts/ios-sim.sh
  selftest` (2,448 runs) and `scripts/rt-variations.sh selftest` set the variable to `/dev/null` for
  themselves, and `scripts/ios-device.sh --selftest` has a tool cache of its own. The card has the callers
  under "Not to touch": only the entry of their self-test sets the variable. A recording or a run on a
  simulator is a real use and is in the ledger, and so is the host lock's run around `pins.sh selftest`. No
  test holds these four to it, or finds a new one.
- `scripts/lib/gate-env.sh` lets the variable through. Without that line the stand-in checks of
  `tests/check-lane-checks.sh`, which runs a copy of the gate's scripts, are in the machine's ledger.

## When it is ready

`READY` (exit 0) takes 500 `ok` runs, from 3 labels, on 7 calendar days (UTC), and no anomaly in the
ledger. The numbers are at the top of the script. Else the line is `NOT-READY 312/500 callers 3/3 days
4/7 anomalies 0` (exit 1), with the kinds and the latest anomaly in brackets. A line that has not the
ledger's form, with a day of the calendar and a newline, is an anomaly (`malformed`); one that has it is
taken as it is, whoever wrote it. A missing or unreadable ledger is `NOT-READY`.

An anomaly does not go away by itself. Find its cause, on the card; then move `supervise-ledger` and
the marker `supervise-ready` out of the tool cache, both, and the count begins anew. A marker that
stays would have the loop quote a `READY` that was thrown away. Do the same with a full ledger that is
not ready, and after a change to how the supervisor stops, watches or judges a group: one ledger serves
every version of it on the machine, so `READY` can rest on runs of older code.

## How the alert reaches the loop

1. `scripts/test.sh` runs the script at its end, green or red, and prints `test.sh: the process
   supervisor: <line>`. The script has 10 s, under the supervisor; one that is missing, fails or hangs
   gives `no answer from scripts/supervise-ready.sh`. The gate's exit status does not depend on it. A
   gate that a signal stops, or that ends before its first step, prints no such line.
2. At the first `READY` the script, called with `--mark`, writes the file `supervise-ready` beside the
   ledger, once: the time and the line.
3. The loop, not the gate, reads the gate's line. When it is `READY` and #769 has no such comment yet,
   the loop posts one there: the supervisor is ready for its promotion (#768), with the marker's text.

## Where the card and the code differ

- The card has `proc_listpgrppids` say that the group is empty. That list still holds members that are
  being torn down, so the look is `sg_left`, which reads their state.
- The card has the gate write the marker. The script does, since it knows where the ledger is.
- Outside the card's list of files are: `scripts/lib/supervise_group.h` (four lines: signals are sent
  there, and `escaped` has to see to whom); `scripts/lib/gate-env.sh` and the line of
  `tests/check-ci-parity.sh` that holds its list; one line in each of 25 checks and of three self-tests
  (all above);
  `tests/ci-map.txt`, where a new check needs a group; and the script's row in `docs/README.md`.

## Limits

- A supervisor that is KILLed or crashes writes no line, and the ledger does not show it.
- An anomaly whose line cannot be written is in that run's one line on standard error and nowhere else:
  the script does not count it. One past the last bound is dropped and not said.
- The gate names its runs after the checks, so one gate gives about a hundred labels: "3 callers"
  proves little. `bench_bounded` and `bounded.py` pass no `--name` yet and count as `unnamed`.

## Tests and cost

`tests/check-supervise.sh`, the part "ledger", and `tests/check-supervise-ready.sh`. The 216 runs of the
older cases of the first each left an `ok`, and the check fails on another line. On commit 90ea6cd6d, on
a shared host, by turns, the first took 42 and 31 s, and 36 and 27 s before this change; the second took
8 to 13 s. A supervised run costs 0.35 ms more processor time (400 runs of `true`, three times).
