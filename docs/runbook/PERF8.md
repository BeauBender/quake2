# PERF8: less work in the gate's long checks

Card: PERF8 (#1156). It asks for shards of `check-ci-map`, `check-bench` and
`check-ref-metal`. Three slices do less work instead: the first in `check-ci-map` and
`check-ci-parity`, the second in `check-ref-metal` ("Slice 2" below), the third in `check-bench`
("Slice 3" below). A fourth only counts repeated gates ("Slice 4"), and a fifth is about the order
of the checks, `check-ci-map` again, `check-ios` and `check-bench-quake2` ("Slice 5"). The cases
and the mutants
are the same, but for what slices 2 and 3 add: one case and one mutant in `check-ci-map`, in
`check-ref-metal` the self-check of `cco`, and in `check-bench` the tests of its new runner, one
case and 20 mutants. The shards are not made, and the card stays open.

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
Replaced by PERF5: such a line is refused (`map-kind:*`).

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

Most groups build one test program many times, each mutant with one file changed. `cco` in the check
takes the arguments of `$cc`, builds each source to an object and links them. Before it compiles a
source it preprocesses it. It takes an object it built before only if the options are the same (but
for `-I`, which the text covers) and the preprocessed text is the same byte for byte. That text
holds the source, every header it includes and their paths. So a source is compiled again when its
own text changes, or that of a header or a `.c` file it includes. If a step fails, or an argument
has a blank in it, `$cc` builds the program in one command as before, and its messages and its
status are the answer.

The programs of one source file (the denoiser, RT-primary's accumulation and filter, the model
accumulation, the upsample, Retro's textures) still call `$cc`: they have no unchanged object.

### The shaders

126 kernel mutants are compiled. The others, such as the 10 temporal ones of segment 5.5, are
refused as text and not compiled, as before. 90 of the 126 are one unit each. The 36 of the water
were compiled in three units (the stock one, the reduced-size one and the render stage's), and most
of them change one. The water's clean file is now compiled first, and a unit of a mutant whose
preprocessed text is the same as the clean file's is not compiled again.

The compiles of one group run side by side, as jobs of `make`. `mtl_later` writes one target for a
mutant into a makefile in the check's scratch directory, and `mtl_wait` runs `make -k` on it. Each
target writes its status and the compiler's messages into a directory of its own. `mtl_wait` then
reads the status of each target it expects, so a failed compile is reported by the mutant's name,
and so is a target that never ran. At most four run at a time, fewer on a host with fewer CPUs: the
number the check already gave to `make` for its build of `ref_metal`. The shell starts no child of
its own in the background and waits on no pid, as point 1 of
`docs/decisions/0016-harness-supervision.md` asks. With the Metal compiler, a mutant is counted only
when it compiled.

Without the Metal compiler, as on the CI runner, no shader is compiled and only the C part does less
work.

### The same cases

A copy of the old check and one of this slice's first version, which started the compiles from the
shell, ran with a trace that writes a line each time a counter of the check goes up, with the names
of the case, and a checksum and the first failure line of the last test output. The old check's
2,956 lines were all in the new trace, and the set of shader texts with the compiler's status and
the check's output were the same. 57 compiles of a water unit were left out. After `make` took the
compiles over, the trace was not run again: the check's `ok` line, which prints the counters, is the
same as before.

Faults planted in a copy:

- `cco` takes an object by the file's name alone. Every group that uses `cco` for its mutants went
  red (`passes the ... mutant`). Two mutants were still refused, since their files have names of
  their own: one of the nine of the reader parity test, and the device line's.
- A bad line at the end of each kernel mutant that is compiled. All 126 were reported as not compiling.
- 40 stand-in compiles, 5 of them failing: the 5 names were reported, in `/bin/sh` and in `/bin/dash`. With one
  target taken out of the makefile, or its recipe killed, that one was reported.

The check holds the rule of `cco` itself: it builds a small program, changes its header and builds
it again.

### Times

One run each, on a shared host with 12 CPUs. The first two columns ran one after the other, the
second of them with this slice's first version:

| Run | Before | After | After, with `make` |
| --- | --- | --- | --- |
| every mutant | 458 s | 262 s | 282 s |
| `CHECK_REF_METAL_MUTANTS=0` | 72 s | 75 s | 83 s |

The gain is in the run with every mutant: a push to `main`, the nightly run, `GATE_ALL=1`, and a
change for which `tests/ci-map.txt` asks for the mutants. An ordinary change, whose mutants are left
out, gains nothing (75 s for 72 s): there is little to take again, and the preprocessing costs a few
seconds.

The groups that changed most, with every mutant, from the traced runs of the first version (513 s
and 380 s, one each; the host was busier in the second, where groups this slice does not touch took
up to a third longer):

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

What is left is mostly the test programs' own runs (the colour-space probe, the model light) and the
text checks (`awk`, `sed`, `grep`), which are as before.

### `map-kind-case`

`tests/check-ci-map.sh` has a case with a `Mutants` line, in that letter case: it must not be
taken for a second group. The mutant `kind-as-written` compares the kind as it is written
and is refused by that case.

Replaced by PERF5: such a line is refused (`map-kind:*`).

## Slice 3: `tests/check-bench.sh`

### Where the time went

A run with a time stamp at each case and mutant: the 55 cases took 490 s and 212 s of processor
time, the 127 mutants 1,348 s and 482 s. So three quarters of the time were mutants, and nearly two
thirds were waits. A mutant ran its whole test up to the assertion that refuses it: the last record
of `t_lock_bridge_dead_records` came after all the others, nearly each a lock run that has to give
up, and the last part of `t_lock_bridge` after eight others.

### A mutant runs the part that refuses it

Seven long tests are now lists of parts (`parts`): `t_lock_bridge`, `t_lock_bridge_log`,
`t_lock_bridge_dead_records`, `t_sv_path`, `t_settle`, `t_gate` and `t_prewarm`. The whole test
runs every part, in the order as before. Each part has a shell, a lock state, a store and stubs of
its own, also in the whole test, so a part a mutant runs alone starts as it does when the real tree
passes it.

A mutant names its part (`t_gate:bound`; `t_lock_bridge_dead_records:kept=dup2` for one record).
That part runs first, alone. When it refuses the mutant, the test does. When it passes, the whole
test runs (`mutant_test`), so the rule is the old one: a mutant is red when its whole test passes
it. The line of a mutant whose part passed says so. A part, a record or a call that does not exist
counts as a mutant that passed. In the whole test a part with no function is a failure with its
name, and so is a part that says nothing and ends with a status other than 0.

The second step is there because a part can depend on the host's speed. `gate-no-reading` (the gate
takes any reading for a quiet one) was first given the part `wait`, which counts the readings:
fewer than five refuse it. In the second whole run the mutant took five in time and passed, and the
check was red. The old test would have gone on to its part `bound`, where the mutant always stores
a set that must be refused. It names that part now.

Two things that were made once for each run are made once for each worker: the two older trees out
of `git archive`, which the bridge's test only runs, and the four answers of the real tree in
`store_setup` (the host's name, the two hashes of the inputs, the hash of the case).

`wait_held` and `wait_line` counted 50 or 100 looks at `lock status`, a third of a second each,
also when the lock run they wait for had ended. With its pid they look once more after its end and
stop: that line cannot come any more. While it runs, the bound is the old one. No other wait
changed.

### Three workers

The check runs its cases, then its mutants, in up to three workers: two on a host with 3 or 4 CPUs,
one with fewer. A worker is the same file with `--worker`, so it has its own scratch directory
(below the check's), cleanup list and throwaway repository. `make -k -j` starts them and waits for
them, as in slice 2 and for the same point of record 0016. Each worker goes through the whole list
and takes an item by making its directory; one that cannot list or take an item ends there. The
check then goes through the list: an item with no status 0, a name that is there twice, a worker
that ended early and a worker whose list is not the cases asked for (for the mutants, not the first
worker's) are each a failure. The output of the items is printed in the order of the list, after
the phase. A named test (`tests/check-bench.sh t_gate`) runs in the check's own shell, as before.

`tests/check-ci-parity.sh` takes a test of a variable in capitals before an `exit 0` for a skip, so
`tests/ci-skip-allow.txt` has two entries for `WORKER`, which only the file sets.

The two longest cases and the five mutants that end only at a wait's bound (25 to 50 s) come first
in the lists, so that no worker is left alone with one.

### What a case or a worker leaves running

The first version started make with the number of workers after `-j`. GNU make 3.81, the one macOS
has, then makes a pipe of job slots, hands its write end to every process below it and, before it
ends, reads that pipe until the last holder has closed it. So a process that a case left, or the
lock run of a killed worker, held up the whole check, with no word, for as long as it lived. The
review found it. Now:

- make gets `-j` with no number. There is one target for each worker, and with no number make makes
  no such pipe: 3.81 was tried, and in the source of 4.3 and 4.4.1 (`src/main.c`) `-j` alone is
  `inf_jobs`, 0, and `jobserver_setup` is called only for `job_slots > 1`. Those two also keep the
  pipe from a child that is no make itself (`jobserver_pre_child` in `src/posixos.c`).
- make starts a worker with the descriptors 3 to 9 closed, so a process below it holds none that
  comes from outside, whatever the make.
- What a worker says itself, such as the pid of a process that its case left, goes straight to the
  check's output, so it is there also when the run is cut off.
- A worker that was killed made no clean-up. The check ends the shell of its case, which goes on
  without it, and what is on the worker's cleanup list (TERM, then KILL), names each pid and fails.
  It takes a process for such a shell only when it is in the check's process group and its command
  line is the worker's from the first word to the directory. The words anywhere in the arguments,
  as first written, also fitted the shell of someone who watched that worker by its command line.
- make starts a worker with `exec`, so the worker is its own child. With a shell between the two, a
  TERM to the group ended that shell and then make, and the check took its workers, which were
  still cleaning up, for killed ones: its KILL came before theirs, and a command that ignores TERM
  stayed. The second review found both.
- make sends its workers a TERM of its own, after the group's. The second one could end a clean-up
  that had just begun, so the handler ignores signals until the clean-up has a trap of its own.
- `t_workers` and `t_stopped` start a check in a process group of its own, which a TERM to the real
  check does not reach. While that check started, the TERM left it running for ever; both cases now
  end what they started (`case_start`), and `t_lock_stop_end` ends its plant, which two mutants
  leave. The third review found these.

A process that a case leaves and nothing recorded is named and not ended, as before (FIX354). It is
found by the scratch directory in its arguments, so one without it is still not seen, but it holds
up nothing any more.

The case `t_workers` gives the runner short lists: a case that fails, a name used twice, a worker
with another list, a process that is left, a worker that is killed beside two bystanders, and a TERM
to the group while a case holds a command that ignores it; and without a worker a part
with no function, a part that fails by its status, a mutant that its part passes, and an item that
cannot be listed or taken. Twenty mutants of the file itself drop one rule each. The case took
12 s and the first 18 of the mutants 56 s added up, spread over the workers (load 17).

### The same cases and mutants

The slice was built, compared and reviewed on a base that had FIX492 and FIX301, and it lands ahead
of both. On that base the names of the old run and of a whole run of the new check were compared: 55
cases and 127 mutants in both. The 128th mutant, `edits-dropped`, which compares the list of the
files, is in both too; the old check did not count it, and the ok line does now. `t_workers` and its
20 mutants came after that comparison, which made 56 cases and 148 mutants.

The version that lands has 55 cases and 145 mutants. It leaves out the case `t_drift_waits` and the
mutants `bridge-any-token` and `covers-any-caller` of FIX301, and the mutant `other-not-asked` of
FIX492 with its records `eperm0` to `eperm3`. The lanes behind it add theirs.
Its whole run names the other 125 mutants, each refused by the same test, and the 20.

For each of the 127 the test that refuses it is the same as before the slice. The first failure the test said, with pids, times, tokens and paths
left out, is the same text for 122 of them. Four differ in what the message
quotes: a path that is longer now (`novalid`, `crc-no-range`), the shell's word for a TERM
(`settle-no-bound`), and which of two holds `lock status` lists first (`status-held-as-waiting`).
The fifth is `gate-no-reading`, refused by its new part. The check used to print the first line of
the test's output for a mutant; it prints the first failure now, since that line was sometimes the
lock shell's.

Two mutants of `t_gate` can be refused by another assertion than in that run: `gate-no-hold` by the
first or the second of the part `wait`, by whether a second ends between two readings (both were
seen before this slice too), and `gate-no-reading` by `bound`, as above.

Faults planted in a copy, each red and named: a mutant that changes nothing, a record and a call
that do not exist, and a pattern that no longer applies. The faults of the runner are in `t_workers`
now. Two were also tried on the whole runner, before and after, in `t_case` with a process that ran
for 150 s and more:

| Planted | `-j` with a number | now |
| --- | --- | --- |
| a process that nothing recorded | no word for 183 s, until it ended | named by the worker; ended after 153 s, while it still ran |
| the worker killed under its case | no word for 190 s, until the process ended | both pids ended and named, after 6 s |

The 153 s are two looks for what is left, the worker's and the check's, of 30 s each in name: they
count 300 looks, and a look takes longer on a busy host. The killed worker was tried again after the
last change of the clean-up: 2 s.

Signals to the check's process group, as the gate sends them, while two workers each held a command
that ignores TERM (a copy with those two cases, load 13 to 19): INT ended the check with 130 after
3.6 s, twice; TERM with 143 after 3.7 s; TERM with one of the workers killed just before with 143
after 5.8 to 6.6 s, three times. No process and no directory was left in any. The gate sends KILL
after 10 s. A TERM at the start of the nested check of `t_workers` and of `t_stopped`, or 0.4 s
later, and while the two mutants held their plant, ended the check with 143 after 2.2 to 5.2 s;
8 s later nothing was left (11 runs). A TERM to the check's main shell alone waits for the end of
the phase, where it waited for the end of one case.

### Times

One run each, one after the other, both with the time stamps, on a host with 6 CPUs that ran a gate
and other work (load 9 to 18):

| Run | Wall | Processor time |
| --- | --- | --- |
| before | 1,840 s | 695 s |
| after | 444 s | 445 s |
| after, half an hour later, no stamps | 375 s | 446 s |
| with `t_workers` and its first 15 mutants, on a busier host | 668 s | 467 s |
| with 18 of its mutants (load 12 to 16) | 593 s | 468 s |
| the version reviewed, with FIX492 and FIX301, 56 cases and 148 mutants (load 8 to 13) | 416 s | 465 s |
| the version that lands (`b10df8701`), 55 cases and 145 mutants (load 8 to 11) | 398 s | 448 s |

Every row but the last, and the table of the mutants below, are with the cases and mutants of FIX492
and FIX301. The check as it was on the base that this version lands on was not timed.

The 668 s are the host's load and not the new test. The version before it and that one, started
together on the same host (load 28 to 35), took 1,216 s and 1,259 s of wall time and 453 s and 471 s
of processor time. The 182 items that both have took 3,475 s and 3,534 s added up; `t_workers` and
its mutants add 100 s to that, a third of it in wall time.

Added up over the items of the first two runs, the cases took 507 s (490 s before) and the mutants 795 s (1,348 s). So of
the 1,396 s saved, some 540 s are waits and work that are gone, and the rest is the three workers
side by side. The check now keeps about one CPU busy, where it kept 0.4 of one busy.

| Mutants | Wall before | Wall after | Processor before | Processor after |
| --- | --- | --- | --- | --- |
| the 16 of `t_lock_bridge_dead_records` | 262 s | 40 s | 104 s | 13 s |
| the 13 of `t_lock_bridge` | 214 s | 64 s | 65 s | 13 s |
| the 6 of `t_settle` | 146 s | 102 s | 60 s | 25 s |
| `cpu-always-given` | 50 s | 3 s | 20 s | 2 s |
| the 4 of `t_lock_bridge_log` | 48 s | 40 s | 5 s | 3 s |
| the 6 of `t_gate` | 113 s | 86 s | 44 s | 25 s |
| the 10 of `t_sv_path` | 31 s | 8 s | 18 s | 6 s |
| `grant-dir-slash` | 20 s | 1 s | 8 s | under 1 s |
| `status-waiting-as-held` | 26 s | 9 s | 11 s | 6 s |

Processor time falls by a third, not by half. What holds it are the cases, 202 s for 212 s: they
start `bench.sh` some hundreds of times, and one `baseline put` takes about 2 s of processor time
(`t_store` alone 27 s). Fewer calls would be fewer cases. What holds the wall time are waits that
must last: a mutant that takes a bound away is refused when the test's own bound of 20 to 40 s ends
(`settle-no-bound`, `gate-no-bound`, `covers-no-old-hold`), and the test's bound is there for a
loaded host, so it stays.

## Slice 4: how often one tree is gated again

`scripts/gate-times.sh --since` says how many trees were gated more than once and what the repeats
took, a repeat after a green run apart from one after a red or stopped run. The record had the
commit's tree, but not whether the worktree held other changes, so a line now has `dirty`. Older
lines do not have it and count as unknown (`doc/085_unittests.md`, "The gate's record").

## Slice 5: the order of the checks, and four long ones

The median of the three quiet gates was 1,651 s (8 CPUs, four checks at a time). The target is
1,500 s.

### The gate's order

`gate_first` in `scripts/test.sh` was written when other checks were the long ones.
`check-bounded-run`, `check-bench-quake2`, `check-scenario-parsers` and `check-unit-sanitizers`,
220 to 560 s each, were not in it. They started late, by their names, and at the end of the gate one
of them ran beside idle slots. The list has ten names, as before: the longest checks that their
names do not start early, `check-video-menu`, which its name would start last, and
`check-identity-env`. The scheduler itself is as it was.

`check-gate-parallel` stands first. The three gates left out its mutants (116 s); a gate that runs
them, as one for a change of `scripts/test.sh` does, has it for 650 s.

A list of 18 names was tried first, and `check-gate-parallel` failed with it: it makes gates with a
fake of each name in the list, and one of its cases looks for a line among a gate's last 40. Another
of its cases needs `check-identity-env` in the list.

A replay of the scheduler on the recorded seconds of each check gives 1,593 s for the third gate, as
that gate's own line does, and 1,564 and 1,855 s for the other two. In each, slots stand idle at the
end, 330 to 480 s added up.

### `check-ci-map`

Most of its 175 mutants change one line of a workflow, of the map or of the selector, and each had
everything judged again. Now:

- The rules read two halves of the tree: the lists (all but `.github/`) and the flows (`.github/`).
  A half that is the clean tree's byte for byte (`diff -r`) is not read again when the clean tree passed
  that half. `half_cases` holds that a changed byte, a new file and a missing file are each seen, and
  that no half reads the other. One rule of the lists does ask whether `macos.yml` is there; the
  rules of the flows refuse a tree without it. With a comparison that always says "the same" the
  check goes red.
- A mutant of the selector or of `ci-checks.sh` ends at the first failed case that holds the text it
  must be refused with. The cases behind it could not take that line back. Where that case stands
  late, its function runs first, and after it all of them.
- So judged, a mutant does not show that the real run still calls that function and takes its
  status. One mutant of each group (`whole:`) is judged by all the cases, as the real run is, and
  the check is red when a group has none. A text rule, with a mutant of its own (176 now), holds
  that each case line hands its status on. So a group that `sel_cases`, `mut_cases` or `bundle_test`
  (of `check-bench-quake2`) no longer calls, or a case whose status is dropped inside a group, is
  red. That the real run calls `sel_cases`, `base_cases` and `e2e_cases` at all is not checked, as
  before the slice.

### `check-ios`

It took 707 s and used 260 s of processor time: the self-tests of `ios-sim.sh` (400 s) and of
`ios-device.sh` (109 s) and the runs of the device script's mutants mostly wait for bounds and for
fakes that hang, and a wait must last. The first is now one job of a `make`, the second with the
mutants after it is the other. `make -j` has no number, for the reason in slice 3. The check keeps
about half a CPU busy, where it kept a third of one busy, so it still counts as one check for the
scheduler. A job that ends early leaves runs without a status, and each of those is a failure.

### `check-bench-quake2`

It is mostly waits too: a stand-in engine runs for the one second of `seconds=1`. The test of the
bundle is now five parts, and a mutant of it runs the part that has its fault first. When that part
does not refuse it with that fault, the whole test and the test of the bundle's build judge it, as
before. One mutant of each part is judged only so, which shows that the whole test still has the part.

### The same cases and mutants

The lines of `check-ci-map` (176) and of `check-bench-quake2` (80) are the same before and after, in
the same order, before that one mutant. `check-ios` prints only counts, so both versions were run with a trace of what they
judge: 172 names with the text each must be refused with, the same in the same order. Its counts are
the same: 149 mutants, 255 and 147 cases of the self-tests, 205 objects for each target.

Planted in a copy: a job of `check-ios` that is killed after six runs, the sixth with the script
unchanged. Each mutant that did not run was named, and the unchanged one as passed. A TERM to the
group of `check-ios` after 40 and after 70 s ended it in under a second with no process left, as
before the change.

### Times

One run each on the host of the quiet gates, beside one or two other checks (load 2 to 11). Every
mutant ran:

| Check | Wall before | Wall after | Processor before | Processor after |
| --- | --- | --- | --- | --- |
| `check-ci-map` | 588 s | 189 s | 456 s | 182 s |
| `check-ios` | 707 s | 434 s | 261 s | 227 s |
| `check-bench-quake2` | 405 s | 367 s | 155 s | 151 s |

A second run of the three, two at a time, took 206, 446 and 324 s. `check-bench-quake2` gains little
processor time, so most of its difference is waits not made, and one run each does not say how much.
A third took 198, 440 and 317 s. The mutants judged whole came later: with them
`check-ci-map` took 210 s for 185 s and `check-bench-quake2` 340 s for 311 s, one run each.

The three gates left out the mutants of `check-ios` too; so run, it took 427 s, and 572 to 635 s in
the gates. The replay, in seconds for the three gates, with the 2, 75 and 58 s that each gate took
beside its checks (without them, the 1,564, 1,855 and 1,593 s above). Gate 1 was red, and its
`check-bench` ended after 210 s (521 and 515 s in the others), so its column is too low:

| | Gate 1 | Gate 2 | Gate 3 | Median |
| --- | --- | --- | --- | --- |
| As it was | 1,566 | 1,930 | 1,651 | 1,651 |
| The new order alone | 1,482 | 1,820 | 1,573 | 1,573 |
| With the shorter checks | 1,344 | 1,655 | 1,439 | 1,439 |
| With them, and the mutants of `check-gate-parallel` and `check-bench-entry` | 1,491 | 1,798 | 1,584 | 1,584 |

The sum of the checks' seconds falls by 535 to 654 s. These are estimates: no whole gate was run for
this slice.

### Limits

- `check-ios` cannot be shorter than the self-test of `ios-sim.sh`, 400 s of waits in a row. To
  divide its cases would take a change of that script.
- `check-scenario-parsers`, `check-ref-metal`, `check-metalfx-report`, `check-unit-sanitizers` and
  `check-pins` were left as they are.
- `check-bounded-run` and `check-bench` belonged to other work at the time.

## Left

- The shards or a decision against them, and the card's target of 25 minutes for the gate, with
  three gate records on a quiet host after slice 5.
