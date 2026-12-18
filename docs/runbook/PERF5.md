# PERF5: a self-test edit, or an added check, no longer runs every harness check

Cards: PERF5 (#1105) and FIX320 (#1099). Both change `scripts/ci-select.sh`, which names the
checks and the mutants that CI and the local gate run. A wrong answer skips a check without
a word, so every doubt still selects every harness check and every mutant.

## FIX320: an answer that cannot be written

The selector printed one name at a time, took no status and ended with exit 0. It now
collects the names and writes them with one `printf`. When that fails it exits 2 with one
line, `ci-select: cannot write the answer`.

Measured with bash 3.2.57, the old and the new script on the same calls. macOS has no
`/dev/full`, so a file size limit (`ulimit -f`, SIGXFSZ ignored) makes the write fail.

| Standard output | Group | Before | After |
| --- | --- | --- | --- |
| closed | harness | exit 0, nothing written | exit 2 |
| no byte can be written | harness | exit 0, nothing written | exit 2 |
| 1,024 bytes can be written | fast | exit 0, 1,024 of 1,438 bytes | exit 2 |
| a file with room | fast | exit 0, 1,438 bytes | exit 0, 1,438 bytes |

- bash 3.2 flushes standard output before `printf` returns, so the status covers the last
  byte. The third row shows it: the write fails at its end.
- The bytes of a failed write stay in bash's buffer, and the next `printf` sent them to
  standard error. The write runs in a subshell, which takes them along.
- An empty answer writes nothing, so it cannot fail. It is also the right answer then.

The second row had another cause. The map was read through a here-string, and bash 3.2
writes one to a temporary file. With no room for it every line came back empty, and the
selector said `every harness check (0)` and exited 0. So a full disk did make it answer
"none". The shell splits each line itself now, with no file.

The callers take a non-zero selector as a doubt:

- `scripts/test.sh:361` (every path) and `:372` (the changed paths) set `gate_why`, and every
  check runs. At `:381` (the mutants) no mutant is left out.
- `scripts/ci-checks.sh:139` goes to `ok=0` at `:150`, and from `:182` every check of the list
  runs. At `:157` and `:164` no mutant is left out.

## The trace: which self-test reads another one's file

Found by reading the six checks, their helpers and the file lists of their mutants. Lines
are those of this branch.

| Self-test | Files it takes from `tests/` | Other self-tests it reads |
| --- | --- | --- |
| `check-metalfx-report` | itself (`:1278`, `:1288`) and `tests/metalfx-report-helper.py` (`:60`). Its trees copy from `scripts/` (`:302`, `:304`, `:787`, `:788`, `:901`, `:902`) | none |
| `check-bench` | itself (`:867`). Its mutants copy `scripts/bench/` and `scripts/lib/` (`:3933`, `:3938`). The older trees it takes from git hold `scripts` alone (`:1908`, `:1925`) | none: `check-bounded-run`, `check-require-guards` and `check-bench-entry` are named in comments (`:3978`, `:1965`, `:197`) |
| `check-bounded-run` | `tests/lib/proc.sh` (`:1326`). Its guard lists `scripts` (`:395`) and its trees copy `scripts` (`:448`, `:1567`) | none: `check-bench` is named in a comment (`:1864`) |
| `check-gate-parallel` | itself (`:1745`, `:1771`, `:1987`) and `tests/lib/proc.sh` (`:169`, `:1986`). `tests/check-*.sh` is text it looks for in `scripts/test.sh` (`:659`). The checks in its tree are fakes it writes (`:835`, `:839`) | none: `check-bench` is named in a comment (`:110`) |
| `check-require-guards` | every `tests/check-*.sh`, to count the guards (`:256`). Links to all of `tests/` in each mutant's tree (`:391`) | all five. It also runs `check-bench.sh` (`:107` to `:112`) and mutates it (`:459`, `:475`) |
| `check-bench-entry` | itself (`:1261`). The checks in its tree are fakes it writes (`:426`, `:431`) | none: `check-bench` is named in comments (`:101`, `:136`) |

So `check-require-guards` is the one reader. The map already had its lines: `harness
check-require-guards.sh tests/*`, and a `mutants` line for `tests/check-bench.sh`.

## What changed in the map

Each `all tests/check-<X>.sh` line is now `harness check-<X>.sh tests/check-<X>.sh`. The
`mutants` line for the same file was there. An edit of one self-test runs that self-test with
its mutants, and `check-require-guards`. `scripts/test.sh` and `scripts/bench/*` stay `all`.

`tests/check-ci-map.sh` also holds part of the trace: a self-test that names another one
outside a comment must be run by a change to that file.

## Added lines

Both callers pass `--base <commit>`: `HEAD^1` of the merge in CI, the merge base in the local
gate. The rule is in `scripts/ci-select.sh` alone, so it is the same in both. It adds 82 lines
of code to the three scripts and takes 9 away, FIX320 included.

- The selector reads `tests/ci-map.txt` and `tests/ci-checks.txt` at that commit from git.
  Every line of them must still be there, in order.
- Then it matches the changed paths with the globs of the base's map alone. It also selects the
  checks that the added lines name, with their mutants.
- An added glob counts for nothing in that change. A path that only an added line maps is in
  no entry, and everything runs.

Everything still runs, with every mutant, on:

- a removed, an edited or a moved line of either list, a comment too;
- an added `all`, `full` or `product` line, which names no check;
- a copy in the work tree that is not the one of `HEAD`, so the local gate is narrow only
  once the lists are committed;
- a file that git cannot give, or no `--base`;
- a change to `tests/ci-local-only.txt`, `scripts/ci-select.sh`, `scripts/ci-checks.sh` or
  `.github/` in the same change.

## The replay

The ten changes merged between 2026-12-06 20:05Z and 2026-12-07 08:25Z. "Before" is each
change's own selector and map. "After" is the new selector on the same map, with the six
`all` lines replaced and the parent's lists as the base. The numbers are harness checks
selected, and in brackets those of them that run their mutants.

| Change | Before | After | Selected after |
| --- | --- | --- | --- |
| TASK239 (#1060) | 0 (0) | 0 (0) | none |
| TASK296 (#1062) | 1 (0) | 1 (0) | require-guards |
| TASK258 slice 2 (#1069) | 6 (6) | 4 (0) | bounded-run, gate-parallel, metalfx-report, require-guards |
| FIX297 (#1081) | 6 (1) | 2 (1) | gate-parallel, require-guards |
| FIX255 (#1082) | 6 (1) | 2 (1) | bounded-run, require-guards |
| TASK258 slice 3a (#1083) | 4 (0) | 4 (0) | bounded-run, gate-parallel, metalfx-report, require-guards |
| FIX303 (#1070) | 6 (6) | 6 (6) | all: `scripts/gate-checks.sh` is a `full` path |
| TASK287 (#1063) | 1 (0) | 1 (0) | require-guards |
| TASK258 slice 3b-1 (#1090) | 6 (6) | 6 (6) | all: a `full` path |
| FIX308 (#1088) | 6 (6) | 4 (3) | bench-entry, bounded-run, metalfx-report, require-guards |

TASK258 slice 2 and FIX308 added a check and also changed files that harness checks read, so
they keep four. The four changes the card names now select 12 checks in place of 24.

## Cost

`tests/check-ci-map.sh` refuses 86 mutants, for 72 with FIX320 alone. One run each on the same
host, which ran other work too: 232 s, for 120 s. With its mutants left out it takes 22 s, for
16 s.

## Left

- The gate's time on a head that changes only a self-test, before and after, is not measured.
- `scripts/test.sh` was not run on this branch by its author; the merge gate runs it.
- The trace by name in `tests/check-ci-map.sh` does not see a reader that builds the name or
  uses a glob. The nightly run of every check is the backstop, as for every glob of the map.
