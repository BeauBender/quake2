# PERF8: less work in the gate's long checks

Card: PERF8 (#1156). It asks for shards of `check-ci-map`, `check-bench` and
`check-ref-metal`. This slice does less work instead, in two checks, and runs the same
cases and the same mutants. The shards are not made, and the card stays open.

## Why not shards first

In CI the job `invariants_macos (fast)` runs two checks at a time. On the head of #1216 its
checks took about 4,700 s together and the job 2,380 s, so it is as long as the work
divided by two. Shards of one check move that work and take none away.

| Check | Seconds in that job |
| --- | --- |
| `check-ci-map` | 1429 |
| `check-ref-metal` | 946 |
| `check-pins` | 383 |
| `check-ci-parity` | 276 |
| `check-bench-quake2` | 228 |

## `scripts/ci-select.sh`

For each named line of the map, and for each candidate, it looked the check's group up by a
scan of the whole map in a subshell: 0.42 s a call. `check-ci-map` calls it some fifty times
for each of 15 mutants. It now keeps the named checks and their groups in two arrays, built
once. A check in two groups is still an error, whatever the candidates, with the same message for
one conflict; of two conflicts it names the first in the map.

The old and the new script were run on the same calls, 878 of them: the real map and 14 changed ones
(a check in two groups, names that differ in letter case, a `mutants` line for a check in no
group, a short line, a `Mutants` line with a capital letter, `product *`, a carriage return, an empty map), lists of one to six tracked
paths, odd names, an empty list, and every group with and without a list. Standard output,
standard error and the exit code were the same in all. The review ran 7,000 random maps, with the
same output and exit code; of 1,500 with kinds in other letter case it found some that differed,
since the parser takes `Mutants` as `mutants` and the new table did not. It does now.

## `tests/check-ci-parity.sh`

Its self-test makes some 50 copies of the checks, each with one file changed, and read every
file of every copy for skips. `skips_once` keeps the first answer for a name with the file and
the allow list it was read from, and prints it again only where both are byte for byte the
same. A reader that fails is an error and is not kept.

The output of each copy was the same before and after (55 files). Without the comparison of the
file, or of the allow list, the self-test goes red (`mutant skip passed`, `mutant stale passed`).

## Times

One run each on the same host, which ran other work too:

| Check | Before | After |
| --- | --- | --- |
| `check-ci-map` | 550 s | 174 s |
| `check-ci-parity` | 98 s | 39 s |

Both refuse the mutants they refused before, 70 and 52.

## Left

- `check-ref-metal` and `check-bench`, and the card's target of 25 minutes for the gate.
