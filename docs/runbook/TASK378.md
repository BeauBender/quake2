# TASK378: the wide claims that a change adds to its texts

Card: TASK378 (#1648). `scripts/wide-claims.sh [<base>] [--text <file>]...` runs on the final commit, before the review.
Its header says what it reads. Give a line of the first group its evidence, or write the sentence narrower. In a
stacked lane, name the parent's commit as the base.

## The replay

The input was 395 saved reviewer reports of 2026-12-22 to 2026-12-25, with 258 Important findings, 201 of which
mention a runbook or the manual. In 115 a script found a quote of five words or more that the reviewed head has and its
base lacks. The first such quote of a finding was taken. Read by hand, 55 of the 115 call the quoted sentence wrong or
too wide; the others are about code, a ticket or something left out.

The findings were cut in two halves by report name. The word list was changed after the first half and then left alone.
Sentences of one or two words, such as the "no" of a table, were left out later; that changed the numbers of other lines alone.

| Half | Sentences | Found | Missed | Heads | Other lines, median of a head |
| --- | --- | --- | --- | --- | --- |
| first, used for the word list | 25 | 19 | 6 | 19 | 101 |
| second, the measurement | 30 | 20 | 10 | 21 | 109 |

- The other lines add up to 16990 and 13065; a head has between 13 and 5727. Where a lane had merged others, the change
  against the base holds their texts too. The heads of the second half that had merged none have between 13 and 109.
  In the ticket's own runbook the median is 43 and 36.
- Of the 16 missed, 15 have no word of the list where the claim stands: "The items write their cvars at once", "once,
  at the first start with it". The last one stood in the lane's base already.
- Of the 39 found, 3 stood in the group that names evidence. A name there does not show that the sentence is true.
- The slowest head took 1.6 s.

## What it does not see

- A sentence that stands in a changed file of the base is taken as old, also where it is moved or repeated.
- A claim without a word of the list, and a count of a noun that is not in the list.
- A code block by indentation inside a list is read as text.

## Left

The comment on the card after ten reviewed tickets: text findings for each before and after. If the number did not
fall, the command goes.
