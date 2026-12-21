# TASK309: the mutant-file extractors of check-ci-map fail on a mutant line no rule names

Slice a of the card (#1078), the AR-10 note of the architecture review: `mutfiles` in
`tests/check-ci-map.sh` read the files a check's mutants change, and for `check-gate-parallel.sh`
and `check-bench-entry.sh` a mutant line that no rule matched printed nothing. A bench-entry mutant
on a path with a `/` (the rule took only `^[a-z.-]+\.sh$`) or a new gate-parallel keyword was
never mapped to a "mutants" glob, so a change to its file would not have turned the mutants on.

## What changed

- Both extractors end with a rule for any call of a function whose name holds `mut` (a line that
  starts with such a word and a blank, not a comment) that no earlier rule took: it prints
  `unknown-shape-<line>`, and `mutfiles_reached` reports `tests/<check> line <N>: unknown-shape`
  and fails the check. The rules take `next`, so a recognised line is never also flagged.
- Two lines of the current checks had no rule and now have one: `intmut mutant ...` of
  check-gate-parallel (the gate-checks.sh mutant it wraps) and the indented `mutant "pins-$_c-no-lock"
  pins.sh` loops of check-bench-entry (scripts/pins.sh).
- Two mutants, each required to fail: `ar10-bench-entry-slash` (a bench-entry mutant line on
  `scripts/lib/zz.sh`) and `ar10-gate-parallel-keyword` (a `zmut` call with no rule).

## Observed

Against origin/main's `mutfiles`, the two appended lines print nothing; against this change
`mutfiles` prints `missing:unknown-shape-<line>` for each, and the unchanged tree passes.
