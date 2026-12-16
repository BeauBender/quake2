# TASK341: the capacity split is computed, not classed by hand

Slice a of #1291: `scripts/capacity-split.sh` and `tests/check-capacity-split.sh`. The one-time
relabelling of the open cards and the refusal of a card filed without `kind:` and `origin:` are
slice b and are not here.

## What the script does

`scripts/capacity-split.sh [--repo owner/name] [--last N] [--range FROM..TO]` is read-only and
uses the REST API only (`gh api`, no GraphQL). It reads the closed pull requests of the default
branch, keeps those with `merged_at` set, sorts them by `merged_at` and takes the last N (default
20), or, with `--range`, every merge numbered FROM through TO. For each it finds the card: the
issue in the body's `Closes #N`, `Fixes #N`, `Resolves #N` or `Part of #N`, else the card id at the
start of the title (`FIX385: ...`, found by its `id:` label). It reads that card's `kind:` and
`origin:` labels, classes it, prints one line a merge, the counts and percentages against
70/15/15 and the class due, the one furthest below its share (a tie goes to feature, fix,
follow-up in that order).

It never guesses. A merged card with no `kind:` or no `origin:`, a card with no `id:` label, a
card whose labels the table below does not class, and a PR that names no card all end the run with
exit 1, each named by PR and card, and no split is printed.

## The mapping (an assumption of this slice)

The repository holds no written definition of the three classes: `70/15/15`, `kind:` and
`origin:` appear in no document or rule, and the card (#1291) gives only the three shares and the
by-hand result 4/6/10 for #1256..#1286. The mapping is the plainest one over the label values in
use (`kind:` chore, decision, docs, feature, fix, harness; `origin:` arch-review, ci, friction,
hold, orchestrate, owner, pre-pr-review, reflect, review, session, split). It is one table
(`CLASS_TABLE`) at the top of the script; the first row whose label is on the card wins:

| label | class |
|---|---|
| `origin:review`, `origin:pre-pr-review`, `origin:arch-review` | follow-up |
| `kind:feature` | feature |
| `kind:fix`, `kind:chore`, `kind:harness`, `kind:docs` | fix |

Not classed, so refused rather than guessed: `kind:decision`. The owner should confirm or amend
the table; the result for #1256..#1286 below shows where it differs from the by-hand 4/6/10.

## The check

`tests/check-capacity-split.sh` runs offline. `CAPACITY_SPLIT_FIXTURE_DIR` makes the script read
recorded JSON (`repo.json`, `pulls.json`, `issue-<N>.json`, `labelled-<ID>.json`) instead of
calling `gh`; a `gh` shim first on `PATH` fails the check if it is called. Cases: a labelled set
with a known split (7/1/2 of ten) and due class (fix); `--last` and `--range`; an unlabelled card
(no `origin:`, then no `kind:`) refused naming PR and card; a PR naming no card refused; and a
mutant that guesses `fix` for an unlabelled card, which the unlabelled-card assertion must fail on.
