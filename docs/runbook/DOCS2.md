# The docs after TASK225, TASK168 and TASK286 (DOCS2)

Words only (#1357). In `tests/check-bounded-run.sh` only the header comment changed. The card files are
history, so each keeps what it recorded and says what changed since.

| Where | Before | After | Proof in the tree |
|---|---|---|---|
| `CLAUDE.md`, the harness process-control rule | no new card to harden `scripts/lib/bounded.py` (retired by #762) or the lock's identity code | `bounded.py` is no longer frozen: a wrapper of the supervisor since #762 | the docstring of `scripts/lib/bounded.py`; [record 0016](../decisions/0016-harness-supervision.md), point 5 |
| [FIX321](FIX321.md), the knobs and Q3 | five delay knobs; the `partial` case holds `stop()` at its CONT | the fifth knob and the hold are removed since TASK225 | `unset` at the start of `tests/check-bounded-run.sh` |
| [TASK225](TASK225.md), Tests | The four pymutants | The ten pymutants, named | the `pymutant` lines of `tests/check-bounded-run.sh` and its last line |
| [FIX191](FIX191.md), The proof | The check makes the stop file after 15 s at the latest | once the probe has exited; 15 s is the writer's own bound | case `engine-escaped-log` of `tests/check-metalfx-report.sh` |
| [FIX191](FIX191.md), The proof | Mutant `engine-leftover-unbounded` | gone since TASK225; `engine-drain-unbounded` | the `mutant engine-drain-unbounded` line of the same check |
| [TASK158](TASK158.md), twice | `r_rt_water_hits` default `0` | `1` since TASK168 | `Cvar_Get("r_rt_water_hits", "1", ...)` in `rm_rtwaterscene.c`; [TASK168](TASK168.md) |
| [INDEX](INDEX.md), TASK286 | asserts the group and `cancel-in-progress: false`, with three mutants | also refuses any `if` and `needs`; nine workflow mutants, each held to its own refusal | `wf_yaml` and the `wf_mutant` lines of `tests/check-card-acceptance.sh` |
| `tests/check-bounded-run.sh`, header | nine mutants | ten mutants | its last line, "pyprobe and its 10 mutants" |
