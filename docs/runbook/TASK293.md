# A default a runbook claims for a cvar is checked against the code (TASK293)

`docs/runbook/TASK158.md` said `r_rt_water_hits` had default `0` at two places, while the code
default is `1`. The flip was TASK168 (commit `16f9297e`, 2026-11-24, found with
`git log -S'"r_rt_water_hits", "1"' -- src`). The runbook is a historical record, so its text stays
and a dated note says the default changed.

## The check

`tests/check-runbook-defaults.sh [runbook-dir] [src-dir]` (awk and grep only, no compiler) takes each
claim written as a cvar name in backticks, an opening parenthesis, then the word default and its value in backticks (optionally after `archived,`; no `)` or backtick
between the name and the word) in `docs/runbook/*.md` and compares the value with the second argument of
`Cvar_Get("cvar", "N"` in `src`. A claim of a cvar with no `Cvar_Get` is refused. A line that carries
the marker `(was default ` is a history note and is skipped.

## First run on the tree before this card

Nine lines match the loose form; the pattern matches 7 claims on 7 lines. Two were refused, both
TASK158 (`:10` and `:150`: claims `0`, code says `1`); the other five agree with `Cvar_Get`. Fewer
than 20 hits, so the marking is in this card. Disposition: both marked, in place, with
`(was default `0` when written; `1` since TASK168, 2026-11-24, see doc/040_cvarlist.md)`.

## Self-cases (scratch copies of TASK56.md and TASK158.md)

| case | result |
| --- | --- |
| unchanged copies | ok, rc 0 |
| `r_rt_sunfloor` claimed `0.9` (code `0.5`) | FAIL, rc 1 |
| the same line with `(was default `0.5`)` added | ok, rc 0 |
| claim of `r_rt_nosuchcvar` | FAIL, "has no Cvar_Get in src", rc 1 |
| TASK158 markers removed again (revert proof) | FAIL on `:10` and `:150`, rc 1 |

The check is in `tests/ci-checks.txt` and as a `fast` line of `tests/ci-map.txt`.
