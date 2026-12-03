# 0017. An owner-gated call's stated default applies after 72 hours, with a weekly digest of gated cards

Status: approved by the owner 2026-11-25. Until tooling exists, the
orchestrator applies this rule by hand.

Extends [0004](0004-no-human-tier.md), which already says that nothing waits
for a person. This record sets the time after which a waiting owner-gated
call is taken, and makes the board show which cards are waiting.

## Context

The reflection of 2026-11-25 found three things:

- the median INFORM card took 25.6 days to close;
- 25 cards were parked `gate:manual:port-first`, 12 to 38 days old;
- #553 was labelled `state:in-progress` while it waited on the owner.

An INFORM card is information for the owner, and record 0004 says nothing
waits for it. In practice the parked cards still stopped their own work, and
nothing showed the owner which of them were waiting on the owner.

## Decision

1. **Auto-apply.** An INFORM card, or any other owner-gated card, whose
   decision is reversible and which states a default, has that default
   applied 72 hours after the card is posted, unless the owner objects in
   that time. The orchestrator applies it. The loop comments on the card
   when it applies the default, saying which default it took, its reasons
   and how to reverse it.
2. **Exclusions.** These never auto-apply and always wait for the owner:
   - one-way doors, meaning a change that cannot be reversed by a later
     change (a published release, a deleted asset, a removed record);
   - spending, and any new package or dependency (see the standing rules
     in 0004);
   - anything that decision 0007 forbids publishing (game data, demos,
     cinematics, renderer traces, pin-store files), or the security rules
     reserve for the owner;
   - any acceptance-criterion verdict that record 0015 requires the owner
     to agree, the `dropped: <reason>` verdict among them.
3. **Weekly digest.** Once a week, one comment on a pinned tracking card
   lists every `gate:manual:*` card and every card labelled `blocked:owner`,
   each with its age in days. The digest is one comment per week, not one
   per card.
4. **Blocked cards.** A card that waits on the owner carries the
   `blocked:owner` label and leaves `state:in-progress`. Its state says it
   is waiting, not working, so the board shows the truth.

## Costs

- A default applied in the owner's absence is taken on the card's stated
  reasoning, not on the owner's review. The 72 hours and the comment are the only
  objection window; a default that is wrong is corrected by the owner's
  later change.
- The digest and the label are a convention until tooling exists. A card
  that is not labelled `blocked:owner` will not show in the digest.

## Reversing it

Write a record that supersedes this one, and remove the digest comment and
the label from the tracking card. Record 0004 stands either way.
