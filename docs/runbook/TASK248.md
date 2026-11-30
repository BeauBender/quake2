# TASK248: a docs-only change runs a docs gate

On 2026-11-29 a branch that changed three files under `docs/plans/` ran the whole merge gate: 61
checks, 6 at a time, about 23 minutes (1376 s). That included the iOS objects, the slow harness
self-tests, the `q2ded` and game builds and `make test`, none of which a Markdown file can change.
This card gives such a change a gate of the checks that read a doc, chosen the same way by the
local gate and by a pull request's CI.

## How the checks were chosen before

Traced from `main` before this card (`5baa35425`):

- **`scripts/test.sh`** globbed every `tests/check-*.sh` and ran them all through
  `scripts/gate-checks.sh`, then `make -B server game` and `make -B test`. Since
  [TASK227](TASK227.md) it first left out harness checks: it collected the changed paths (the
  tree's difference from `git merge-base HEAD refs/remotes/origin/main`, every path a commit since
  then touched, the staged, unstaged and untracked files, each `-z`) and ran
  `scripts/ci-select.sh tests/ci-map.txt harness <changed> <names>`. The checks of the harness
  group that the selector did not print were taken out of the glob by `GLOBIGNORE` and out of
  `gate_first`. Every check ran on `GATE_ALL=1`, on a missing selector or map, on no
  `origin/main` or merge base, on a git error, on a selector that failed or printed a stranger or
  a name twice, and when it chose no harness check at all ("a selector that prints nothing never
  means none", so a change to `README.md` alone ran every check).
- **`scripts/ci-select.sh`** narrowed the harness group only. For `fast` and `ios` it printed
  every candidate of the group whatever changed (`fast` also took every candidate the map does
  not name). For `harness`, the checks whose globs matched a changed path; every harness check on
  `-` (a push, the schedule), an empty list, a list not ended by a NUL, a path that is the map,
  `tests/ci-checks.txt`, `tests/ci-local-only.txt`, `scripts/ci-checks.sh`, the selector or under
  `.github/`, a path of an `all` glob, or a path in no `harness` or `product` glob.
- **`scripts/ci-checks.sh`** (the invariants job, a matrix of `fast`, `harness` and `ios`) passed
  the pull request's paths (`HEAD^1..HEAD` of the merge checkout) to the selector for the
  `harness` group only; `fast` and `ios` got `-`. An empty choice was accepted for `harness`
  alone.
- **Always ran:** every fast check (about 55), `check-ios.sh`, the two local-only checks
  (`check-no-local-identity.sh`, `check-identity-env.sh`), both builds and `make test`. Only the
  six harness self-tests could be left out.

## What changed

- **The docs set** is declared in `tests/ci-map.txt` by `docs <glob>` lines: the Markdown files
  under `doc/` and `docs/` (`doc/*.md`, `docs/*.md`; `*` matches `/` too) and `README.md`,
  `CLAUDE.md`, `AGENTS.md` and `FORK.md`. A file of another kind under `docs/` (an `action.yml`
  a workflow could use) is not in it, nor is a new top-level Markdown file until it is named.
- **A change is docs-only** when the list holds a path, is ended by a NUL, and every path matches
  a `docs` glob, is none of the fixed paths (the map, the two lists, `scripts/ci-checks.sh`,
  `scripts/ci-select.sh`, `scripts/test.sh`, `.github/`) and matches no `all` glob. With `-` it
  is not. The selector's new group `docs` prints one word, `docs-only` or `every`, so a caller
  can tell a docs-only change from a selector that printed nothing.
- **For a docs-only change** the `fast` and `ios` groups print only the checks named by a
  `reads <check> <glob>` line whose glob matches a changed path, and `fast` also every candidate
  the map does not name (the local-only checks, a new check): fail closed. A `reads` line must
  name a fast or ios check. `harness` is chosen by its own globs either way.
- **`scripts/test.sh`** asks the selector for `docs`, then for `fast`, `ios` and `harness`, and
  runs their union. It leaves the rest out through the same `GLOBIGNORE` and `gate_first`
  filtering as TASK227, skips both builds and `make test`, and prints one line:
  `test.sh: a docs-only change: ... left out: <names>`, naming the rule, `make test` and
  `GATE_ALL=1`. It ends with `test.sh: the docs-only gate passed in <n> s (no build, no make
  test)`. Every check and both makes run, as before, on `GATE_ALL=1`, on any path outside the
  set, and when the selector fails or prints anything but one of the two words, a name it was not
  given, or no check at all for a docs-only change.
- **`scripts/ci-checks.sh`** passes a pull request's paths to every group, not only `harness`,
  and accepts an empty `ios` or `fast` choice only when the selector said `docs-only`; the ios job
  of a docs-only pull request then runs no check and passes. So for the same paths CI's three jobs
  run the same checks the local gate runs (less the local-only ones). The build job of
  `.github/workflows/macos.yml` is unchanged: it still builds, runs `make test` and coverage on
  every pull request.

## The checks that read the docs set

Found by reading each check and what it runs. A check that compares a doc against the code runs
when that doc changes.

| Check | What it reads in the docs set |
| --- | --- |
| `check-doc-links.sh` | every tracked `*.md` (`git ls-files '*.md'`) |
| `check-runbook-headings.sh` | `docs/runbook/*.md` |
| `check-runbook-index.sh` | `docs/runbook/` and its `INDEX.md`, and the method of `docs/plans/metal-port-harness.md` |
| `check-cvar-docs.sh` | `doc/040_cvarlist.md` and `doc/050_commands.md`, against the source |
| `check-rt-variations.sh` | `doc/040_cvarlist.md` (`scripts/pins/rtvar.py`: every preset cvar is documented) |
| `check-memory-rules.sh` | the memory rule of `CLAUDE.md`, against `.claude/settings.json` and the hook |
| `check-removed-deps.sh` | the Homebrew scan of the whole tree, which reads `README.md`, `AGENTS.md` and `FORK.md`; its excludes (`doc/**/*.md`, `docs/**/*.md`, `CLAUDE.md`) are case-sensitive git pathspecs while the docs set ignores case, so the map names `doc/*`, `docs/*` and `CLAUDE.md` for it too |
| `check-no-tracked-memory.sh` | every tracked path and the index's modes, so every docs glob: the only check that refuses a gitlink, and a docs path can become one |
| `check-vendored.sh` | the SDL3 manifest's pin in `docs/DEPENDENCIES.md` (`scripts/check-vendored.sh`) |
| `check-metal-shim.sh` | the coverage table of `docs/plans/metal-shim-design.md` (`tests/metal/shim-coverage.sh`) |
| `check-no-local-identity.sh`, `check-identity-env.sh` | every tracked file (local-only: not in the map, so they always run) |
| `check-require-guards.sh` (harness) | its `doc/*` and `docs/*` harness globs (the design document `check-metal-shim.sh` reads) |

Read and found to read nothing in the set (a doc path in them is a fixture in a scratch tree or
text in a message): `check-card-acceptance.sh` (card and pull-request bodies against
`scripts/card-acceptance.sh`), `check-card-close-labels.sh` (the workflow), `check-codeql-changes.sh`,
`check-checkout-current.sh`, `check-pre-commit-hook.sh`, `check-pre-push-hook.sh`,
`check-runbook-dedupe.sh`, `check-workflow-pins.sh`, `check-cvar-docs-selftest.sh` (fixtures and
the upstream commit), `check-image-decoder-selftest.sh`, `check-static-modules.sh`, `check-tvos.sh`,
`check-visionos.sh`, `check-ios.sh`, `check-ref-metal.sh`, and the rest of the fast group, which
read source, scripts and fixtures only.

## Proofs

`tests/check-ci-map.sh` holds the rule, in three parts:

- **The selector** on a map with a known docs set (`docs_cases`): a docs-only list prints
  `docs-only` and narrows `fast` and `ios`; one source path, a file of another kind under
  `docs/`, a name with a newline, no list, an empty list, a list not ended by a NUL, each fixed
  path and `scripts/test.sh` (in a map that calls them docs) and a path of an `all` glob print
  `every` and run every fast and ios check. On the real map each doc a check reads runs that
  check (`doc/040_cvarlist.md` and `doc/050_commands.md` run `check-cvar-docs.sh`), and no
  docs-only change runs `check-ref-metal.sh`.
- **`scripts/ci-checks.sh`** in a scratch repository whose `HEAD` merges a branch that changes
  `README.md` and adds a runbook: `fast` runs the selector's docs choice, fewer than every fast
  check; `ios` runs none and its job passes; `harness` runs `check-require-guards.sh`; a push runs
  every fast check; a selector that prints nothing, or fails for `ios`, runs every check.
- **`scripts/test.sh`** in scratch repositories with a stub scheduler and a make that records its
  calls: a docs-only change (a committed and an untracked doc) runs exactly the union the
  selector chooses for the three groups, runs no make, and prints one line naming the rule, each
  check left out, `make test` and `GATE_ALL=1`; `GATE_ALL=1`, a source path beside the doc, and a
  selector that fails or prints garbage for `docs`, or fails, prints a stranger or nothing for
  `fast` and `ios`, run every check and both makes. Every earlier case now also requires both
  makes to have run.

Mutants, each refused by its own case: the "any doubt" rule dropped (a path in no docs glob
counted as docs), the fixed list dropped, the `all` glob ignored, an empty list and a list not
ended by a NUL taken as docs-only; `ci-checks.sh` reading the change for `harness` only, letting
`ios` be empty without `docs-only`, and trusting the docs answer without its word; `test.sh`
trusting a stranger name for `fast`, running with no check chosen, dropping the harness choice
from a docs-only run, and skipping the makes on every change.

The selftest was written first and failed on the tree before `test.sh` and `ci-checks.sh` were
changed (the `docs-pr` and `docs-only` cases); the selector cases passed, since the selector's
docs rule was in the scaffolding commit.

## Measured

Informal, one run each with `BENCH_LOCK=0`, not timing baselines: they are not taken in a quiet
window and are not stored with `bench.sh baseline put`.

- Before: the card's own run, 1376 s for 61 checks on a docs-only branch. A whole gate of that
  length cannot be waited on in one bounded foreground call here, so it was not repeated.
- After: 1548 s for 6 checks, a one-line edit of `docs/README.md` in a scratch clone whose
  `origin/main` is this branch, so the change was docs-only as it will be after the merge (load
  average about 17). The builds and `make test` were skipped. Five checks took 2 to 201 s; the
  sixth, `check-require-guards.sh`, took 1544 s on its own, because its `harness` lines name
  `doc/*` and `docs/*`, so every docs change still runs it. The saving is the builds and the unit
  suite, not the wall time, until that check is fast (FIX241, #911) or its docs lines go. (The
  clone's two identity checks failed because its `origin` is a local path, and
  `check-removed-deps.sh` failed on a comment this branch then fixed in e041bef.)

## Limits

- The docs set and the `reads` lines are kept by hand. A check that starts to read a doc needs a
  `reads` line, or a docs-only change can skip it; only the nightly run and the push to `main`,
  which run every check, would show it. `tests/check-ci-map.sh` holds the real map's lines for
  the checks above, so dropping one fails there.
- `check-require-guards.sh` still runs for any change under `doc/` or `docs/` (its harness globs).
  Narrowing them to `docs/plans/metal-shim-design.md` would cut the docs gate further; that is a
  change to the harness map's reviewed globs and is left out here.
- The changed-path list holds names, not modes, so a docs path replaced by a gitlink (mode
  160000) is still judged docs-only. `check-no-tracked-memory.sh`, the one check that refuses a
  gitlink, therefore has a `reads` line for every docs glob, and `tests/check-ci-map.sh` requires
  it for `README.md`, `CLAUDE.md`, `AGENTS.md`, `FORK.md` and a path under `docs/`. No other check
  judges a tracked path by its mode: `check-no-local-identity.sh` reads symbolic-link targets but
  is local-only and always runs, and the symbolic-link refusals of `check-ref-metal.sh`,
  `scripts/check-vendored.sh` and `scripts/dedupe-runbook-index.sh` are about paths outside the
  docs set or a script's own run, not the tree's index.
- The local gate's changed-path list leaves out ignored files (`git ls-files --others
  --exclude-standard`). So a local `config.mk`, which `*.mk` ignores and the Makefile includes,
  edited next to a doc still gets the docs-only gate. This affects only a local checkout; CI
  reads the committed paths, and an ignored file that is committed is among them.
- The build job of CI is not narrowed: a docs-only pull request still builds and runs `make test`
  there, so CI proves more than the local docs gate for such a change, never less.
