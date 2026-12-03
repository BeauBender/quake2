# A default a runbook claims for a cvar is checked against the code (TASK293)

`docs/runbook/TASK158.md` said `r_rt_water_hits` had default `0` at two places, while the code
default is `1`. The flip was TASK168 (commit `16f9297e`, 2026-11-24, found with
`git log -S'"r_rt_water_hits", "1"' -- src`). TASK158.md is a historical record, so its text stays
and a dated note says the default changed.

## The check

`tests/check-runbook-defaults.sh [runbook-dir] [src-dir]` (bash, grep and sed only, no compiler) takes each
claim written as a cvar name in backticks, an opening parenthesis, then the word default and its value in backticks (optionally after `archived,`; no `)` or backtick
between the name and the word) in `docs/runbook/*.md` and compares the value with the second argument of
`Cvar_Get("cvar", "N"` in `src`. A claim of a cvar with no `Cvar_Get` is refused. A claim that
the marker `(was default ` follows directly is a history note and is skipped; another claim on the same line is still checked.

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

## Rework round 1

The spec review found that the script had no committed self-cases (I1). It now runs five on scratch
copies under `mktemp -d` before the real check, each with its expected message: a changed default
(refused, "claims default 9, Cvar_Get says 1"), a marked claim (accepted), an unknown cvar (refused,
"has no Cvar_Get in src"), the old TASK158 text with default `0` and no marker (refused), and a second,
unmarked, wrong claim on a marked line (refused). The marker now exempts only the claim it directly
follows (N1), not the whole line. Revert proof: with a rule removed, the script stops at that rule's
self-case (changed-default rule off: "self-case 'changed default': rc 0, wanted 1"; marker strip off:
"self-case 'marked line': rc 1, wanted 0"; unknown-cvar check off: "self-case 'unknown cvar': message
lacks"; whole-line skip back: "self-case 'second claim on a marked line': rc 0, wanted 1"). The INDEX
typo (N2) and the tool list in this file (N3: bash, grep and sed) are fixed.
