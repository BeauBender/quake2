# TASK294: shapes the check of write opens did not see

`tests/check-qfopen-sites.sh` ([TASK283](TASK283.md)) reads C as text. It helps
an author who forgets a guard; it does not stop one who means to hide an open.
No line of `src` changed, and the 24 sites and their baseline are the same.

| Shape | Now | Self-cases |
| --- | --- | --- |
| `return`, `else` or `do` in column 0 before the open | a call, not a declaration | `return`, `else`, `do` |
| `?`, or a comma outside inner parentheses, in the guard's condition | the guard does not count | `\|\| over ? 0 : 0`, `\|\| 0, 0` |
| `goto` in the guard's `{ }` block | the guard does not count | one |
| a name defined twice in one file | a guard counts for the opens of its own definition | a second definition; one in `#ifdef _WIN32`, which TASK283's `#if` rule refused already |
| a line that ends in `\`, a directive or a `//` comment | read as one line with the next, as C does | an `#endif` that belongs to a `#define`; a `return;` that belongs to a comment |
| `#define` of `FS_SafeRelativeName`, `RTP_NameOk`, `CL_DownloadFilter` or `strstr` in a scanned file | refused, with the name and the file | one |

With the rule of a row taken out, on a copy of the tree, the check says
`self-case '...' was accepted` for that row's cases. The `#ifdef` twin is
accepted once the `#if` rule is taken out too.

## Known limits

They are in the header of the script too. A search of `src`
with `grep` on 2026-12-27 found none of them.

- `open()` with its flags as a number (`open(x, 0x601, 0644)`) or in a macro;
- a macro that stands for `fopen`, a function pointer to it, `fopen64`, `popen`;
- a code line that starts with `*` and a space (`* (FILE **)p = fopen(x, "w");`):
  it looks like a line of a block comment;
- a `goto` that jumps over the guard.
