# PERF8: less work in the gate's long checks

Card: PERF8 (#1156). It asks for shards of `check-ci-map`, `check-bench` and
`check-ref-metal`. Two slices do less work instead: the first in `check-ci-map` and
`check-ci-parity`, the second in `check-ref-metal` ("Slice 2" below). The cases and the mutants
are the same, but for one case and one mutant that slice 2 adds to `check-ci-map`. The shards are
not made, and the card stays open.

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

## Slice 2: `tests/check-ref-metal.sh`

### The C programs

Most groups build one test program many times, each time with one file changed. `cco` in the check
takes the arguments of `$cc`, builds each source to an object and links them. Before it compiles
a source it preprocesses it. It takes an object it built before only if the options are the same
(but for `-I`, which the text covers) and the preprocessed text is the same byte for byte. That text holds the source, every header it
includes and their paths. So a mutant of a source, a header or an included `.c` file is compiled,
and so is everything that reads it. If a step fails, `$cc` builds the program in one command as
before, and its messages and its status are the answer.

The programs of one source file (the denoiser, RT-primary's accumulation and filter, the model
accumulation, the upsample, Retro's textures) still call `$cc`: they have no unchanged object.

### The shaders

Each kernel mutant is a text of its own, compiled once, but for the water's: each of its 36 mutants was
compiled in three units (the stock one, the reduced-size one and the render stage's), and most mutants
change one of them. The clean file is now compiled first, and a unit of a mutant whose preprocessed
text is the same as the clean file's is not compiled again. The compiles run side by side: `mtl_later`
starts the one of a kernel mutant and `mtl_wait` reads the status of each one. At most four run at a time,
fewer on a host with fewer CPUs. That is the number the check already gave to `make` for its
build of `ref_metal`, so the check never starts more compiles at once than before, but it
runs four for longer. It is `&` and `wait`, with no supervision
(`docs/decisions/0016-harness-supervision.md`). A mutant is now counted when its compile starts;
a compile that fails still makes the check red, with the same message.

Without the Metal compiler, as on the CI runner, no shader is compiled and only the C part is
faster.

### The same cases

A copy of the old and of the new check ran with a trace that writes a line each time a counter of
the check goes up, with the names of the case, and a checksum and the first failure line of the
last test output. The 2,956 lines were the same, and so were the set of shader texts with the
compiler's status, and the check's output. The new trace has 126 lines more, the starts of the kernel
mutants' compiles, and 57 compiles of a water unit fewer.

Two faults were planted in a copy:

- `cco` takes an object by the file's name alone. Every group that uses `cco` for its mutants went
  red (`passes the ... mutant`). Two mutants were still refused, since their files have names of
  their own: one of the nine of the reader parity test, and the device line's.
- A bad line at the end of each kernel mutant. All 126 were reported as not compiling.

The check holds the first rule itself: it builds a small program, changes its header and builds it
again.

### Times

One run each of the old and the new check, one after the other, on a shared host with 12 CPUs:

| Run | Before | After |
| --- | --- | --- |
| every mutant | 458 s | 262 s |
| `CHECK_REF_METAL_MUTANTS=0` | 72 s | 75 s |

Without the mutants there is little to take again, and the preprocessing costs a few seconds.

The groups that changed most, from the traced runs (513 s and 380 s, one each; the host was busier
in the second, where groups this slice does not touch took up to a third longer):

| Group | Before | After |
| --- | --- | --- |
| the water at its scale | 93 s | 22 s |
| the image-quality outputs | 38 s | 16 s |
| the model light | 39 s | 27 s |
| the MD5 models | 25 s | 12 s |
| the shadows at their scale | 19 s | 8 s |
| the exposure fit | 18 s | 7 s |
| the reader parity | 13 s | 8 s |
| the model pass | 11 s | 6 s |
| the model accumulation | 12 s | 7 s |
| the sun at its scale | 9 s | 4 s |

What is left is mostly the test programs' own runs (the colour-space probe, the model light) and the text checks
(`awk`, `sed`, `grep`), which are as before.

### `map-kind-case`

`tests/check-ci-map.sh` has a case with a `Mutants` line, in that letter case: it must not be
taken for a second group. The mutant `kind-as-written` compares the kind as it is written
and is refused by that case.

## Left

- `check-bench`, and the card's target of 25 minutes for the gate.
