# The optimizer's starting candidates by device class (TASK205)

Card: TASK205 (#697). Plan: [the settings optimizer](../plans/settings-optimizer.md), sections 9 and 10, stage 3.
Decision: [0014, no feature is gated on performance](../decisions/0014-no-performance-gating.md).

## What it is

The mechanism only. The two measurement cards the rows would come from, #539 and #249, are open, so no
measured cost exists and the shipped table has no row.

- **The table** (`src/client/menu/optsearch.c`, `opt_start_table`; type `optstart_t` in `header/optsearch.h`): a
  device class name and the position on each priority's ladder that the first candidate takes.
  `OptSearch_StartTable` returns it, `OptSearch_StartFor(class, table, n)` finds the entry (NULL for no class,
  no table or no entry). It is read only when a run starts.
- **The search**: the caller copies an entry to `optinput_t.start` and sets `have_start`. `OptSearch_Init` holds
  each position to its ladder (a priority with no ladder stays at 0), and `Search` begins its first trial there
  instead of at the top. The give-up and buy-back steps are unchanged, so with `have_start` 0 the candidates,
  the report and the result are what they were. The same inputs still give the same result.
- **No default changes**: `r_metalfx_scale 0` already picks 1080 or 720 lines by GPU family
  (`rm_fx_default_rows`) and is documented per class in `doc/040_cvarlist.md`; it is not a table row, and no
  shipped default differs from before.
- **Nothing greyed or hidden by device class**: the table changes no ladder and no "why" line. A capability
  (`r_rt_available`, `r_metalfx_modes`, extended range) stays the only reason an item is unavailable.
  `optsearch_start_greys_nothing` checks it.
- **Wired**: when a run starts, `Opt_Inputs` (`optimize.c`) calls `OptSearch_SetStart` with the shipped table.
  The device class is the capabilities the renderer already publishes and the run already reads,
  `rt<r_rt_available>-fx<r_metalfx_modes>` (`rt1-fx15`, say); its entry sets `start` and `have_start`, and with
  none `have_start` is 0 and the run starts as before.

## Adding a row

Put `{ "rt1-fx15", { [OPT_RT] = p, ... } }` (the class as `OptSearch_SetStart` spells it) in `opt_start_table`, give its measured source in the commit and
here, and add a test that reads the row through `OptSearch_StartFor`.

## Tests

`tests/unit/test_optsearch.c`, each against a test-only table: `optsearch_start_from_table_entry` (the search
starts from the entry, held to the ladder), `optsearch_no_entry_starts_as_today` (unknown class, no class,
empty table and the shipped table give today's candidates), `optsearch_start_deterministic`,
`optsearch_start_greys_nothing`. Red first (a stub returned no entry: two tests failed, `got 0, want 2`),
then green.

Follow-up (review round 2): the plan paragraph now names reading (a) of section 9 (per-class shipped defaults come with #539 and #249), and `opt_start_table` carries a comment that the first real row replaces the placeholder and `OptSearch_StartTable` must then report the real count.

## Round after main

- The run-start path is wired: `optsearch_run_start_takes_entry` failed first against a stub of
  `OptSearch_SetStart` that set no start (`in.have_start == 1: got 0, want 1`), then passed. It checks that a run
  takes its class's entry, and that no entry, no table and the shipped table give today's candidates.
- The device class is the published capability pair, not the GPU family: the family (`rmb_caps_t.families`) stays
  inside `ref_metal`, and no cvar carries it to the client. A family key would need the renderer to publish one, a
  new value outside this card's scope.
- `doc/040_cvarlist.md` now says that shipped defaults may differ by device class, that the optimizer's starting
  point comes from the table, empty until #539 and #249 have measured, and that nothing is greyed or hidden by class.
- The table stays empty. Its rows wait on #539 (RT-primary on an apple7 Mac and an iPhone) and #249 (ray-query and
  MetalFX costs on apple7), which need hardware this host does not have.
