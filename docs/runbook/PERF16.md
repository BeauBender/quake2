# PERF16: a change of text only gets a short check in the local gate and in CI

A change that touches only documents took the whole gate, about an hour on a host that runs one gate at a time. The
owner decided on 2026-12-22 (#1067, option b) that such a change runs the text checks and every other check that reads
one of its files, and nothing else (#1572). The local gate came first; "CI" below is the second half.

## What the gate does now

`scripts/test.sh` lists the changed paths as before: every path that differs from the merge base with `origin/main`,
every path a commit since then touched, the staged and unstaged ones, and the untracked files beside them. If the
harness selection has no doubt, it takes `scripts/text-select.sh` **from the merge base** and hands it that list. The
script answers yes, with the names of the checks to run, or no. On yes the gate runs those checks and stops before the
two builds. It prints

    test.sh: the short check: every path changed since the merge base with origin/main is a text that ...
    test.sh: the gate passed in <n> s: the short check of a change of text only

and ends with status 0, which is all that the loop's gate runner reads before it writes its stamp. The gate's record
(`gate-times.jsonl`) holds the first line, and its outcome is `short`, not `pass`: `scripts/gate-times.sh --since`
counts the short passes on a line of their own, so they do not pull down the median of the full gate. A short check
that ends red is a `fail`. No other script here reads the record. On no, on a missing or failing script, on a name that
is no check and in a shell that ignores `GLOBIGNORE` (dash), the gate is the full one, with its two builds.
`GATE_ALL=1` is the full one always.

The rules come from the merge base, not from the change. So a lane that changes the lists, a check or the script itself
gets the full gate, and the first lane that can be short is one that starts after this change has landed.

## What counts as a text

- `README.md` and `docs/README.md`;
- the Markdown in `docs/analysis/`, `docs/audits/`, `docs/decisions/`, `docs/reviews/` and `docs/runbook/`;
- the Markdown in `docs/plans/` whose name does not begin with `m`, or begins with `metal-` and then no `s` (this
  leaves out `metal-shim-design.md`);
- the Markdown in `doc/`, but not `020_installation.md`, `040_cvarlist.md` and `050_commands.md`.

These are eleven globs of `merge.allowedDrift` in `.claude/dev-loop.json`, and `tests/check-text-only.sh` fails on one
that is not there. `doc/020_installation.md` matches one of them, and the script leaves it out by name
([TASK345](TASK345.md)): the unit suite reads it, and the merge guard's list is the owner's. Two entries of that list
count as no text: `.claude/memory/*` and the images.

Each path must also be a plain file of mode 100644 at the merge base (or new), in `HEAD`, in the index and in the work
tree. A deletion is no text, so a rename is none. A file that steers an agent or a tool is none at any depth:
`CLAUDE.md` and `AGENTS.md` in any letter case, and a path with a name that starts with a dot (`.claude/`, `.github/`).
Every doubt is a no.

## Who reads a text

| Text | Read by | In the short check |
| --- | --- | --- |
| every `*.md` | `tests/check-doc-links.sh` | yes |
| `doc/085_unittests.md`, `docs/README.md`, `docs/plans/*.md` | `tests/check-doc-names.sh` | yes |
| `doc/085_unittests.md` | `tests/check-unittest-doc.sh` | yes |
| `docs/README.md` | `tests/check-license-entries.sh`: one of its mutants wants no copyright line there | yes |
| `docs/runbook/*.md` | `tests/check-runbook-headings.sh`, `tests/check-runbook-index.sh`, `tests/check-runbook-dedupe.sh` | yes |
| every tracked file, from the index | `tests/check-removed-deps.sh`, `tests/check-no-local-identity.sh` | yes |
| the same, in a hostile environment and with made-up names | `tests/check-identity-env.sh` | yes, without its run of `check-pre-push-hook.sh`, see below |
| a copy of `HEAD` | `tests/check-stop-invariants.sh`, which runs the Stop hook's checks on it | yes |
| names and modes of all files | `tests/check-allowed-drift.sh`, `tests/check-no-tracked-memory.sh` | yes |
| `README.md` and nine files of `doc/` | `.github/workflows/macos.yml`, which copies them into the test build | no: only a missing file changes the result, and a deletion is no text |

`tests/check-identity-env.sh` took 161 to 658 s in the full gate, for two reasons that have nothing to do with a text:

- It runs `tests/check-pre-push-hook.sh`, which works on scratch repositories alone. The short check sets
  `CHECK_IDENTITY_ENV_PRE_PUSH=0`, which leaves that run out. The full gate unsets the variable, and the check ignores it
  when `check-pre-push-hook.sh` left its cases to it (`GATE_PRE_PUSH_IN_IDENTITY_ENV=1`), so these cases never get lost.
- Each of its ten cases ran the self-test of `tests/check-no-local-identity.sh` (11 s) before the scan (1 s). The cases
  are about the scan, so they now pass `--no-selftest`. The first run, under the hostile environment, has the self-test
  as before. This makes the full gate shorter too.

What is left took 20 s alone, with a load of 28 from other work.

Files that look like texts and are none, because a test reads them:

| File | Read by |
| --- | --- |
| `doc/020_installation.md` | the unit suite (`tests/unit/test_keypreset.c`: its three key tables, since [TASK345](TASK345.md)) |
| `doc/040_cvarlist.md` | the unit suite (`tests/unit/test_vidrules.c`, `tests/unit/test_gfx_saved.c`), `check-cvar-docs`, `check-unit-sanitizers`, `check-rt-variations` (`scripts/pins/rtvar.py`), `check-require-guards` |
| `doc/050_commands.md` | `check-cvar-docs`, `check-require-guards` |
| `docs/plans/metal-shim-design.md` | `check-metal-shim` (`tests/metal/shim-coverage.sh`), `check-require-guards` |
| `docs/menus/AUDIT.md` | the unit suite (`tests/unit/test_gfx_saved.c`, `tests/unit/test_menu_saved.c`), `check-menu-audit`, `check-unit-sanitizers` |
| `docs/DEPENDENCIES.md` | `check-vendored` (`scripts/check-vendored.sh`) |
| `CLAUDE.md`, `LICENSE` | `check-memory-rules`, `check-license-entries` |

The `Makefile` and `src/` name such files in comments alone, but for one web address that the client prints
(`src/common/frame.c`).

## How we looked for the readers

1. **By name.** `tests/check-allowed-drift.sh` searches every file under `tests/` and `scripts/` and the `Makefile` for
   the full name of each such path ([FIX377](FIX377.md)), and now the hooks, the workflows and the scripts of `.github/`
   and `stuff/` too. A name counts with no path before it, and behind `$var/`, `${var}/`, `$(cmd)/`, `%s/`, `var + "/"`
   or `:-`, also with `./`, `../`, `//` or `x/../` in between, and where the variable has the name of its first folder
   (`$docs/runbook/INDEX.md`, not `${docs}/runbook/INDEX.md`). The default value (`${2:-doc/085_unittests.md}`) hid
   `check-unittest-doc.sh` from it before.
2. **By folder or command.** In the code files among those, but for the checks of the short check,
   `tests/text-readers.py` looks for the looser spellings that this repository uses: a folder of texts as a word of its
   own or after a `/` (`doc`, `"$here/../docs/runbook"`, `"$root"/docs`, `${X:-docs}`, `root + "/docs"`), a file of it
   that is not there, a glob that matches `x.md`, and a command that walks, copies or lists a tree or reads a repository
   (`grep -r`, `find`, `cp -R`, `tar`, `ls -R`, a `for` or `cat` over `"$x"/*`, `os.walk`, `opendir`, `git grep`,
   `git ls-files`, `git archive`, `git diff`). The command counts when an operand may hold a text: none, a shell
   variable alone, `.`, `..`, or an unquoted glob that a text or a folder of texts matches. One that starts with a plain
   name (`src`, `"$root/scripts"`) is taken for a place with no text, and so are a quoted glob and a variable of Python
   (the list below). Each present hit is a line of `tests/text-readers.txt`, with
   how often it is there and why it reads no text, so a new one turns the check red until somebody writes its line. The
   check also fails when one that it knows as a reader, itself among them, is missing from `scripts/text-select.sh`.
3. **By what a run opens.** In a scratch clone the access time of every text was set back before each check
   and read after it (`core.trustctime` off, so that git itself reopens nothing). 82 of the 95 checks ran so. Those that
   opened a text were `check-doc-links`, `check-doc-names`, `check-license-entries`, `check-removed-deps`,
   `check-runbook-headings`, `check-runbook-index` and `check-unittest-doc`, all in the short check; the readers of
   the index and of a copy of `HEAD` open none, so for them the search above is all there is. This found
   `check-license-entries.sh`, whose read `check-allowed-drift.sh` had listed as the text of a mutant. Not traced, since
   they take minutes each: the six harness checks (`tests/ci-map.txt` says for each what it reads), `check-ci-map`,
   `check-ci-parity`, `check-identity-env` (now in the short check), `check-ios`, `check-pins`,
   `check-scenario-parsers`, and the new `check-text-only`. `check-bench-quake2` was cut off after 15 minutes, and
   `check-ref-metal` ran without its mutants. Four ended red there, so what they do after the failure may be untraced:
   `check-gate-quick`, `check-grant`, `check-pins-latch` and `check-unit-sanitizers`. The trace ran on the commit that this
   change starts from.

`scripts/readers-of.sh` alone is not enough. It finds a file's name or its folder in a check's text, so it misses a
reader of `*.md`, a reader of the index and a script that a check runs.

These are the ordinary spellings, not all there are. What the search of `tests/check-allowed-drift.sh` does not see, and
a reviewer must (its header has the same list):

- a path put together at run time from words that are each no folder and no file of the documentation (`"do" + "cs"`),
  or read from a data file;
- a full name behind a prefix that is not in the list above (`"%@/README.md"`), and another case of a name (`DOCS/`),
  which a case-folding volume accepts;
- a command in a variable (`"$real_git" ls-files`), in a folder other than `/bin` and `/usr/bin`, or split over lines
  with no backslash;
- a command or call that `tests/text-readers.py` does not know: `diff -r`, `wc`, `head` or `perl` with a glob or a tree,
  `git diff-tree`, `git rev-list`, a program of its own, a function that runs git (`git("ls-files")` in Python, `g grep`
  in the shell), and a call with a letter in its quoted argument (`Path(root).glob("**/*.m*")`);
- an operand that starts in a folder with no text and leaves it (`src/../*`, a link);
- an operand that is taken for a plain name: a quoted glob (`git grep foo -- '*'`), and a variable in a list of Python
  (`["grep", "-rn", "foo", ROOT]`);
- `tar` with an option before its letters (`tar -C "$x" -czf y.tgz .`), and a command in a string of C, or in one of
  Python with more after it (`check_output("git ls-files", shell=True)`);
- a line that starts as a comment does (`//`, `/*`, in C also `*`, elsewhere also `#`) and is none;
- a file outside the searched ones: `src/`, `third_party/` but `sdl3.make`, and in the folders of hooks, workflows and
  `stuff/` each file that is no script, makefile or workflow;
- a folder or a command in a data file under `tests/` or `scripts/` (`.case`, `.json`, `.txt` and the like): those are
  searched for full names only;
- a wrong reason in a list, a second meaning of a line that is listed (a function whose argument becomes the top
  directory), and a new hit that takes the place of a listed one with the same words.

A reader that is missed so is found a day late. The nightly run runs every check that the short check leaves out on
every text of `main`, and a text that turns one red shows there. It does not find a reader that stays green.

## The tests

`tests/check-text-only.sh`, 80 cases and mutants, about a minute on a busy host:

- 26 cases of the script, each a scratch repository. Two are a yes: texts edited and added, and texts staged, unstaged
  and untracked. The others are a no: another path (committed, uncommitted, untracked, set back by a later commit, moved
  into `docs/`), 31 paths that never count, a deletion (also from the index alone), a rename, a link and an executable
  on each side, a conflict, an odd name, no path, a list cut off, and a base, a list or a git that fails.
- 11 runs of `scripts/test.sh` with a stub scheduler and a stub `make`: short, red, `GATE_ALL=1`, another path, an
  untracked file, no change, a lane that edits the script so that it says yes, a script at the merge base that is
  missing, silent or names a stranger, and a text under `/bin/dash`, which gets every check and both builds. Each also
  looks at the outcome in the record and at what the scheduler is told about `check-pre-push-hook.sh`.
- 3 runs of `tests/check-identity-env.sh` with stubs of the checks it runs: told to leave the hook's check out, told so
  although its cases were handed over, and not told.
- 40 mutants, one or more for each rule, each refused by the case named with it.

`scripts/test.sh` sets `gate_passed=short` where a full pass sets `gate_passed=1`. Any value means passed. It is another
word because `tests/check-gate-quick.sh` has a mutant that drops `gate_passed=1` and must find it once; the mutant for
the short pass is in `tests/check-text-only.sh`.

`tests/check-allowed-drift.sh` has four new mutants (a reader that the short check does not run, the check itself
missing there, a looser spelling that is not listed, one listed with a wrong count) and 66 scratch lines for the looser
search: 51 that it must find, among them each spelling that the first review planted, and 15 that it must leave alone.
23 more try the full names, among them behind `../`, `//` and `%s/`, and on a `#define` line of a C file.

## A run

`scripts/test.sh` in a scratch clone whose `origin/main` is this change (0a4fbe793), on a commit that adds one line to
`docs/runbook/TASK211.md`, on a host with 6 cores and a load of 19 to 25 from other work:

    gate: check-allowed-drift.sh: ok, 76 s
    gate: check-doc-links.sh: ok, 14 s
    gate: check-doc-names.sh: ok, 32 s
    gate: check-identity-env.sh: ok, 42 s
    gate: check-license-entries.sh: ok, 6 s
    gate: check-no-local-identity.sh: ok, 17 s
    gate: check-no-tracked-memory.sh: ok, 6 s
    gate: check-removed-deps.sh: ok, 5 s
    gate: check-runbook-dedupe.sh: ok, 8 s
    gate: check-runbook-headings.sh: ok, 8 s
    gate: check-runbook-index.sh: ok, 66 s
    gate: check-stop-invariants.sh: ok, 89 s
    gate: check-unittest-doc.sh: ok, 13 s
    gate: checks: all 13 passed in 160 s, 3 at a time
    test.sh: the gate passed in 163 s: the short check of a change of text only

The whole run took 139 s of processor time. A run of the same thirteen checks with a load of 25 to 29 took 198 s.

A trial that started the three longest checks first took 205 s, so it gained nothing, and two of its three runs ended
red: `check-stop-invariants.sh` runs the Stop hook, which gives its checks 40 s of wall time, and beside two other heavy
checks on a busy host one of them did not finish. So the order is that of the full gate. The limit itself is there in the
full gate too, and a host that is busy enough can still turn the check red.

All runs were made with `BENCH_LOCK=0`, beside a full gate and other lanes. Without it the short check waits for the
host lock, like every gate, so no other gate runs beside it.

## The replay

Of the 230 changes merged to `main` from 2026-12-01 to 2026-12-22 (UTC), 23 would have been short. They are
`git rev-list --first-parent 020fde2974c1^..1f96d57ae`. The script ran on each in a checkout of the merged commit,
against its parent.

| What they changed | Pull requests |
| --- | --- |
| an architecture review in `docs/reviews/`, one with a decision as well | #1038, #1166, #1196, #1211, #1214, #1228, #1238, #1315, #1335, #1397 |
| one or two runbooks | #900, #1032, #1060, #1299, #1431, #1437 |
| `README.md`, once with `docs/README.md` and a runbook | #1127, #1204, #1283, #1425 |
| decisions, plans, `docs/README.md`, `doc/085_unittests.md`, runbooks | #1059, #1126, #1325 |

No check that the short check leaves out reads one of these files. Two others changed only `doc/`, `docs/` and
`README.md` and stay full: #1131 (`doc/040_cvarlist.md`) and #1140 (an image).

Red checks in their history that the short check would have left out:

- `check-ios` in one local gate each of #1166 and #1299 (2026-12-10 and 2026-12-11), from the record of one host. The
  check builds from `Makefile`, `src/`, `stuff/ios/` and `scripts/lib/`, and neither change touches those. The cause was
  not looked for here.
- `invariants_macos (harness)` in run 46351194540 of #900 (2026-11-30). Its log is gone, so the check is not known. That
  job runs harness checks only, and none of them reads a runbook (`tests/ci-map.txt`, the `product` lines).
- The other runs that did not pass were cancelled, or a job of them got no runner.

## CI

A pull request of texts only, and the push to `main` that lands it, take one macOS job of about a minute and a half.

`.github/scripts/ci-same-tree.sh`, which the Linux job `same_tree` reads from `HEAD^1`, takes `scripts/text-select.sh`
from `HEAD^1` as well and hands it the paths of `HEAD^1..HEAD`. When the answer is yes it writes `text=true`. Then

| Required context | What it is |
| --- | --- |
| `invariants_macos (fast)` | the macOS job: the checks that `scripts/text-select.sh` names, less the two of `tests/ci-local-only.txt`, eleven |
| `invariants_macos (fast2)`, `invariants_macos (ios)` | the same matrix on a Linux runner: a checkout, and `scripts/ci-checks.sh`, which runs no check and passes |
| `build_macos_aarch64 (macos)`, `invariants_macos (harness)` | skipped, which GitHub counts as passed |

`gated` is skipped, so nothing waits for the merge gate. The matrix cannot be skipped: it would report once, as
`invariants_macos`, and three required contexts would be missing. The build job was a matrix of one leg for its name alone.
It now has the name itself, so it keeps it when it is skipped, for a tree that already passed too. That a skip passes is
GitHub's rule: "A job that is skipped will report its status as "Success". It will not prevent a pull request from
merging, even if it is a required check."
([conditions](https://docs.github.com/en/actions/how-tos/write-workflows/choose-when-workflows-run/control-jobs-with-conditions))

No job is new and none has another name, so `scripts/release-tag.sh` reads the nightly run as before. That run has no
`same_tree`, so it never sees `text=true`: every job, every check, every mutant.

**When it is the full suite.** `same_tree` writes nothing on every doubt of the selector (above), on no answer, an error
or an empty list, without `HEAD^1`, for a pull request whose checkout is no merge commit, and on a later attempt of
`same_tree`: "Re-run all jobs" runs the suite, as before. A re-run of the failed jobs keeps the answer of the first
attempt and asks for the other image: "Jobs that aren't included keep their outputs from the previous attempt, which the
newly run jobs can use."
([re-runs](https://docs.github.com/en/actions/how-tos/manage-workflow-runs/re-run-workflows-and-jobs))
If the list cannot be read in the macOS job, that job runs every check. The other jobs run the scripts of the merge
commit, which are those of the base: no script is a text.

**What it costs.** In run 51233597618 the eleven checks took 133 s of check time, two at a time, so about 80 s, and the
job needs about 10 s around them. The macOS jobs that a text no longer starts took 65 minutes there (`fast` 29, `fast2`
20, `ios` 14, the build 2). This is a calculation: no text has gone through it yet.

### A full suite is never claimed where none ran

`full_suite_passed` is skipped for a change of texts: it wants `head_tree` from `gated` and a build that passed, and both
are skipped. `ci-same-tree.sh` exits 1, so `run=false` is not written either. A later lookup reads a run of a text as
"no one job `full_suite_passed` that passed", so it proves nothing about its tree.

A push run of `main` that passed now means: every change up to its commit had a full suite, or was of texts only. A text
that lands gets the short check only if the push run of the commit before passed, or was cancelled or still runs on its
first attempt and a pull request tested that change, and so on back: the rule of
[record 0018](../decisions/0018-ci-once-per-change.md), decision 4. The three orders:

1. **A text pull request into `main`.** The short check runs on the pull request. After the merge the push run asks again,
   for the change that landed: texts only, and the push run before passed. Short again. The next change of code finds a
   push run that passed, and needs a full suite of its own tree against this one (`text`, `pull-text`).
2. **A text pull request stacked on code whose suite has not passed.** Its base is not `main`, so it gets the full suite,
   as before. With the short check it would be green, setting its base to `main` starts no run, and a merge would land the
   code below it with no suite. The full suite ran on a tree that holds that code (`pull-text-into-lane`). Merged into the
   lane below instead, it starts that lane's own run, which has code in its change.
3. **A text that lands behind a push run that was cancelled or is red.** Red, no run, or a second attempt that did not
   pass: the full suite runs, on a tree that holds the untested code (`text-before-failed`, `text-before-none`). Cancelled
   by this push: short only if a pull request tested that code on its own tree and base (`text-before-stopped`), else the
   full suite (`text-before-stopped-new`). If the next push cancels that suite, the text was tested by nobody, and the
   next push runs it.

One more order gets code to `main` behind a short check, but not past the push run. A text lane still holds code that has
landed, `main` then reverts that code, which starts no run on the pull request, and the merge brings the code back. The
push run finds code in the change and runs the full suite.

**Its price.** Only the pushed change itself may be a text, not one behind it. So a change that lands while the push run
of a text still goes cancels it and gets the full suite. Of the 23 texts of the replay, three had another merge
within ten minutes. A text before it in the line could be judged too, in a work tree of its own; that is left out until
it happens often.

### The tests

- `tests/check-full-suite.sh`: 19 cases of a change of texts and 12 mutants of `ci-same-tree.sh`.
- `tests/check-ci-map.sh`: the needs, conditions, runners, names and steps of the jobs, with 15 mutants; the choice of
  `scripts/ci-checks.sh` under each shell of the two runners, with 3. `tests/check-ci-parity.sh` holds the same lines of
  the jobs that run checks.

The conditions of the workflow were also evaluated by a scratch script for ten kinds of run (a text, its re-run, a push
behind a green and behind a red run, code, a known tree, all jobs again, a failed `same_tree`, the schedule twice). Each
required context is there in all but the known tree, where the three of the matrix were missing before too.

### What only a real run shows

That GitHub names a skipped job without a matrix as its `name:` says is known from `invariants_macos (harness)`. Not seen
yet: a leg of the matrix on Linux beside one on macOS, and what the merge queue makes of a run whose `gated` is skipped.
For the first pull request of texts, look at

1. the log of `same_tree`: "run the text checks alone: the change is of texts only";
2. `gh pr checks`: the five contexts above, none pending; `full_suite_passed` and `gated` skipped;
3. the log of `invariants_macos (fast)`: "gate: checks: all 11 passed", and the time;
4. after the merge, the same three on the push to `main`, and that the next change of code still finds its own run.
