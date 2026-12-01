# Documents that said what was no longer true (TASK272)

Card: TASK272 (#952), from AR-42 and AR-48 of the architecture review of
2026-11-30: six statements in the tree had drifted from the code, and nothing
would have caught the next drift.

## The six drifts

1. The gate paragraph of `CLAUDE.md` said a changed path that is in no map
   entry, the map, `scripts/ci-select.sh`, `scripts/ci-checks.sh` or under
   `.github/` ran the harness checks with their mutants left out. It does not:
   every such trigger runs every mutant, and only a path that matches an `all`
   glob runs every harness check and leaves the mutants to their `mutants`
   lines (`scripts/ci-select.sh`, rubric item 5 in the header of
   `tests/ci-map.txt`). The paragraph now names the selector's six fixed
   paths, `tests/ci-checks.txt` and `tests/ci-local-only.txt` included.
2. `CLAUDE.md` and the TASK268 runbook called the MD5 parser shared by all
   renderers. It is linked into `ref_metal` and the unit suite only
   (`Makefile`), and nothing in `src` outside `md5.c` calls it yet: the import
   command `cl_md5import.c` copies files and does not parse them. Part 3
   (TASK270) is its first caller. Both say so.
3. The test count: the TASK268 runbook (Tests section) and its index line said
   13 tests; `tests/unit/test_md5.c` has 18. The narrative of the first red run
   (13 tests, 13 failed) is the history and is left alone.
4. `docs/plans/high-resolution.md` P3 gave 800, 900 and 500 line estimates and
   no cards. It now names TASK268 (#942, merged), TASK269 (#943, merged) and
   TASK270 (#944, open), marks the estimates superseded and gives the merged
   sizes of parts 1 and 2 from their squash commits (3,310 and 2,585 lines
   added).
5. The `Makefile` comment on `METAL_FAST_MATH` said macOS only; the iOS app
   ships the same metallib. The comment is fixed and `CLAUDE.md` lists the
   switch.
6. `CLAUDE.md`'s architecture list did not name the menu's seam into the
   renderer: `src/client/menu/vidrules.c` includes `rm_dn_reader.h`,
   `rm_fx_reader.h` and `rm_pres_table.h` from
   `src/client/refresh/metal/common/`. It is the one allowed client-to-renderer
   seam: static inline, `<math.h>` only, no struct crosses the module API.

## The check

`tests/check-doc-claims.sh` (in `tests/ci-checks.txt`, a `fast` line of
`tests/ci-map.txt`) holds three claims, each read over a root so its
self-cases can run it over a scratch copy with one fault:

- a count: a line that names a `tests/unit/test_*.c` file in the form
  `file (N tests)` or a Markdown link on the file name followed by `: N tests`, must give the file's
  number of lines that start with `TEST(`; no other "N tests" is read;
- the trigger list: each fixed path of the case in `scripts/ci-select.sh`
  that sets `fwhy` is named in the gate paragraph of `CLAUDE.md`;
- the seam: a quoted include from `src/client/menu/` into `src/client/refresh/`
  points into `metal/common/` and at a header with no function definition at
  brace depth 0 that is not `static inline`.

Self-cases (each refused by its own line): a wrong count in each of the two
forms, a count of a file that does not exist, `scripts/ci-select.sh` and
`.github/` dropped from the paragraph, a menu include into `refresh/files/`,
an include of a header with an external function, one with a `static` function
that is not `inline`, and a missing header; an all-inline header is accepted.
On the real tree: the 13 in the TASK268 runbook is refused (`claims 13 tests
of tests/unit/test_md5.c, which has 18`), and so is `tests/ci-local-only.txt`
removed from the paragraph.

The grammar is narrow on purpose: a count in prose (`yq2test: 462 tests`, a
round of a card) is not a claim about a file.

## Review round 1

All three passes noted that the check could pass vacuously: if a wording
change stopped the `count_claims` patterns matching, or `vidrules.c` moved out
of what `menu_claims` reads, no claim was found and nothing failed.
`trigger_claims` already failed closed. The check now has a floor: a root with
no count claim, or no menu include into `src/client/refresh/`, is refused by
its own line. The real tree has 2 count claims and 3 menu includes. Two
self-cases (`floor-count`, `floor-menu`) show each refusal.
