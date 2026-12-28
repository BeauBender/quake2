# TASK373, slice 2: a measured criterion is ticked with the runner's record

The rule and its limit are decisions 6 and 7 of
[record 0015](../decisions/0015-acceptance-verdicts.md).

## How to write it

Name the benchmark case in the criterion:

```
- [ ] The stock look reaches 60 frames a second (bench: preset-5k-stock)
```

Measure it, then tick the box and paste the `record` line under it, with two
spaces in front and outside a code block:

```
- [x] The stock look reaches 60 frames a second (bench: preset-5k-stock)
  record case=preset-5k-stock case_hash=c-55f2c15156b3 commit=0123456789abcdef0123456789abcdef01234567 runs=3 metric=fps median=61.5 quiet=yes game_mode=on source=system
```

The figures in this example are made up. `scripts/bench/bench.sh baseline put
<case> <commit>` prints the line when it stores a baseline, and `baseline get`
prints it again without a measurement. The commit in it is the one the runs
were made at.

A card with a label for hardware (`$hardware` in `scripts/card-acceptance.sh`)
names a case like this, or a `.sh` file below `scripts/` or `tests/`, in its
acceptance section, or says `no command: <reason>` there.

## What is refused

The refusal says which of these it is: no record of the case; a record of
another text of the case file (the hash differs); no full commit; no runs,
metric or median; not `quiet=yes`; not `source=system`; not `game_mode=on`
where the settings of the case have `game_mode=1`; a case that does not exist;
a marker with no case name. An unticked, moved or dropped criterion is judged as before, but in a
ticked one with a marker "dropped:" right after a word ("frames dropped: 0") is
a result, not a verdict.

A case file that is edited after the measurement refuses the old record: a new
setting is a new measurement.

`source` says who read the state of the host, as `drift` prints it: `stub` is a
stand-in of the self-test, `unknown` a run that does not say. A line printed
before TASK399 has no `source` and is refused too. Nobody had pasted one then;
`baseline get` prints a stored baseline's line anew, with the field.

## What is not checked

- A benchmark command that is written out (`scripts/bench/bench.sh baseline put
  <case> HEAD`) without the marker: its tick is not held to a record. On an open
  card for hardware with no marker at all the comment asks for the marker
  instead; a marker in another criterion of the card keeps it silent.
- A marker in another form, such as `[bench: null-sleep]` or one with
  `**bench**` in it: a marker is only read in the plain form `(bench: <case>)`,
  with or without backticks. The literal `<case>` is that form, quoted, and asks
  for no record.
- That the record is genuine, that its commit holds the change, or that the
  median reaches the figure in the criterion. A reviewer reads those.
- A command written another way, such as `make macos-app`: the comment says
  that the card names none, and a `no command:` reason answers it.
- A label that is added after the card was opened: the workflow runs when an
  issue is opened or edited, so the next edit of the text finds it.

## The proof

`tests/check-card-acceptance.sh` (its parts record, command and failure, and its mutants
`rec-*` and `cmd-*`) and the cases `t_store` and `t_record` of
`tests/check-bench.sh`. `t_record` gives the line that the runner printed to
`card-acceptance.sh check`: a field renamed on one side alone is red (TASK399).
No issue and no workflow run on GitHub was used.
