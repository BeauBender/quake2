# DOCS9: "Making a release" has its steps in the order in which they are done

Card #1777, from [the review of 2026-12-30](../reviews/2026-12-30-window-2ce76fc6.md), AR-2 and AR-3. The list is in [`doc/070_packaging.md`](../../doc/070_packaging.md).

## Decided

- One list goes from the choice of the commit to the published release. The two lists before it had the tag pushed ahead of the run over
  the maps and of the first try of the disk image.
- The whole gate stays step 2. `scripts/mac-run.sh`, `doc/100_renderpins.md` and the page of FIX551 name it by that number. So the
  name of the tag is in step 1, with the commit.
- There are two disk images of a release, with one file name and two checksums. The first is there to try before the tag. The second, of
  `release-mac.sh --draft`, is what players get, and its SHA-256 is the one to give to others. `scripts/check-mac-download.sh` now looks at
  that one before the draft is published.
- That check takes the file in the folder that `--draft` wrote, which is the file that the script gave to GitHub.
- What the run over the maps does and does not show has a section of its own behind the list, as it was but for the first
  sentence.

## Compared

Each command of the list with the usage and the refusals of its script, by reading: `release-tag.sh`, `release-mac.sh`, `play-maps.sh`,
`check-mac-download.sh`. No step was run for this change.

## Texts that were out of date

| text | now |
|---|---|
| the `ruby` row of `docs/DEPENDENCIES.md` | names `check-pull-image.sh` too |
| title and index row of [FIX395](FIX395.md) | say that FIX564 replaced it |
| [FIX564](FIX564.md) | names the real runs, among them the first in which one registry refused and the next one gave the image |

Two counts of six slow harness self-tests were left, though there are ten: the one in `CLAUDE.md`, and the one in a comment of
`tests/ci-map.txt`, because a change of the map that is more than added lines makes CI run each slow self-test with its mutants.
