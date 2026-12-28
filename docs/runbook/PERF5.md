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

- `scripts/test.sh:445` (every path) and `:455` (the changed paths) set `gate_why`, and every
  check runs. At `:464` (the mutants) no mutant is left out.
- `scripts/ci-checks.sh:168` goes to `ok=0` at `:180`, and from `:212` every check of the list
  runs. At `:194` and `:198` no mutant is left out.

A map line whose kind is not spelled as in the grammar (`Fast check-x.sh`, `nightly ...`) ends
the selector with exit 2 too. It took a kind in any letter case before, and a check on a
`Fast` line was then in a group that no job runs.

## The trace: which self-test reads another one's file

Found by reading the checks of the harness group, their helpers and the file lists of their
mutants. Lines are those of 2026-12-27; the last two checks came with PERF20.

| Self-test | Files it takes from `tests/` | Other self-tests it reads |
| --- | --- | --- |
| `check-metalfx-report` | itself (`:1487`, `:1497`, `:1506`) and `tests/metalfx-report-helper.py` (`:82`). It works in a copy of the files it lists (`:56`, `:78`), and its trees copy from `scripts/` there (`:351`, `:354`, `:847`, `:848`, `:962`, `:963`) | none |
| `check-bench` | itself (`:1317`, `:5344`, `:5454`, `:5525`, `:5746`) and `tests/lib/cases.sh` (`:5453`). Its mutants copy `scripts/bench/` and `scripts/lib/` (`:5644`, `:5649`). The older trees it takes from git hold `scripts` alone (`:2713`) | none: `check-bounded-run`, `check-require-guards` and `check-bench-entry` are named in comments (`:5790`, `:2788`, `:270`) |
| `check-bounded-run` | itself (`:189`, `:1313`, `:1642`), `tests/lib/proc.sh` (`:1632`) and `tests/lib/cases.sh` (`:1641`). It copies the files it lists (`:143`, `:1326`). Its guard lists `scripts` (`:444`) and its trees copy `scripts` (`:498`, `:1876`) | none: `check-bench` is named in a comment (`:2202`) |
| `check-gate-parallel` | itself (`:1799`, `:1825`, `:2050`) and `tests/lib/proc.sh` (`:175`, `:2049`). `tests/check-*.sh` is text it looks for in `scripts/test.sh` (`:713`). The checks in its tree are fakes it writes (`:888`, `:891`) | none: `check-bench` is named in a comment (`:115`) |
| `check-require-guards` | every `tests/check-*.sh`, to count the guards (`:305`). Links to all of `tests/` in each mutant's tree (`:535`) | all seven. It also runs `check-bench.sh` (`:121` to `:126`) and mutates it (`:614`, `:632`) |
| `check-bench-entry` | itself (`:1264`). The checks in its tree are fakes it writes (`:427`, `:432`) | none: `check-bench` is named in comments (`:101`, `:136`) |
| `check-release-mac`, `check-mac-download` | `tests/lib/listed.sh` (`:55`, `:73`), which copies the files that the map lists for the check, itself among them, and the check works in that copy | none |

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

## The gate on a self-test edit

One gate each on 2026-12-27, one after the other, on one M6 virtual machine; "after" ran first.
The head is efa524617 with one comment line added to `tests/check-bounded-run.sh`. "Before" has
the six own-file lines of the map put back to `all`. The gate ran four checks at a time.

| | Before | After |
| --- | --- | --- |
| Harness checks run | 8 | 2 |
| Checks run in the gate | 102 | 96 |
| Time of the checks | 1,344 s | 1,368 s |
| `check-bounded-run`, with its mutants | 808 s, failed | 554 s |
| `check-ci-map` | 468 s, failed | 655 s |
| `check-ios` | 562 s | 631 s |
| Load at the start | 2.4 | 6.5 |

- The six harness checks left out took 437 s in "before", their own times added up.
- One run each shows no gain in the time of the checks. The edited check runs its mutants either
  way, and it, `check-ci-map` and `check-ios` are long in both.
- "Before" ended red, so it stopped before the builds, and its figure is that of the checks alone.
  `check-ci-map` refuses the old map, as it must. `check-bounded-run` failed in one case,
  `sv-126-nospawn`: the lock was held for 301 s and then freed, and the case did not see the
  line that says the command ended. The case passed in "after" on the same text. So part of the
  808 s is that wait.

The choice spares the work of six checks, two of them in the harness group since PERF20, and
leaves their room to other work, but these two runs show no shorter wait. Processor time was not
measured.

## Left

- The trace by name in `tests/check-ci-map.sh` covers the first six checks of the table, and does
  not see a reader that builds the name or uses a glob. Since TASK271 four of them also print
  the files of their mutants (`--mutant-inputs`), which it compares with the map. The nightly
  run of every check is the backstop for the rest.
