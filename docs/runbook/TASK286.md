# The acceptance workflow runs for every actor (TASK286)

[`.github/workflows/card-acceptance.yml`](../../.github/workflows/card-acceptance.yml)
had `if: github.actor == github.repository_owner` on its one job. A close by
anyone else skipped the job, and a skipped job counts as passing, so a card
closed that way kept its closed state with criteria that have no verdict,
against [decision 0015](../decisions/0015-acceptance-verdicts.md). The
condition is gone. [`card-close-labels.yml`](../../.github/workflows/card-close-labels.yml)
keeps its owner condition: it guards label edits, not the check.

## Trace: what a closer controls

Removing the condition means anyone who can close an issue starts the job:
a collaborator, and the author of an issue on an issue they opened. The job
gets the `issues: write` token whoever closed the issue. Traced on the tree
before the edit:

| Input | Reaches a shell as text? | Effect |
| --- | --- | --- |
| Title | No. Not named in the workflow; the script never reads it. | None. |
| Body | No. Not in `${{ }}` anywhere. `scripts/card-acceptance.sh` reads it with `gh api ... --jq '.body // ""'` into a file, and parses it only after the issue is known to be a card. awk and grep compare it; the reopen comment quotes the unverdicted lines in a fence with every backtick and tilde removed, passed to `gh issue comment` as `--body-file`. The `shell-text` parse case and the "no gh call reads stdin" case in `tests/check-card-acceptance.sh` cover it. | A card's lines in the comment. |
| Labels | No. Read with `gh api --paginate .../labels` into a file and compared by `grep -Fx` against fixed names (`state:*`, `state:promoted`, `state:done`). | Decide whether the issue is a card. |
| Number | Through `env` only (`N: ${{ github.event.issue.number }}`), quoted as `"$N"`. The script's `numeric` refuses anything that is not digits with exit 2 before any gh call (the `1x` case). GitHub sets it as an integer. | Which issue is read. |
| Close reason | Through `env` only (`REASON`), quoted; GitHub sets it from a fixed list. Anything but `completed` exits 0 before any gh call. | Whether to check at all. |

No `${{ }}` sits in the `run:` block; the check asserts it.

Which issues it acts on. The closed mode edits an issue only when all of
these hold: the close reason is `completed`, the issue is still closed when
the job reads it, it is not a pull request, it carries a `state:*` label and
not `state:promoted`, and a criterion in its body has no verdict. The script
keys on a `state:*` label, not an `id:` label as the brief put it; both are
set only by someone with triage access or more. The repository has no
`.github/ISSUE_TEMPLATE`, so no template can put a label on an issue as it
is opened. An author without that access therefore cannot make their own
issue a card.

- A non-card issue closed by its author: four reads at most (state,
  `has("pull_request")`, body and labels, each into a variable or a file),
  then `issue N is not a card: not
  checked` and exit 0. No comment, no reopen, no label edit, no failure. It
  is not reopened, not commented on, and does not fail noisily, so the
  condition can be dropped as it is, with no card-label condition in its
  place.
- A card closed by its author (an outside issue the owner later labelled as
  a card): checked like any other card, which is the point of this card. If
  a criterion has no verdict, it is reopened as `state:review` and the run
  fails.
- The reopen is made with the job's `GITHUB_TOKEN`, so it starts no further
  workflow run.

## Concurrency

The workflow shares the group `Card close labels-<number>` with
`card-close-labels.yml`, with `cancel-in-progress: false`, so the two runs
for one close never interleave. That policy is kept and now asserted:
`tests/check-card-acceptance.sh` parses the workflow with macOS's `ruby` and
its `yaml` (as `tests/check-workflow-pins.sh` does) and refuses a job or
step `if` that names `github.actor`, a group other than card-close-labels's
name, `-` and the issue number, `cancel-in-progress` other than `false`, and
a job-level `concurrency`. Three workflow mutants must each fail: the actor
condition re-added, `cancel-in-progress: true`, and the group renamed.

## Pending: the close, reopen, close experiment

The review's concern is GitHub's rule that only one run waits in a
concurrency group, a newer pending run replacing the older one; whether a
close, reopen and close within a minute loses a check is not proven. The
experiment (one close, reopen and close of a scratch issue) is not run
here. It needs this workflow on `main`, since `issues` events run the
default branch's copy, and it is an outward action on the public
repository. It is left to a follow-up card. Until then the shared group is
kept. If the experiment loses a run, the plan in the card stands: a group of
its own for this workflow.

## Not decided here

Whether "Acceptance verdicts" becomes a required check in the repository's
ruleset belongs to the INFORM card for that question, not to this one.
