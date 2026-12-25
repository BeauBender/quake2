# TASK320: guards for documents that drift from the code

Card #1154, from the architecture review of 2026-12-10. The class "the documents say one thing, the
code another" had been fixed by hand twice (FIX317, FIX328) with nothing that finds it. Tests and
documents only: no script changed.

## What the card says, on 2026-12-23

| The card | Now |
| --- | --- |
| record 0017 gives `cpu` the default 2, `lock run` asks for 1 | still so: `bench_lock_run` passes `--cpu-default 1` when `BENCH_LOCK_CPU` is not set |
| record 0017 cites `lock.sh` and `test.sh` by line | still so, and eight other files by line too |
| no grammar for `lock status` | still so; since then it has got `unread=` (FIX329), `rm -rf` for a directory (FIX499), and the group of a KILLed hold's own command among the ids of a `stale=` line (FIX425) |
| a case missing from a list never runs | still so; no case was missing |
| doc/085 and the writer of the gate's record are not compared | still so; the two agreed, 15 fields in one order |

## Record 0017

The default stays 1, and the record says so, with the reason for the 2 it had: that is the
grant's own default, which `lock run` never leaves to it. Citations by line are the names of
functions; where a script has none at that place, the text names the variable, the section or what
the script does. Its Context describes the mkdir lock, whose functions slice 3b-2 removed, and says
so.

## The grammar of `lock status`

`t_lock_status_grammar` in `tests/check-bench.sh` takes three states of one directory and wants, of
each, the kinds of its lines in their order, and every line in a known form:

| State | Lines |
| --- | --- |
| a hold, a waiter, a `bridge.log` | `lock=held`, `waiter`, `cpu`, `bridge-older` |
| the same, with an older tree's holder in `<state>/lock` and a record of each kind | `bridge`, `hand`, `lock=waiting`, `hand`, `unread`, `waiter`, `cpu`, `stale`, `bridge-older` |
| both over | `lock=free`, `stale`, `bridge-older` |

The forms and the order are those of the header of `bench_lock_status`, which names every kind.
doc/085 named only some of them, and now lists them all in order; `docs/plans/bench-harness.md`
left `needs=` out of a waiter's line and points at that list. The grammar showed no fault in
`lock status`.

Mutants, each refused by the first state: `status-older-first` (`bridge-older=` before the grants)
and `status-unknown-kind` (the count under a name of its own).

## Every case runs

One rule in one place, `tests/lib/cases.sh`, asked by each of the three checks about its own file:
a function with the prefix of the check's cases is in its list (`all=`, `CASES=`), or, in
`check-bounded-run`, which has no list, is named somewhere outside comments. Three copies would
differ in the list alone, and a check of its own would leave `tests/check-bench.sh`, run by hand,
saying ok. Each call adds one function that nothing calls to what it reads and wants that one name
back, so the mutant of the card (an unlisted `t_x`) is part of every run.

What it does not see: in `check-bounded-run`, a case that only a mutant still calls. The other
checks with a list of cases (`check-bench-entry`, `check-gate-parallel`, `check-gate-quick`,
`check-pins-prune`, `check-scenario-parsers`) do not ask it.

## The gate's record

The comparison is in `tests/check-unittest-doc.sh`, not in `check-gate-quick` as the card has it. A
check that reads doc/085 has to run in the short check of a change of text (PERF16), or a dropped
bullet would pass it; `check-unittest-doc` is there already and takes seconds, `check-gate-quick`
takes minutes. The writer writes one line into a scratch repository, and its keys are the names
that head the bullets, in the same order. Refused: a writer that renames `wall_s`, and a doc
without its bullet.

## A case that was red before

`t_lock_release_fifo` failed on the tree this card was first written on (ac8ab078e), on every run:
its command made the hold's directory `held/<token>` with a plain `mkdir`, and since FIX425 the lock
shell's command has made that directory for its own record before the command starts. FIX499 landed
in front of this card with `mkdir -p` there, so this change has no edit for it.
`t_lock_release_signal` had the plain `mkdir` too, so its command planted no record. The review of
FIX239 found that, and the case uses `mkdir -p` since: the record is planted, and the case passes
and still refuses its two mutants, `release-signalled` and `exit-signalled`.

