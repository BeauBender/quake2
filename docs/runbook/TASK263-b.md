# TASK263 slice B: two doc lists that named less than the tree has

Slice A of TASK263 (`docs/runbook/TASK263.md`) is separate; this file covers
findings 2 (AR-22) and 3 (AR-23) only.

## AR-22: the unit runner's client files

`CLAUDE.md` named eight client files as linked into the unit runner and told
the reader to write the failing test first for a change in one of them.
`TEST_OBJS` in the `Makefile` links 25 `src/client` objects (the list grew
with FIX232, FIX236, TASK269 and others), so a change to `cl_prediction.c`,
`cl_input.c`, `menu/optsearch.c` and others was outside the sentence.

`CLAUDE.md` now points at `TEST_OBJS` and `doc/085_unittests.md` instead of
naming files, and keeps the rule: write the failing test first for a change in
`src/common`, `src/server` or one of the client files `TEST_OBJS` links.
`doc/085_unittests.md` lacked `cl_cinsize.c`, `input/touch.c`,
`menu/optimize.c`, `menu/optsearch.c` and `menu/rtpreset.c`; it now has a list
of all 25.

## AR-23: the workflow table

`docs/README.md` named only `card-close-labels.yml`. It now names every file
under `.github/workflows/`: `macos.yml`, `codeql.yml`, both
`card-acceptance*.yml`, and `prune-branches.yml` with its rule (job-level
`contents: write`; a weekly plan that deletes nothing; deletion only in a run
started by hand by the owner with `apply` set). No workflow changed.
`CLAUDE.md` lists no workflow file, so it needed no change.

## The check

`tests/check-unit-docs.sh` (fast group) fails when the `src/client` objects of
`TEST_OBJS` and the list in `doc/085_unittests.md` differ either way or a
listed file is missing, and when a workflow file is not named in
`docs/README.md`. It takes an optional root so a scratch copy can be checked.
Mutants, each run on a scratch copy of the tree, each exit 1:

- an object added to `TEST_OBJS` only: `TEST_OBJS links src/client/cl_scrn.c
  but doc/085_unittests.md does not list it`;
- a file added to the doc only: `doc/085_unittests.md lists
  src/client/cl_main.c but TEST_OBJS does not link it`;
- an empty `.github/workflows/new.yml`: `docs/README.md does not name
  .github/workflows/new.yml`.

## Review round 1

**I1: a workflow named only in a comment or as a substring passed.** The
matcher was `grep -qF "$w" docs/README.md`. Now
`tests/check-unit-docs.sh` first writes `docs/README.md` without its HTML
comments (an awk pass that also drops multi-line ones), then requires the
path as a backticked token, `` `.github/workflows/x.yml` ``, which is how
`docs/README.md` already names every workflow. Mutants on a scratch copy of
the tree (README mention of `prune-branches.yml` replaced by `x`):

- the path only in an appended one-line `<!-- ... -->`: exit 1, `docs/README.md
  does not name .github/workflows/prune-branches.yml`;
- the path only in an appended multi-line comment: exit 1, same line;
- the mention changed to `` `.github/workflows/prune-branches.ymlx` ``: exit
  1, same line.

**N1: the `TEST_OBJS` read.** The greedy `sed` kept one object per line and
the awk window stopped at `^TEST_BIN`. The check now asks make itself: a
one-rule makefile in the scratch dir (`q2-print-test-objs: ; @echo
$(TEST_OBJS)`, passed as a second `-f`, because Xcode's make 3.81 has no
`--eval`) prints the expanded value, so every `=`, `+=` and `:=` anywhere in
the file counts, comments are gone, and the output is split into one object
per word. Chosen over a better regex because make is already required by the
gate and no regex handles `+=`, `$(patsubst ...)` or a variable object the way
make does; it runs in 0.6 s with no SDL. Mutants, each exit 1 with
`TEST_OBJS links src/client/cl_scrn.c but doc/085_unittests.md does not list
it`:

- two objects (`cl_cinsize.o` and `cl_scrn.o`) on one line;
- `TEST_OBJS += $(TESTDIR)/src/client/cl_scrn.o` appended after `TEST_BIN`.

The real tree prints `check-unit-docs: ok` before and after the mutants. The
mutants are a scratch run (copy the tree with `git archive HEAD`, edit, run
`sh tests/check-unit-docs.sh <copy>`), not part of the check.
