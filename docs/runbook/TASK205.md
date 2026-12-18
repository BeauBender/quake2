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
  each position to its ladder (a priority with no ladder stays at 0), and `Search` times that candidate first.
  It then runs from the top of every ladder exactly as with no entry, and the result is the best trial. The
  entry's trial counts toward neither `optimize_rounds` nor `optimize_seconds` (round 3), so the search after it
  makes every trial it makes with none, and the result is never worse at any cap. An entry adds one trial and
  never saves one: saving rounds, the card's Goal, needs a search seeded from the entry and designed against
  measured rows, which is left to a follow-up card. With
  `have_start` 0, or an entry at the top of every ladder, the candidates, the report and the result are what
  they were. The same inputs still give the same result.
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

Each against a test-only table. In `tests/unit/test_optsearch.c`:

- `optsearch_start_from_table_entry`: the first trial is the entry, held to the ladder.
- `optsearch_no_entry_starts_as_today`: an unknown class, no class, an empty table and the shipped table give
  today's candidates.
- `optsearch_start_deterministic`.
- `optsearch_start_when_everything_meets` and `optsearch_start_bought_back_above_settled` (round 2): the result
  with the entry equals the one with none.
- `optsearch_start_no_worse_under_a_cap` (round 3): a cost grid at rounds 1, 2 and 10 and at a 40 s time cap.
- `optsearch_start_greys_nothing`.
- `optsearch_run_start_takes_entry`: `OptSearch_SetStart` takes the class's entry.

In `tests/unit/test_optimize.c`:

- `optimize_run_start_takes_the_class_entry` (round 2): a run started by `optimize run` times the entry first.
- `optimize_time_cap_leaves_the_entry_out` (round 3): the time cap leaves the entry trial's play out.

The first four failed first (a stub returned no entry: two tests failed, `got 0, want 2`), then passed; the
rounds below give the red output of the others.

Follow-up (review round 2): the plan paragraph now names reading (a) of section 9 (per-class shipped defaults come with #539 and #249). `OptSearch_StartTable` counts the rows above the NULL one (round 2, N2), so a row needs no count edited.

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

## Round 2

The correctness review of 0983a3a found two Important defects.

- **I1, an entry could end worse than no entry.** `Search` started at the entry and kept TASK203's steps, which
  assume trial 1 is the top of every ladder. An entry that met the target ended the run at once ("nothing is
  given up", while the report listed rt and resolution steps given up), and one that missed bought back only the
  priorities ranked below the one that settled. Two tests from the reviewer's probes, on `test_table`'s apple7
  entry (rt 2, resolution 1), failed first:

  ```
  FAIL optsearch_start_bought_back_above_settled (tests/unit/test_optsearch.c:589): rb.pos[OPT_RT] == 0: got 2, want 0
  FAIL optsearch_start_bought_back_above_settled (tests/unit/test_optsearch.c:590): rb.pos[OPT_RESOLUTION] == 0: got 1, want 0
  FAIL optsearch_start_when_everything_meets (tests/unit/test_optsearch.c:589): rb.pos[OPT_RT] == 0: got 2, want 0
  FAIL optsearch_start_when_everything_meets (tests/unit/test_optsearch.c:594): rb.pos[p] == 0: got 2, want 0
  yq2test: 5 tests, 2 failed
  ```

  The fix: `Search` times the entry first, then runs from the top of every ladder as it does with no entry
  (a trial equal to the entry is looked up, not timed again). The result is the best trial, so it holds at least
  as much of each priority, highest-ranked first, as the run with no entry, and the "gave up" lines are read off
  that result. The line that says nothing is given up names the trial that met (`trial %d`), which is trial 1
  with no entry, so that run's report is byte for byte as before. Under a round or time cap this fix still
  ended worse; round 3 settles that.
- **I2, the wiring test passed without the wiring.** `optsearch_run_start_takes_entry` called
  `OptSearch_SetStart` itself. `OptSearch_SetStartTable` now lets a test replace the table that
  `OptSearch_StartTable` returns (NULL puts back the shipped one), and `test_optimize.c`'s
  `optimize_run_start_takes_the_class_entry` starts a run through the `optimize run` command with
  `r_rt_available 1` and `r_metalfx_modes 15` and reads the first trial's B side. With `optimize.c`'s run-start
  call reverted in a scratch copy it fails:

  ```
  FAIL optimize_run_start_takes_the_class_entry (tests/unit/test_optimize.c:1349): check failed: strstr(with, "r_rt_water_hits=0;") != NULL
  FAIL optimize_run_start_takes_the_class_entry (tests/unit/test_optimize.c:1350): check failed: strstr(with, "r_rt_ao_rays=1;") != NULL
  FAIL optimize_run_start_takes_the_class_entry (tests/unit/test_optimize.c:1351): check failed: strstr(with, "r_metalfx_scale=0.75;") != NULL
  yq2test: 1 tests, 1 failed
  ```
- **N2**: `OptSearch_StartTable` counts the rows above the NULL one instead of returning 0. The shipped table
  stays empty.

## Round 3

The correctness review of 35415b1 found one Important defect, I1: the entry's trial counted against
`optimize_rounds` and `optimize_seconds`. Under the default 10 rounds an entry could end with less of a
higher-ranked priority than no entry (559 of the reviewer's 3125 cost cases), and with no cap it always cost one
trial more and saved none.

- **The decision** (the reviewer's option 1): the entry's trial is still timed and reported, but it counts toward
  nothing that ends the search. `Measure` leaves trial 1 out of the round count and of the seconds when
  `OptSearch_HasEntry` says it is the entry's, and the trial arrays hold one more (`OPT_MAXTRIALS`). A run
  (`optimize.c`) moves its time-cap reference later by the entry trial's play, from the last frame of your
  settings to the last frame of the entry, so the clock leaves it out too. The menu's "at most N trials" counts
  the entry's. With no entry nothing changes: the same trials, report and round count.
- **What it buys:** nothing but the order of the trials. The result is never worse at any cap; an entry adds one
  trial and never saves one. Saving rounds needs a seeded search designed against measured rows, a follow-up card.
- **Red first**: `optsearch_start_no_worse_under_a_cap`, the reviewer's probe on a smaller grid (weights 0, 5 and
  14 ms, 243 cases at each of rounds 1, 2 and 10 and at a 40 s time cap), at 35415b1:

  ```
  FAIL optsearch_start_no_worse_under_a_cap (tests/unit/test_optsearch.c:686): worse == 0: got 75, want 0
  yq2test: 1 tests, 1 failed
  ```

  (6, 9, 39 and 21 cases by cap.) `optimize_time_cap_leaves_the_entry_out` fails with either half of the time fix
  reverted alone (`after_top == 1: got 0, want 1`); the grid test fails with the seconds half reverted
  (`got 21, want 0`).
