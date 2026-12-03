# Plan and rule sentences brought in line with decision 0004 (TASK74)

Documentation only. Decision 0004 says no change waits for a person: the loop
decides an owner-gated card, records the decision, its reasons and how to
reverse it on the card, and proceeds; the owner may reverse it afterwards.
This card corrects the sentences its "Supersedes" section names.

## What was checked

- `.claude/memory/` is not tracked any more (agent memory lives outside the
  tree), so the memory notes the record names have nothing to correct here.
- `docs/plans/trust-boundary.md` names `scripts/check-vendored.sh`. That file
  exists (`tests/check-vendored.sh` runs it), so the pointer was right and is
  unchanged.
- Decision 0017 is not on main; nothing here depends on it.
- Searched the tracked tree, leaving out `third_party/`, `docs/runbook/`,
  `CHANGELOG` and record 0004 itself, for: owner merges, wait for the owner,
  owner must, owner approves, owner sign-off, human reviewer, waits on the
  owner, owner checkpoint, owner-gated, gate:manual:BeauBender, owner closes,
  until the owner, owner accepts, owner decides.

## Hits, by class

(a) contradicts 0004, fixed in place (13 sentences in 9 files):

- `docs/plans/metal-port-agent-prompt.md:26` RTA waits for the owner.
- `docs/plans/metal-port-agent-prompt.md:28` blocked "on the owner".
- `docs/plans/metal-port-cards.md:167` the RTA row: owner-gated, "the owner
  closes the card" (two edits).
- `docs/plans/metal-renderer.md:10`, `:14`, `:15` owner-gated decision records.
- `docs/plans/trust-boundary.md:10` owner-gated records and `:199` removals
  that wait for the owner to close the cards.
- `docs/plans/metal-raytracing-design.md:1881` the owner checkpoint.
- `docs/plans/settings-optimizer.md:641` TASK205 waits for the owner's answer.
- `docs/decisions/0001-remove-optional-dependencies.md:24` cards gated on
  owner decisions: a dated note added, the text not rewritten.
- `.claude/rules/savegame.md:15` and `.claude/skills/savegame-tables/SKILL.md:39`
  "the owner's decision" / "let the owner decide": now "a card that asks for
  it", which is the standing rule 0004 keeps.

(b) standing rules 0004 keeps, kept (said unchanged where a reader might
doubt it): no install or dependency without the owner's approval
(`docs/plans/trust-boundary.md:73`, `docs/plans/high-resolution.md:419`,
`docs/plans/hdr-output.md:475` and its section 8, `tests/check-removed-deps.sh:68`);
savegame, protocol and module API changes need a card (`.claude/rules/savegame.md`);
game data never uploaded (`docs/plans/metal-port-agent-prompt.md:9`);
hardware-blocked stays blocked (`docs/plans/metal-port-agent-prompt.md`
limits); owner-only repository settings, a fact and not a wait
(`docs/plans/trust-boundary.md:206` to `:222`).

(c) historical or in a decision's own context, kept: INFORM7 to INFORM9
closed on 2026-11-12 (`docs/plans/metal-port-cards.md:62`, `:73`, `:89`,
`:196`), the owner's hold on INFORM12 of 2026-11-14 and the 2026-11-22
approval (`docs/plans/metal-raytracing-design.md`, `docs/plans/metal-renderer.md:15`),
`docs/decisions/0005`, `0006`, `0010`, `0011`, `0013`, `0014`, `0016` (each
records its own owner approval or label), the "what the owner decides"
sections of `docs/plans/presentation-modes.md` and `hdr-output.md` (calls the
plan makes with the owner able to reverse), the "awaiting review" rule in
`docs/plans/presentation-modes.md`, `src/client/menu/header/vidrules.h` and
`tests/unit/test_vidrules.c` (a product rule, source not touched), the scenario
`.cfg` comments ("once the owner accepts the look"), and comments in
`scripts/pins.sh` and the workflows about the owner opening files.

## Not touched

`.claude/settings.json`, `.claude/hooks/`, `.claude/dev-loop.json`, CI
workflows, source under `src/`, `third_party/`.

## Rework round 1

The spec review of the first commit found three more places, all in the class
the first search missed, because "owner's acceptance", "owner acceptance",
"owner accepts" and "owner's answer" were not among its search terms. Those
four terms are now searched too (same tree, same exclusions).

Fixed in place (class (a)):

- `docs/plans/metal-raytracing-design.md`, the RT3 row ("recorded after owner
  acceptance") and the RT12 row ("the owner's acceptance of the RT look"): both
  now depend on the loop's recorded decision on the RT look (RTA, decision 0004).
- `docs/plans/settings-optimizer.md`: the TASK205 row of section 10 ("waits on
  section 9; if the answer is yes") and its acceptance cell, and section 9's
  "a matter for the owner's answer", now agree with the sentence below the
  table: TASK205 takes the plan's default (no device-class table), records it and
  its reversal on the card, and proceeds; the owner may reverse it.
- `docs/plans/presentation-modes.md`: PM11 in the status paragraph, the two
  "once ... the owner accepts it" cells of the hardware table, the scenario
  pinning sentence ("the commit where the owner accepts the look") and P9's
  "Reverse" line now say the loop records its decision on the look and the owner
  may reverse it.

Kept, as product behaviour and not a process gate: rule P9 itself (a mode not
yet accepted is greyed "awaiting review", the cvar still working from the
console), its UI label, `vidrules.h` and `tests/unit/test_vidrules.c`. Only
P9's "Reverse" sentence changed.

Kept under (c), historical comments on pin records: "provisional until the owner
accepts the look (PM11)" in `doc/100_renderpins.md:106`,
`scripts/pins/scenarios/README.md:51` and the `rtprimary-*.cfg` comments, and
"once the owner accepts the look" in `rt-ao.cfg`, `rt-shadows.cfg`, `rt-sun.cfg`
and `rt-water.cfg` (scenario files are not touched here).

The widened search now finds only (b) and (c) hits.
