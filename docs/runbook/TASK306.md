# TASK306: check-metalfx-report runs each mutant against its covered case only

`tests/check-metalfx-report.sh` makes 132 mutants of the MetalFX report
generator (`mfx.py`, `ssim.c`, `scripts/lib/bounded.py`,
`scripts/lib/outpath.py`). Each one must make its covered case fail. Before
this card, each mutant ran its covered case's whole group of `assertions()`:
for example `lock`, with its five ways out under the host lock, or `run`, with
every end-to-end run. Up to 8 mutants ran at once, inside one slot of the
gate's pool. The gate-time analysis of 2026-12-05 found that this check set a
full gate's critical path. Its mutants also ran on any change under
`scripts/pins/`, including the many scenario files they never read.

## The change

- **One block per case.** In `assertions()`, each block of cases (one command
  and the checks of its output, or one fixture and the cases that read it)
  is wrapped in `if on <case>...; then ... fi`. On the real code every block
  runs. A mutant passes its covered case as the fifth argument (`ONLY`).
  `on` matches that case against each name as a case pattern, so only the
  blocks that name it run, with their setup. A covered case that no block
  names runs nothing, does not fail, and is reported as `survived`, so the
  check fails closed.
- **2 at a time.** The mutant loop starts a new mutant only while fewer than
  2 run (it was 8).
- **The two copies of the check** (`decoy-kowhy-kept`, `chunk-load-blank-kept`)
  run only the blocks of the case each must fail: `MFX_ONLY=e2e-group` and
  `MFX_ONLY=chunk-load`. Before, each ran the whole `run` group.
  `MFX_ONLY=<case>` also works on the real code while iterating.
- **The trigger.** In `tests/ci-map.txt`, the mutants of
  `check-metalfx-report` no longer run on `scripts/pins/*`. They run on the
  `scripts/pins/` files they read: `framediff.c` (built), `text/*` (the
  cadence file of `plan-every`), and `scenarios/world.cfg` and
  `scenarios/models.cfg`. Each tree copies `scenarios/`, but the runs name
  only `world` and, for the chunks, `world,models`. `scripts/pins.sh`, which
  the stub runs for `scenario-args`, keeps its own line. The `harness` line
  `scripts/pins/*` is unchanged, so the plain cases still run on any pins
  change.

No sleep, retry or time bound was added (record 0016). No case asserts on a
wall time it did not already assert on (record 0014).
`scripts/lib/supervise*`, `scripts/bench/core/lock.sh` and
`scripts/gate-checks.sh` are untouched.

## State one case left for another

These cases depended on state that an earlier block of their group left
behind. Each dependency is now in the case's own setup:

1. `build-unknown` and `run-lock-scen` run `$w/loose/quake2`. The first
   end-to-end block (`build-stale` and the cases after it) made that binary.
   Now `mkeng "$w/loose"` runs at the start of the `run` group, outside any
   block.
2. `e2e-lock-off` ran in the `lk` tree (`$lk`), with the environment
   (`lenv`) that the `e2e-lock-wait` setup made. That setup is now a block of
   its own, for both `e2e-lock-wait` and `e2e-lock-off`.
3. `chunk-*` writes its reports into `$w/out`, which the `report` group made.
   The chunk block now makes it.
4. Kept as it was: the second `run` block adds 15 cvars to the tree's
   `world.cfg` for `e2e-args`. Every case after it (`e2e-noexec`,
   `e2e-relative`, `chunk-*`) has always run on that larger scenario. The
   lines stay at the start of the block, outside every `on` block, so each of
   those cases still runs on the same file.
5. Already explicit before this card: `io-*` makes `$w/ha` when the `report`
   group did not.

## Proof

PROOF-PLACEHOLDER

## Limits

- Wall times are information from one run each, on a shared host whose load
  is given. They are not a benchmark (record 0014).
- A change to a scenario other than `world.cfg` or `models.cfg` now runs the
  plain cases alone. A change that breaks the generator's plan in a way only
  a mutant shows is caught on main's push run or the nightly run.
- `scripts/test.sh` was not run here (the brief said not to). The parent's
  merge gate runs it.
