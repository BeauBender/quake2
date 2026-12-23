# PERF16: a change of text only gets a short check in the local gate

A change that touches only documents took the whole gate, about an hour on a host that runs one gate at a time. The
owner decided on 2026-12-22 (#1067, option b) that such a change runs the text checks and every other check that reads
one of its files, and nothing else. This is the local half of the card (#1572). CI is as before; "What is left: CI"
below has its plan.

## What the gate does now

`scripts/test.sh` lists the changed paths as before: every path that differs from the merge base with `origin/main`,
every path a commit since then touched, the staged and unstaged ones, and the untracked files beside them. If the
harness selection has no doubt, it takes `scripts/text-select.sh` **from the merge base** and hands it that list. The
script answers yes, with the names of the checks to run, or no. On yes the gate runs those checks and stops before the
two builds. It prints

    test.sh: the short check: every path changed since the merge base with origin/main is a text that ...
    test.sh: the gate passed in <n> s: the short check of a change of text only

and ends with status 0, which is all that the loop's gate runner reads before it writes its stamp. The gate's record
(`gate-times.jsonl`) holds the first line. On no, on a missing or failing script and on a name that is no check, the
gate is the full one. `GATE_ALL=1` is the full one always.

The rules come from the merge base, not from the change. So a lane that changes the lists, a check or the script itself
gets the full gate, and the first lane that can be short is one that starts after this change has landed.

## What counts as a text

- `README.md` and `docs/README.md`;
- the Markdown in `docs/analysis/`, `docs/audits/`, `docs/decisions/`, `docs/reviews/` and `docs/runbook/`;
- the Markdown in `docs/plans/` whose name does not begin with `m`, or begins with `metal-` and then no `s` (this
  leaves out `metal-shim-design.md`);
- the Markdown in `doc/`, but not `040_cvarlist.md` and `050_commands.md`.

These are eleven globs of `merge.allowedDrift` in `.claude/dev-loop.json`, and `tests/check-text-only.sh` fails on one
that is not there. Two entries of that list count as no text: `.claude/memory/*` and the images.

Each path must also be a plain file of mode 100644 at the merge base (or new), in `HEAD`, in the index and in the work
tree. A deletion is no text, so a rename is none. Every doubt is a no.

## Who reads a text

| Text | Read by | In the short check |
| --- | --- | --- |
| every `*.md` | `tests/check-doc-links.sh` | yes |
| `doc/085_unittests.md`, `docs/README.md`, `docs/plans/*.md` | `tests/check-doc-names.sh` | yes |
| `doc/085_unittests.md` | `tests/check-unittest-doc.sh` | yes |
| `docs/README.md` | `tests/check-license-entries.sh`: one of its mutants wants no copyright line there | yes |
| `docs/runbook/*.md` | `tests/check-runbook-headings.sh`, `tests/check-runbook-index.sh`, `tests/check-runbook-dedupe.sh` | yes |
| every tracked file, from the index | `tests/check-removed-deps.sh`, `tests/check-no-local-identity.sh` | yes |
| a copy of `HEAD` | `tests/check-stop-invariants.sh`, which runs the Stop hook's checks on it | yes |
| names and modes of all files | `tests/check-allowed-drift.sh`, `tests/check-no-tracked-memory.sh` | yes |
| every tracked file, from the index | `tests/check-identity-env.sh` (161 to 658 s) | no, see below |
| `README.md` and nine files of `doc/` | `.github/workflows/macos.yml`, which copies them into the test build | no: only a missing file changes the result, and a deletion is no text |

`tests/check-identity-env.sh` runs `tests/check-no-local-identity.sh` on the index again, in a hostile environment.
What a text can change there is what the plain run finds too, but for the check's own made-up names. Those all begin
with the same three letters (the word that the last `grep` in `scripts/text-select.sh` looks for), so a file that holds
these letters is no text.

Files that look like texts and are none, because a test reads them:

| File | Read by |
| --- | --- |
| `doc/040_cvarlist.md` | the unit suite (`tests/unit/test_vidrules.c`), `check-cvar-docs`, `check-unit-sanitizers`, `check-rt-variations` (`scripts/pins/rtvar.py`), `check-require-guards` |
| `doc/050_commands.md` | `check-cvar-docs`, `check-require-guards` |
| `docs/plans/metal-shim-design.md` | `check-metal-shim` (`tests/metal/shim-coverage.sh`), `check-require-guards` |
| `docs/menus/AUDIT.md` | `check-menu-audit` |
| `docs/DEPENDENCIES.md` | `check-vendored` (`scripts/check-vendored.sh`) |
| `CLAUDE.md`, `LICENSE` | `check-memory-rules`, `check-license-entries` |

The `Makefile` names neither folder, and `src/` names them in comments alone.

## How we know that no reader is missing

1. **By name.** `tests/check-allowed-drift.sh` searches every file under `tests/` and `scripts/` and the `Makefile` for
   each such path ([FIX377](FIX377.md)). It now also sees a default value (`${2:-doc/085_unittests.md}`), which hid
   `check-unittest-doc.sh` from it.
2. **By folder or glob.** The same check now fails on any looser spelling that it does not list with a reason: the
   folder alone, a file of it that is not there, `*.md`, and `git archive`, `ls-tree`, `clone` and `worktree`. It also
   fails when a check it knows as a reader is missing from `scripts/text-select.sh`.
3. **By what a run opens.** In a scratch clone the access time of every text was set back before each check
   and read after it (`core.trustctime` off, so that git itself reopens nothing). 82 of the 95 checks ran so. Those that
   opened a text were `check-doc-links`, `check-doc-names`, `check-license-entries`, `check-removed-deps`,
   `check-runbook-headings`, `check-runbook-index` and `check-unittest-doc`, all in the short check; the readers of
   the index and of a copy of `HEAD` open none, so for them the search above is the proof. This found
   `check-license-entries.sh`, whose read `check-allowed-drift.sh` had listed as the text of a mutant. Not traced, since
   they take minutes each: the six harness checks (`tests/ci-map.txt` says for each what it reads), `check-ci-map`,
   `check-ci-parity`, `check-identity-env`, `check-ios`, `check-pins`, `check-scenario-parsers`, and
   the new `check-text-only`. `check-bench-quake2` was cut off after 15 minutes, and
   `check-ref-metal` ran without its mutants. Four ended red there, so what they do after the failure may be untraced:
   `check-gate-quick`, `check-grant`, `check-pins-latch` and `check-unit-sanitizers`. The trace ran on the commit that this
   change starts from.

`scripts/readers-of.sh` alone is not enough. It finds a file's name or its folder in a check's text, so it misses a
reader of `*.md`, a reader of the index and a script that a check runs.

What stays a matter of review: a path built at run time in a check that no trace covers, and a check that is listed
with the wrong reason. The full gate of any other lane and the nightly run still run every check on every text.

## The tests

`tests/check-text-only.sh`, 68 cases and mutants, about 30 s on a busy host:

- 29 cases of the script, each a scratch repository. Two are a yes: texts edited and added, and texts staged, unstaged
  and untracked. The others are a no: another path (committed, uncommitted, untracked, set back by a later commit, moved
  into `docs/`), 24 paths that never count, a deletion (also from the index alone), a rename, a link and an executable
  on each side, a conflict, an odd name, the three letters, no path, a list cut off, and a base, a list or a git that
  fails.
- 10 runs of `scripts/test.sh` with a stub scheduler and a stub `make`: short, red, `GATE_ALL=1`, another path, an
  untracked file, no change, a lane that edits the script so that it says yes, and a script at the merge base that is
  missing, silent or names a stranger.
- 29 mutants, one or more for each rule, each refused by the case named with it.

`scripts/test.sh` sets `gate_passed=short` where a full pass sets `gate_passed=1`. Any value means passed. It is another
word because `tests/check-gate-quick.sh` has a mutant that drops `gate_passed=1` and must find it once; the mutant for
the short pass is in `tests/check-text-only.sh`.

`tests/check-allowed-drift.sh` has two new mutants (a reader that the short check does not run, a looser spelling
that is not listed) and eight new scratch lines.

## A run

`scripts/test.sh` in a scratch clone whose `origin/main` is this change, on a commit that adds one line to
`docs/runbook/TASK211.md`, on a host with 6 cores and a load of 26 from other work:

    gate: check-allowed-drift.sh: ok, 78 s
    gate: check-doc-links.sh: ok, 10 s
    gate: check-no-tracked-memory.sh: ok, 5 s
    gate: check-removed-deps.sh: ok, 7 s
    gate: check-runbook-dedupe.sh: ok, 9 s
    gate: check-runbook-headings.sh: ok, 10 s
    gate: check-runbook-index.sh: ok, 49 s
    gate: check-unittest-doc.sh: ok, 9 s
    gate: check-doc-names.sh: ok, 15 s
    gate: check-license-entries.sh: ok, 5 s
    gate: check-no-local-identity.sh: ok, 13 s
    gate: check-stop-invariants.sh: ok, 62 s
    gate: checks: all 12 passed in 145 s, 3 at a time
    test.sh: the gate passed in 147 s: the short check of a change of text only

The run was made with `BENCH_LOCK=0`, so no wait is in it. The clone before it lacked this runbook, which
`doc/085_unittests.md` links to, and `check-doc-links` ended the short check red.

The short check still waits for the host lock, like every gate.

## The replay

Of the 228 changes merged to `main` from 2026-12-01 to 2026-12-22, 23 would have been short. The script ran on each in
a checkout of the merged commit, against its parent.

| What they changed | Pull requests |
| --- | --- |
| an architecture review in `docs/reviews/`, one with a decision as well | #1038, #1166, #1196, #1211, #1214, #1228, #1238, #1315, #1335, #1397 |
| one or two runbooks | #900, #1032, #1060, #1299, #1431, #1437 |
| `README.md`, once with `docs/README.md` and a runbook | #1127, #1204, #1283, #1425 |
| decisions, plans, `docs/README.md`, `doc/085_unittests.md`, runbooks | #1059, #1126, #1325 |

No check that the short check leaves out reads one of these files, but for `check-identity-env.sh` as told above. Two
others changed only `doc/`, `docs/` and `README.md` and stay full: #1131 (`doc/040_cvarlist.md`) and #1140 (an image).

Red checks in their history that the short check would have left out:

- `check-ios` in one local gate each of #1166 and #1299 (2026-12-10 and 2026-12-11), from the record of one host. The
  check builds from `Makefile`, `src/`, `stuff/ios/` and `scripts/lib/`, and neither change touches those. The cause was
  not looked for here.
- `invariants_macos (harness)` in run 46351194540 of #900 (2026-11-30). Its log is gone, so the check is not known. That
  job runs harness checks only, and none of them reads a runbook (`tests/ci-map.txt`, the `product` lines).
- The other runs that did not pass were cancelled, or a job of them got no runner.

## What is left: CI

A pull request of texts still starts every macOS job. The plan, for a slice of its own:

- The job `same_tree` runs `git show HEAD^1:scripts/text-select.sh` on the paths of `HEAD^1..HEAD`, as it already does
  with `ci-same-tree.sh`, and writes `text=true` on a yes. It is a Linux job; the script needs only bash, git and grep.
- `scripts/ci-checks.sh` gets a group `text`: the names that the script prints, less those of
  `tests/ci-local-only.txt`, and every check when the script says no.
- With `text=true`, `gated` is skipped and `invariants_macos (fast)` runs that group on macOS. The build job and the
  other groups take a Linux runner, skip their steps and pass. So each context of
  `.github/rulesets/main-protect.json` reports under its own name, which a matrix job skipped by its `if:` does not.
- `full_suite_passed` must not pass then: no suite ran on that tree.
- On a push to `main`, `text=true` also needs the push run of the commit before to have passed. Otherwise a text that
  lands behind a cancelled run would hide a change that nothing tested from the next push
  ([record 0018](../decisions/0018-ci-once-per-change.md), decision 4).
- No job may be added: `scripts/release-tag.sh` refuses a nightly run with another list of jobs. The nightly run
  makes no selection.
