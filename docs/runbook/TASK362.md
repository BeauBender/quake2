# TASK362: the lines that apply a tested helper are held by a check

## What was missing

FIX105, FIX262 and FIX421 each added a pure helper with a unit test that calls
the helper itself. The product's own call could be deleted with everything
green (architecture review of 2026-12-21, AR-3).

## The check

`tests/check-call-sites.sh` holds one table, a row per site: file, function,
fix, the preprocessor conditional the body may hold, and the text the body
must hold. The text is written without comments: they are taken out of the
body, so a row with a `//` or a `/*` outside a string is refused. White space
does not matter. The header says what else a row may hold, what the check
refuses and what it does not catch. A new site is a new row at the end of the
table; the mutants of a row are made from it.

It reads source only: no compiler, no lock, under 10 s with its mutants on an
8-core host. `scripts/test.sh` runs it with the other checks, and CI runs it
in the `fast` group. It is not in the quick stage of `scripts/test.sh`.

## Each line undone by hand

Each block is a scratch copy of the four files with one product line undone or
moved, then `tests/check-call-sites.sh <copy>`. Each exited 1.

FIX105, the result of `S_VorbisWavinfo` ignored (the call stays, the refusal
goes):

```
check-call-sites: FIX105: src/client/sound/ogg.c: OGG_LoadAsWav: the body no longer holds: if (!S_VorbisWavinfo(stb_vorbis_stream_length_in_samples(ogg2wav_file), ogg2wav_file->sample_rate, ogg2wav_file->channels, info)) { ... return; } final_buffer = Z_Malloc(info->samples * sizeof(short)); (the header of tests/check-call-sites.sh says what a row holds and what is refused)
```

FIX105, `if (!S_VorbisDecoded(info, read_frames))` replaced by `if (0)` (one
line per row of the function):

```
check-call-sites: FIX105: src/client/sound/ogg.c: OGG_LoadAsWav: the body holds if (0) (the header of tests/check-call-sites.sh says what a row holds and what is refused)
check-call-sites: FIX105: src/client/sound/ogg.c: OGG_LoadAsWav: the body holds if (0) (the header of tests/check-call-sites.sh says what a row holds and what is refused)
```

FIX105, the `S_VorbisWavinfo` block moved below the `Z_Malloc` it bounds:

```
check-call-sites: FIX105: src/client/sound/ogg.c: OGG_LoadAsWav: the body no longer holds: if (!S_VorbisWavinfo(stb_vorbis_stream_length_in_samples(ogg2wav_file), ogg2wav_file->sample_rate, ogg2wav_file->channels, info)) { ... return; } final_buffer = Z_Malloc(info->samples * sizeof(short)); (the header of tests/check-call-sites.sh says what a row holds and what is refused)
```

FIX105, the `S_VorbisDecoded` block moved below `*buffer = final_buffer;`:

```
check-call-sites: FIX105: src/client/sound/ogg.c: OGG_LoadAsWav: the body no longer holds: if (!S_VorbisDecoded(info, read_frames)) { ... return; } *buffer = final_buffer; (the header of tests/check-call-sites.sh says what a row holds and what is refused)
```

FIX262, `CL_StartPrecache();` removed:

```
check-call-sites: FIX262: src/client/cl_main.c: CL_Precache_f: the body no longer holds: return; } CL_StartPrecache(); (the header of tests/check-call-sites.sh says what a row holds and what is refused)
```

FIX421, `rm_safe_area_corners(w, h, &safe, corner);` removed:

```
check-call-sites: FIX421: src/client/refresh/metal/common/rm_safe_window.h: rm_safe_window: the body no longer holds: if (SDL_GetWindowSize(win, &w, &h) && rm_corner_insets(win, corner)) { rm_safe_area_corners(w, h, &safe, corner); r->x = safe.x; r->y = safe.y; r->w = safe.w; r->h = safe.h; (the header of tests/check-call-sites.sh says what a row holds and what is refused)
```

FIX421, the iOS condition around the menu's empty bar removed:

```
check-call-sites: FIX421: src/client/menu/qmenu.c: Menu_DrawStatusBar: the body no longer holds: #if !defined(__APPLE__) || !TARGET_OS_IOS else { Draw_Fill(0, VID_HEIGHT - 8 * scale, VID_WIDTH, 8 * scale, 0); } #endif (the header of tests/check-call-sites.sh says what a row holds and what is refused)
```

## The sweep over possible rows

338 rows were tried at the end of the table in a scratch copy: 323 drawn from
the real sources of the client, the server, `src/common` and the game in 25
kinds (calls with and without a string, assignments, `x++;`, `if` blocks over
several lines with and without ` ... `, character literals, backslashes, lines
under a guard, eight with a comment left in, and so on), and 15 mostly
malformed texts. The rules read all of them, then the mutants ran for the rows
the rules accept.

| Result | Rows |
| --- | --- |
| accepted | 279 |
| refused: the body holds the text twice (`mutant drop-line-... was NOT refused`) | 35 |
| refused: the row's guard is `#if 0` (`mutant hashif0 ... was NOT refused`) | 2 |
| refused: a comment left in the text (`the body no longer holds`) | 8 |
| refused: a conditional that is not the row's guard | 3 |
| refused: a malformed text (`the body no longer holds`) | 11 |

With its line deleted from a copy, each of the 275 accepted rows that come from
a source was refused by the rules alone. The first run of the sweep had also refused
healthy rows for a string, for a line without a space, for a closing brace
followed by another, for an `if` on the same line before the text, and for a
`...` inside a string; those are fixed.

## Each rule deleted by hand

Each rule of the awk program, of `row()` and of `rows()` was deleted or
weakened in a scratch copy of the check, which was then run whole. Each copy
in the table exited 1.

| Rule | What turns red |
| --- | --- |
| removal of spaces, of tabs (each) | the unchanged tree is refused: `the body no longer holds` |
| removal of CR | the CR copy of a row's file is refused: `a CR copy of FIX105 OGG_LoadAsWav was refused` |
| `/* */` comments, their state, their end | the unchanged tree is refused |
| a comment goes on to the next line | `CL_Precache_f: the body holds if (0)` (the harmless two-line comment) |
| `//` comments | `decoded-line-commented ... was NOT refused` |
| string literals | the harmless `"... /*"` is refused |
| char literals | the harmless `'"'` line is refused |
| a backslash escape in a literal | the harmless `"\"/*"` is refused |
| a literal ends at its quote | the harmless `'"'` line is refused |
| `NAME(` starts at column 0 | `the function is defined 5 times` on the unchanged tree |
| `defs == 0` | `gone: wanted 'the function is gone'` |
| `defs > 1` | `twice: wanted 'the function is defined 2 times'` |
| `#if` | `hashif0 was NOT refused` |
| `#ifdef` | `#ifdef X was NOT refused` |
| `#ifndef` | `#ifndef X was NOT refused` |
| `#elif` | `#elif X was NOT refused` |
| `#else` | `#else was NOT refused` |
| a directive starts the line | the harmless string holding `#if` is refused |
| the row's own guard is allowed | the unchanged tree is refused |
| the body ends at the column-0 `}` | `precache-in-next-function ... was NOT refused` |
| `if (0)` | `if0 was NOT refused` |
| `if (false)` | `corners-if-false: wanted 'the body holds if (false)'` |
| no brace inside `...` | `decoded-return-in-else was NOT refused` |
| the text after `...` must be there | `drop-line-892 ... was NOT refused` |
| a later occurrence of the text is tried | the harmless earlier `if (!S_VorbisDecoded(...` line is refused |
| a blank line is no held line | `drop-line-894 ... was NOT refused` |
| a text is more than braces and white space | `text ' ': wanted '... the body no longer holds', got: accepted` |
| a text keeps its comments, which the body has lost | `text 'CL_StartPrecache(); // x();': wanted '... the body no longer holds', got: accepted` |
| `...` is a gap only with its spaces | `text 'CL_PrepRefresh();...return;': wanted '... the body no longer holds', got: accepted` |
| the reflow changes at least one file | `the reflow changed no file` (with its three edits deleted) |
| the lines of the text before `...` are held | `comment of FIX262 ... did not change the file` |
| a missing field | `missing-field: wanted 'a row is missing a field', got: accepted` |
| a missing field fails the row | `missing-field was NOT refused` |
| a missing file | `file-gone: wanted '... the file is gone'` |
| awk's status is read | `drop-line-886 ... was NOT refused` |
| a refusal by awk fails the row | `drop-line-886 ... was NOT refused` |
| one bad row fails the run | `bad-row-first was NOT refused` |
| an empty table | `empty-table: wanted 'the table is empty', got: accepted` |
| an empty table fails the run | `empty-table was NOT refused` |

Not proven by a red run:

- The lines of the text after `...` are held. This chooses which lines the
  drop-line mutants remove; without it the check is green with 84 mutants, not
  88.
- A line of braces alone is no held line, the result-ignored mutant is made
  only for a text that starts with `if (`, and the reflow leaves lines with a
  literal or a comment alone. No row of the table needs these; without the
  first the check is green with 96 mutants. Rows of the sweep need them, and
  for a character literal a row for `MD5_ExpectPunct(lex, '(')` in `md5.c`.
- The words `awk failed`. Only an awk that fails and prints nothing reaches them.
  The refusal itself is proven above.
- `return 1` after "the file is gone". Without it awk fails on the missing
  file and the row is still refused, with a second line.
- `read -r`. No row of the table holds a backslash.
- `|| exit 1` after the run of the table. `set -e` stops the script without it.

Four pieces that no run could turn red, because they changed nothing, are
gone: a flag in `die()`, a special case for the guard `"-"`, the space put
where a comment was, and a length test in `lineof()`.
