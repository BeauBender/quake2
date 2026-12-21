# TASK341: the capacity split is computed, not classed by hand

Slice a of #1291: `scripts/capacity-split.sh` and `tests/check-capacity-split.sh`. The one-time
relabelling of the open cards and the refusal of a card filed without `kind:` and `origin:` are
slice b and are not here.

## What the script does

`scripts/capacity-split.sh [--repo owner/name] [--last N] [--range FROM..TO]` is read-only and
uses the REST API only (`gh api`, no GraphQL). It reads the closed pull requests of the default
branch, keeps those with `merged_at` set, sorts them by `merged_at` and takes the last N (default
20). With `--range FROM..TO` it takes instead every merge to the default branch whose `merged_at`
lies from FROM's `merged_at` through TO's, both included: a merge-time window, so a PR with an
older number that merged inside it is in (FROM and TO must both be merges to the default branch).
For each merge it finds the card: the card id at the start of the title (`FIX385: ...`, found by
its `id:` label), else the issue in the body's `Closes #N`, `Fixes #N`, `Resolves #N` or
`Part of #N`, the keyword starting at a word boundary (`prefixes #13` names nothing). It reads that
card's `kind:` and `origin:` labels, classes it, prints one line a merge, the counts and
percentages against 70/15/15 and the class due, the one furthest below its share (a tie goes to
feature, fix, follow-up in that order). One PR is one merge with one class: a PR that closes
several cards counts once, as its own card.
A title card id whose card is not found is refused, and does not fall back to the body's `#N`.
The id lookup ignores pull requests.

It never guesses. Each of these ends the run with exit 1, named by PR and card, and no split is
printed: a PR that names no card; a card with no `id:` label; a card with no `kind:` label, more
than one, or one the table below does not class (`kind:decision`, even beside `origin:review`);
a card with no `origin:` label, or one that is not among the accepted origins. The accepted
origins are the `origin:` labels the repository has, read live from
`gh api repos/<owner>/<name>/labels --paginate` at each run (today: arch-review, ci, friction,
hold, orchestrate, owner, pre-pr-review, reflect, review, session, split). Every `gh` response is
written to a file in the scratch directory and `gh`'s own exit status is checked, so a call that
fails, even after printing its first page, ends the run with exit 2 and
`capacity-split: gh api failed`. An interrupt (INT, TERM or HUP) removes the scratch directory and
ends the run non-zero (130, 143, 129).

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

Not classed, so refused rather than guessed: `kind:decision`. The table is an assumption awaiting
the owner, who should confirm or amend it; the result for #1256..#1286 below shows why it cannot
yet be compared with the by-hand 4/6/10.

## The result for #1256..#1286

`scripts/capacity-split.sh --range 1256..1286`, live and read-only, from this slice's final commit
(exit 1):

```
PR #1256  FIX368  followup
PR #1257  FIX350  followup
PR #1260  FIX371  fix
PR #1261  FIX370  followup
PR #1262  PERF8  UNCLASSED
PR #1263  FIX373  followup
PR #1264  FIX369  followup
PR #1265  FIX372  followup
PR #1268  TASK301  UNCLASSED
PR #1165  TASK242  UNCLASSED
PR #1166  (no card)  UNCLASSED
PR #1276  TASK329  feature
PR #1168  FIX342  UNCLASSED
PR #900  FIX218  UNCLASSED
PR #1163  FIX249  UNCLASSED
PR #1279  TASK330  feature
PR #1280  FIX374  fix
PR #1283  (no card)  UNCLASSED
PR #1284  TASK333  feature
PR #1286  TASK334  feature
capacity-split: refusing to guess; fix the labels:
  PR #1262: card PERF8 has no kind: label and no origin: label
  PR #1268: card TASK301 has no kind: label
  PR #1165: card TASK242 has no kind: label
  PR #1166 names no card (no Closes/Part of #N, no card id in the title)
  PR #1168: card FIX342 has no kind: label and no origin: label
  PR #900: card FIX218 has no kind: label
  PR #1163: card FIX249 has no kind: label and no origin: label
  PR #1283 names no card (no Closes/Part of #N, no card id in the title)
```

- The window holds 20 merges by merge time, five of them numbered below #1256 (#900, #1163,
  #1165, #1166, #1168).
- #1166 and #1283 name no card: no card id in the title and no `Closes`, `Fixes`, `Resolves` or
  `Part of` in the body. While a card-less merge is refused, no labelling of the cards can make
  the script print a split for this window, so the by-hand 4/6/10 cannot be reproduced by it.
- TASK301, FIX249 and FIX342 are closed and have no `kind:` label (FIX249 and FIX342 no `origin:`
  either). The card's criterion 1 relabels open cards only, so it does not reach them.
- The class table above is an assumption awaiting the owner; until it is confirmed, even a fully
  labelled window would show this table's split, not necessarily the by-hand one.

## The check

`tests/check-capacity-split.sh` runs offline. `CAPACITY_SPLIT_FIXTURE_DIR` makes the script read
recorded JSON (`repo.json`, `labels.json`, `pulls.json`, `issue-<N>.json`, `labelled-<ID>.json`) instead of
calling `gh`; a `gh` shim first on `PATH` fails the check if it is called. Cases: a labelled set
with a known split (7/1/2 of ten) and due class (fix); `--last` and `--range`; an unlabelled card
(no `origin:`, then no `kind:`) refused naming PR and card; a PR naming no card refused; a mutant
that guesses `fix` for an unlabelled card, which the unlabelled-card assertion must fail on;
`kind:decision` with `origin:review`, two `kind:` labels and an `origin:` not in the label set,
each refused, and a mutant without the unclassed-`kind:` refusal, which must be caught; a PR
titled `T2: b` whose body reads `This prefixes #13 in names. Closes #12`, classed as T2, and the
same body with no title card, classed by #12; a PR numbered below the window but merged inside it,
which `--range` includes. With the fixture unset, the shim serves the recorded files instead: a
`gh` that prints one page of pull requests and exits 1 must end the run with exit 2 and no `due:`
line, and a TERM sent during a `gh` call must end it with 143 and leave no scratch directory.
