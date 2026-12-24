# A runbook records measurements and decisions (DOCS4)

Words only (#1468). The rule is stated once, in
[`README.md`](README.md#what-a-runbook-holds) of this directory, in a section at
its end.

No check refuses a heading that recounts a review, and
`tests/check-runbook-headings.sh` is unchanged. Older runbooks keep their
headings that recount a review, so a new check needs a baseline of the headings
they have today.

## Measured

On commit `612bd8a81`, over the 439 files of this directory before this one,
with `## ` and `### ` lines outside fenced blocks, matched without case:

| Headings matched | Baseline lines (file and heading) | Files |
|---|---|---|
| any with the word review, reviewed, reviews, round, rounds, panel, panels or rework | 211 | 114 |
| starting `Review`, `Rework` or `Round N` | 152 | 94 |
| holding `review round` or `rework round` | 105 | 71 |
| `## Review round N` or `### Review round N`, the narrowest tried with both levels | 76 | 54 |
| `## Review round N` with nothing after it | 63 | 47 |

A list of 63 to 211 old headings would have to be kept, and the narrowest
pattern still misses `## Round 2` and `## Rework round 1`.

The word match also takes headings that recount nothing, among them "The
`config.cfg` round trip: only the player's bindings are written" (FIX156),
"Round 3 measurements" (FIX51) and "Who requires the full panel for a
settings or hook change" (TASK326).

## Limits and open points

The rule is held by whoever writes and reads a runbook, not by the gate. A
check of only the files a branch adds would need no baseline, but it would
have to read the merge base from git, which the headings check does not do;
it was not built.

## Beyond the card

The same change corrects sentences that were false or incomplete in older
runbooks, [record 0018](../decisions/0018-ci-once-per-change.md), the audits of
the asset loaders and the network parsers, the plan of `ref_metal`, and the
guides 040, 050, 060 and 085 under `doc/`. In [FIX207](FIX207.md),
[TASK358](TASK358.md) and [TASK359](TASK359.md) it adds the results of runs
that came later. It adds the architecture review of the window up to 6110bce31
([`docs/reviews/2026-12-23-window-6110bce3.md`](../reviews/2026-12-23-window-6110bce3.md)).
`doc/040_cvarlist.md` documents `gamedir`, so that name leaves
`tests/baselines/undocumented-cvars.txt`. No older runbook is rewritten to the
rule.
