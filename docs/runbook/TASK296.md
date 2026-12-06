# TASK296: check-script-imports, the allow-listed-file spellings it missed

`tests/check-script-imports.sh` (TASK289) kept `scripts/pins/rtvar.py` from
putting `scripts/metalfx-report` on `sys.path`, but five spellings in an
allow-listed `.py` file got past it. Each is now refused, and each has a
self-case that the parent check accepted and this one refuses, with a revert
proof (a copy of the check with the one rule taken out accepts the case).

| Case | Spelling | Rule |
| --- | --- | --- |
| `dirname`, `dirname2` | `MF = join(ROOT, "scripts", "metalfx-report", "mfx.py")` or `"%s/scripts/metalfx-report/mfx.py" % ROOT`, then `sys.path.insert(1, os.path.dirname(MF))` | a `sys.path` line in an allow-listed `.py` that puts a `dirname(` on the path is refused unless it names `__file__` |
| `percent` | `"%s/scripts/metalfx-report" % ROOT` | the scan also reads a path that ends before a `%` format |
| `trailing` | `"scripts", "metalfx-report", ""` | the scan also reads a directory followed by an empty element |
| `shutilline` | a path assigned on a line that also calls `shutil.` | the exemption holds only for a path after the `shutil.<fn>(` or `os.makedirs(` call on its line |

Not changed: a file path with a dot, assigned on a line of its own (the real
`MFX = join(ROOT, "scripts", "metalfx-report", "mfx.py")` of `rtvar.py`, which
`shutil.copy2` then copies), is still accepted there; only the `dirname(` use
on a `sys.path` line is refused. The base variable (`SC = join(ROOT, "scripts")`)
and pathlib (`ROOT / "scripts" / "metalfx-report"`) spellings are a text lint's
blind spots and are listed as known limits in the check's header.

## Round 1

Panel on head 30bba96: the correctness pass blocked on two shapes in the
`shutil.`/`os.makedirs(` exemption, and the notes asked for a `"."` element
and a longer limits list. Changes, each with a self-case and a revert proof:

| Case | Spelling | Rule |
| --- | --- | --- |
| `mkspace` | `os.makedirs (T); D = join(ROOT, "scripts", "metalfx-report")` | the call is also read with a space before its paren (`os.makedirs (`, `shutil.copy2 (`); a path outside its parens is not exempt |
| `after` | `shutil.copy2(A, B); D = join(ROOT, "scripts", "metalfx-report")` | the exemption ends at the call's closing paren (the end of the line if unclosed), so a later statement is refused; both cases are proved by the `position` revert |
| `dot`, `dot2` | `"scripts", "metalfx-report", "."` and `"/scripts/metalfx-report/."` | the trailing-element rule also reads a `"."` or `'.'` last element and a `/.` suffix |
| `mkok` | `os.makedirs (join(tree, "scripts", "metalfx-report"), exist_ok=True)` | accepted: a path inside the spaced call is still exempt |

Known limits added to the header: a paren inside a string literal ends an
exempt call early (the safe side); a `__file__` anywhere on the line, a comment
included, lifts the dirname rule, which refuses every allow-listed `sys.path`
line with `dirname(` and no `__file__`; `.format(...)` and
`os.path.split(...)[0]`; an assignment (walrus) inside an exempt call's
arguments. Not widened: `sys.path` extend, slice and `+=` detection (a
follow-up card).

## Round 2

Panel on head 271cbec: the correctness pass found two Importants and three
notes. Changes, each with a self-case and a revert proof (`parent` is the
`origin/main` check, `271cbec` the round-1 head; 0 is accepted, 1 refused):

| Case | Spelling | Rule | parent | 271cbec | head |
| --- | --- | --- | --- | --- | --- |
| `walrus16` | `os.makedirs((D := join(ROOT, "scripts", "metalfx-report")))` | no exemption when the exempt call's span holds `:=` (`walrus`) | 0 | 0 | 1 |
| `walrus17` | the same with a space before the paren | `walrus` | 1 | 0 | 1 |
| `strparen4`, `strparen4s` | `shutil.copy2(A, "(x"); D = join(ROOT, "scripts", "metalfx-report")`, also single-quoted | the paren-depth loop skips `"..."` and single-quoted strings, a backslash escaping the next character (`strparen`) | 0 | 0 | 1 |
| `strparen22` | `os.makedirs(join(T, "(")); D = ...` | `strparen` | 0 | 0 | 1 |
| `strparen21` | `shutil.copy2(A, ")"); D = ...` | refused before and after | 0 | 1 | 1 |
| `dotlit` | `"scripts", "metalfx-report", "a"` | the `"."` and `'.'` trailing alternative now holds a literal dot, so a one-character last element is not a trailing element; accepted | 0 | 1 | 0 |

Header limits: the walrus line is gone (now refused); the string-paren limit
now names triple-quoted strings and strings that run over the end of the
line; only the first exempt call on a line is exempt; `"%s/scripts/<dir>/." %
ROOT` and a `//` suffix are not read; a one-character last element other than
a dot is not read as a trailing element.
