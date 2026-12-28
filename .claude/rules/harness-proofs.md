---
paths:
  - "scripts/**"
  - "tests/**"
  - ".githooks/**"
  - ".claude/hooks/**"
---

# Scripts, hooks and checks: what a change has to show

Show what applies in the hand-back, with the command and its last lines. The
name in brackets is the find, in `docs/runbook/` unless it says otherwise.

- **Its readers were run.** Paste the output of `scripts/readers-of.sh`. Run each
  `tests/check-*.sh` that it lists, or name it with the reason (FIX378).
- **Each fix has a case that fails without it.** Undo the line, show the case
  red, and list what was undone (TASK371, TASK380).
- **Each new case ran.** Its name is in the output. A case that is missing from
  the check's own list never runs, and the check says ok
  (`docs/reviews/2026-12-10-window-22fb7237.md`, AR-7).
- **"It is not there" has a control.** Where a case passes because a line or a
  file is absent, a second run shows that it appears without the fix (FIX417).
- **A read that fails is red.** Show the check red when the tool it asks fails,
  and when it prints nothing. `set -e` is off in a function that is called
  before `||` or `&&`, or in an `if` (FIX203, FIX111).
- **No variable of the caller makes it skip.** A mode that leaves cases out is
  an argument, not a variable (FIX378, round 3), but for the gate's own
  `CHECK_<NAME>_MUTANTS=0`. The gate and CI clear what
  `scripts/lib/gate-env.sh` does not list; a check that is run alone has no such
  help (FIX442).
- **A scratch repository is the only one it writes.** Clear git's variables at
  the top, before anything else. Show a run with `GIT_DIR` and `GIT_INDEX_FILE`
  at a second scratch repository, whose HEAD and index stay as they were
  (FIX378, round 2).
- **A committed file cannot take another out of a scan.** Show the scan with a
  `.gitattributes` that says `-diff` and `binary` (`docs/decisions/0005`,
  addendum of 2026-11-17).
- **A path it writes to is the one it checked.** Show a symbolic link refused or
  resolved, as the last part and as a parent (TASK221). For a report's output
  use the shared refusal; `tests/check-outpath-refusal.sh` stops a third copy.
- **What it hides, it never prints.** A check that looks for a name or a secret
  gives the place and the kind, also when it fails (FIX176, slice 3).
- **Text from the input can stand in a log.** Say which looked-for line a level,
  a server or a file could print itself, and what follows from it (FIX365).
- **A mutant's files are in the map.** A file that a mutant only reads needs its
  `mutants` line in `tests/ci-map.txt`; for some checks nothing else notices
  (TASK271).
- **A time is a range.** Take it from several runs, with the load. One check took
  444 s, and 375 s half an hour later (PERF8).

Two properties of the card (#171) are left out. Fixed-size buffers: the find is
renderer code, which this file does not cover. The row of a new library or tool:
`CLAUDE.md` asks for the owner's approval first, and `docs/DEPENDENCIES.md` says
itself when it is updated.

How the list grows: a review that finds a new class adds its line here, with the
find, in the same pull request or in a follow-up card; a line goes when a check
enforces it completely.
