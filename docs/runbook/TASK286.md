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
| Title | No. Not named in the workflow; the closed mode never reads it. (The title mode FIX351 added reads a pull request's title, in `card-acceptance-pr.yml` only.) | None. |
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

Not run here. `issues` events run the default branch's copy of a workflow,
so the experiment means nothing until this workflow is on `main`, and it is
an outward action on the public repository. It is left to TASK347 (#1356).
Until it is run the shared group is kept.

The question. One close of a card queues two runs in the group
`Card close labels-<number>`: this workflow's and `card-close-labels.yml`'s.
GitHub lets one run of a group run and one wait; a newer waiting run
cancels the older one. A close, reopen and close queues four runs, so up to
two are cancelled, and the order of the two runs one event queues is not
fixed. A cancelled run for the first close does no harm, because the
second close is checked. What matters is whether this workflow's run for
the last close can be the one cancelled, leaving that close unchecked.

The experiment, run by the owner once this branch is merged:

1. Open a scratch issue labelled `state:backlog` (so both workflows treat it
   as a card) whose body has a `## Acceptance criteria` section with one
   unticked item.
2. As the owner, run `gh issue close N --reason completed`,
   `gh issue reopen N` and `gh issue close N --reason completed` back to
   back, all within a minute.
3. Wait for the runs to finish, then read both workflows' runs for the
   three events (`gh run list -w "Card acceptance" -e issues` and the same
   for `Card close labels`, with `--json databaseId,conclusion,createdAt`),
   and the issue's final state, labels and comments.
4. Repeat steps 2 and 3 five times on the same issue, open again and
   relabelled from `state:review` to `state:backlog` between trials, since
   one trial may not show the ordering that loses the run.

Reading the result:

- In every trial the issue ends open, labelled `state:review`, with the
  reopen comment, and this workflow's run queued by the last close
  concludes `success` or `failure` (not `cancelled`): no close is left
  unchecked. The shared group is kept, and this section records the
  trials' run ids and conclusions as the reason.
- In any trial this workflow's run for the last close is `cancelled` or
  absent, or the issue ends closed with the unticked item: a run is lost,
  and the plan changes. This workflow gets a group of its own,
  `${{ github.workflow }}-${{ github.event.issue.number }}` with
  `cancel-in-progress: false`; `card-close-labels.yml` keeps its own group
  and waits on nothing of this workflow's (its edits are already limited to
  an issue that is still closed); and `tests/check-card-acceptance.sh`
  asserts the new group, its group-renamed mutant changed to match.

## Not decided here

Whether "Acceptance verdicts" becomes a required check in the repository's
ruleset belongs to the INFORM card for that question, not to this one.

## Merge of main

`origin/main` at `ef026dc21` was merged into this branch (not rebased).
Since the branch was cut, main changed `scripts/card-acceptance.sh` and
`tests/check-card-acceptance.sh` once, in FIX351 (`d2c60ebb4`: a title mode
and the `pr` mode's title check, and the pull-request workflow's text
asserted). The only conflict was the check's header comment, resolved by
keeping both descriptions and dropping the owner-only wording for this
workflow. The closed mode, which this workflow runs, is unchanged, so the
trace above holds; its title row now names FIX351's title mode. The two
workflows of this card were not changed on main.
