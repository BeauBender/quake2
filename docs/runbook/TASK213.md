# TASK213: the card index is generated from each runbook's header
<!-- index: scripts/runbook-index.sh generates the index from line 2 of each card file; the line format, the sort order, and what the header can and cannot derive -->

TASK213 (issue #749) makes `docs/runbook/INDEX.md` a generated file, so no lane
edits it by hand. `scripts/runbook-index.sh` writes it from the card files;
`tests/check-runbook-index.sh` compares the committed file with a
regeneration and prints `scripts/runbook-index.sh` as the fix.

## The line format

One list line per card file `docs/runbook/<CARD>.md` (every `.md` file in the
directory except `README.md` and `INDEX.md`):

    - [CARD] then a link target ../runbook/CARD.md in parentheses, a colon, a space, TEXT

The index opens with `# Card results index`, a blank line, one paragraph that
says the file is generated, and a blank line. The card id is the file name;
`TEXT` is free prose and may hold backticks and colons.

## The sort order

Before this card the order was the order lines were added (the old header said
"in no required order", and a union merge interleaved them): `FIX` rows, then
`TASK` rows, then rows in the order cards landed. There was no order to
reproduce, so the generator picks one: the card id's letter prefix
(bytewise, so `FIX` before `TASK`), then its number ascending (`FIX9` before
`FIX10`), then the whole id. The first regeneration is therefore a reorder.

## What a card file's own first lines can give

- **The card id: derived.** It is the file name.
- **The title: not derivable.** The first heading equals the index text in
  3 of the 205 files and differs in 202 (it carries the card id, an epic tag
  such as `(TASK158, RT6)` or a `TASK23:` prefix, or is a different phrase).
- **The card or epic: not in the old index lines, so not added.**

So the index text had to be stored. Each of the 205 card files gains one line,
line 2, directly under the title: `<!-- index: TEXT -->`, holding today's
index text byte for byte. It is an HTML comment, so a rendered runbook shows
no change. No body line of any runbook changed (205 files, 205 insertions, 0
deletions, all on line 2). The generator refuses a card file whose line 2 is
not that comment and writes nothing.

## The first regeneration

The 205 row texts are identical to today's: the sorted multiset of rows
before and after is the same (`cmp` of the two sorted lists is empty). The
diff is the new header paragraph and the reordering:

    docs/runbook/INDEX.md | 246 +++++++++++++++++++++++++-------------------------
    1 file changed, 123 insertions(+), 123 deletions(-)

(The header paragraph is 1 of those lines; 122 row lines differ in position,
because the old order was the landing order and `FIX` and `TASK` rows were
interleaved.) The full diff is in the commit.

## Two branches that each add a runbook

Run in a scratch clone: two branches off the same commit each add a card file
and run the script, then `git merge-tree --write-tree`:

- Both rows sort to the same place (`TASK9001` and `TASK9002`, both after the
  last real row): **clean**, because `.gitattributes` already marks the index
  `merge=union`. The same two branches on a base with no `.gitattributes`
  **conflict** in `INDEX.md` (stages 1, 2 and 3), so regeneration alone does not
  avoid the conflict for rows that land in the same place; the union attribute
  does, and it stays.
- The rows sort to different places (`FIX9000` near the top, `TASK9100` at
  the end): clean.
- After a real `git merge` of the two, running the script again changes
  nothing: the union merge already produced the sorted file.

So the answer to "does generation remove the conflicts" is: with the
existing union attribute, yes; without it, only for rows that do not land
side by side. The attribute was already there and is not new work. What this
card removes is the hand edit, the wrong-spot rows and the `indexed twice`
class (a rewritten row is regenerated, not merged).

## Not done

- The per-card rows of `scripts/pins/scenarios/README.md` (optional in the
  card): a follow-up.
- `scripts/dedupe-runbook-index.sh` is unchanged. It still works on a
  merged-in duplicate row; regenerating also removes one.

## Rework round 1

- **I1.** The "stale" self-case of `tests/check-runbook-index.sh` ran its own
  private `cmp`, so replacing the check's real comparison changed nothing.
  The self-case now copies the tree (docs, the generator, the check,
  `.gitattributes`) to a scratch directory, makes it a repository of its own
  so the file listing works there, changes line 2 of one runbook without
  regenerating, runs the check from the copy with `--no-selftest`, and
  requires a non-zero exit and the message `differs from a regeneration; run:
  scripts/runbook-index.sh`. The private `cmp` leg is gone. Mutant proof:
  with the comparison line replaced by `elif false; then`, in a scratch copy,
  the check fails with "self-case: a runbook header changed without
  regenerating the index exited 0 without the regeneration message" and
  exits 1; unmutated it prints `ok`.
- **N3.** The generator's temporary output file is removed by the EXIT trap,
  so a failed `cat` or `mv` leaves no `.runbookindex.*` file.
- **N5.** The generator refuses a symlinked runbook directory or output file
  (`-d`, `-o` or the defaults), as `scripts/dedupe-runbook-index.sh` does.
- **N2.** The usage text says a relative `-d` or `-o` is resolved from the
  repository root.
- **N1, merge order.** Every open lane that adds a runbook after this lands
  needs the `<!-- index: TEXT -->` header on line 2 of the new file and a
  regeneration (`scripts/runbook-index.sh`); the check's message says so.
  A lane that edits lines 1 to 3 of an existing runbook gets an ordinary text
  conflict, because line 2 is new in every one. Merging this early keeps the
  cost low.
