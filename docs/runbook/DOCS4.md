# A runbook records measurements and decisions (DOCS4)

Words only (#1468). The rule is stated once, in
[`docs/README.md`](../README.md#what-a-runbook-holds), which the
`docs/runbook/` row of the repository map points to.

No check refuses a heading that recounts a review, and
`tests/check-runbook-headings.sh` is unchanged. Runbooks already on main stay
as they are, so a new check needs a baseline of the headings they have today.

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

A baseline was to be added only at about 60 lines or fewer, so every one of
these is too long. The narrowest ones also let through `## Round 2` and
`## Rework round 1`.

The word match also takes headings that recount nothing, among them "The
`config.cfg` round trip: only the player's bindings are written" (FIX156),
"Round 3 measurements" (FIX51) and "Who requires the full panel for a
settings or hook change" (TASK326).

## Limits and open points

The rule is held by whoever writes and reads a runbook, not by the gate. A
check of only the files a branch adds would need no baseline, but it would
have to read the merge base from git, which the headings check does not do;
it was not built.
