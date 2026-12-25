# Card results

This directory holds what each card measured and observed, one file per
card: `docs/runbook/<CARD>.md` (for example `TASK55.md`, `FIX53.md`). The
file's first heading is the card's section heading.

The method lives in the shared runbook, [`docs/plans/metal-port-harness.md`](../plans/metal-port-harness.md):
what the pin harness is, how a run works and how a renderer is judged.

The index is [`INDEX.md`](INDEX.md) in this directory, one line per card:
a link to the card's file, a colon and the card's short title. The order is
free (by card id is tidy, `FIX` before `TASK`, numbers ascending, but no
check requires it).

The rule: a card writes its results to its own file here and adds only its
one index line to `INDEX.md`. It does not add a section to
`docs/plans/metal-port-harness.md`. Two cards then touch different files,
and where they both add a line to `INDEX.md`, the merge is by union
(`.gitattributes` marks it `merge=union`, and nothing else), keeping both
lines, so it needs no hand resolution.

The review stamp carries across a merge of the default branch for such a
file because it compares a union-merged doc-only file as a multiset of
lines. `INDEX.md` counts as doc-only: the repository's gate configuration
sets no doc-only globs of its own, so the defaults apply, and
`docs/runbook/INDEX.md` matches the glob `docs/*`; no exclude pattern (the
excludes name agent, command and skill prompt files, `CLAUDE.md` and
`AGENTS.md`) matches it. Keep it that way: do not move the index outside
`docs/`, and keep each line unique, since a union merge keeps a line both
sides added. `tests/check-runbook-index.sh` runs the two-branch merge in a
scratch repository, with the attribute (clean, both lines kept) and without
it (conflict).

Three checks keep this directory in shape, and the gate runs them first, as
part of its quick stage:

- `tests/check-runbook-index.sh`: every card file has exactly one index line,
  and every index line names a file that exists. An index line is a Markdown
  list item with the card id as link text, a link to `../runbook/<CARD>.md`,
  a colon and the title. It also refuses the bare word pair "the" and
  "runbook" in any Markdown file under `docs/`, unless it opens a link's text:
  name or link the card file instead.
- `tests/check-runbook-headings.sh`: no card file holds the same `## `
  heading twice (headings inside fenced blocks do not count).
- `tests/check-runbook-dedupe.sh`: the self-test of
  `scripts/dedupe-runbook-index.sh`.

When a merge of `main` leaves a row twice in `INDEX.md` (main edited a row
the branch also carries), the index check fails with "indexed twice". Run
`scripts/dedupe-runbook-index.sh`: it keeps the row as `origin/main` has it
and drops the others. It exits 1 and changes nothing when `origin/main` has
no row for the duplicated card, which is the author's own mistake to fix.
After a merge to `main` that left the row twice, the repair is
`scripts/dedupe-runbook-index.sh MERGE^`, with MERGE the merge commit
(`origin/main` itself holds both rows, so with no argument it refuses); the
case, the scan's reach and the list's other readers are in
[`FIX233.md`](FIX233.md).

## What a runbook holds

A file under `docs/runbook/` records what was decided and why, what was
measured and on which commit, the limits of the result, and what is left
open. It does not record the history of its review: which review found what,
rounds of rework, reworded sentences or who said what. That history is in the
pull request and its commits. When a finding changes the result, correct the
text so that it states the result as it now is, with the reason.
