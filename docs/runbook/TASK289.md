# TASK289: one output-path refusal, in scripts/lib (AR-10)

The report tools refuse an output inside a git work tree: their output holds
frames of the player's game data and stays out of every repository. There were
two copies of that refusal. `scripts/metalfx-report/mfx.py` had
`check_out_path`, which refuses a relative path, `..`, a symbolic link at any
component and a place inside a work tree (a `.git` at it or above, or git
saying so). `scripts/upscale-report/report.py` had a weaker `git_tree` and
`check_out`: it resolved the path with `realpath`, so it followed a link, and
it accepted a relative path. `scripts/pins/rtvar.py` reached mfx's helpers by
putting `scripts/metalfx-report` on `sys.path`.

## The change

- `scripts/lib/outpath.py` (new) holds `Refuse`, `git_env`, `_git_says_inside`,
  `check_out_path`, `sh_group` and the lock state `sh_group`'s grace reads
  (`LOCK_HELD`, `lock_stop_wait`), moved unchanged from `mfx.py`.
  `sh_group` calls only `bounded.run`, the public bounded-run primitive, so it
  moved. It also reads `LOCK_HELD` through `lock_stop_wait`, so both moved
  with it. `mfx.py`'s `lock_self` now sets `outpath.LOCK_HELD`.
  `scripts/lib/bounded.py` is frozen (record 0016) and was not touched.
- `mfx.py` imports these names from `outpath`, so `mfx.Refuse`,
  `mfx.check_out_path` and `mfx.sh_group` are the same objects as before.
- `report.py` deletes `git_tree` and its own check. `check_out` calls
  `outpath.check_out_path` and turns `Refuse` into the tool's error line. The
  later check of the engine copy calls it too.
- `rtvar.py` puts `scripts/lib` on its path in place of
  `scripts/metalfx-report`, and calls `outpath.*`. Its selftest tree copies
  `outpath.py` beside `bounded.py`.
- `tests/check-metalfx-report.sh`: the tree it builds copies `outpath.py`.
  The output-path and stop-wait mutants (`git-*`, `link-allowed-*`,
  `unwritable-allowed`, `relative-allowed`, `stop-wait-outlives-lock`) now
  mutate the tree's copy of `outpath.py`, the new mutant kind `out`.
  `tests/metalfx-report-helper.py` sets `m.outpath.LOCK_HELD`.
- `tests/check-bounded-run.sh`: the `py-from-import` mutant follows
  `sh_group` into `outpath.py`.
- `tests/ci-map.txt`: `mutants` lines for `scripts/lib/outpath.py` (for
  `check-metalfx-report` and `check-bounded-run`), and `fast
  check-script-imports.sh`. `tests/ci-checks.txt` lists the new check.

`git grep -n 'def check_out_path'` shows one Python definition,
`scripts/lib/outpath.py`. The shell function of the same name that
`scripts/pins.sh` had then was not its check for the store (that is
`check_store_path`): it was a weaker copy of this refusal, guarding
`pins.sh footprint --out` and `where --out`. It resolved symbolic links
instead of refusing them, accepted a relative path, walked no `.git`
ancestor and read a git failure as "outside". It was not part of this card.
FIX308 deleted it: those two options now call `bench_outside_repo`
(`scripts/bench/core/common.sh`), the shell form of this refusal, and
`tests/check-outpath-refusal.sh` allows a work-tree probe or a `.git` walk
only in those two refusals and the places its named allow list gives.
Around that call `pins.sh` keeps two checks of its own that are neither a
probe nor a walk: a control character anywhere in `--out` is refused
before any resolution (`$(dirname ...)` strips a trailing newline, so a
component ending in one would be judged as another path), and a path
under the script's own tree, links resolved, is refused by text, since a
tree with no `.git` (a `git archive` extract) is no work tree and
`bench_outside_repo` accepts it. The check runs its cases on a scratch copy
of the tree with no `.git`, and passes when run from an extract.

## The lint

`tests/check-script-imports.sh` reads every `sys.path.insert(` and
`sys.path.append(` line in `scripts/` and `tests/`:

- **other**: the line names a `scripts/` directory other than `scripts/lib`.
  It is refused in every file.
- **unnamed**: the line names no directory the check can read, such as an
  argument or `HERE`. It is refused unless its file is on the commented allow
  list. The allow list holds the two report checks, which import the copy
  under test from the directory they pass, `scripts/pins.sh` and
  `scripts/pins/rtvar.py`, which import `evidence.py` from their own
  `scripts/pins`.

A call split over several lines is read by its first line only.

Its self-cases run on a scratch tree. A `sys.path.insert` of
`scripts/metalfx-report` is refused, both in a plain file and in an
allow-listed one. An argument path outside the allow list is refused.
`scripts/lib` is accepted. The revert proof runs a copy of the check with the
`other` rule taken out, which accepts the allow-listed case. On the
pre-TASK289 `rtvar.py` the check prints
`scripts/pins/rtvar.py:30: other: ...` and exits 1.

## Proof

Red, `tests/check-upscale-report.sh` with the new cases before the move:

    check-upscale-report: check-out accepted a path through a symbolic link: <tmp>/link-out/out
    check-upscale-report: run accepted a path through a symbolic link: <tmp>/link-out/out
    check-upscale-report: something was made through a symbolic link
    check-upscale-report: check-out accepted the relative path rel-out in <tmp>
    check-upscale-report: run accepted the relative path rel-out in <tmp>

A link into a work tree (`link-in`) and a relative path inside one were
already refused by the old copy, through `realpath` and `abspath`. The link
out of every tree and the relative path outside one were not.

Green after the move:

    check-upscale-report: OK (a fake run of 3 backends, the refusals, links and names refused, vt without its model, no network or git code)

The lint's self-case and revert proof:

    check-script-imports: self-case refused: scripts/pins/rtvar.py:2: other: puts a scripts/ directory other than scripts/lib on the path (move the shared code to scripts/lib)
    check-script-imports: revert proof: without the rule, accepted: scripts/pins/rtvar.py

The other runs, on the final head:

    check-metalfx-report: ok (real code; 134 mutants made and not run: CHECK_METALFX_REPORT_MUTANTS=0, no file they edit changed)   (BENCH_LOCK=0, the plain run, after rework 1)
    check-metalfx-report: ok (4 mutants killed)         (BENCH_LOCK=0 MFX_MUTANTS="rewrite-refused stop-wait-unfloored stop-wait-leading-zero stop-wait-cap9", after rework 1)
    check-bounded-run: mutant py-from-import: refused (scripts/lib/outpath.py:26: a KILL outside the bounded-run primitive)   (that mutant alone, in a scratch copy of the check that returns from every other guard mutant)
    check-ci-map: ok (65 checks in the map, 52 mutants refused)   (tests/check-ci-map.sh with /bin/bash, after rework 1)
    rt-variations selftest: 0 failed                     (tests/check-rt-variations.sh)
    pins selftest: ok                                    (BENCH_LOCK=0 scripts/pins.sh selftest)
    check-bounded-run: ok (guard, probe, the supervisor cases, pyprobe; 93 mutants made and not run: CHECK_BOUNDED_RUN_MUTANTS=0, no file they edit changed)
    check-ci-parity: ok (65 checks in CI, 2 local only, 9 allowed skips; 49 mutants refused)
    check-ci-map: ok (65 checks in the map, 52 mutants refused)
    check-doc-links: ok
    check-runbook-index: ok

The full mutant runs of `check-metalfx-report` and `check-bounded-run` were
not run here (see Rework round 1 for the runs made since). The gate and CI run them, since `scripts/lib/outpath.py` is on
their `mutants` lines.

## Limits

- The refusal line `report.py` prints for `..` changed, from "refusing an
  output path with '..'" to `check_out_path`'s "must not contain '..'". The
  check's grep follows it.
- `report.py` now also refuses an output whose deepest existing directory
  cannot be written, as `mfx.py` does.

## Rework round 2

The round-1 panel passed all but one Important in `tests/check-script-imports.sh`.

- **I1.** In an allow-listed file the lint missed a reach into
  `scripts/metalfx-report` written with single quotes, or held in a variable
  that is put on the path later. The parts now match in either quote and with
  any spacing, and in an allow-listed `.py` file the `other` rule holds on any
  line that ends a path at another `scripts/` directory, not only on the
  `sys.path` line. A line that copies or makes files (`shutil.`,
  `os.makedirs(`) and a name with a dot (a file such as `pins.sh`) are not
  such a path. Self-cases: `squote`, `variable`, `variable2`.
- **N1 (security).** A line counted as `scripts/lib` whenever it held
  `"lib")`. It must now name `"scripts", "lib"` or a literal `scripts/lib`.
  `scripts/upscale-report/report.py` spelled its path with a bare `"lib"`, so
  it now names `"scripts", "lib"`. Self-case: `libvar2`.
- **N2 (security).** The scan failed open when its `cd` or `grep` failed. It
  now fails closed and needs at least one scanned file. Self-cases: `empty`,
  `emptydirs`, `missing`.
- **N1 (spec).** The blank line before `def lock_self` in `mfx.py` is back.

Each rule has a revert proof: a copy of the check with that rule removed
accepts the case, the head refuses it.

## Rework round 1

The correctness review found the check red on the head. The earlier line
"ok (9 mutants killed)" came from a run limited to the nine retargeted
mutants, so it never saw four others: `rewrite-refused`,
`stop-wait-unfloored`, `stop-wait-leading-zero` and `stop-wait-cap9`. Their
text now lives only in `scripts/lib/outpath.py`, but their kind was still
`py`, and `mutate` refuses text it cannot find exactly once even when the
mutants are skipped. Their kind is now `out`.

Every `mutant` and `pymutant` line of `tests/check-metalfx-report.sh` and
`tests/check-bounded-run.sh` was then counted against its target file: 137
and 39 texts, each found exactly once (two apparent zeros were the counting
script's own shell-quoting artifacts, and a grep found each once).
