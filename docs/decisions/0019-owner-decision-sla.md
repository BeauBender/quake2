# 0019. An owner-gated call's stated default applies after 72 hours, with a weekly digest of gated cards

Status: approved by the owner, 2026-11-25.
Card: TASK214. Until tooling exists, the orchestrator applies this rule by hand.

## Context

The reflection of 2026-11-25 found three things:

- the median INFORM card took 25.6 days to close;
- 25 cards were parked `gate:manual:port-first`, 12 to 38 days old;
- #553 was labelled `state:in-progress` while it waited on the owner.

[Record 0004](0004-no-human-tier.md) already says that nothing waits for a
decision card. This record covers cards that wait on the owner all the same:
it sets when a stated default is applied, and makes the board show which cards
are waiting. It does not delay a reversible decision that 0004 lets the loop
take at once. Its exclusions limit 0004 too, and win over it: an excluded
decision is not the loop's to take, and waits for the owner.

## Decision

1. **Auto-apply.** An INFORM card, or any other owner-gated card, whose
   decision is reversible and which states a default, has that default applied
   72 hours after the default stands on the card, unless the owner objects. For
   a card posted with its default that is 72 hours after posting; a default added
   later starts its own 72 hours. The loop comments on the card when it applies
   the default.
2. **Exclusions.** These never auto-apply:
   - a one-way door, a decision that is not reversible. A decision to publish
     something that no record or working rule allows yet is one, since a
     published asset cannot be recalled
     ([record 0007](0007-pr-evidence-frames.md)); what they already allow stays
     allowed;
   - spending;
   - anything that the security rules reserve for the owner.

   A default also overrides no other rule. What 0007 says may never be published
   is not published at all. A default never changes or sets aside a working rule
   of [`CLAUDE.md`](../../CLAUDE.md). The standing rules of 0004 remain (for one,
   no package is installed and no dependency is added without the owner's
   approval), and a default never drops an acceptance criterion:
   [record 0015](0015-acceptance-verdicts.md) needs the owner's agreement for
   `dropped: <reason>`.
3. **Weekly digest.** Each week, a digest of every `gate:manual:*` card and
   every card blocked on the owner, each with its age, is posted as one comment
   on a pinned tracking card.
4. **Blocked cards.** A card that waits on the owner carries the
   `blocked:owner` label and leaves `state:in-progress`.

## Costs

- A default applied this way rests on the card's own reasoning, not on the
  owner's review. An owner who did not object in time changes it afterwards.
- No tool does any of this yet. A default is applied, the digest written and
  the label set only when the orchestrator does it, and a card that waits on the
  owner without the label can be missed in the digest.
- When this record was written, the repository had no pinned issue, so the
  tracking card of decision 3 was still to be pinned.

## How to reverse it

Write a record that supersedes this one, and stop applying defaults after 72
hours and posting the digest. Record 0004 stands either way.
