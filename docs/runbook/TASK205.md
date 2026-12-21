# The optimizer's starting candidates by device class (TASK205)

Card: TASK205 (#697). Plan: [the settings optimizer](../plans/settings-optimizer.md), sections 9 and 10, stage 3.
Decision: [0014, no feature is gated on performance](../decisions/0014-no-performance-gating.md).

## What it is

The data half only (round 3 scope cut, below). The two measurement cards the rows would come from, #539 and
#249, are open, so no measured cost exists and the shipped table has no row.

- **The table** (`src/client/menu/optsearch.c`, `opt_start_table`; type `optstart_t` in `header/optsearch.h`): a
  device class name and the position on each priority's ladder that the first candidate would take.
  `OptSearch_StartTable` returns it, `OptSearch_StartFor(class, table, n)` finds the entry (NULL for no class,
  no table or no entry), and `OptSearch_StartClass` builds the class name `rt<r_rt_available>-fx<r_metalfx_modes>`
  (`rt1-fx15`).
- **Read by nothing**: no part of the search or a run reads the table until #1361. No default changes, no run
  changes, and nothing is greyed or hidden by device class (a capability stays the only reason an item is
  unavailable).

## Adding a row

Put `{ "rt1-fx15", { [OPT_RT] = p, ... } }` (the class as `OptSearch_StartClass` spells it) in `opt_start_table`, give its measured source in the commit and
here, and add a test that reads the row through `OptSearch_StartFor`.

## Tests

In `tests/unit/test_optsearch.c`, against a test-only table: `optsearch_start_lookup_by_class`,
`optsearch_start_no_entry` (unknown class, empty table, no class, the shipped table with 0 rows),
`optsearch_start_deterministic`, `optsearch_start_class_key`, and `optsearch_no_entry_starts_as_today`
(a run is deterministic and starts at the top with the shipped table; it needs no test seam, so `OptSearch_SetStartTable` is gone).

## Round 3 scope cut

Three review rounds each found a new defect in seeding the search from an entry:

- Round 1 (I1): an entry could end a run worse than none.
- Round 2 (I1): under a round or time cap the entry run could still end worse, and the cap counts were off.
- Round 3: the probe played the entry, and an entry equal to the top contradicted its own report.

The seeded search (`OptSearch_SetStart`, `have_start` and `start` in `optinput_t`, the entry trial in `Search`
and `Measure`, `OPT_MAXTRIALS`, the `Opt_Inputs` call in `optimize.c`) and its tests are removed back to
main's bytes. They move to TASK348 (#1361), which waits for measured rows and carries these lessons. The
round-by-round history is in the branch's earlier commits.
